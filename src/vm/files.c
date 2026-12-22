#define _POSIX_C_SOURCE 200809L
#include "vm/slots.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Reserve GC storage before opening descriptors. No VM operations that can
// unwind are allowed while a descriptor is live.
static bool transfer(const char *name, Id op, unsigned char *input, const unsigned char *output, size_t length) {
    bool read_only = op == 0xc1;
    int flags = read_only ? O_RDONLY : O_WRONLY | O_CREAT | (op == 0xc3 ? O_APPEND : 0);
    int fd = open(name, flags | O_NONBLOCK | O_CLOEXEC | O_NOCTTY, 0666);
    if (fd < 0) return false;
    struct stat info;
    bool ok = fstat(fd, &info) == 0 && S_ISREG(info.st_mode);
    if (ok && read_only) ok = info.st_size == (off_t)length;
    if (ok && op == 0xc2) ok = ftruncate(fd, 0) == 0;
    while (ok && length) {
        ssize_t n = read_only ? read(fd, input, length) : write(fd, output, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        length -= (size_t)n;
        if (read_only) input += n;
        else output += n;
    }
    if (ok && read_only) {
        unsigned char end;
        ok = read(fd, &end, 1) == 0;
    }
    return close(fd) == 0 && ok;
}

Scalar bb_file_op(BBImage *b, Id op, Scalar path, Scalar data) {
    path = bb_constrain(b, STRING, path);
    Scalar result = {.type=BOOLEAN};
    if (op == 0xc1) {
        result.type = LIST;
        result.object = bb_object(b, 1, 0);
    } else data = bb_constrain(b, STRING, data);
    if (!path.length || path.length >= 4096 || memchr(path.text, 0, path.length)) return result;
    char name[4096];
    memcpy(name, path.text, path.length);
    name[path.length] = 0;
    struct stat info;
    bool exists = stat(name, &info) == 0;
    if (exists ? !S_ISREG(info.st_mode) : errno != ENOENT) return result;
    if (op == 0xc1) {
        if (!exists || info.st_size < 0 || info.st_size > MAX_FILE) return result;
        Id length = (Id)info.st_size;
        HeapObject *owner = bb_object(b, 0, length);
        unsigned char *bytes = (unsigned char *)owner->items;
        if (transfer(name, op, bytes, NULL, length)) {
            result.length = 1;
            result.object->items[0] = (Scalar){.type=STRING, .object=owner,
                                               .text=bytes, .length=length};
        }
    } else {
        result.i = transfer(name, op, NULL, data.text, data.length);
    }
    return result;
}
