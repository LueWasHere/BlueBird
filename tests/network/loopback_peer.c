#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static int exchange(int connection, unsigned port, const char *mode) {
    SSL_CTX *context = SSL_CTX_new(TLS_server_method());
    if (!context) return 1;
    int status = 1;
    SSL *tls = NULL;
    if (SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_use_certificate_chain_file(context, "ca.pem") != 1 ||
        SSL_CTX_use_PrivateKey_file(context, "key.pem", SSL_FILETYPE_PEM) != 1)
        goto done;

    tls = SSL_new(context);
    if (!tls || SSL_set_fd(tls, connection) != 1) goto done;
    int accepted = SSL_accept(tls);
    if (strcmp(mode, "reject") == 0) {
        const char *reason = ERR_reason_error_string(ERR_peek_last_error());
        if (accepted != 1 && reason &&
            (strstr(reason, "alert") || strstr(reason, "certificate")))
            status = 0;
        goto done;
    }
    if (accepted != 1) goto done;

    if (!strcmp(mode, "retry_read")) {
        // Send the reply only after the client has observed its read timeout.
        char signal;
        if (SSL_read(tls, &signal, 1) != 1 || signal != 'Q') goto done;
        if (SSL_write(tls, "R", 1) == 1) status = 0;
        goto done;
    }
    char expected[256], request[256];
    int length = snprintf(expected, sizeof expected,
        "GET / HTTP/1.1\r\nHost: localhost:%u\r\n"
        "Connection: close\r\nContent-Length: 0\r\n\r\n", port);
    if (length < 0 || (size_t)length >= sizeof expected) goto done;
    int offset = 0;
    while (offset < length) {
        int count = SSL_read(tls, request + offset, length - offset);
        if (count <= 0) goto done;
        offset += count;
    }
    if (memcmp(request, expected, (size_t)length) != 0) {
        fputs("TLS peer received a different HTTP request\n", stderr);
        goto done;
    }

    const char body[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n\x00\xff";
    const char partial[] = "HTTP/1.1 200 OK\r\n\r\npartial";
    int abrupt = strcmp(mode, "abrupt") == 0;
    const char *response = abrupt ? partial : body;
    int size = abrupt ? (int)sizeof partial - 1 : (int)sizeof body - 1;
    if (SSL_write(tls, response, size) != size) goto done;
    if (!abrupt) (void)SSL_shutdown(tls);
    status = 0;

done:
    if (status) ERR_print_errors_fp(stderr);
    SSL_free(tls);
    SSL_CTX_free(context);
    return status;
}

static int probe_ipv6(void) {
    int fd = socket(AF_INET6, SOCK_STREAM, 0);
    if (fd < 0) {
        if (errno == EAFNOSUPPORT || errno == EPROTONOSUPPORT) return 77;
        perror("IPv6 probe socket");
        return 1;
    }
    struct sockaddr_in6 address = {.sin6_family = AF_INET6, .sin6_addr = IN6ADDR_LOOPBACK_INIT};
    int result = bind(fd, (struct sockaddr *)&address, sizeof address);
    int error = errno;
    close(fd);
    if (result == 0) return 0;
    if (error == EADDRNOTAVAIL || error == EAFNOSUPPORT) return 77;
    errno = error;
    perror("IPv6 probe bind");
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    if (strcmp(argv[1], "ipv6-probe") == 0) return probe_ipv6();
    signal(SIGPIPE, SIG_IGN);
    alarm(8);
    int reserve = strcmp(argv[1], "reserve") == 0;
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) return 1;
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    socklen_t length = sizeof address;
    int status = 1;
    if (bind(listener, (struct sockaddr *)&address, sizeof address) < 0 ||
        (!reserve && listen(listener, 1) < 0) ||
        getsockname(listener, (struct sockaddr *)&address, &length) < 0) {
        perror("loopback socket");
        goto done;
    }
    unsigned port = ntohs(address.sin_port);
    FILE *ready = fopen("port.pending", "w");
    if (!ready) goto done;
    int written = fprintf(ready, "%u", port);
    if (fclose(ready) != 0 || written < 0 || rename("port.pending", "port") != 0)
        goto done;

    if (reserve) {
        // Keep the port bound so connects are refused and competing binds fail.
        // The supervisor terminates this process after the runner finishes.
        for (;;) pause();
    }
    int connection = accept(listener, NULL, NULL);
    if (connection >= 0) {
        struct timeval timeout = {.tv_sec = 4};
        if (setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) == 0 &&
            setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) == 0)
            status = exchange(connection, port, argv[1]);
        close(connection);
    }
done:
    close(listener);
    return status;
}
