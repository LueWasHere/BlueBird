#define _GNU_SOURCE
#include "net_exports.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <sys/stat.h>
#include <poll.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { SOCKET_KIND = 1, MAX_RECEIVE = 1024 * 1024 };
typedef struct {
    int fd;
    bool listener, write_closed, datagram, tls_failed;
    SSL *tls;
} Socket;

// One bounded cache per loaded package. No mutable TLS settings are
// shared across independently loaded images.
typedef struct {
    BIO_METHOD *method;
    SSL_CTX *config;
    char trust[4096];
    struct stat identity;
} TLSCache;

static void free_tls_cache(void *state) {
    TLSCache *cache = state;
    SSL_CTX_free(cache->config);
    BIO_meth_free(cache->method);
    free(cache);
}
typedef struct { struct sockaddr_storage storage; socklen_t size; } Address;

static _Atomic(const BBApiV3 *) packed;
static _Atomic(const BBApi *) api;

static BBStatus network_error(BBContext *ctx, const char *message) {
    return api->raise(ctx, "NetworkError", message, strlen(message));
}

static BBStatus socket_error(BBContext *ctx, const char *operation, int reason) {
    char message[384];
    snprintf(message, sizeof message, "%s: %s (errno %d)", operation, strerror(reason), reason);
    return network_error(ctx, message);
}

static BBStatus number(BBContext *ctx, size_t index, int64_t *out) {
    BBHandle h;
    if (api->arg(ctx, index, &h)) return BB_PANIC;
    return api->as_i64(ctx, h, out);
}

static BBStatus return_number(BBContext *ctx, int64_t value) {
    BBHandle h;
    if (api->integer(ctx, value, &h)) return BB_PANIC;
    return api->result(ctx, h);
}

static BBStatus endpoint(BBContext *ctx, size_t index, bool allow_ephemeral, Address *address) {
    BBHandle h;
    const char *text;
    size_t size;
    int64_t port;
    if (api->arg(ctx, index, &h) || api->view(ctx, h, &text, &size) ||
        number(ctx, index + 1, &port)) return BB_PANIC;
    if (port < (allow_ephemeral ? 0 : 1) || port > 65535)
        return network_error(ctx, "port out of range");
    char input[NI_MAXHOST];
    if (!size || size >= sizeof input || memchr(text, 0, size))
        return network_error(ctx, "expected a numeric IP address");
    memcpy(input, text, size);
    input[size] = 0;
    struct sockaddr_in v4 = {.sin_family=AF_INET, .sin_port=htons((uint16_t)port)};
    struct sockaddr_in6 v6 = {.sin6_family=AF_INET6, .sin6_port=htons((uint16_t)port)};
    if (inet_pton(AF_INET, input, &v4.sin_addr) == 1) {
        memcpy(&address->storage, &v4, sizeof v4);
        address->size = sizeof v4;
    } else if (inet_pton(AF_INET6, input, &v6.sin6_addr) == 1) {
        memcpy(&address->storage, &v6, sizeof v6);
        address->size = sizeof v6;
    } else if (strchr(input, '%')) {
        /* Resolver output can include an IPv6 interface name or scope ID.
           Numeric-only lookup parses the scope without querying DNS. */
        struct addrinfo hints = {.ai_family=AF_INET6, .ai_socktype=SOCK_STREAM,
                                 .ai_flags=AI_NUMERICHOST};
        struct addrinfo *scoped;
        if (getaddrinfo(input, NULL, &hints, &scoped))
            return network_error(ctx, "invalid scoped IPv6 address");
        memcpy(&v6, scoped->ai_addr, sizeof v6);
        freeaddrinfo(scoped);
        v6.sin6_port = htons((uint16_t)port);
        memcpy(&address->storage, &v6, sizeof v6);
        address->size = sizeof v6;
    } else return network_error(ctx, "expected a numeric IP address");
    return BB_OK;
}

static void destroy_socket(void *payload) {
    Socket *s = payload;
    if (s->tls && !s->tls_failed && SSL_is_init_finished(s->tls)) {
        ERR_clear_error();
        (void)SSL_shutdown(s->tls);
        ERR_clear_error();
    }
    SSL_free(s->tls);
    close(s->fd);
    free(s);
}

static BBStatus adopt_socket(BBContext *ctx, Socket *s) {
    BBHandle h;
    if (packed->base.resource_adopt(ctx, SOCKET_KIND, s, destroy_socket, &h)) {
        destroy_socket(s);
        return BB_PANIC;
    }
    return api->result(ctx, h);
}

static BBStatus adopt(BBContext *ctx, int fd, bool listener, bool datagram) {
    Socket *s = malloc(sizeof *s);
    if (!s) {
        close(fd);
        return network_error(ctx, "cannot allocate socket");
    }
    *s = (Socket){.fd=fd, .listener=listener, .datagram=datagram};
    return adopt_socket(ctx, s);
}

static BBStatus borrow_socket(BBContext *ctx, Socket **out) {
    BBHandle h;
    void *payload;
    if (api->arg(ctx, 0, &h) ||
        packed->base.resource_borrow(ctx, h, SOCKET_KIND, &payload)) return BB_PANIC;
    if (!payload) return network_error(ctx, "socket is closed");
    *out = payload;
    return BB_OK;
}

static int64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) return -1;
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static BBStatus deadline_for(BBContext *ctx, size_t index, int64_t *deadline) {
    int64_t timeout;
    if (number(ctx, index, &timeout)) return BB_PANIC;
    if (timeout < 0) return network_error(ctx, "timeout must be nonnegative");
    int64_t start = now_ns();
    if (start < 0) return socket_error(ctx, "cannot read monotonic clock", errno);
    *deadline = start + timeout * 1000000;
    return BB_OK;
}

/* Return 1 for readiness, 0 for timeout, and -1 for a clock or poll error.
   On hangup/error, retry the syscall to distinguish EOF from failure. */
static int wait_ready(int fd, short events, int64_t deadline) {
    struct pollfd p = {.fd=fd, .events=events};
    for (;;) {
        int64_t now = now_ns();
        if (now < 0) return -1;
        if (now >= deadline) return 0;
        int64_t remaining = deadline - now;
        struct timespec timeout = {
            .tv_sec=remaining / 1000000000,
            .tv_nsec=remaining % 1000000000
        };
        int result = ppoll(&p, 1, &timeout, NULL);
        if (result >= 0 || errno != EINTR) return result;
    }
}

static BBStatus bb_impl_listen(BBContext *ctx) {
    Address address = {0};
    BBStatus status = endpoint(ctx, 0, true, &address);
    if (status != BB_OK) return status;
    int64_t backlog;
    if (number(ctx, 2, &backlog)) return BB_PANIC;
    if (backlog <= 0) return network_error(ctx, "backlog must be positive");
    int fd = socket(address.storage.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return socket_error(ctx, "cannot create listener", errno);
    int reuse = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse) < 0 ||
        bind(fd, (struct sockaddr *)&address.storage, address.size) < 0 ||
        listen(fd, (int)backlog) < 0) {
        int reason = errno;
        close(fd);
        return socket_error(ctx, "cannot bind or listen", reason);
    }
    return adopt(ctx, fd, true, false);
}

static BBStatus bb_impl_local_port(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    Address address = {.size=sizeof address.storage};
    if (getsockname(s->fd, (struct sockaddr *)&address.storage, &address.size) < 0)
        return socket_error(ctx, "cannot get local port", errno);
    if (address.storage.ss_family == AF_INET) {
        struct sockaddr_in v4;
        memcpy(&v4, &address.storage, sizeof v4);
        return return_number(ctx, ntohs(v4.sin_port));
    }
    struct sockaddr_in6 v6;
    memcpy(&v6, &address.storage, sizeof v6);
    return return_number(ctx, ntohs(v6.sin6_port));
}

/* Return an owned descriptor, or -1 with the timeout flag set as needed. */
static int dial(const struct sockaddr *address, socklen_t size,
                int64_t deadline, bool *timed_out) {
    *timed_out = false;
    int fd = socket(address->sa_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (connect(fd, address, size) == 0) return fd;
    if (errno == EINPROGRESS || errno == EINTR) {
        struct pollfd p = {.fd=fd, .events=POLLOUT};
        int ready = poll(&p, 1, 0);
        if (ready == 0 || (ready < 0 && errno == EINTR))
            ready = wait_ready(fd, POLLOUT, deadline);
        int error = 0;
        socklen_t error_size = sizeof error;
        if (ready > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_size) == 0 && !error)
            return fd;
        *timed_out = ready == 0;
        if (error) errno = error;
    }
    int saved = errno;
    close(fd);
    errno = saved;
    return -1;
}

static BBStatus bb_impl_connect(BBContext *ctx) {
    Address address = {0};
    BBStatus status = endpoint(ctx, 0, false, &address);
    if (status != BB_OK) return status;
    int64_t deadline;
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    bool timed_out;
    int fd = dial((struct sockaddr *)&address.storage, address.size, deadline, &timed_out);
    if (fd >= 0) return adopt(ctx, fd, false, false);
    return timed_out ? network_error(ctx, "connect timed out") : socket_error(ctx, "cannot connect", errno);
}

static BBStatus resolve_host(BBContext *ctx, const char *service, struct addrinfo **out) {
    BBHandle h;
    const char *text;
    size_t size;
    if (api->arg(ctx, 0, &h) || api->view(ctx, h, &text, &size)) return BB_PANIC;
    char host[NI_MAXHOST];
    if (!size || size >= sizeof host || memchr(text, 0, size))
        return network_error(ctx, "invalid hostname");
    memcpy(host, text, size);
    host[size] = 0;
    struct addrinfo hints = {.ai_family=AF_UNSPEC, .ai_socktype=SOCK_STREAM,
                             .ai_protocol=IPPROTO_TCP, .ai_flags=AI_NUMERICSERV};
    int error = getaddrinfo(host, service, &hints, out);
    if (!error) return BB_OK;
    char message[256];
    snprintf(message, sizeof message, "resolve failed: %s", gai_strerror(error));
    return network_error(ctx, message);
}

static BBStatus bb_impl_resolve(BBContext *ctx) {
    struct addrinfo *addresses;
    BBStatus status = resolve_host(ctx, NULL, &addresses);
    if (status != BB_OK) return status;
    BBHandle result;
    status = api->list(ctx, &result);
    for (const struct addrinfo *p = addresses; p && status == BB_OK; p = p->ai_next) {
        char host[NI_MAXHOST];
        if (getnameinfo(p->ai_addr, p->ai_addrlen, host, sizeof host,
                        NULL, 0, NI_NUMERICHOST)) {
            freeaddrinfo(addresses);
            return network_error(ctx, "cannot format resolved address");
        }
        BBHandle item;
        status = api->string(ctx, host, strlen(host), &item);
        if (status == BB_OK)
            status = api->append(ctx, result, item, &result);
    }
    freeaddrinfo(addresses);
    return status == BB_OK ? api->result(ctx, result) : status;
}

static BBStatus connect_host_socket(BBContext *ctx, size_t timeout_index,
                                    int *socket_fd, int64_t *socket_deadline) {
    int64_t port, timeout;
    if (number(ctx, 1, &port) || number(ctx, timeout_index, &timeout)) return BB_PANIC;
    if (port < 1 || port > 65535) return network_error(ctx, "port out of range");
    if (timeout < 0) return network_error(ctx, "timeout must be nonnegative");
    char service[6];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo *addresses;
    BBStatus status = resolve_host(ctx, service, &addresses);
    if (status != BB_OK) return status;
    int64_t start = now_ns();
    if (start < 0) {
        freeaddrinfo(addresses);
        return socket_error(ctx, "cannot read monotonic clock", errno);
    }
    int64_t deadline = start + timeout * 1000000;
    bool timed_out = false;
    int fd = -1;
    for (const struct addrinfo *p = addresses; p; p = p->ai_next) {
        fd = dial(p->ai_addr, p->ai_addrlen, deadline, &timed_out);
        if (fd >= 0) break;
        if (timeout && (timed_out || now_ns() >= deadline)) {
            timed_out = true;
            break;
        }
    }
    freeaddrinfo(addresses);
    if (fd < 0) return timed_out ? network_error(ctx, "connect_host timed out") : socket_error(ctx, "cannot connect to host", errno);
    *socket_fd = fd;
    *socket_deadline = deadline;
    return BB_OK;
}

static bool retryable(int error) {
    return error == EAGAIN || error == EWOULDBLOCK || error == EINTR;
}

static BBStatus bb_impl_connect_host(BBContext *ctx) {
    int fd;
    int64_t deadline;
    BBStatus status = connect_host_socket(ctx, 2, &fd, &deadline);
    return status == BB_OK ? adopt(ctx, fd, false, false) : status;
}

/* A socket BIO keeps SIGPIPE suppression local to writes on this connection. */
static int tls_bio_read(BIO *bio, char *data, int size) {
    const Socket *s = BIO_get_data(bio);
    BIO_clear_retry_flags(bio);
    ssize_t n = recv(s->fd, data, (size_t)size, 0);
    if (n < 0 && retryable(errno)) BIO_set_retry_read(bio);
    return (int)n;
}

static int tls_bio_write(BIO *bio, const char *data, int size) {
    const Socket *s = BIO_get_data(bio);
    BIO_clear_retry_flags(bio);
    ssize_t n = send(s->fd, data, (size_t)size, MSG_NOSIGNAL);
    if (n < 0 && retryable(errno)) BIO_set_retry_write(bio);
    return (int)n;
}

static long tls_bio_ctrl(BIO *bio, int command, long arg, void *ptr) {
    (void)bio;
    (void)arg;
    (void)ptr;
    return command == BIO_CTRL_FLUSH;
}

static bool tls_attach(Socket *s, TLSCache *cache) {
    if (!cache->method) {
        BIO_METHOD *method = BIO_meth_new(BIO_TYPE_SOURCE_SINK, "BlueBird socket");
        if (!method || !BIO_meth_set_read(method, tls_bio_read) ||
            !BIO_meth_set_write(method, tls_bio_write) || !BIO_meth_set_ctrl(method, tls_bio_ctrl)) {
            BIO_meth_free(method);
            return false;
        }
        cache->method = method;
    }
    BIO *bio = BIO_new(cache->method);
    if (!bio) return false;
    BIO_set_data(bio, s);
    BIO_set_init(bio, 1);
    SSL_set_bio(s->tls, bio, bio);
    return true;
}

static BBStatus tls_text(BBContext *ctx, size_t index, char *out, size_t capacity) {
    BBHandle h;
    const char *text;
    size_t size;
    if (api->arg(ctx, index, &h) || api->view(ctx, h, &text, &size)) return BB_PANIC;
    if (size >= capacity || memchr(text, 0, size))
        return network_error(ctx, "invalid TLS hostname or trust path");
    memcpy(out, text, size);
    out[size] = 0;
    return BB_OK;
}

static bool tls_identity(SSL *ssl, const char *host) {
    unsigned char ip[16];
    X509_VERIFY_PARAM *verify = SSL_get0_param(ssl);
    X509_VERIFY_PARAM_set_hostflags(verify, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS |
                                              X509_CHECK_FLAG_NEVER_CHECK_SUBJECT);
    if (inet_pton(AF_INET, host, ip) == 1 || inet_pton(AF_INET6, host, ip) == 1)
        return X509_VERIFY_PARAM_set1_ip_asc(verify, host) == 1;
    return SSL_set1_host(ssl, host) == 1 && SSL_set_tlsext_host_name(ssl, host) == 1;
}

static int tls_wait(Socket *s, int error, int64_t deadline) {
    if (error == SSL_ERROR_WANT_READ) return wait_ready(s->fd, POLLIN, deadline);
    if (error == SSL_ERROR_WANT_WRITE) return wait_ready(s->fd, POLLOUT, deadline);
    return -1;
}

static BBStatus bb_impl_tls_connect(BBContext *ctx) {
    char host[NI_MAXHOST], trust[4096];
    BBStatus status = tls_text(ctx, 0, host, sizeof host);
    if (status != BB_OK) return status;
    status = tls_text(ctx, 2, trust, sizeof trust);
    if (status != BB_OK) return status;
    if (!host[0] || strchr(host, '%')) return network_error(ctx, "invalid TLS hostname");
    void *state = NULL;
    if (api->state(ctx, &state) != BB_OK || !state) return BB_PANIC;
    TLSCache *cache = state;
    struct stat info = {0};
    if (*trust && stat(trust, &info)) return network_error(ctx, "cannot load TLS trust file");
    const struct stat *old = &cache->identity;
    if (!cache->config || strcmp(cache->trust, trust) || old->st_dev != info.st_dev ||
        old->st_ino != info.st_ino || old->st_size != info.st_size ||
        old->st_ctim.tv_sec != info.st_ctim.tv_sec || old->st_ctim.tv_nsec != info.st_ctim.tv_nsec) {
        SSL_CTX *config = SSL_CTX_new(TLS_client_method());
        if (!config) return network_error(ctx, "cannot create TLS context");
        SSL_CTX_set_verify(config, SSL_VERIFY_PEER, NULL);
        if (SSL_CTX_set_min_proto_version(config, TLS1_2_VERSION) != 1 ||
            (*trust ? SSL_CTX_load_verify_locations(config, trust, NULL) :
                     SSL_CTX_set_default_verify_paths(config)) != 1) {
            SSL_CTX_free(config);
            return network_error(ctx, "cannot configure TLS trust");
        }
        // Existing streams retain their own reference to their original context.
        SSL_CTX_free(cache->config);
        cache->config = config;
        cache->identity = info;
        strcpy(cache->trust, trust);
    }
    SSL *ssl = SSL_new(cache->config);
    if (!ssl || !tls_identity(ssl, host)) {
        SSL_free(ssl);
        return network_error(ctx, "cannot configure TLS trust or identity");
    }
    int fd;
    int64_t deadline;
    status = connect_host_socket(ctx, 3, &fd, &deadline);
    if (status != BB_OK) {
        SSL_free(ssl);
        return status;
    }
    Socket *s = calloc(1, sizeof *s);
    if (!s) {
        SSL_free(ssl);
        close(fd);
        return network_error(ctx, "cannot allocate TLS socket");
    }
    s->fd = fd;
    s->tls = ssl;
    if (!tls_attach(s, cache)) {
        destroy_socket(s);
        return network_error(ctx, "cannot attach TLS socket");
    }
    SSL_set_mode(ssl, SSL_MODE_ENABLE_PARTIAL_WRITE);
    int ready;
    do {
        ERR_clear_error();
        int result = SSL_connect(ssl);
        if (result == 1) return adopt_socket(ctx, s);
        ready = tls_wait(s, SSL_get_error(ssl, result), deadline);
    } while (ready > 0);
    const char *message = ready == 0 ? "TLS handshake timed out" :
        SSL_get_verify_result(ssl) != X509_V_OK ? "TLS peer certificate verification failed" :
        "TLS handshake failed";
    char details[384];
    const char *cause = SSL_get_verify_result(ssl) != X509_V_OK ?
        X509_verify_cert_error_string(SSL_get_verify_result(ssl)) : ERR_reason_error_string(ERR_peek_last_error());
    snprintf(details, sizeof details, "%s%s%s", message, cause && ready != 0 ? ": " : "",
             cause && ready != 0 ? cause : "");
    destroy_socket(s);
    return network_error(ctx, details);
}

/* On a failed TLS write or fatal read, retire the session. A pending write must
   never be retried by another API call with a different buffer. */
static ssize_t tls_transfer(Socket *s, uint8_t *input, const uint8_t *output,
                            size_t size, int64_t deadline) {
    if (s->tls_failed) return -1;
    for (;;) {
        size_t count = 0;
        ERR_clear_error();
        int result = output ? SSL_write_ex(s->tls, output, size, &count) :
                              SSL_read_ex(s->tls, input, size, &count);
        if (result == 1) return (ssize_t)count;
        int error = SSL_get_error(s->tls, result);
        if (!output && error == SSL_ERROR_ZERO_RETURN) return 0;
        int ready = tls_wait(s, error, deadline);
        if (ready > 0) continue;
        // A pending write must be retried with the original bytes. A read
        // timeout, by contrast, leaves the TLS stream usable.
        if (output || ready < 0) s->tls_failed = true;
        return ready == 0 ? -2 : -1;
    }
}

/* Linux can return pending errors from the incoming connection via accept4.
   Keep the listener alive and wait for another connection within the deadline. */
static bool retry_accept(int error) {
    switch (error) {
    case ECONNABORTED: case ENETDOWN: case EPROTO: case ENOPROTOOPT:
    case EHOSTDOWN: case ENONET: case EHOSTUNREACH: case EOPNOTSUPP:
    case ENETUNREACH:
        return true;
    default:
        return retryable(error);
    }
}

static BBStatus bb_impl_accept(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (!s->listener) return network_error(ctx, "expected a listener");
    int64_t deadline;
    status = deadline_for(ctx, 1, &deadline);
    if (status != BB_OK) return status;
    int ready = -1;
    do {
        int fd = accept4(s->fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd >= 0) return adopt(ctx, fd, false, false);
        if (!retry_accept(errno)) break;
        ready = wait_ready(s->fd, POLLIN, deadline);
    } while (ready > 0);
    return ready == 0 ? network_error(ctx, "accept timed out") : socket_error(ctx, "cannot accept", errno);
}

static BBStatus progress_error(BBContext *ctx, const char *operation,
                               const char *reason, size_t total) {
    char message[128];
    snprintf(message, sizeof message, "%s %s after %zu bytes", operation, reason, total);
    return network_error(ctx, message);
}

static BBStatus send_bytes(BBContext *ctx, bool all) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (s->listener || s->datagram) return network_error(ctx, "expected a stream");
    int64_t deadline;
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    BBHandle h;
    const uint8_t *data;
    size_t size;
    if (api->arg(ctx, 1, &h) || packed->bytes_view(ctx, h, &data, &size)) return BB_PANIC;
    size_t total = 0;
    bool timed_out = false;
    while (total < size) {
        ssize_t sent = s->tls ? tls_transfer(s, NULL, data + total, size - total, deadline) :
                               send(s->fd, data + total, size - total, MSG_NOSIGNAL);
        if (sent > 0) {
            total += (size_t)sent;
            if (!all) return return_number(ctx, sent);
            if (total < size && now_ns() >= deadline) {
                timed_out = true;
                break;
            }
            continue;
        }
        if (s->tls) { timed_out = sent == -2; break; }
        if (sent == 0 || !retryable(errno)) break;
        int ready = wait_ready(s->fd, POLLOUT, deadline);
        if (ready > 0) continue;
        timed_out = ready == 0;
        break;
    }
    if (total == size) return return_number(ctx, (int64_t)total);
    if (all) return progress_error(ctx, "send_all", timed_out ? "timed out" : "failed", total);
    return timed_out ? network_error(ctx, "send timed out") : socket_error(ctx, "cannot send", errno);
}

static BBStatus bb_impl_send(BBContext *ctx) { return send_bytes(ctx, false); }
static BBStatus bb_impl_send_all(BBContext *ctx) { return send_bytes(ctx, true); }

static BBStatus receive_bytes(BBContext *ctx, bool exact) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (s->listener || s->datagram) return network_error(ctx, "expected a stream");
    int64_t limit, deadline;
    if (number(ctx, 1, &limit)) return BB_PANIC;
    if (limit < (exact ? 0 : 1) || limit > MAX_RECEIVE)
        return network_error(ctx, "receive limit out of range");
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    uint8_t *buffer = limit ? malloc((size_t)limit) : NULL;
    if (limit && !buffer) return network_error(ctx, "cannot allocate receive buffer");
    size_t total = 0;
    const char *reason = NULL;
    while (total < (size_t)limit) {
        ssize_t size = s->tls ? tls_transfer(s, buffer + total, NULL, (size_t)limit - total, deadline) :
                               recv(s->fd, buffer + total, (size_t)limit - total, 0);
        if (size > 0) {
            total += (size_t)size;
            if (!exact) break;
            if (total < (size_t)limit && now_ns() >= deadline) {
                reason = "timed out";
                break;
            }
            continue;
        }
        if (!size) {
            if (exact) reason = "reached EOF";
            break;
        }
        int ready = s->tls ? (size == -2 ? 0 : -1) :
                    retryable(errno) ? wait_ready(s->fd, POLLIN, deadline) : -1;
        if (ready > 0) continue;
        reason = ready == 0 ? "timed out" : "failed";
        break;
    }
    if (reason) {
        free(buffer);
        if (exact) return progress_error(ctx, "receive_exact", reason, total);
        return !strcmp(reason, "timed out") ? network_error(ctx, "receive timed out") : socket_error(ctx, "cannot receive", errno);
    }
    BBHandle h;
    status = packed->bytes(ctx, buffer, total, &h);
    free(buffer);
    return status == BB_OK ? api->result(ctx, h) : status;
}

static BBStatus bb_impl_receive(BBContext *ctx) { return receive_bytes(ctx, false); }
static BBStatus bb_impl_receive_exact(BBContext *ctx) { return receive_bytes(ctx, true); }

static BBStatus bb_impl_shutdown_write(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (s->listener || s->datagram) return network_error(ctx, "expected a stream");
    if (s->tls) return network_error(ctx, "TCP half-close is unavailable on TLS streams");
    if (!s->write_closed && shutdown(s->fd, SHUT_WR) < 0)
        return network_error(ctx, "cannot shut down write side");
    s->write_closed = true;
    return api->finish(ctx);
}

static BBStatus bb_impl_udp_bind(BBContext *ctx) {
    Address address = {0};
    BBStatus status = endpoint(ctx, 0, true, &address);
    if (status != BB_OK) return status;
    int fd = socket(address.storage.ss_family, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return socket_error(ctx, "cannot create datagram socket", errno);
    if (bind(fd, (struct sockaddr *)&address.storage, address.size) < 0) {
        close(fd);
        return network_error(ctx, "cannot bind datagram socket");
    }
    return adopt(ctx, fd, false, true);
}

static BBStatus bb_impl_send_to(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (!s->datagram) return network_error(ctx, "expected a datagram socket");
    Address address = {0};
    status = endpoint(ctx, 1, false, &address);
    if (status != BB_OK) return status;
    int64_t deadline;
    status = deadline_for(ctx, 4, &deadline);
    if (status != BB_OK) return status;
    BBHandle handle;
    const uint8_t *data;
    size_t size;
    if (api->arg(ctx, 3, &handle) || packed->bytes_view(ctx, handle, &data, &size))
        return BB_PANIC;
    for (;;) {
        ssize_t sent = sendto(s->fd, data, size, MSG_NOSIGNAL,
                              (struct sockaddr *)&address.storage, address.size);
        if (sent >= 0) return return_number(ctx, sent);
        int ready = retryable(errno) ? wait_ready(s->fd, POLLOUT, deadline) : -1;
        if (ready <= 0) return ready == 0 ? network_error(ctx, "send_to timed out") : socket_error(ctx, "cannot send datagram", errno);
    }
}

static BBStatus put_field(BBContext *ctx, BBHandle *dict, const char *name, BBHandle value) {
    BBHandle key;
    if (api->string(ctx, name, strlen(name), &key)) return BB_PANIC;
    return api->put(ctx, *dict, key, value, dict);
}

static BBStatus return_datagram(BBContext *ctx, BBHandle data, const Address *peer, bool truncated) {
    char host[NI_MAXHOST], service[NI_MAXSERV];
    if (getnameinfo((const struct sockaddr *)&peer->storage, peer->size,
                    host, sizeof host, service, sizeof service, NI_NUMERICHOST | NI_NUMERICSERV))
        return network_error(ctx, "cannot format datagram peer");
    BBHandle result, address, port, flag;
    if (api->dictionary(ctx, &result) || api->string(ctx, host, strlen(host), &address) ||
        api->integer(ctx, strtol(service, NULL, 10), &port) || api->boolean(ctx, truncated, &flag) ||
        put_field(ctx, &result, "data", data) || put_field(ctx, &result, "address", address) ||
        put_field(ctx, &result, "port", port) || put_field(ctx, &result, "truncated", flag))
        return BB_PANIC;
    return api->result(ctx, result);
}

static BBStatus bb_impl_receive_from(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (!s->datagram) return network_error(ctx, "expected a datagram socket");
    int64_t limit, deadline;
    if (number(ctx, 1, &limit)) return BB_PANIC;
    if (limit < 1 || limit > 65535) return network_error(ctx, "datagram receive limit out of range");
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    uint8_t *buffer = malloc((size_t)limit);
    if (!buffer) return network_error(ctx, "cannot allocate datagram buffer");
    struct iovec segment = {.iov_base=buffer, .iov_len=(size_t)limit};
    for (;;) {
        Address peer = {0};
        struct msghdr msg = {.msg_name=&peer.storage, .msg_namelen=sizeof peer.storage,
                             .msg_iov=&segment, .msg_iovlen=1};
        ssize_t size = recvmsg(s->fd, &msg, 0);
        if (size >= 0) {
            BBHandle data;
            status = packed->bytes(ctx, buffer, (size_t)size, &data);
            free(buffer);
            peer.size = msg.msg_namelen;
            return status == BB_OK ? return_datagram(ctx, data, &peer, msg.msg_flags & MSG_TRUNC) : status;
        }
        int ready = retryable(errno) ? wait_ready(s->fd, POLLIN, deadline) : -1;
        if (ready <= 0) {
            free(buffer);
            return ready == 0 ? network_error(ctx, "receive_from timed out") : socket_error(ctx, "cannot receive datagram", errno);
        }
    }
}

static BBStatus bb_impl_close(BBContext *ctx) {
    BBHandle h;
    if (api->arg(ctx, 0, &h) || packed->base.resource_close(ctx, h, SOCKET_KIND))
        return BB_PANIC;
    return api->finish(ctx);
}

BBStatus bb_module_init_v3(const BBApiV3 *table, BBModule *module) {
    if (!bb_compatible_v3(table)) return BB_PANIC;
    packed = table;
    api = &table->base.base;
    TLSCache *cache = calloc(1, sizeof *cache);
    if (!cache) return BB_PANIC;
    return bb_register_exports(table, module, cache, free_tls_cache);
}
