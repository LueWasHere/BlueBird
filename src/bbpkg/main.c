#define _POSIX_C_SOURCE 200809L
#include "bbpkg/package.h"
#include <errno.h>
#include <limits.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifndef BLUEBIRD_VERSION
#define BLUEBIRD_VERSION "development"
#endif

static void print_usage(FILE *out) {
    fputs(
        "Usage: bbpkg [--help | --version]\n"
        "       bbpkg init [DIR] [--name NAME]\n"
        "       bbpkg add [DIR] (--path PATH | --archive FILE | --url URL)\n"
        "           [--ca-bundle FILE] [--pin] [--no-install]\n"
        "       bbpkg remove [DIR] NAME [--no-install]\n"
        "       bbpkg pack MODULE_DIR [--check] [-o FILE.bbpkg]\n"
        "       bbpkg inspect FILE.bbpkg\n"
        "       bbpkg install [DIR] [--frozen] [--offline]\n"
        "       bbpkg update [DIR]\n"
        "       bbpkg verify [DIR]\n"
        "       bbpkg list [DIR]\n",
        out);
}

// Use the compiler installed alongside bbpkg, never a project-local executable.
static bool check_package(const char *directory) {
    char path[PATH_MAX];
    ssize_t length = readlink("/proc/self/exe", path, sizeof path - 1);
    if (length <= 0 || (size_t)length >= sizeof path - 1) return false;
    path[length] = 0;
    char *slash = strrchr(path, '/');
    if (!slash || (size_t)(slash - path) + sizeof "/bluebird" > sizeof path) return false;
    strcpy(slash, "/bluebird");
    pid_t child = fork();
    if (child < 0) return false;
    if (!child) {
        execl(path, path, "check", "--package", directory, (char *)NULL);
        perror(path);
        _exit(127);
    }
    int status;
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(stderr);
        return 2;
    }
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        print_usage(stdout);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        printf("bbpkg %s (manifest format 1, lock format 1)\n", BLUEBIRD_VERSION);
        return 0;
    }

    const char *cmd = argv[1];
    char err[512] = {0};

    if (!strcmp(cmd, "init")) {
        const char *dir = NULL, *name = NULL;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--name")) {
                if (name || i + 1 >= argc || !argv[i + 1][0]) {
                    print_usage(stderr);
                    return 2;
                }
                name = argv[++i];
            } else if (argv[i][0] == '-' || dir) {
                print_usage(stderr);
                return 2;
            } else {
                dir = argv[i];
            }
        }
        if (!bb_pkg_init(dir, name, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "add")) {
        const char *dir = NULL;
        BbAddOptions opts = {0};
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--path") || !strcmp(argv[i], "--archive") || !strcmp(argv[i], "--url")) {
                if (opts.kind != BBPKG_SRC_NONE || i + 1 >= argc || !argv[i + 1][0]) {
                    print_usage(stderr);
                    return 2;
                }
                opts.kind = !strcmp(argv[i], "--path") ? BBPKG_SRC_PATH :
                            !strcmp(argv[i], "--archive") ? BBPKG_SRC_ARCHIVE : BBPKG_SRC_URL;
                opts.source = argv[++i];
            } else if (!strcmp(argv[i], "--ca-bundle")) {
                if (opts.ca_bundle || i + 1 >= argc || !argv[i + 1][0]) {
                    print_usage(stderr);
                    return 2;
                }
                opts.ca_bundle = argv[++i];
            } else if (!strcmp(argv[i], "--pin") && !opts.pin) {
                opts.pin = true;
            } else if (!strcmp(argv[i], "--no-install") && !opts.no_install) {
                opts.no_install = true;
            } else if (argv[i][0] == '-' || dir) {
                print_usage(stderr);
                return 2;
            } else {
                dir = argv[i];
            }
        }
        if (opts.kind == BBPKG_SRC_NONE) {
            print_usage(stderr);
            return 2;
        }
        if (!bb_pkg_add(dir, &opts, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "remove")) {
        const char *pos[2] = {NULL, NULL};
        int npos = 0;
        bool no_install = false;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--no-install") && !no_install) {
                no_install = true;
            } else if (argv[i][0] == '-' || npos >= 2) {
                print_usage(stderr);
                return 2;
            } else {
                pos[npos++] = argv[i];
            }
        }
        if (npos == 0) {
            print_usage(stderr);
            return 2;
        }
        const char *dir = npos == 2 ? pos[0] : NULL;
        const char *name = npos == 2 ? pos[1] : pos[0];
        if (!bb_pkg_remove(dir, name, no_install, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "pack")) {
        if (argc < 3 || argv[2][0] == '-') {
            print_usage(stderr);
            return 2;
        }
        const char *mod_dir = argv[2], *out_path = NULL;
        bool check = false;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--check") && !check) check = true;
            else if (!strcmp(argv[i], "-o")) {
                if (out_path || i + 1 >= argc || !argv[i + 1][0]) {
                    print_usage(stderr);
                    return 2;
                }
                out_path = argv[++i];
            } else {
                print_usage(stderr);
                return 2;
            }
        }
        if (check && !check_package(mod_dir)) {
            fputs("bbpkg: module compiler check failed\n", stderr);
            return 1;
        }
        if (!bb_pkg_pack(mod_dir, out_path, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "inspect")) {
        if (argc != 3 || argv[2][0] == '-') {
            print_usage(stderr);
            return 2;
        }
        if (!bb_pkg_inspect(argv[2], stdout, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "install")) {
        const char *dir = NULL;
        bool frozen = false, offline = false;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--frozen") && !frozen) frozen = true;
            else if (!strcmp(argv[i], "--offline") && !offline) offline = true;
            else if (argv[i][0] == '-' || dir) {
                print_usage(stderr);
                return 2;
            } else {
                dir = argv[i];
            }
        }
        if (!bb_pkg_install(dir, frozen, offline, err, sizeof err)) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    if (!strcmp(cmd, "update") || !strcmp(cmd, "verify") || !strcmp(cmd, "list")) {
        const char *dir = NULL;
        if (argc == 3 && argv[2][0] != '-') dir = argv[2];
        else if (argc != 2) {
            print_usage(stderr);
            return 2;
        }
        bool ok = !strcmp(cmd, "update") ? bb_pkg_update(dir, err, sizeof err) :
                  !strcmp(cmd, "verify") ? bb_pkg_verify(dir, err, sizeof err) :
                                           bb_pkg_list(dir, stdout, err, sizeof err);
        if (!ok) {
            fprintf(stderr, "bbpkg: %s\n", err);
            return 1;
        }
        return 0;
    }

    print_usage(stderr);
    return 2;
}
