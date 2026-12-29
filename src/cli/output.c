#define _POSIX_C_SOURCE 200809L
#include "cli/output.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Use a sibling temporary file so publishing a finished output is atomic. */
int open_output(OutputFile *file, const char *input, const char *output) {
    struct stat src, dst;
    if (!stat(output, &dst) && (!S_ISREG(dst.st_mode) ||
        (!stat(input, &src) && src.st_dev == dst.st_dev && src.st_ino == dst.st_ino))) {
        fprintf(stderr, "output must be a regular file distinct from input\n");
        return 0;
    }
    const char *base = strrchr(output, '/');
    size_t length = base ? (size_t)(base + 1 - output) : 0;
    char *tmp = malloc(length + sizeof ".bb.XXXXXX");
    if (!tmp) { perror(output); return 0; }
    memcpy(tmp, output, length);
    memcpy(tmp + length, ".bb.XXXXXX", sizeof ".bb.XXXXXX");
    int fd = mkstemp(tmp);
    if (fd >= 0) {
        mode_t mask = umask(0);
        umask(mask);
        mode_t mode = !stat(output, &dst) ? dst.st_mode & 0777 : 0666 & ~mask;
        if (fchmod(fd, mode) < 0) {
            perror(output);
            close(fd);
            unlink(tmp);
            free(tmp);
            return 0;
        }
    }
    FILE *stream = fd < 0 ? NULL : fdopen(fd, "wb");
    if (!stream) {
        perror(output);
        if (fd >= 0) { close(fd); unlink(tmp); }
        free(tmp);
        return 0;
    }
    *file = (OutputFile){output, tmp, stream};
    return 1;
}

int finish_output(OutputFile *file, int success) {
    if (success && rename(file->temporary, file->output)) {
        perror(file->output);
        success = 0;
    }
    if (!success) unlink(file->temporary);
    free(file->temporary);
    return success ? 0 : 1;
}
