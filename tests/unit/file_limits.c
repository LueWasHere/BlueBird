#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include "vm/slots.h"
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static volatile sig_atomic_t delivered;

static void host_handler(int sig) {
    delivered = sig;
}

static Scalar text(const char *s) {
    return (Scalar){.type=STRING, .text=(const unsigned char *)s, .length=strlen(s)};
}

int main(void) {
    char path[] = "/tmp/bluebird-limit-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0 && close(fd) == 0);
    BBImage b = {0};
    Constant name = {.length=5};
    b.bytes = (unsigned char *)"write";
    b.pool = &name;
    Scalar handle = bb_open_file(&b, NULL, NULL, 18, text(path), text("w"));
    assert(unlink(path) == 0 && handle.type == FILE_HANDLE);
    struct sigaction action = {.sa_handler=host_handler};
    sigemptyset(&action.sa_mask);
    assert(sigaction(SIGXFSZ, &action, NULL) == 0);
    struct rlimit limit = {1, 1};
    assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    sigset_t set, pending;
    sigemptyset(&set);
    sigaddset(&set, SIGXFSZ);
    assert(pthread_sigmask(SIG_UNBLOCK, &set, NULL) == 0);
    Scalar data = text("ab");
    assert(bb_file_method(&b, handle, 0, &data, 1).type == 18);
    assert(!delivered);
    // The host's handler and mask must survive the failed write.
    assert(raise(SIGXFSZ) == 0 && delivered == SIGXFSZ);
    delivered = 0;
    assert(pthread_sigmask(SIG_BLOCK, &set, NULL) == 0);
    assert(raise(SIGXFSZ) == 0);
    assert(bb_file_method(&b, handle, 0, &data, 1).type == 18);
    assert(sigpending(&pending) == 0 && sigismember(&pending, SIGXFSZ));
    assert(!delivered);
    assert(pthread_sigmask(SIG_UNBLOCK, &set, NULL) == 0 && delivered == SIGXFSZ);
    bb_collect(&b, NULL, NULL);
}
