#define _GNU_SOURCE
#include "net_exports.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <poll.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { SOCKET_KIND = 1, MAX_RECEIVE = 1024 * 1024 };
typedef struct { int fd; bool listener, write_closed; } Socket;
typedef struct { struct sockaddr_storage storage; socklen_t size; } Address;

static const BBApiV3 *packed;
static const BBApi *api;

static BBStatus network_error(BBContext *ctx, const char *message) {
    return api->raise(ctx, "NetworkError", message, strlen(message));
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

static BBStatus endpoint(BBContext *ctx, bool listener, Address *address) {
    BBHandle h;
    const char *text;
    size_t size;
    int64_t port;
    if (api->arg(ctx, 0, &h) || api->view(ctx, h, &text, &size) ||
        number(ctx, 1, &port)) return BB_PANIC;
    if (port < (listener ? 0 : 1) || port > 65535)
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
    close(s->fd);
    free(s);
}

static BBStatus adopt(BBContext *ctx, int fd, bool listener) {
    Socket *s = malloc(sizeof *s);
    if (!s) {
        close(fd);
        return network_error(ctx, "cannot allocate socket");
    }
    *s = (Socket){.fd=fd, .listener=listener};
    BBHandle h;
    if (packed->base.resource_adopt(ctx, SOCKET_KIND, s, destroy_socket, &h)) {
        destroy_socket(s);
        return BB_PANIC;
    }
    return api->result(ctx, h);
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
    if (start < 0) return network_error(ctx, "cannot read monotonic clock");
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
    BBStatus status = endpoint(ctx, true, &address);
    if (status != BB_OK) return status;
    int64_t backlog;
    if (number(ctx, 2, &backlog)) return BB_PANIC;
    if (backlog <= 0) return network_error(ctx, "backlog must be positive");
    int fd = socket(address.storage.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return network_error(ctx, "cannot create listener");
    if (bind(fd, (struct sockaddr *)&address.storage, address.size) < 0 ||
        listen(fd, (int)backlog) < 0) {
        close(fd);
        return network_error(ctx, "cannot bind or listen");
    }
    return adopt(ctx, fd, true);
}

static BBStatus bb_impl_local_port(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    Address address = {.size=sizeof address.storage};
    if (getsockname(s->fd, (struct sockaddr *)&address.storage, &address.size) < 0)
        return network_error(ctx, "cannot get local port");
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
        int error;
        socklen_t error_size = sizeof error;
        if (ready > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_size) == 0 && !error)
            return fd;
        *timed_out = ready == 0;
    }
    close(fd);
    return -1;
}

static BBStatus bb_impl_connect(BBContext *ctx) {
    Address address = {0};
    BBStatus status = endpoint(ctx, false, &address);
    if (status != BB_OK) return status;
    int64_t deadline;
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    bool timed_out;
    int fd = dial((struct sockaddr *)&address.storage, address.size, deadline, &timed_out);
    if (fd >= 0) return adopt(ctx, fd, false);
    return network_error(ctx, timed_out ? "connect timed out" : "cannot connect");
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

static BBStatus bb_impl_connect_host(BBContext *ctx) {
    int64_t port, timeout;
    if (number(ctx, 1, &port) || number(ctx, 2, &timeout)) return BB_PANIC;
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
        return network_error(ctx, "cannot read monotonic clock");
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
    if (fd >= 0) return adopt(ctx, fd, false);
    return network_error(ctx, timed_out ? "connect_host timed out" : "cannot connect to host");
}

static bool retryable(int error) {
    return error == EAGAIN || error == EWOULDBLOCK || error == EINTR;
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
        if (fd >= 0) return adopt(ctx, fd, false);
        if (!retry_accept(errno)) break;
        ready = wait_ready(s->fd, POLLIN, deadline);
    } while (ready > 0);
    return network_error(ctx, ready == 0 ? "accept timed out" : "cannot accept");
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
    if (s->listener) return network_error(ctx, "expected a stream");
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
        ssize_t sent = send(s->fd, data + total, size - total, MSG_NOSIGNAL);
        if (sent > 0) {
            total += (size_t)sent;
            if (!all) return return_number(ctx, sent);
            if (total < size && now_ns() >= deadline) {
                timed_out = true;
                break;
            }
            continue;
        }
        if (sent == 0 || !retryable(errno)) break;
        int ready = wait_ready(s->fd, POLLOUT, deadline);
        if (ready > 0) continue;
        timed_out = ready == 0;
        break;
    }
    if (total == size) return return_number(ctx, (int64_t)total);
    if (all) return progress_error(ctx, "send_all", timed_out ? "timed out" : "failed", total);
    return network_error(ctx, timed_out ? "send timed out" : "cannot send");
}

static BBStatus bb_impl_send(BBContext *ctx) { return send_bytes(ctx, false); }
static BBStatus bb_impl_send_all(BBContext *ctx) { return send_bytes(ctx, true); }

static BBStatus receive_bytes(BBContext *ctx, bool exact) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (s->listener) return network_error(ctx, "expected a stream");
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
        ssize_t size = recv(s->fd, buffer + total, (size_t)limit - total, 0);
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
        int ready = retryable(errno) ? wait_ready(s->fd, POLLIN, deadline) : -1;
        if (ready > 0) continue;
        reason = ready == 0 ? "timed out" : "failed";
        break;
    }
    if (reason) {
        free(buffer);
        if (exact) return progress_error(ctx, "receive_exact", reason, total);
        return network_error(ctx, !strcmp(reason, "timed out") ? "receive timed out" : "cannot receive");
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
    if (s->listener) return network_error(ctx, "expected a stream");
    if (!s->write_closed && shutdown(s->fd, SHUT_WR) < 0)
        return network_error(ctx, "cannot shut down write side");
    s->write_closed = true;
    return api->finish(ctx);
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
    return bb_register_exports(table, module, NULL, NULL);
}
