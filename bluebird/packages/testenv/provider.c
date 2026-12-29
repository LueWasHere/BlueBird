#define _GNU_SOURCE
#include "testenv_exports.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { TEMP_DIR_KIND = 1, MAX_OUTPUT = 1048576, MAX_ARGS = 128, MAX_ARG_BYTES = 4096 };
typedef struct { char path[sizeof "/tmp/bluebird-test.XXXXXX"]; int fd; bool removed; } Temp;
typedef struct { int read_fd, write_fd; uint8_t *data; size_t size; } Capture;
static _Atomic(const BBApiV3 *) packed;
static _Atomic(const BBApi *) api;
extern char **environ;

static BBStatus fail(BBContext *ctx, const char *message) {
    return api->raise(ctx, "TestEnvError", message, strlen(message));
}

static bool clear_directory(int fd, unsigned depth) {
    if (depth >= 64) return false;
    int scan = openat(fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (scan < 0) return false;
    DIR *dir = fdopendir(scan);
    if (!dir) { close(scan); return false; }
    bool ok = true;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            if (errno) ok = false;
            break;
        }
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        int sub = openat(fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (sub >= 0) {
            bool cleared = clear_directory(sub, depth + 1);
            close(sub);
            if (!cleared || unlinkat(fd, name, AT_REMOVEDIR) < 0) ok = false;
        } else if (errno == ENOTDIR || errno == ELOOP) {
            if (unlinkat(fd, name, 0) < 0) ok = false;
        } else if (errno != ENOENT) ok = false;
    }
    closedir(dir);
    return ok;
}

static bool owns_path(const Temp *temp) {
    struct stat held, named;
    return fstat(temp->fd, &held) == 0 && lstat(temp->path, &named) == 0 &&
           held.st_dev == named.st_dev && held.st_ino == named.st_ino;
}

static bool remove_temp(Temp *temp) {
    if (temp->removed) return true;
    temp->removed = owns_path(temp) && clear_directory(temp->fd, 0) &&
                    owns_path(temp) && rmdir(temp->path) == 0;
    return temp->removed;
}

static void destroy_temp(void *object) {
    Temp *temp = object;
    (void)remove_temp(temp);
    close(temp->fd);
    free(temp);
}

static BBStatus bb_impl_temp_dir(BBContext *ctx) {
    Temp *temp = malloc(sizeof *temp);
    if (!temp) return fail(ctx, "cannot allocate temporary directory");
    strcpy(temp->path, "/tmp/bluebird-test.XXXXXX");
    temp->removed = false;
    if (!mkdtemp(temp->path)) {
        free(temp);
        return fail(ctx, "cannot create temporary directory");
    }
    temp->fd = open(temp->path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (temp->fd < 0) {
        rmdir(temp->path);
        free(temp);
        return fail(ctx, "cannot open temporary directory");
    }
    BBHandle handle;
    if (packed->base.resource_adopt(ctx, TEMP_DIR_KIND, temp, destroy_temp, &handle)) {
        destroy_temp(temp);
        return BB_PANIC;
    }
    return api->result(ctx, handle);
}

static BBStatus bb_impl_temp_path(BBContext *ctx) {
    BBHandle handle, path;
    void *object;
    if (api->arg(ctx, 0, &handle) ||
        packed->base.resource_borrow(ctx, handle, TEMP_DIR_KIND, &object)) return BB_PANIC;
    if (!object) return fail(ctx, "temporary directory is closed");
    const Temp *temp = object;
    if (!owns_path(temp)) return fail(ctx, "temporary directory path has changed");
    if (api->string(ctx, temp->path, strlen(temp->path), &path)) return BB_PANIC;
    return api->result(ctx, path);
}

static BBStatus bb_impl_close_temp(BBContext *ctx) {
    BBHandle handle;
    void *object;
    if (api->arg(ctx, 0, &handle) ||
        packed->base.resource_borrow(ctx, handle, TEMP_DIR_KIND, &object)) return BB_PANIC;
    if (object && !remove_temp(object)) return fail(ctx, "cannot remove temporary directory");
    if (packed->base.resource_close(ctx, handle, TEMP_DIR_KIND)) return BB_PANIC;
    return api->finish(ctx);
}

static BBStatus number(BBContext *ctx, size_t index, int64_t *out) {
    BBHandle arg;
    if (api->arg(ctx, index, &arg)) return BB_PANIC;
    return api->as_i64(ctx, arg, out);
}

static BBStatus copy_text(BBContext *ctx, BBHandle handle, char **out) {
    size_t n;
    const char *text;
    if (api->view(ctx, handle, &text, &n)) return BB_PANIC;
    if (n > MAX_ARG_BYTES || memchr(text, 0, n)) return fail(ctx, "invalid process path or argument");
    char *value = malloc(n + 1);
    if (!value) return fail(ctx, "cannot allocate process argument");
    memcpy(value, text, n);
    value[n] = 0;
    *out = value;
    return BB_OK;
}

static int64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) return -1;
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static bool open_capture(Capture *capture, size_t limit) {
    int pipe_fds[2];
    if (pipe2(pipe_fds, O_CLOEXEC) < 0) return false;
    capture->read_fd = pipe_fds[0];
    capture->write_fd = pipe_fds[1];
    int *fds[] = {&capture->read_fd, &capture->write_fd};
    for (size_t i = 0; i < 2; i++) {
        if (*fds[i] >= 3) continue;
        int fd = fcntl(*fds[i], F_DUPFD_CLOEXEC, 3);
        if (fd < 0) return false;
        close(*fds[i]);
        *fds[i] = fd;
    }
    if (fcntl(capture->read_fd, F_SETFL, O_NONBLOCK) < 0) return false;
    capture->data = malloc(limit);
    return capture->data != NULL;
}

static int start_child(pid_t *pid, char **args, const char *cwd, Capture *out, Capture *err) {
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    int rc = posix_spawn_file_actions_init(&actions);
    if (rc) return rc;
    rc = posix_spawnattr_init(&attributes);
    if (!rc) {
        rc = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
        if (!rc) rc = posix_spawnattr_setpgroup(&attributes, 0);
        if (!rc && *cwd) rc = posix_spawn_file_actions_addchdir_np(&actions, cwd);
        if (!rc) rc = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        if (!rc) rc = posix_spawn_file_actions_adddup2(&actions, out->write_fd, STDOUT_FILENO);
        if (!rc) rc = posix_spawn_file_actions_adddup2(&actions, err->write_fd, STDERR_FILENO);
#if defined(__GLIBC__) && __GLIBC_PREREQ(2, 34)
        if (!rc) rc = posix_spawn_file_actions_addclosefrom_np(&actions, 3);
#endif
        if (!rc) rc = posix_spawnp(pid, args[0], &actions, &attributes, args, environ);
        posix_spawnattr_destroy(&attributes);
    }
    posix_spawn_file_actions_destroy(&actions);
    return rc;
}

static void close_fd(int *fd) {
    if (*fd >= 0) close(*fd);
    *fd = -1;
}

static void stop_child(pid_t child) {
    if (kill(-child, SIGKILL) < 0) (void)kill(child, SIGKILL);
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
}

static const char *collect_child(pid_t child, Capture *captures, size_t limit,
                                 int64_t deadline, int *exit_code, bool *timed_out) {
    for (;;) {
        if (captures[0].read_fd < 0 && captures[1].read_fd < 0) {
            int status;
            pid_t done = waitpid(child, &status, WNOHANG);
            if (done == child) {
                *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
                return NULL;
            }
            if (done < 0 && errno != EINTR) {
                if (errno != ECHILD) stop_child(child);
                return "cannot reap subprocess";
            }
        }
        int64_t tick = now_ns();
        if (tick < 0) { stop_child(child); return "cannot read monotonic clock"; }
        if (tick >= deadline) {
            *timed_out = true;
            stop_child(child);
            return NULL;
        }
        struct pollfd fds[2] = {{.fd=captures[0].read_fd, .events=POLLIN},
                                {.fd=captures[1].read_fd, .events=POLLIN}};
        int64_t ms = (deadline - tick + 999999) / 1000000;
        if (fds[0].fd < 0 && fds[1].fd < 0 && ms > 10) ms = 10;
        int ready = poll(fds, 2, (int)ms);
        if (ready < 0) {
            if (errno == EINTR) continue;
            stop_child(child);
            return "cannot poll subprocess output";
        }
        for (size_t i = 0; i < 2; i++) {
            if (!fds[i].revents) continue;
            uint8_t bytes[4096];
            ssize_t n = read(fds[i].fd, bytes, sizeof bytes);
            if (n == 0) close_fd(&captures[i].read_fd);
            else if (n > 0) {
                if ((size_t)n > limit - captures[i].size) {
                    stop_child(child);
                    return "subprocess output limit exceeded";
                }
                memcpy(captures[i].data + captures[i].size, bytes, (size_t)n);
                captures[i].size += (size_t)n;
            } else if (errno != EAGAIN && errno != EINTR) {
                stop_child(child);
                return "cannot read subprocess output";
            }
        }
    }
}

static BBStatus put(BBContext *ctx, BBHandle *dict, const char *name, BBHandle value) {
    BBHandle key;
    if (api->string(ctx, name, strlen(name), &key)) return BB_PANIC;
    return api->put(ctx, *dict, key, value, dict);
}

static BBStatus result_process(BBContext *ctx, Capture *capture, int code, bool timed_out) {
    BBHandle result, out, err, exit_code, timeout;
    if (api->dictionary(ctx, &result) ||
        packed->bytes(ctx, capture[0].data, capture[0].size, &out) ||
        packed->bytes(ctx, capture[1].data, capture[1].size, &err) ||
        api->integer(ctx, code, &exit_code) || api->boolean(ctx, timed_out, &timeout) ||
        put(ctx, &result, "stdout", out) || put(ctx, &result, "stderr", err) ||
        put(ctx, &result, "exit_code", exit_code) || put(ctx, &result, "timed_out", timeout))
        return BB_PANIC;
    return api->result(ctx, result);
}

static BBStatus bb_impl_run_process(BBContext *ctx) {
    BBHandle list, cwd_arg;
    size_t count;
    int64_t timeout, limit;
    if (api->arg(ctx, 0, &list) || api->length(ctx, list, &count) ||
        api->arg(ctx, 1, &cwd_arg) || number(ctx, 2, &timeout) || number(ctx, 3, &limit))
        return BB_PANIC;
    if (!count || count > MAX_ARGS || timeout < 1 || timeout > 3600000 ||
        limit < 1 || limit > MAX_OUTPUT) return fail(ctx, "invalid subprocess limits or arguments");
    struct sigaction child_action;
    if (sigaction(SIGCHLD, NULL, &child_action) < 0 || child_action.sa_handler == SIG_IGN ||
        (child_action.sa_flags & SA_NOCLDWAIT))
        return fail(ctx, "host must allow subprocess reaping");
    char *args[MAX_ARGS + 1] = {0}, *cwd = NULL;
    Capture capture[2] = {{.read_fd=-1, .write_fd=-1}, {.read_fd=-1, .write_fd=-1}};
    BBStatus status = copy_text(ctx, cwd_arg, &cwd);
    for (size_t i = 0; i < count && status == BB_OK; i++) {
        BBHandle index, value;
        if (api->integer(ctx, (int64_t)i, &index) || api->get(ctx, list, index, &value))
            status = BB_PANIC;
        else status = copy_text(ctx, value, &args[i]);
    }
    if (status == BB_OK && !args[0][0]) status = fail(ctx, "missing subprocess executable");
    if (status == BB_OK && (!open_capture(&capture[0], (size_t)limit) ||
                            !open_capture(&capture[1], (size_t)limit)))
        status = fail(ctx, "cannot allocate subprocess capture");
    if (status == BB_OK) {
        pid_t child;
        int64_t start = now_ns();
        if (start < 0 || start_child(&child, args, cwd, &capture[0], &capture[1]))
            status = fail(ctx, "cannot start subprocess");
        else {
            close_fd(&capture[0].write_fd);
            close_fd(&capture[1].write_fd);
            int code = -1;
            bool timed_out = false;
            const char *error = collect_child(child, capture, (size_t)limit,
                                              start + timeout * 1000000, &code, &timed_out);
            status = error ? fail(ctx, error) : result_process(ctx, capture, code, timed_out);
        }
    }
    for (size_t i = 0; i < count; i++) free(args[i]);
    free(cwd);
    for (size_t i = 0; i < 2; i++) {
        close_fd(&capture[i].read_fd);
        close_fd(&capture[i].write_fd);
        free(capture[i].data);
    }
    return status;
}

static int compare_names(const struct dirent **a, const struct dirent **b) {
    return strcmp((*a)->d_name, (*b)->d_name);
}

static BBStatus bb_impl_list_files(BBContext *ctx) {
    BBHandle path_arg, suffix_arg;
    if (api->arg(ctx, 0, &path_arg) || api->arg(ctx, 1, &suffix_arg)) return BB_PANIC;
    char *path = NULL, *suffix = NULL;
    BBStatus status = copy_text(ctx, path_arg, &path);
    if (status == BB_OK) status = copy_text(ctx, suffix_arg, &suffix);
    int fd = -1, count = 0;
    struct dirent **entries = NULL;
    if (status == BB_OK) {
        fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd >= 0) count = scandirat(fd, ".", &entries, NULL, compare_names);
        if (fd < 0 || count < 0) status = fail(ctx, "cannot list fixture directory");
    }
    BBHandle result;
    if (status == BB_OK) status = api->list(ctx, &result);
    size_t n = suffix ? strlen(suffix) : 0;
    for (int i = 0; i < count && status == BB_OK; i++) {
        const char *name = entries[i]->d_name;
        size_t len = strlen(name);
        if (len < n || strcmp(name + len - n, suffix)) continue;
        struct stat info;
        if (fstatat(fd, name, &info, AT_SYMLINK_NOFOLLOW) < 0) {
            if (errno != ENOENT) status = fail(ctx, "cannot inspect fixture entry");
            continue;
        }
        if (!S_ISREG(info.st_mode)) continue;
        BBHandle item;
        status = api->string(ctx, name, len, &item);
        if (status == BB_OK) status = api->append(ctx, result, item, &result);
    }
    for (int i = 0; i < count; i++) free(entries[i]);
    free(entries);
    close_fd(&fd);
    free(path);
    free(suffix);
    return status == BB_OK ? api->result(ctx, result) : status;
}

BBStatus bb_module_init_v3(const BBApiV3 *table, BBModule *module) {
    if (!bb_compatible_v3(table)) return BB_PANIC;
    packed = table;
    api = &table->base.base;
    return bb_register_exports(table, module, NULL, NULL);
}
