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

// The object owns one descriptor. Copies retain its identity and cursor.
typedef struct {
    int fd;
    Id error;
    bool binary, readable, writable;
} OpenFile;

static Scalar failure(Id type, const char *message) {
    return (Scalar){.type=type, .text=(const unsigned char *)message, .length=strlen(message)};
}

static bool close_file(OpenFile *file) {
    int fd = file->fd;
    file->fd = -1; // Never retry close on a possibly reused descriptor.
    return fd < 0 || close(fd) == 0;
}

void bb_finalize_file(HeapObject *o) {
    close_file((OpenFile *)o->items);
}

static int parse_mode(Scalar mode, OpenFile *file) {
    if (!mode.length || mode.length > 3) return -1;
    bool update = false, text = false;
    for (Id i = 1; i < mode.length; i++) {
        unsigned char c = mode.text[i];
        if (c == '+' && !update) update = true;
        else if (c == 'b' && !text && !file->binary) file->binary = true;
        else if (c == 't' && !text && !file->binary) text = true;
        else return -1;
    }
    file->readable = update || mode.text[0] == 'r';
    file->writable = update || mode.text[0] != 'r';
    int access = update ? O_RDWR : file->readable ? O_RDONLY : O_WRONLY;
    switch (mode.text[0]) {
    case 'r': return access;
    case 'w': return access | O_CREAT;
    case 'a': return access | O_CREAT | O_APPEND;
    case 'x': return access | O_CREAT | O_EXCL;
    default: return -1;
    }
}

Scalar bb_open_file(BBImage *b, Frame *frame, Scalar *globals, Id error, Scalar path, Scalar mode) {
    path = bb_constrain(b, STRING, path);
    mode = bb_constrain(b, STRING, mode);
    OpenFile file = {.fd=-1, .error=error};
    int flags = parse_mode(mode, &file);
    if (flags < 0) return failure(error, "invalid file mode");
    char name[4096];
    if (!path.length || path.length >= sizeof name || memchr(path.text, 0, path.length))
        return failure(error, "invalid file path");
    memcpy(name, path.text, path.length);
    name[path.length] = 0;
    struct stat info;
    if (stat(name, &info) == 0 && !S_ISREG(info.st_mode))
        return failure(error, "expected regular file");

    // Allocate before opening. Check the actual descriptor before truncation.
    // Descriptor limits can be reached long before the heap threshold.
    // The arguments still reside in the caller's rooted slots or constants.
    flags |= O_NONBLOCK | O_CLOEXEC | O_NOCTTY;
    HeapObject *owner = bb_object(b, 0, sizeof file);
    file.fd = open(name, flags, 0666);
    if (file.fd < 0 && (errno == EMFILE || errno == ENFILE)) {
        bb_collect(b, frame, globals);
        owner = bb_object(b, 0, sizeof file);
        file.fd = open(name, flags, 0666);
    }
    if (file.fd < 0) return failure(error, "cannot open file");
    if (fstat(file.fd, &info) || !S_ISREG(info.st_mode) ||
        (mode.text[0] == 'w' && ftruncate(file.fd, 0)) ||
        (mode.text[0] == 'a' && lseek(file.fd, 0, SEEK_END) < 0)) {
        close_file(&file);
        return failure(error, "cannot initialize file");
    }
    memcpy(owner->items, &file, sizeof file);
    owner->file = true;
    return (Scalar){.type=FILE_HANDLE, .object=owner};
}

static Scalar number(int64_t n) {
    return (Scalar){.type=SIGNED, .i=n};
}

static bool integer(Scalar v, int64_t *out) {
    if (v.type == SIGNED) *out = v.i;
    else if (v.type == UNSIGNED && v.u <= INT64_MAX) *out = (int64_t)v.u;
    else return false;
    return true;
}

// A binary list has one Scalar per byte. Bound each allocation independently
// of the size of the file so a caller can stream arbitrarily large inputs.
enum { BINARY_LIMIT = 1 << 20 };

static Scalar read_chunk(BBImage *b, OpenFile *file, bool line, Id count, Scalar size) {
    if (!file->readable) return failure(file->error, "file is not readable");
    int64_t requested = 0;
    if (count && (!integer(size, &requested) || requested < 0))
        return failure(file->error, "invalid read size");
    struct stat info;
    off_t pos = lseek(file->fd, 0, SEEK_CUR);
    if (pos < 0 || fstat(file->fd, &info)) return failure(file->error, "cannot measure file");
    int64_t remaining = info.st_size > pos ? info.st_size - pos : 0;
    if (!count || requested > remaining) requested = remaining;
    Id limit = file->binary ? BINARY_LIMIT : MAX_FILE;
    if (requested > limit && !line) return failure(file->error, "read too large, use smaller chunks");
    Id capacity = requested > limit ? limit : (Id)requested;
    // Size a line before allocating a list. A short first line in a large
    // file should not keep a megabyte of unused scalar slots alive.
    if (line) {
        unsigned char block[4096];
        Id scanned = 0;
        while (scanned < capacity) {
            Id chunk = capacity - scanned;
            if (chunk > sizeof block) chunk = sizeof block;
            ssize_t n = pread(file->fd, block, chunk, pos + scanned);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) return failure(file->error, "cannot read line");
            if (!n) break;
            unsigned char *lf = memchr(block, '\n', (size_t)n);
            if (lf) {
                scanned += (Id)(lf - block) + 1;
                break;
            }
            scanned += (Id)n;
        }
        capacity = scanned;
    }
    HeapObject *owner = bb_object(b, file->binary ? capacity : 0, file->binary ? 0 : capacity);
    unsigned char *data = (unsigned char *)owner->items;
    Id used = 0;
    while (used < capacity) {
        size_t chunk = capacity - used;
        ssize_t n = read(file->fd, data + used, chunk);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return failure(file->error, "cannot read file");
        if (!n) break;
        unsigned char *lf = line ? memchr(data + used, '\n', (size_t)n) : NULL;
        used += (Id)n;
        if (lf) {
            Id end = (Id)(lf - data) + 1;
            if (end < used && lseek(file->fd, pos + end, SEEK_SET) < 0)
                return failure(file->error, "cannot restore file position");
            used = end;
            break;
        }
    }
    if (!file->binary)
        return (Scalar){.type=STRING, .object=owner, .text=data, .length=used};
    // Expand backwards so a scalar never overwrites an unread byte.
    for (Id i = used; i; i--) owner->items[i-1] = number(data[i-1]);
    owner->count = used;
    return (Scalar){.type=LIST, .object=owner, .length=used};
}

static Scalar write_chunk(BBImage *b, OpenFile *file, Scalar value) {
    if (!file->writable) return failure(file->error, "file is not writable");
    if (value.type != (file->binary ? LIST : STRING))
        return failure(file->error, "expected binary byte list or text string for file mode");
    const unsigned char *data;
    if (file->binary) {
        if (value.length > BINARY_LIMIT) return failure(file->error, "byte list too large");
        HeapObject *buffer = bb_object(b, 0, value.length);
        unsigned char *bytes = (unsigned char *)buffer->items;
        for (Id i = 0; i < value.length; i++) {
            int64_t byte;
            if (!integer(value.object->items[i], &byte) || byte < 0 || byte > 255)
                return failure(file->error, "expected byte in range 0..255");
            bytes[i] = (unsigned char)byte;
        }
        data = bytes;
    } else data = value.text;
    Id done = 0;
    while (done < value.length) {
        ssize_t n = write(file->fd, data + done, value.length - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return failure(file->error, "cannot write file");
        done += (Id)n;
    }
    return number(done);
}

static bool named(BBImage *b, Id id, const char *name) {
    Constant c = b->pool[id];
    return c.length == strlen(name) && !memcmp(b->bytes + c.start, name, c.length);
}

Scalar bb_file_method(BBImage *b, Scalar self, Id method, Scalar *args, Id count) {
    OpenFile *file = (OpenFile *)self.object->items;
    Id error = file->error;
    Scalar none = {0};
    if (named(b, method, "close") && !count)
        return close_file(file) ? none : failure(error, "cannot close file");
    if (file->fd < 0) return failure(error, "file is closed");
    Scalar first = count ? bb_read(args[0]) : none;
    if (named(b, method, "read") && count <= 1)
        return read_chunk(b, file, false, count, first);
    if (named(b, method, "readline") && count <= 1)
        return read_chunk(b, file, true, count, first);
    if (named(b, method, "write") && count == 1)
        return write_chunk(b, file, first);
    if (named(b, method, "flush") && !count)
        return !file->writable || !fsync(file->fd) ? none : failure(error, "cannot flush file");
    if (named(b, method, "tell") && !count) {
        off_t pos = lseek(file->fd, 0, SEEK_CUR);
        return pos < 0 ? failure(error, "cannot get position") : number(pos);
    }
    if (named(b, method, "seek") && (count == 1 || count == 2)) {
        int64_t offset, origin = 0;
        if (!integer(first, &offset) || (count == 2 && !integer(bb_read(args[1]), &origin)) ||
            origin < 0 || origin > 2) return failure(error, "invalid seek arguments");
        int whence[] = {SEEK_SET, SEEK_CUR, SEEK_END};
        off_t pos = lseek(file->fd, offset, whence[origin]);
        return pos < 0 ? failure(error, "cannot seek file") : number(pos);
    }
    if (named(b, method, "truncate") && count <= 1) {
        int64_t size;
        if (!file->writable) return failure(error, "file is not writable");
        if (!count) size = lseek(file->fd, 0, SEEK_CUR);
        else if (!integer(first, &size)) return failure(error, "invalid truncate size");
        if (size < 0 || ftruncate(file->fd, size)) return failure(error, "cannot truncate file");
        return none;
    }
    return failure(error, "unknown file operation or wrong argument count");
}
