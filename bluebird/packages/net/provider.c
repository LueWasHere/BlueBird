#define _GNU_SOURCE
#include "net_exports.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { SOCKET_KIND = 1, MAX_RECEIVE = 1024 * 1024 };
typedef struct { int fd; bool listener; } Socket;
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
    char input[INET6_ADDRSTRLEN];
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
    *s = (Socket){fd, listener};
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

static BBStatus bb_impl_connect(BBContext *ctx) {
    Address address = {0};
    BBStatus status = endpoint(ctx, false, &address);
    if (status != BB_OK) return status;
    int64_t deadline;
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    int fd = socket(address.storage.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return network_error(ctx, "cannot create stream");
    if (connect(fd, (struct sockaddr *)&address.storage, address.size) == 0)
        return adopt(ctx, fd, false);
    int ready = -1;
    if (errno == EINPROGRESS || errno == EINTR) {
        /* Always check for immediate completion, including with timeout zero. */
        struct pollfd p = {.fd=fd, .events=POLLOUT};
        ready = poll(&p, 1, 0);
        if (ready == 0 || (ready < 0 && errno == EINTR))
            ready = wait_ready(fd, POLLOUT, deadline);
        int error;
        socklen_t size = sizeof error;
        if (ready > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && !error)
            return adopt(ctx, fd, false);
    }
    close(fd);
    return network_error(ctx, ready == 0 ? "connect timed out" : "cannot connect");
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

static BBStatus bb_impl_send(BBContext *ctx) {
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
    if (!size) return return_number(ctx, 0);
    int ready = -1;
    do {
        ssize_t sent = send(s->fd, data, size, MSG_NOSIGNAL);
        if (sent >= 0) return return_number(ctx, sent);
        if (!retryable(errno)) break;
        ready = wait_ready(s->fd, POLLOUT, deadline);
    } while (ready > 0);
    return network_error(ctx, ready == 0 ? "send timed out" : "cannot send");
}

static BBStatus bb_impl_receive(BBContext *ctx) {
    Socket *s;
    BBStatus status = borrow_socket(ctx, &s);
    if (status != BB_OK) return status;
    if (s->listener) return network_error(ctx, "expected a stream");
    int64_t limit, deadline;
    if (number(ctx, 1, &limit)) return BB_PANIC;
    if (limit < 1 || limit > MAX_RECEIVE)
        return network_error(ctx, "receive limit out of range");
    status = deadline_for(ctx, 2, &deadline);
    if (status != BB_OK) return status;
    uint8_t *buffer = malloc((size_t)limit);
    if (!buffer) return network_error(ctx, "cannot allocate receive buffer");
    int ready = -1;
    do {
        ssize_t size = recv(s->fd, buffer, (size_t)limit, 0);
        if (size >= 0) {
            BBHandle h;
            status = packed->bytes(ctx, buffer, (size_t)size, &h);
            free(buffer);
            return status == BB_OK ? api->result(ctx, h) : status;
        }
        if (!retryable(errno)) break;
        ready = wait_ready(s->fd, POLLIN, deadline);
    } while (ready > 0);
    free(buffer);
    return network_error(ctx, ready == 0 ? "receive timed out" : "cannot receive");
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
