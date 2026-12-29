#define _POSIX_C_SOURCE 200809L
#include "bbpkg/fetch.h"
#include "bbpkg/zip.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { MAX_HTTP_HEADERS = 65536 };

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int remaining_ms(int64_t deadline) {
    int64_t left = deadline - now_ms();
    if (left <= 0) return 0;
    return left > 300000 ? 300000 : (int)left;
}

static bool parse_url(const char *url, bool *https, char *host, size_t host_cap,
                      char *port, size_t port_cap, char *target, size_t target_cap,
                      char *err, size_t err_cap) {
    const char *p = NULL;
    if (strncmp(url, "http://", 7) == 0) {
        *https = false;
        p = url + 7;
    } else if (strncmp(url, "https://", 8) == 0) {
        *https = true;
        p = url + 8;
    } else {
        snprintf(err, err_cap, "unsupported URL scheme");
        return false;
    }

    const char *host_start = p;
    const char *host_end = NULL;
    if (*p == '[') {
        host_start = p + 1;
        host_end = strchr(host_start, ']');
        if (!host_end) {
            snprintf(err, err_cap, "malformed IPv6 host in URL");
            return false;
        }
        p = host_end + 1;
    } else {
        while (*p && *p != ':' && *p != '/' && *p != '?' && *p != '#') p++;
        host_end = p;
    }
    size_t hlen = (size_t)(host_end - host_start);
    if (hlen == 0 || hlen >= host_cap) {
        snprintf(err, err_cap, "invalid host in URL");
        return false;
    }
    memcpy(host, host_start, hlen);
    host[hlen] = '\0';

    if (*p == ':') {
        p++;
        const char *port_start = p;
        while (*p >= '0' && *p <= '9') p++;
        size_t plen = (size_t)(p - port_start);
        if (plen == 0 || plen >= port_cap) {
            snprintf(err, err_cap, "invalid port in URL");
            return false;
        }
        memcpy(port, port_start, plen);
        port[plen] = '\0';
        unsigned long pv = strtoul(port, NULL, 10);
        if (pv == 0 || pv > 65535) {
            snprintf(err, err_cap, "port out of range in URL");
            return false;
        }
    } else {
        snprintf(port, port_cap, "%s", *https ? "443" : "80");
    }

    if (*p == '\0') {
        snprintf(target, target_cap, "/");
    } else if (*p == '/') {
        const char *frag = strchr(p, '#');
        size_t tlen = frag ? (size_t)(frag - p) : strlen(p);
        if (tlen == 0 || tlen >= target_cap) {
            snprintf(err, err_cap, "URL path too long");
            return false;
        }
        memcpy(target, p, tlen);
        target[tlen] = '\0';
    } else {
        snprintf(err, err_cap, "malformed URL path");
        return false;
    }
    return true;
}

static bool wait_fd(int fd, short events, int64_t deadline, char *err, size_t err_cap) {
    for (;;) {
        int left = remaining_ms(deadline);
        if (left <= 0) {
            snprintf(err, err_cap, "network request timed out");
            return false;
        }
        struct pollfd pfd = {.fd = fd, .events = events};
        int rc = poll(&pfd, 1, left);
        if (rc > 0) return true;
        if (rc == 0) {
            snprintf(err, err_cap, "network request timed out");
            return false;
        }
        if (errno != EINTR) {
            snprintf(err, err_cap, "poll failed: %s", strerror(errno));
            return false;
        }
    }
}

static int connect_tcp(const char *host, const char *port, int64_t deadline,
                       char *err, size_t err_cap) {
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *res = NULL;
    int gai = getaddrinfo(host, port, &hints, &res);
    if (gai != 0) {
        snprintf(err, err_cap, "cannot resolve '%s': %s", host, gai_strerror(gai));
        return -1;
    }
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        int s = socket(ai->ai_family, ai->ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC,
                       ai->ai_protocol);
        if (s < 0) continue;
        int rc = connect(s, ai->ai_addr, ai->ai_addrlen);
        if (rc == 0) { fd = s; break; }
        if (errno == EINPROGRESS) {
            if (wait_fd(s, POLLOUT, deadline, err, err_cap)) {
                int so_err = 0;
                socklen_t slen = sizeof so_err;
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 && so_err == 0) {
                    fd = s;
                    break;
                }
                snprintf(err, err_cap, "connect failed: %s", strerror(so_err));
            }
        } else {
            snprintf(err, err_cap, "connect failed: %s", strerror(errno));
        }
        close(s);
        if (remaining_ms(deadline) <= 0) break;
    }
    freeaddrinfo(res);
    if (fd < 0 && !err[0]) snprintf(err, err_cap, "unable to connect to %s:%s", host, port);
    return fd;
}

typedef struct {
    int fd;
    SSL *ssl;
} Transport;

static bool transport_write_all(Transport *t, const void *buf, size_t len,
                                int64_t deadline, char *err, size_t err_cap) {
    const uint8_t *p = buf;
    while (len > 0) {
        if (t->ssl) {
            int n = SSL_write(t->ssl, p, (int)(len > 16384 ? 16384 : len));
            if (n > 0) { p += n; len -= (size_t)n; continue; }
            int ssl_err = SSL_get_error(t->ssl, n);
            if (ssl_err == SSL_ERROR_WANT_READ || ssl_err == SSL_ERROR_WANT_WRITE) {
                short ev = ssl_err == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT;
                if (!wait_fd(t->fd, ev, deadline, err, err_cap)) return false;
                continue;
            }
            snprintf(err, err_cap, "TLS write failed");
            return false;
        } else {
            ssize_t n = send(t->fd, p, len, MSG_NOSIGNAL);
            if (n > 0) { p += n; len -= (size_t)n; continue; }
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                if (!wait_fd(t->fd, POLLOUT, deadline, err, err_cap)) return false;
                continue;
            }
            snprintf(err, err_cap, "socket write failed: %s", strerror(errno));
            return false;
        }
    }
    return true;
}

// Returns bytes read (>0), 0 on clean EOF, -1 on error.
static ssize_t transport_read_some(Transport *t, uint8_t *buf, size_t cap,
                                   int64_t deadline, char *err, size_t err_cap) {
    for (;;) {
        if (t->ssl) {
            int n = SSL_read(t->ssl, buf, (int)(cap > 16384 ? 16384 : cap));
            if (n > 0) return n;
            int ssl_err = SSL_get_error(t->ssl, n);
            if (ssl_err == SSL_ERROR_ZERO_RETURN) return 0;
            if (ssl_err == SSL_ERROR_WANT_READ || ssl_err == SSL_ERROR_WANT_WRITE) {
                short ev = ssl_err == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT;
                if (!wait_fd(t->fd, ev, deadline, err, err_cap)) return -1;
                continue;
            }
            snprintf(err, err_cap, "TLS read failed");
            return -1;
        } else {
            ssize_t n = recv(t->fd, buf, cap, 0);
            if (n >= 0) return n;
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                if (!wait_fd(t->fd, POLLIN, deadline, err, err_cap)) return -1;
                continue;
            }
            snprintf(err, err_cap, "socket read failed: %s", strerror(errno));
            return -1;
        }
    }
}

static bool append_bytes(uint8_t **buf, size_t *len, size_t *cap,
                         const uint8_t *src, size_t n, size_t limit,
                         char *err, size_t err_cap) {
    if (*len + n > limit) {
        snprintf(err, err_cap, "HTTP response exceeds %zu byte limit", limit);
        return false;
    }
    if (*len + n > *cap) {
        size_t ncap = *cap ? *cap * 2 : 4096;
        while (ncap < *len + n) ncap *= 2;
        if (ncap > limit) ncap = limit;
        uint8_t *grown = realloc(*buf, ncap + 1);
        if (!grown) { snprintf(err, err_cap, "out of memory"); return false; }
        *buf = grown;
        *cap = ncap;
    }
    if (n > 0) memcpy(*buf + *len, src, n);
    *len += n;
    (*buf)[*len] = 0;
    return true;
}

static bool decode_chunked(const uint8_t *raw, size_t raw_len,
                           uint8_t **out_data, size_t *out_size,
                           char *err, size_t err_cap) {
    size_t pos = 0;
    uint8_t *body = NULL;
    size_t blen = 0, bcap = 0;
    for (;;) {
        const uint8_t *crlf = NULL;
        for (size_t i = pos; i + 1 < raw_len; i++) {
            if (raw[i] == '\r' && raw[i + 1] == '\n') { crlf = raw + i; break; }
        }
        if (!crlf) {
            snprintf(err, err_cap, "truncated chunk header");
            free(body);
            return false;
        }
        size_t line_len = (size_t)(crlf - (raw + pos));
        if (line_len == 0 || line_len > 64) {
            snprintf(err, err_cap, "invalid chunk size line");
            free(body);
            return false;
        }
        char line[65];
        memcpy(line, raw + pos, line_len);
        line[line_len] = '\0';
        char *semi = strchr(line, ';');
        if (semi) *semi = '\0';
        char *end = NULL;
        unsigned long chunk_size = strtoul(line, &end, 16);
        if (!line[0] || !end || *end != '\0' || chunk_size > BBPKG_MAX_ARCHIVE_BYTES) {
            snprintf(err, err_cap, "invalid hex chunk size");
            free(body);
            return false;
        }
        pos = (size_t)(crlf - raw) + 2;
        if (chunk_size == 0) {
            // Require terminating CRLF (with optional trailers).
            if (pos + 2 <= raw_len && raw[pos] == '\r' && raw[pos + 1] == '\n') {
                if (!body) body = calloc(1, 1);
                *out_data = body;
                *out_size = blen;
                return body != NULL;
            }
            const uint8_t *end_trailers = NULL;
            for (size_t i = pos; i + 3 < raw_len; i++) {
                if (raw[i] == '\r' && raw[i + 1] == '\n' &&
                    raw[i + 2] == '\r' && raw[i + 3] == '\n') {
                    end_trailers = raw + i + 4;
                    break;
                }
            }
            if (!end_trailers) {
                snprintf(err, err_cap, "unterminated chunked trailer");
                free(body);
                return false;
            }
            if (!body) body = calloc(1, 1);
            *out_data = body;
            *out_size = blen;
            return body != NULL;
        }
        if (pos + chunk_size + 2 > raw_len ||
            raw[pos + chunk_size] != '\r' || raw[pos + chunk_size + 1] != '\n') {
            snprintf(err, err_cap, "truncated chunk payload");
            free(body);
            return false;
        }
        if (!append_bytes(&body, &blen, &bcap, raw + pos, chunk_size,
                          BBPKG_MAX_ARCHIVE_BYTES, err, err_cap)) {
            free(body);
            return false;
        }
        pos += chunk_size + 2;
    }
}

bool bb_http_fetch(const char *url, const char *ca_bundle, int timeout_ms,
                   uint8_t **out_data, size_t *out_size,
                   char *err, size_t err_cap) {
    *out_data = NULL;
    *out_size = 0;
    if (err_cap) err[0] = '\0';

    bool https = false;
    char host[256], port[16], target[512];
    if (!parse_url(url, &https, host, sizeof host, port, sizeof port,
                   target, sizeof target, err, err_cap))
        return false;

    if (timeout_ms <= 0) timeout_ms = 15000;
    int64_t deadline = now_ms() + timeout_ms;

    int fd = connect_tcp(host, port, deadline, err, err_cap);
    if (fd < 0) return false;

    SSL_CTX *ctx = NULL;
    SSL *ssl = NULL;
    uint8_t *raw = NULL;
    bool ok = false;

    if (https) {
        ctx = SSL_CTX_new(TLS_client_method());
        if (!ctx || SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION) != 1) {
            snprintf(err, err_cap, "failed to initialize OpenSSL TLS context");
            goto cleanup;
        }
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
        if (ca_bundle && *ca_bundle) {
            if (SSL_CTX_load_verify_locations(ctx, ca_bundle, NULL) != 1) {
                snprintf(err, err_cap, "failed to load CA bundle '%s'", ca_bundle);
                goto cleanup;
            }
        } else if (SSL_CTX_set_default_verify_paths(ctx) != 1) {
            snprintf(err, err_cap, "failed to load system CA trust store");
            goto cleanup;
        }
        ssl = SSL_new(ctx);
        if (!ssl || SSL_set_fd(ssl, fd) != 1) {
            snprintf(err, err_cap, "failed to create TLS session");
            goto cleanup;
        }
        X509_VERIFY_PARAM *param = SSL_get0_param(ssl);
        struct in_addr v4;
        struct in6_addr v6;
        if (inet_pton(AF_INET, host, &v4) == 1 || inet_pton(AF_INET6, host, &v6) == 1) {
            if (X509_VERIFY_PARAM_set1_ip_asc(param, host) != 1) {
                snprintf(err, err_cap, "failed to configure TLS IP verification");
                goto cleanup;
            }
        } else {
            if (SSL_set_tlsext_host_name(ssl, host) != 1 ||
                X509_VERIFY_PARAM_set1_host(param, host, 0) != 1) {
                snprintf(err, err_cap, "failed to configure TLS hostname verification");
                goto cleanup;
            }
        }
        for (;;) {
            int rc = SSL_connect(ssl);
            if (rc == 1) break;
            int ssl_err = SSL_get_error(ssl, rc);
            if (ssl_err == SSL_ERROR_WANT_READ || ssl_err == SSL_ERROR_WANT_WRITE) {
                short ev = ssl_err == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT;
                if (!wait_fd(fd, ev, deadline, err, err_cap)) goto cleanup;
                continue;
            }
            long vr = SSL_get_verify_result(ssl);
            if (vr != X509_V_OK)
                snprintf(err, err_cap, "TLS certificate verification failed: %s",
                         X509_verify_cert_error_string(vr));
            else
                snprintf(err, err_cap, "TLS handshake failed");
            goto cleanup;
        }
    }

    Transport tr = {.fd = fd, .ssl = ssl};
    char req[1024];
    bool is_ipv6 = strchr(host, ':') != NULL;
    int req_len = snprintf(req, sizeof req,
        "GET %s HTTP/1.1\r\n"
        "Host: %s%s%s:%s\r\n"
        "User-Agent: bbpkg\r\n"
        "Connection: close\r\n\r\n",
        target, is_ipv6 ? "[" : "", host, is_ipv6 ? "]" : "", port);
    if (req_len <= 0 || (size_t)req_len >= sizeof req) {
        snprintf(err, err_cap, "HTTP request too large");
        goto cleanup;
    }
    if (!transport_write_all(&tr, req, (size_t)req_len, deadline, err, err_cap))
        goto cleanup;

    size_t raw_len = 0, raw_cap = 0;
    size_t limit = (size_t)MAX_HTTP_HEADERS + (size_t)BBPKG_MAX_ARCHIVE_BYTES + 65536u;
    uint8_t chunk[8192];
    for (;;) {
        ssize_t n = transport_read_some(&tr, chunk, sizeof chunk, deadline, err, err_cap);
        if (n < 0) goto cleanup;
        if (n == 0) break;
        if (!append_bytes(&raw, &raw_len, &raw_cap, chunk, (size_t)n, limit, err, err_cap))
            goto cleanup;
    }

    if (!raw || raw_len < 16) {
        snprintf(err, err_cap, "empty or truncated HTTP response");
        goto cleanup;
    }

    size_t head_end = 0;
    for (size_t i = 0; i + 3 < raw_len && i < MAX_HTTP_HEADERS; i++) {
        if (raw[i] == '\r' && raw[i + 1] == '\n' &&
            raw[i + 2] == '\r' && raw[i + 3] == '\n') {
            head_end = i + 4;
            break;
        }
    }
    if (head_end == 0) {
        snprintf(err, err_cap, "malformed or oversized HTTP response headers");
        goto cleanup;
    }

    // Parse status line and headers.
    char *headers = malloc(head_end + 1);
    if (!headers) { snprintf(err, err_cap, "out of memory"); goto cleanup; }
    memcpy(headers, raw, head_end);
    headers[head_end] = '\0';

    char *line = headers;
    char *eol = strstr(line, "\r\n");
    if (!eol) { free(headers); snprintf(err, err_cap, "invalid HTTP status line"); goto cleanup; }
    *eol = '\0';

    int status_code = 0;
    if ((strncmp(line, "HTTP/1.1 ", 9) != 0 && strncmp(line, "HTTP/1.0 ", 9) != 0) ||
        sscanf(line + 9, "%d", &status_code) != 1) {
        free(headers);
        snprintf(err, err_cap, "invalid HTTP status line");
        goto cleanup;
    }
    if (status_code != 200) {
        free(headers);
        snprintf(err, err_cap, "HTTP server returned status %d (expected 200)", status_code);
        goto cleanup;
    }

    bool has_cl = false, is_chunked = false;
    size_t content_len = 0;
    line = eol + 2;
    while (*line) {
        eol = strstr(line, "\r\n");
        if (!eol) break;
        *eol = '\0';
        if (!*line) break;
        char *colon = strchr(line, ':');
        if (colon) {
            *colon++ = '\0';
            while (*colon == ' ' || *colon == '\t') colon++;
            if (strcasecmp(line, "Content-Length") == 0) {
                char *end = NULL;
                unsigned long v = strtoul(colon, &end, 10);
                while (end && (*end == ' ' || *end == '\t')) end++;
                if (!*colon || !end || *end != '\0' || v > BBPKG_MAX_ARCHIVE_BYTES) {
                    free(headers);
                    snprintf(err, err_cap, "invalid Content-Length header");
                    goto cleanup;
                }
                if (has_cl && content_len != (size_t)v) {
                    free(headers);
                    snprintf(err, err_cap, "conflicting Content-Length headers");
                    goto cleanup;
                }
                has_cl = true;
                content_len = (size_t)v;
            } else if (strcasecmp(line, "Transfer-Encoding") == 0) {
                if (strcasecmp(colon, "chunked") == 0) {
                    is_chunked = true;
                } else {
                    snprintf(err, err_cap, "unsupported Transfer-Encoding '%s'", colon);
                    free(headers);
                    goto cleanup;
                }
            }
        }
        line = eol + 2;
    }
    free(headers);

    if (has_cl && is_chunked) {
        snprintf(err, err_cap, "conflicting Content-Length and Transfer-Encoding");
        goto cleanup;
    }

    const uint8_t *body_raw = raw + head_end;
    size_t body_raw_len = raw_len - head_end;
    if (is_chunked) {
        ok = decode_chunked(body_raw, body_raw_len, out_data, out_size, err, err_cap);
    } else if (has_cl) {
        if (body_raw_len != content_len) {
            snprintf(err, err_cap, "HTTP body length mismatch (expected %zu, got %zu)",
                     content_len, body_raw_len);
            goto cleanup;
        }
        uint8_t *copy = malloc(content_len + 1);
        if (!copy) { snprintf(err, err_cap, "out of memory"); goto cleanup; }
        if (content_len > 0) memcpy(copy, body_raw, content_len);
        copy[content_len] = 0;
        *out_data = copy;
        *out_size = content_len;
        ok = true;
    } else {
        if (body_raw_len > BBPKG_MAX_ARCHIVE_BYTES) {
            snprintf(err, err_cap, "HTTP response exceeds 32 MiB limit");
            goto cleanup;
        }
        uint8_t *copy = malloc(body_raw_len + 1);
        if (!copy) { snprintf(err, err_cap, "out of memory"); goto cleanup; }
        if (body_raw_len > 0) memcpy(copy, body_raw, body_raw_len);
        copy[body_raw_len] = 0;
        *out_data = copy;
        *out_size = body_raw_len;
        ok = true;
    }

cleanup:
    free(raw);
    if (ssl) { (void)SSL_shutdown(ssl); SSL_free(ssl); }
    if (ctx) SSL_CTX_free(ctx);
    close(fd);
    return ok;
}
