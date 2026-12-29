#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static bool read_all_file(const char *path, uint8_t **out, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long size = ftell(fp);
    if (size < 0 || fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return false; }
    uint8_t *buf = malloc((size_t)size + 1);
    if (!buf) { fclose(fp); return false; }
    size_t got = size > 0 ? fread(buf, 1, (size_t)size, fp) : 0;
    fclose(fp);
    if (got != (size_t)size) { free(buf); return false; }
    buf[size] = 0;
    *out = buf;
    *out_len = (size_t)size;
    return true;
}

static bool write_exact_fd(int fd, const void *data, size_t len) {
    const uint8_t *p = data;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool write_exact_ssl(SSL *ssl, const void *data, size_t len) {
    const uint8_t *p = data;
    while (len > 0) {
        int n = SSL_write(ssl, p, (int)(len > 16384 ? 16384 : len));
        if (n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool read_request_plain(int fd) {
    char buf[4096];
    size_t used = 0;
    while (used < sizeof buf - 1) {
        ssize_t n = read(fd, buf + used, sizeof buf - 1 - used);
        if (n <= 0) return false;
        used += (size_t)n;
        buf[used] = 0;
        if (strstr(buf, "\r\n\r\n")) return true;
    }
    return false;
}

static bool read_request_ssl(SSL *ssl) {
    char buf[4096];
    size_t used = 0;
    while (used < sizeof buf - 1) {
        int n = SSL_read(ssl, buf + used, (int)(sizeof buf - 1 - used));
        if (n <= 0) return false;
        used += (size_t)n;
        buf[used] = 0;
        if (strstr(buf, "\r\n\r\n")) return true;
    }
    return false;
}

static int serve_plain(int conn, const char *mode, const uint8_t *body, size_t len) {
    if (strcmp(mode, "slow") == 0) {
        // Accept and stall past the client timeout.
        sleep(2);
        return 0;
    }
    if (!read_request_plain(conn)) return 1;
    if (strcmp(mode, "status404") == 0) {
        const char resp[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nnot found";
        return write_exact_fd(conn, resp, sizeof resp - 1) ? 0 : 1;
    }
    if (strcmp(mode, "redirect") == 0) {
        const char resp[] = "HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1/other.bbpkg\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        return write_exact_fd(conn, resp, sizeof resp - 1) ? 0 : 1;
    }
    if (strcmp(mode, "chunked") == 0) {
        const char head[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
        if (!write_exact_fd(conn, head, sizeof head - 1)) return 1;
        size_t off = 0;
        while (off < len) {
            size_t step = len - off;
            if (step > 257) step = 257;
            char hdr[32];
            int hlen = snprintf(hdr, sizeof hdr, "%zx\r\n", step);
            if (hlen <= 0 || !write_exact_fd(conn, hdr, (size_t)hlen) ||
                !write_exact_fd(conn, body + off, step) ||
                !write_exact_fd(conn, "\r\n", 2))
                return 1;
            off += step;
        }
        return write_exact_fd(conn, "0\r\n\r\n", 5) ? 0 : 1;
    }
    char head[256];
    int hlen = snprintf(head, sizeof head,
        "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", len);
    if (hlen <= 0 || !write_exact_fd(conn, head, (size_t)hlen)) return 1;
    return write_exact_fd(conn, body, len) ? 0 : 1;
}

static int serve_tls(int conn, const char *mode, const uint8_t *body, size_t len) {
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx) return 1;
    int status = 1;
    SSL *ssl = NULL;
    if (SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION) != 1 ||
        SSL_CTX_use_certificate_chain_file(ctx, "ca.pem") != 1 ||
        SSL_CTX_use_PrivateKey_file(ctx, "key.pem", SSL_FILETYPE_PEM) != 1)
        goto done;
    ssl = SSL_new(ctx);
    if (!ssl || SSL_set_fd(ssl, conn) != 1) goto done;
    int accepted = SSL_accept(ssl);
    if (strcmp(mode, "https_reject") == 0) {
        status = (accepted != 1) ? 0 : 1;
        goto done;
    }
    if (accepted != 1) goto done;
    if (!read_request_ssl(ssl)) goto done;
    char head[256];
    int hlen = snprintf(head, sizeof head,
        "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", len);
    if (hlen <= 0 || !write_exact_ssl(ssl, head, (size_t)hlen) ||
        !write_exact_ssl(ssl, body, len))
        goto done;
    (void)SSL_shutdown(ssl);
    status = 0;
done:
    if (status) ERR_print_errors_fp(stderr);
    SSL_free(ssl);
    SSL_CTX_free(ctx);
    return status;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    signal(SIGPIPE, SIG_IGN);
    alarm(10);

    // Format: "<mode>:<file>" or "<mode>" (defaults to "payload.bbpkg").
    char mode[64] = {0};
    const char *file = "payload.bbpkg";
    const char *colon = strchr(argv[1], ':');
    if (colon) {
        size_t mlen = (size_t)(colon - argv[1]);
        if (mlen >= sizeof mode) return 2;
        memcpy(mode, argv[1], mlen);
        file = colon + 1;
    } else {
        if (strlen(argv[1]) >= sizeof mode) return 2;
        strcpy(mode, argv[1]);
    }

    uint8_t *body = NULL;
    size_t body_len = 0;
    bool needs_file = strcmp(mode, "status404") != 0 &&
                      strcmp(mode, "redirect") != 0 &&
                      strcmp(mode, "slow") != 0 &&
                      strcmp(mode, "https_reject") != 0;
    if (needs_file && !read_all_file(file, &body, &body_len)) {
        perror(file);
        return 1;
    }

    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) { free(body); return 1; }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    socklen_t addr_len = sizeof addr;
    if (bind(listener, (struct sockaddr *)&addr, sizeof addr) < 0 ||
        listen(listener, 1) < 0 ||
        getsockname(listener, (struct sockaddr *)&addr, &addr_len) < 0) {
        perror("bbpkg-http-fixture");
        close(listener);
        free(body);
        return 1;
    }
    unsigned port = ntohs(addr.sin_port);
    FILE *ready = fopen("port.pending", "w");
    if (!ready) { close(listener); free(body); return 1; }
    int w = fprintf(ready, "%u", port);
    if (fclose(ready) != 0 || w < 0 || rename("port.pending", "port") != 0) {
        close(listener);
        free(body);
        return 1;
    }

    int conn = accept(listener, NULL, NULL);
    close(listener);
    int status = 1;
    if (conn >= 0) {
        if (strncmp(mode, "https", 5) == 0)
            status = serve_tls(conn, mode, body, body_len);
        else
            status = serve_plain(conn, mode, body, body_len);
        close(conn);
    }
    free(body);
    return status;
}
