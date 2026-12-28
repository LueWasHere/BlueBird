#define _GNU_SOURCE
#include <fcntl.h>
#include "cli/test_runner.h"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { DEFAULT_TIMEOUT_MS = 5000, MAX_TIMEOUT_MS = 3600000 };
typedef enum { PASSED, FAILED, TIMED_OUT, INTERRUPTED, RUNNER_ERROR } Outcome;
static volatile sig_atomic_t interrupted;

static void note_interrupt(int signal_number) {
    interrupted = signal_number;
}

static bool initialize_signals(void) {
    /* A test may start subprocesses in separate process groups. Keep their
       orphans attached to this dedicated runner when its worker exits. */
    if (prctl(PR_SET_CHILD_SUBREAPER, 1L, 0L, 0L, 0L) < 0) return false;
    struct sigaction action = {.sa_handler=SIG_DFL};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGCHLD, &action, NULL) < 0) return false;
    action.sa_handler = note_interrupt;
    return sigaction(SIGINT, &action, NULL) == 0 && sigaction(SIGTERM, &action, NULL) == 0;
}

static int is_test_file(const struct dirent *entry) {
    const char *name = entry->d_name;
    size_t size = strlen(name);
    if (size <= 8 || strncmp(name, "test_", 5) || strcmp(name + size - 3, ".bb"))
        return 0;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 32 || *c == 127) return 0;
    return 1;
}

static int compare_names(const struct dirent **a, const struct dirent **b) {
    return strcmp((*a)->d_name, (*b)->d_name);
}

static int64_t monotonic_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return -1;
    return (int64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static void stop_child(pid_t pid) {
    /* Kill the worker group so a timed-out test cannot leave children behind. */
    if (kill(-pid, SIGKILL) < 0) (void)kill(pid, SIGKILL);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
}

static bool stop_adopted_children(void) {
    for (;;) {
        pid_t done = waitpid(-1, NULL, WNOHANG);
        if (done > 0 || (done < 0 && errno == EINTR)) continue;
        if (done < 0) return errno == ECHILD;

        FILE *children = fopen("/proc/thread-self/children", "r");
        if (!children) return false;
        long child;
        pid_t last = 0;
        bool ok = true;
        while (fscanf(children, "%ld", &child) == 1) {
            /* The child remains ours until waitpid, even if it exits here. */
            if (child <= 0 || (kill((pid_t)child, SIGKILL) < 0 && errno != ESRCH)) {
                ok = false;
                break;
            }
            last = (pid_t)child;
        }
        if (ferror(children) || !feof(children)) ok = false;
        fclose(children);
        if (!ok) return false;
        if (last) {
            do { done = waitpid(last, NULL, 0); } while (done < 0 && errno == EINTR);
            if (done < 0) return false;
        }
        /* Killing an adopted parent can expose another generation of children. */
    }
}

static Outcome run_file(const char *path, long timeout_ms, bool no_native) {
    int64_t start = monotonic_ns();
    if (start < 0) return RUNNER_ERROR;
    int64_t deadline = start + (int64_t)timeout_ms * 1000000;
    fflush(NULL);
    int launch[2];
    if (pipe2(launch, O_CLOEXEC) < 0) return RUNNER_ERROR;
    pid_t pid = fork();
    if (pid < 0) {
        close(launch[0]);
        close(launch[1]);
        return RUNNER_ERROR;
    }
    if (pid == 0) {
        close(launch[0]);
        if (setpgid(0, 0) < 0) goto failed;
        if (no_native)
            execl("/proc/self/exe", "bluebird", "run", "--no-native", path, (char *)NULL);
        else
            execl("/proc/self/exe", "bluebird", "run", path, (char *)NULL);
failed:
        (void)write(launch[1], "!", 1);
        _exit(125);
    }
    /* Either process can establish the group before the child execs. */
    (void)setpgid(pid, pid);
    close(launch[1]);
    // Successful exec closes the write end, independent of the test exit code.
    char marker;
    ssize_t launch_error;
    do {
        launch_error = read(launch[0], &marker, 1);
    } while (launch_error < 0 && errno == EINTR);
    close(launch[0]);
    for (;;) {
        if (interrupted) {
            stop_child(pid);
            return INTERRUPTED;
        }
        int status;
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) {
            if (launch_error != 0) return RUNNER_ERROR;
            if (WIFSIGNALED(status))
                fprintf(stderr, "%s terminated by signal %d\n", path, WTERMSIG(status));
            return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? PASSED : FAILED;
        }
        if (done < 0 && errno != EINTR) return RUNNER_ERROR;
        int64_t now = monotonic_ns();
        if (now < 0 || now >= deadline) {
            stop_child(pid);
            return now < 0 ? RUNNER_ERROR : TIMED_OUT;
        }
        int64_t remaining = deadline - now;
        struct timespec pause = {.tv_nsec=remaining < 10000000 ? remaining : 10000000};
        (void)nanosleep(&pause, NULL);
    }
}

static int usage(int status) {
    fputs("Usage: bluebird test DIR [--filter TEXT] [--timeout-ms N] [--no-native]\n",
          status ? stderr : stdout);
    return status;
}

int test_command(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[2], "--help")) return usage(0);
    if (argc < 3) return usage(2);
    const char *directory = argv[2], *filter = "";
    long timeout = DEFAULT_TIMEOUT_MS;
    bool no_native = false;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--filter") && i + 1 < argc) filter = argv[++i];
        else if (!strcmp(argv[i], "--no-native")) no_native = true;
        else if (!strcmp(argv[i], "--timeout-ms") && i + 1 < argc) {
            const char *value = argv[++i];
            if (!*value || value[strspn(value, "0123456789")]) return usage(2);
            errno = 0;
            timeout = strtol(value, NULL, 10);
            if (errno || timeout < 1 || timeout > MAX_TIMEOUT_MS) return usage(2);
        } else return usage(2);
    }

    if (!initialize_signals()) {
        perror("test runner setup");
        return 2;
    }
    struct dirent **entries;
    int count = scandir(directory, &entries, is_test_file, compare_names);
    if (count < 0) {
        perror(directory);
        return 2;
    }
    int passed = 0, failed = 0, timed_out = 0;
    bool runner_error = false;
    for (int i = 0; i < count && !interrupted; i++) {
        const char *name = entries[i]->d_name;
        if (!strstr(name, filter)) continue;
        size_t size = strlen(directory) + strlen(name) + 4;
        char *path = malloc(size);
        if (!path) { runner_error = true; break; }
        /* The leading ./ keeps relative paths from being parsed as options. */
        snprintf(path, size, "%s%s/%s", directory[0] == '/' ? "" : "./", directory, name);
        struct stat info;
        if (lstat(path, &info)) {
            perror(path);
            free(path);
            runner_error = true;
            continue;
        }
        if (!S_ISREG(info.st_mode)) {
            fprintf(stderr, "SKIP %s (not a regular file)\n", path);
            free(path);
            continue;
        }
        printf("RUN %s\n", name);
        Outcome result = run_file(path, timeout, no_native);
        free(path);
        if (!stop_adopted_children()) {
            fprintf(stderr, "cannot clean up test subprocesses: %s\n", name);
            runner_error = true;
            break;
        }
        switch (result) {
        case PASSED: passed++; printf("PASS %s\n", name); break;
        case FAILED: failed++; printf("FAIL %s\n", name); break;
        case TIMED_OUT: timed_out++; printf("TIMEOUT %s\n", name); break;
        case INTERRUPTED: break;
        case RUNNER_ERROR:
            runner_error = true;
            fprintf(stderr, "cannot run test file: %s\n", name);
            break;
        }
    }
    for (int i = 0; i < count; i++) free(entries[i]);
    free(entries);
    printf("Files: %d passed, %d failed, %d timed out\n", passed, failed, timed_out);
    if (interrupted) return 128 + interrupted;
    if (runner_error) return 2;
    if (!passed && !failed && !timed_out) fputs("no test files matched\n", stderr);
    return failed || timed_out || !passed ? 1 : 0;
}
