#define _POSIX_C_SOURCE 200809L
#include "vm/slots.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Linux sends SIGXFSZ to the calling thread on a file-size limit. Keep the
// host's disposition intact and leave any previously pending signal alone.
// No VM calls or nonlocal exits while the thread mask is changed.
static ssize_t resize_or_write(int fd, const unsigned char *data, size_t length, off_t size) {
    sigset_t set, old, pending;
    sigemptyset(&set);
    sigaddset(&set, SIGXFSZ);
    int rc = pthread_sigmask(SIG_BLOCK, &set, &old);
    if (rc) {
        errno = rc;
        return -1;
    }
    ssize_t result = -1;
    if (sigpending(&pending) == 0) {
        do {
            result = data ? write(fd, data, length) : ftruncate(fd, size);
        } while (result < 0 && errno == EINTR);
        if (result < 0 && errno == EFBIG && !sigismember(&pending, SIGXFSZ)) {
            // An ignored signal may never become pending.
            const struct timespec now = {0};
            while (sigtimedwait(&set, NULL, &now) < 0 && errno == EINTR) {}
        }
    }
    pthread_sigmask(SIG_SETMASK, &old, NULL);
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

static Scalar path_error(BBImage *b, Id type, Scalar path, const char *action, int code) {
    char message[768];
    int length = snprintf(message, sizeof message, "%s: %.*s: %s", action,
                          (int)(path.length > 384 ? 384 : path.length), bb_bytes(path),
                          code ? strerror(code) : "operation failed");
    if (length <= 0) return failure(type, action);
    size_t size = (size_t)length < sizeof message ? (size_t)length : sizeof message - 1;
    HeapObject *owner = bb_object(b, 0, size);
    memcpy(owner->items, message, size);
    return (Scalar){.type=type, .length=size, .owned=1, .object=owner};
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
    const unsigned char *mt = bb_bytes(mode);
    if (!mode.length || mode.length > 3) return -1;
    bool update = false, text = false;
    for (Id i = 1; i < mode.length; i++) {
        unsigned char c = mt[i];
        if (c == '+' && !update) update = true;
        else if (c == 'b' && !text && !file->binary) file->binary = true;
        else if (c == 't' && !text && !file->binary) text = true;
        else return -1;
    }
    file->readable = update || mt[0] == 'r';
    file->writable = update || mt[0] != 'r';
    int access = update ? O_RDWR : file->readable ? O_RDONLY : O_WRONLY;
    switch (mt[0]) {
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
    const unsigned char *pt = bb_bytes(path);
    const unsigned char *mt = bb_bytes(mode);
    if (!path.length || path.length >= sizeof name || memchr(pt, 0, path.length))
        return failure(error, "invalid file path");
    memcpy(name, pt, path.length);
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
    if (file.fd < 0) return path_error(b, error, path, "cannot open file", errno);
    if (fstat(file.fd, &info) || !S_ISREG(info.st_mode) ||
        (mt[0] == 'w' && resize_or_write(file.fd, NULL, 0, 0)) ||
        (mt[0] == 'a' && lseek(file.fd, 0, SEEK_END) < 0)) {
        close_file(&file);
        return failure(error, "cannot initialize file");
    }
    memcpy(owner->items, &file, sizeof file);
    bb_set_finalizer(b, owner, FINALIZE_FILE);
    return (Scalar){.type=FILE_HANDLE, .owned=1, .object=owner};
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

// Stage only bytes actually read. Some Linux virtual files report size zero.
// A single extra byte distinguishes an exact fit from an oversized read.
// Positioned reads leave the cursor unchanged until the result is ready.
typedef struct Chunk {
    struct Chunk *next;
    Id length;
    unsigned char data[];
} Chunk;

static Scalar read_chunk(BBImage *b, OpenFile *file, bool line, bool packed, Id count, Scalar size) {
    if (packed && !file->binary) return failure(file->error, "read_bytes requires binary mode");
    bool list = file->binary && !packed;
    if (!file->readable) return failure(file->error, "file is not readable");
    int64_t requested = INT64_MAX;
    if (count && (!integer(size, &requested) || requested < 0))
        return failure(file->error, "invalid read size");
    off_t pos = lseek(file->fd, 0, SEEK_CUR);
    if (pos < 0) return failure(file->error, "cannot get file position");
    Id limit = file->binary ? BINARY_LIMIT : MAX_FILE;
    Id goal = requested > limit ? limit + !line : (Id)requested;
    Block *mark = b->blocks;
    Chunk *head = NULL, *chunk = NULL;
    Id used = 0, capacity = 0;
    while (used < goal) {
        // Short reads can occur before EOF. Fill the current block first.
        if (!chunk || chunk->length == capacity) {
            capacity = goal - used;
            if (capacity > 16384) capacity = 16384;
            Chunk *next = allocate(b, 1, sizeof *next + capacity);
            if (chunk) chunk->next = next;
            else head = next;
            chunk = next;
        }
        unsigned char *start = chunk->data + chunk->length;
        ssize_t n;
        do {
            n = pread(file->fd, start, capacity - chunk->length, pos + used);
        } while (n < 0 && errno == EINTR);
        if (n < 0) {
            release_until(b, mark);
            return failure(file->error, "cannot read file");
        }
        if (!n) break;
        unsigned char *lf = line ? memchr(start, '\n', (size_t)n) : NULL;
        Id take = lf ? (Id)(lf - start) + 1 : (Id)n;
        chunk->length += take;
        used += take;
        if (lf) break;
    }
    if (used > limit) {
        release_until(b, mark);
        return failure(file->error, "read too large, use smaller chunks");
    }
    HeapObject *owner = bb_object(b, list ? used : 0, list ? 0 : used);
    unsigned char *data = (unsigned char *)owner->items;
    Id at = 0;
    for (chunk = head; chunk; chunk = chunk->next) {
        if (list) {
            for (Id i = 0; i < chunk->length; i++)
                owner->items[at+i] = number(chunk->data[i]);
        } else memcpy(data + at, chunk->data, chunk->length);
        at += chunk->length;
    }
    release_until(b, mark);
    if (used && lseek(file->fd, pos + used, SEEK_SET) < 0)
        return failure(file->error, "cannot advance file position");
    if (list) return (Scalar){.type=LIST, .length=used, .owned=1, .object=owner};
    return (Scalar){.type=packed ? BYTES : STRING, .length=used, .owned=1, .object=owner};
}

static Scalar write_chunk(BBImage *b, OpenFile *file, Scalar value) {
    if (!file->writable) return failure(file->error, "file is not writable");
    if (file->binary ? (value.type != LIST && value.type != BYTES) : value.type != STRING)
        return failure(file->error, "expected bytes, byte list or text string for file mode");
    const unsigned char *data;
    if (file->binary && value.length > BINARY_LIMIT)
        return failure(file->error, "binary write too large");
    if (value.type == LIST) {
        HeapObject *buffer = bb_object(b, 0, value.length);
        unsigned char *bytes = (unsigned char *)buffer->items;
        for (Id i = 0; i < value.length; i++) {
            int64_t byte;
            if (!integer(bb_list_get(value.object, i), &byte) || byte < 0 || byte > 255)
                return failure(file->error, "expected byte in range 0..255");
            bytes[i] = (unsigned char)byte;
        }
        data = bytes;
    } else data = bb_bytes(value);
    Id done = 0;
    while (done < value.length) {
        ssize_t n = resize_or_write(file->fd, data + done, value.length - done, 0);
        if (n <= 0) return failure(file->error, "cannot write file");
        done += (Id)n;
    }
    return number(done);
}

static bool named(BBImage *b, Id id, const char *name) {
    Constant c = b->pool[id];
    return c.length == strlen(name) && !memcmp(b->bytes + c.start, name, c.length);
}

// Replace a file only once the entire new value has reached the sibling.
// No VM calls while an unpublished descriptor is live, except the one
// descriptor-recovery collection before retrying a failed open.
static int replace_text(BBImage *b, Frame *frame, Scalar *globals, Scalar path, Scalar data) {
    char name[4096];
    const unsigned char *pt = bb_bytes(path);
    const unsigned char *dt = bb_bytes(data);
    if (!path.length || path.length >= sizeof name || memchr(pt, 0, path.length)) return EINVAL;
    memcpy(name, pt, path.length);
    name[path.length] = 0;
    struct stat info;
    bool exists = lstat(name, &info) == 0;
    if (!exists && errno != ENOENT) return errno;
    if (exists) {
        if (!S_ISREG(info.st_mode)) return EINVAL;
        if (access(name, W_OK)) return errno;
    }
    const char *slash = strrchr(name, '/');
    size_t dir = slash ? (size_t)(slash + 1 - name) : 0;
    char temp[sizeof name + sizeof ".bbwrite.XXXXXX"];
    memcpy(temp, name, dir);
    strcpy(temp + dir, ".bbwrite.XXXXXX");
    int fd = mkstemp(temp);
    if (fd < 0 && (errno == EMFILE || errno == ENFILE)) {
        bb_collect(b, frame, globals);
        strcpy(temp + dir, ".bbwrite.XXXXXX");
        fd = mkstemp(temp);
    }
    if (fd < 0) return errno;
    int error = 0;
    for (Id done = 0; done < data.length;) {
        ssize_t n = resize_or_write(fd, dt + done, data.length - done, 0);
        if (n <= 0) { error = n ? errno : EIO; break; }
        done += (Id)n;
    }
    if (!error && exists && fchmod(fd, info.st_mode & 0777)) error = errno;
    if (!error && fsync(fd)) error = errno;
    if (close(fd) && !error) error = errno;
    if (!error && rename(temp, name)) error = errno;
    if (error) unlink(temp);
    return error;
}

Scalar bb_file_op(BBImage *b, Frame *frame, Scalar *globals, Id op, Scalar path, Scalar data) {
    bool reading = op == 0xc1;
    path = bb_constrain(b, STRING, path);
    if (!reading) data = bb_constrain(b, STRING, data);
    // std.io declares the named effect. Keep legacy status values for
    // functions without that effect, including standalone bytecode clients.
    Id effect = b->fn[frame->fn].effect;
    bool detailed = effect >= 256 && effect - 256 < b->types &&
                    named(b, b->named[effect - 256].name, "IOError");
    if (op == 0xc2) {
        int reason = replace_text(b, frame, globals, path, data);
        if (reason && detailed) return path_error(b, effect, path, "cannot write file", reason);
        return (Scalar){.type=BOOLEAN, .i=!reason};
    }
    const char *mode = reading ? "r" : "a";
    Scalar handle = bb_open_file(b, frame, globals, detailed ? effect : 18, path,
        (Scalar){.type=STRING, .text=(const unsigned char *)mode, .length=1});
    Scalar value = handle;
    bool ok = false;
    if (handle.type == FILE_HANDLE) {
        OpenFile *file = (OpenFile *)handle.object->items;
        errno = 0;
        value = reading ? read_chunk(b, file, false, false, 0, (Scalar){0}) : write_chunk(b, file, data);
        int reason = errno;
        bool closed = close_file(file);
        ok = closed && value.type != file->error;
        if (!ok && detailed)
            return path_error(b, effect, path, reading ? "cannot read file" : "cannot append file",
                              closed ? reason : errno);
    } else if (detailed) return handle;
    if (!reading) return (Scalar){.type=BOOLEAN, .i=ok};
    HeapObject *items = bb_object(b, ok, 0);
    if (ok) items->items[0] = value;
    return (Scalar){.type=LIST, .length=ok, .owned=1, .object=items};
}


Scalar bb_file_method(BBImage *b, Scalar self, Id method, Scalar *args, Id count) {
    OpenFile *file = (OpenFile *)self.object->items;
    Id error = file->error;
    Scalar none = {0};
    if (named(b, method, "close")) {
        if (count) return failure(error, "wrong argument count for file operation");
        return close_file(file) ? none : failure(error, "cannot close file");
    }
    if (file->fd < 0) return failure(error, "file is closed");
    Scalar first = count ? bb_read(args[0]) : none;
    if (named(b, method, "read")) {
        if (count > 1) return failure(error, "wrong argument count for file operation");
        return read_chunk(b, file, false, false, count, first);
    }
    if (named(b, method, "read_bytes")) {
        if (count > 1) return failure(error, "wrong argument count for file operation");
        return read_chunk(b, file, false, true, count, first);
    }
    if (named(b, method, "readline")) {
        if (count > 1) return failure(error, "wrong argument count for file operation");
        return read_chunk(b, file, true, false, count, first);
    }
    if (named(b, method, "write")) {
        if (count != 1) return failure(error, "wrong argument count for file operation");
        return write_chunk(b, file, first);
    }
    if (named(b, method, "flush")) {
        if (count) return failure(error, "wrong argument count for file operation");
        return !file->writable || !fsync(file->fd) ? none : failure(error, "cannot flush file");
    }
    if (named(b, method, "tell")) {
        if (count) return failure(error, "wrong argument count for file operation");
        off_t pos = lseek(file->fd, 0, SEEK_CUR);
        return pos < 0 ? failure(error, "cannot get position") : number(pos);
    }
    if (named(b, method, "seek")) {
        if (count != 1 && count != 2) return failure(error, "wrong argument count for file operation");
        int64_t offset, origin = 0;
        if (!integer(first, &offset) || (count == 2 && !integer(bb_read(args[1]), &origin)) ||
            origin < 0 || origin > 2) return failure(error, "invalid seek arguments");
        int whence[] = {SEEK_SET, SEEK_CUR, SEEK_END};
        off_t pos = lseek(file->fd, offset, whence[origin]);
        return pos < 0 ? failure(error, "cannot seek file") : number(pos);
    }
    if (named(b, method, "truncate")) {
        if (count > 1) return failure(error, "wrong argument count for file operation");
        int64_t size;
        if (!file->writable) return failure(error, "file is not writable");
        if (!count) size = lseek(file->fd, 0, SEEK_CUR);
        else if (!integer(first, &size)) return failure(error, "invalid truncate size");
        if (size < 0 || resize_or_write(file->fd, NULL, 0, size)) return failure(error, "cannot truncate file");
        return none;
    }
    return failure(error, "unknown file operation");
}
