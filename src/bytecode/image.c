#include "core/display.h"
#include "bytecode/internal.h"
#include "extensions/runtime.h"
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct Block { Block *previous; size_t bytes; max_align_t alignment; };

static Id debug_word(const unsigned char *p) {
    return p[0] | (Id)p[1]<<8 | (Id)p[2]<<16 | (Id)p[3]<<24;
}

// Locations are ordered by function, then instruction. Find the last row
// at or before this PC, without scanning the whole table for each caller.
static const unsigned char *mapping(const BBImage *b, Id fn, Id pc, Constant *path) {
    if (!b->verified || !b->sections[8].pos) return NULL;
    const unsigned char *files = b->bytes + b->sections[8].pos;
    const unsigned char *locations = files + 4 + 8*debug_word(files);
    Id lo = 0, hi = debug_word(locations);
    while (lo < hi) {
        Id mid = lo + (hi-lo)/2;
        const unsigned char *row = locations + 4 + mid*20;
        Id id = debug_word(row);
        if (id < fn || (id == fn && debug_word(row+4) <= pc)) lo = mid+1;
        else hi = mid;
    }
    if (!lo) return NULL;
    const unsigned char *best = locations + 4 + (lo-1)*20;
    if (debug_word(best) != fn) return NULL;
    *path = b->pool[debug_word(files + 4 + 8*debug_word(best+8))];
    return best;
}

static void trace_name(const BBImage *b, Constant name) {
    for (Id i = 0; i < name.length; i++) {
        unsigned char c = b->bytes[name.start+i];
        if (c < 32 || c == 127) fprintf(stderr, "\\x%02x", c);
        else fputc(c, stderr);
    }
}

void bb_print_trace(const BBImage *b) {
    for (Id i = b->trace_depth; i; i--) {
        if (b->trace_depth > 64 && i == b->trace_depth - 32) {
            fprintf(stderr, "  ... %u frames omitted ...\n", (unsigned)(b->trace_depth - 64));
            i = 32;
        }
        TraceSite site = b->trace[i-1];
        if (site.external_plus_one) {
            External e = b->external[site.external_plus_one-1];
            fprintf(stderr, "  at %s.%s (native)\n", e.module->name, e.name);
        }
        if (site.fn == ABSENT) continue; // native frame without a BlueBird body
        Function *fn = &b->fn[site.fn];
        fputs("  at ", stderr);
        if (fn->owner != ABSENT) {
            trace_name(b, b->pool[b->named[b->class[fn->owner].type-256].name]);
            fputc('.', stderr);
        }
        trace_name(b, b->pool[fn->name]);
        fputs(" (", stderr);
        Constant path;
        const unsigned char *row = mapping(b, site.fn, site.pc, &path);
        if (row) {
            trace_name(b, path);
            fprintf(stderr, ":%u:%u, ", debug_word(row+12), debug_word(row+16));
        }
        fprintf(stderr, "pc %u)\n", site.pc);
    }
}

static void describe_location(BBImage *b) {
    if (!b->verified || b->current == ABSENT || !b->capacity) return;
    Id pc = b->offset - b->sections[6].pos - b->fn[b->current].start;
    Constant path;
    const unsigned char *best = mapping(b, b->current, pc, &path);
    if (!best) return;
    if (b->source) {
        b->source->file = debug_word(best+8);
        b->source->line = debug_word(best+12);
        b->source->column = debug_word(best+16);
        return;
    }
    size_t used = strlen(b->error);
    char label[4096];
    display_fragment(label, sizeof label, b->bytes + path.start, path.length);
    snprintf(b->error+used, b->capacity-used, " [%s:%u:%u]", label,
             (unsigned)debug_word(best+12), (unsigned)debug_word(best+16));
}

_Noreturn void reject(BBImage *b, const char *message) {
    if (b->active_frame) bb_sync_frame(b);
    if (b->native_trap) {
        if (b->error != message) snprintf(b->error, b->capacity, "%s", message);
        longjmp(*b->native_trap, 1);
    }
    if (b->source) snprintf(b->error, b->capacity, "%s", message);
    else if (b->current == ABSENT)
        snprintf(b->error, b->capacity, "byte %zu: %s", b->offset, message);
    else
        snprintf(b->error, b->capacity, "byte %zu, function %u, pc %zu: %s",
                 b->offset, (unsigned)b->current,
                 b->offset - b->sections[6].pos - b->fn[b->current].start, message);
    describe_location(b);
    longjmp(b->failure, 1);
}

void charge(BBImage *b, size_t work) {
    if (work > b->budget) reject(b, "verification work limit exceeded");
    b->budget -= work;
}

void *allocate(BBImage *b, size_t count, size_t size) {
    if (count > (MAX_MEMORY - sizeof(Block)) / size)
        reject(b, "table too large");
    size_t bytes = sizeof(Block) + count * size;
    if (bytes > MAX_MEMORY - b->allocated) reject(b, "image memory limit exceeded");
    Block *p = calloc(1, bytes);
    if (!p) reject(b, "out of memory");
    p->previous = b->blocks;
    p->bytes = bytes;
    b->blocks = p;
    b->allocated += bytes;
    return p + 1;
}

void release_until(BBImage *b, Block *mark) {
    while (b->blocks != mark) {
        Block *p = b->blocks;
        b->blocks = p->previous;
        b->allocated -= p->bytes;
        free(p);
    }
}

// Decoded data is optional. Keep its budget independent of verifier
// scratch space and frame allocations so caching cannot reject an image.
void *bb_cache_alloc(BBImage *b, size_t count, size_t size) {
    if (!count || count > (MAX_FILE - b->cached_bytes) / size) return NULL;
    void *data = malloc(count * size);
    if (data) b->cached_bytes += count * size;
    return data;
}

void bb_free(BBImage *b) {
    if (!b) return;
    bb_native_shutdown(b);
    // A foreign thread or active provider must leave the entire image alive.
    if (b->native) return;
    for (Id i = 0; i < b->runtime_error_count; i++) free(b->runtime_errors[i]);
    free(b->runtime_errors);
    if (b->fn) {
        for (Id i = 0; i < b->functions; i++) {
            free(b->fn[i].ins);
            free(b->fn[i].fast);
            free(b->fn[i].fast_pc);
            free(b->fn[i].ics);
        }
    }
    free(b->mod_consts);
    free(b->constant_values);
    bb_jit_free(b);
    bb_free_frames(b);
    bb_free_pools(b);
    release_until(b, NULL);
    free(b->bytes);
    free(b);
}

static size_t take(BBImage *b, Reader *r, size_t n) {
    b->offset = r->pos;
    if (n > r->end - r->pos) reject(b, "truncated record");
    r->pos += n;
    return b->offset;
}

Id read_le(BBImage *b, Reader *r, unsigned width) {
    size_t at = take(b, r, width);
    Id value = 0;
    for (unsigned i = 0; i < width; i++)
        value |= (Id)b->bytes[at + i] << (8 * i);
    return value;
}

Id word(BBImage *b, Reader *r) { return read_le(b, r, 4); }

static uint64_t wide(BBImage *b, Reader *r) {
    uint64_t lo = word(b, r);
    return lo | ((uint64_t)word(b, r) << 32);
}

static Id count(BBImage *b, Reader *r, unsigned minimum) {
    Id n = word(b, r);
    if (n > (r->end - r->pos) / minimum) reject(b, "invalid record count");
    return n;
}

static void finish(BBImage *b, Reader r) {
    b->offset = r.pos;
    if (r.pos != r.end) reject(b, "trailing section data");
}

static void directory(BBImage *b, size_t length) {
    Reader r = {0, length};
    if (word(b, &r) != 0x4d564242) reject(b, "invalid BBVM magic");
    Id version = word(b, &r);
    if (version != 0x00010000 && version != 0x00020000) reject(b, "unsupported BBVM version");
    b->minor = version >> 16;
    Id required = 9;
    b->features = word(b, &r);
    if (b->features & ~(BB_FEATURE_RECOVERY | BB_FEATURE_PAIRS | BB_FEATURE_CHECKS)) reject(b, "unsupported feature");
    Id n = word(b, &r);
    if (word(b, &r) != 32) reject(b, "invalid directory offset");
    b->entry = word(b, &r);
    if (wide(b, &r) != length || n < 7 || n > (length - 32) / 24)
        reject(b, "invalid file or directory size");
    size_t pos = 32 + 24 * n;
    Id previous = 0;
    for (Id i = 0; i < n; i++) {
        Id id = word(b, &r);
        Id flags = word(b, &r);
        bool extension = b->minor == 2 && id >= 9 && id <= 11;
        if (id <= previous || (i < 7 && id != i + 1) || flags != (id <= 7 || extension))
            reject(b, "invalid or unsupported section");
        previous = id;
        if (wide(b, &r) != pos) reject(b, "noncontiguous section");
        uint64_t size = wide(b, &r);
        if (size > length - pos) reject(b, "invalid section length");
        if (id <= 8 || extension) b->sections[id] = (Reader){pos, pos + size};
        if (extension && id != required++) reject(b, "missing extension table");
        pos += size;
    }
    if (b->minor == 2 && required != 12) reject(b, "missing extension table");
    if (pos != length) reject(b, "incorrect file extent");
}

static void utf8(BBImage *b, Reader r) {
    while (r.pos < r.end) {
        Id c = read_le(b, &r, 1);
        if (c < 128) continue;
        if (c < 194 || c > 244) reject(b, "invalid UTF-8");
        unsigned n = c < 224 ? 1 : c < 240 ? 2 : 3;
        Id v = c & (63u >> n);
        for (unsigned j = 0; j < n; j++) {
            Id next = read_le(b, &r, 1);
            if ((next & 192) != 128) reject(b, "invalid UTF-8 continuation");
            v = (v << 6) | (next & 63);
        }
        if ((n == 2 && v < 2048) || (n == 3 && v < 65536) ||
            (v >= 0xd800 && v <= 0xdfff) || v > 0x10ffff)
            reject(b, "invalid UTF-8 scalar");
    }
}

static void constants(BBImage *b) {
    Reader r = b->sections[1];
    b->constants = count(b, &r, 2);
    b->pool = allocate(b, b->constants, sizeof(Constant));
    for (Id i = 0; i < b->constants; i++) {
        Constant *c = &b->pool[i];
        Id tag = c->tag = read_le(b, &r, 1);
        c->start = r.pos;
        if (tag == 15) {
            c->length = word(b, &r);
            c->start = take(b, &r, c->length);
            utf8(b, (Reader){c->start, r.pos});
        } else if (tag == 1 || tag == 14) {
            Id byte = read_le(b, &r, 1);
            if (tag == 1 && byte > 1) reject(b, "invalid boolean");
            if (tag == 14 && byte >= 128) reject(b, "char requires one ASCII byte");
        } else if (tag >= 2 && tag <= 9) {
            take(b, &r, 1u << ((tag - 2) % 4));
        } else if (tag >= 10 && tag <= 13) {
            uint64_t bits = tag & 1 ? wide(b, &r) : word(b, &r);
            uint64_t sign = UINT64_C(1) << (tag & 1 ? 63 : 31);
            uint64_t exp = tag & 1 ? UINT64_C(0x7ff0000000000000) : 0x7f800000;
            if ((bits & exp) == exp || (tag >= 12 && bits > sign))
                reject(b, "invalid floating constant");
        } else reject(b, "unknown constant tag");
    }
    finish(b, r);
}

Id name_id(BBImage *b, Id id) {
    if (id >= b->constants || b->pool[id].tag != 15) reject(b, "expected string name");
    Constant c = b->pool[id];
    charge(b, c.length);
    if (!c.length || memchr(b->bytes + c.start, 0, c.length)) reject(b, "invalid name");
    return id;
}

static bool same(BBImage *b, Id x, Id y) {
    Constant a = b->pool[x], c = b->pool[y];
    charge(b, 1);
    if (a.length != c.length) return false;
    charge(b, a.length);
    return !memcmp(b->bytes + a.start, b->bytes + c.start, a.length);
}

static bool literal(BBImage *b, Id id, const char *text) {
    Constant c = b->pool[id];
    return c.length == strlen(text) && !memcmp(b->bytes + c.start, text, c.length);
}

bool is_error(BBImage *b, Id t) {
    if (t < 256) return t == 18;
    Id index = t - 256;
    if (index < b->types) return b->named[index].kind == 2;
    return index - b->types < b->runtime_error_count;
}

static void descriptor(BBImage *b, Id t) {
    if ((t == 25 || t == 26) && b->minor == 2) return;
    if (t > (b->minor == 2 ? 20u : 19u) && (t < 256 || t - 256 >= b->types)) reject(b, "invalid descriptor");
}

static Binding binding(BBImage *b, Reader *r, Id mask) {
    Id type = word(b, r);
    descriptor(b, type);
    Id flags = word(b, r);
    if (flags & ~mask) reject(b, "invalid binding flags");
    return (Binding){type, flags};
}

static void declarations(BBImage *b) {
    Reader r = b->sections[2], classes = b->sections[5];
    b->classes = count(b, &classes, 16);
    b->class = allocate(b, b->classes, sizeof(Class));
    b->types = count(b, &r, 9);
    b->named = allocate(b, b->types, sizeof(Named));
    for (Id i = 0; i < b->types; i++) {
        Named *t = &b->named[i];
        t->name = name_id(b, word(b, &r));
        t->kind = read_le(b, &r, 1);
        t->owner = word(b, &r);
        if (b->minor == 2 && (literal(b, t->name, "callable") ||
                              literal(b, t->name, "resource") ||
                              literal(b, t->name, "bytes")))
            reject(b, "reserved type name");
        static const char *reserved[] = {"bool","int8","int16","int32","int64",
            "Uint8","Uint16","Uint32","Uint64","float32","float64","Ufloat32",
            "Ufloat64","char","string","list","dict","dictionary","Error","class","none"};
        for (size_t j = 0; j < sizeof reserved / sizeof *reserved; j++)
            if (literal(b, t->name, reserved[j])) reject(b, "reserved type name");
        for (Id j = 0; j < i; j++)
            if (same(b, t->name, b->named[j].name)) reject(b, "duplicate type");
        if (t->kind == 1) {
            if (t->owner >= b->classes || b->class[t->owner].type)
                reject(b, "invalid class descriptor");
            b->class[t->owner].type = 256 + i;
        } else {
            Constant c = b->pool[t->name];
            if (t->kind != 2 || t->owner != ABSENT || c.length < 5 ||
                memcmp(b->bytes + c.start + c.length - 5, "Error", 5))
                reject(b, "invalid named error");
        }
    }
    finish(b, r);
    r = b->sections[3];
    b->globals = count(b, &r, 12);
    b->global = allocate(b, b->globals, sizeof(Binding));
    Id *names = b->global_names = allocate(b, b->globals, sizeof(Id));
    for (Id i = 0; i < b->globals; i++) {
        names[i] = name_id(b, word(b, &r));
        for (Id j = 0; j < i; j++)
            if (same(b, names[i], names[j])) reject(b, "duplicate global");
        b->global[i] = binding(b, &r, 1);
    }
    finish(b, r);
}

static void functions(BBImage *b) {
    Reader r = b->sections[4];
    b->functions = count(b, &r, 32);
    if (b->entry >= b->functions) reject(b, "invalid entry ID");
    b->fn = allocate(b, b->functions, sizeof(Function));
    // Bucket on the owner and the name bytes, since distinct constant
    // indices may represent the same name. Zero terminates each chain.
    Id *heads = allocate(b, b->functions, sizeof *heads);
    Id *links = allocate(b, b->functions, sizeof *links);
    unsigned char *initializers = allocate(b, b->classes + 1, 1);
    size_t pos = 0, size = b->sections[6].end - b->sections[6].pos;
    for (Id i = 0; i < b->functions; i++) {
        Function *f = &b->fn[i];
        f->name = name_id(b, word(b, &r));
        f->owner = word(b, &r);
        f->flags = read_le(b, &r, 2);
        f->arity = read_le(b, &r, 2);
        f->slots = word(b, &r);
        f->result = word(b, &r);
        if (f->result != NONE) descriptor(b, f->result);
        f->effect = word(b, &r);
        if (f->effect && !is_error(b, f->effect)) reject(b, "invalid effect");
        f->start = word(b, &r);
        f->length = word(b, &r);
        if (f->start != pos || !f->length || f->length > size - pos)
            reject(b, "invalid function range");
        pos += f->length;
        if (i == b->entry && (f->owner != ABSENT || f->arity || f->result != NONE))
            reject(b, "invalid entry signature");
        Id flags = f->flags;
        if ((f->owner == ABSENT ? flags != 0 : f->owner >= b->classes) ||
            flags > 15 || (flags & 12) == 12 ||
            ((flags & 12) && (!(flags & 1) || f->result != NONE)) ||
            ((flags & 8) && f->arity) ||
            (f->owner != ABSENT && literal(b, f->name, "init") != !!(flags & 4)))
            reject(b, "invalid function flags or owner");
        if (f->owner != ABSENT && (flags & 12)) {
            if (initializers[f->owner] & flags) reject(b, "duplicate function or initializer");
            initializers[f->owner] |= flags & 12;
        }
        Constant key = b->pool[f->name];
        uint32_t hash = 2166136261u ^ f->owner;
        charge(b, key.length);
        for (Id k = 0; k < key.length; k++)
            hash = (hash ^ b->bytes[key.start + k]) * 16777619u;
        Id bucket = hash % b->functions;
        for (Id link = heads[bucket]; link; link = links[link - 1]) {
            Function *other = &b->fn[link - 1];
            charge(b, 1);
            if (other->owner == f->owner && same(b, other->name, f->name))
                reject(b, "duplicate function or initializer");
        }
        links[i] = heads[bucket];
        heads[bucket] = i + 1;
        if (f->slots < f->arity + (flags & 1) || f->slots > MAX_SLOTS)
            reject(b, "invalid frame size");
        f->slot = allocate(b, f->slots, sizeof(Binding));
        for (Id j = 0; j < f->slots; j++) {
            Binding a = binding(b, &r, b->minor == 2 && j < f->arity ? 3 : 1);
            bool class_ref = (b->features & BB_FEATURE_CHECKS) && a.type >= 256 &&
                             a.type - 256 < b->types && b->named[a.type - 256].kind == 1;
            if ((a.flags & 2) && (a.flags != 2 || !a.type ||
                (a.type > 17 && a.type != 20 && a.type != 25 && a.type != 26 && !class_ref)))
                reject(b, "invalid reference parameter");
            f->slot[j] = a;
        }
        if (flags & 1) {
            Id t = f->slot[f->arity].type;
            if (t < 256 || b->named[t - 256].owner != f->owner)
                reject(b, "invalid receiver type");
        }
    }
    if (pos != size) reject(b, "unclaimed code");
    finish(b, r);
}

static void classes(BBImage *b) {
    Reader r = b->sections[5];
    word(b, &r);
    for (Id i = 0; i < b->classes; i++) {
        Class *c = &b->class[i];
        Id name = name_id(b, word(b, &r));
        if (!c->type) reject(b, "missing class descriptor");
        charge(b, b->types);
        for (Id j = 0; j < b->types; j++)
            if (b->named[j].owner == i && !same(b, name, b->named[j].name))
                reject(b, "class name mismatch");
        c->count = count(b, &r, 4);
        c->bases = allocate(b, c->count, sizeof(Id));
        for (Id j = 0; j < c->count; j++) {
            Id base = c->bases[j] = word(b, &r);
            if (base >= i) reject(b, "invalid base");
            charge(b, j);
            for (Id k = 0; k < j; k++)
                if (base == c->bases[k]) reject(b, "duplicate base");
        }
        Id fields = c->fields = count(b, &r, 12);
        c->field = allocate(b, fields, sizeof(Binding));
        Id *names = c->names = allocate(b, fields, sizeof(Id));
        for (Id j = 0; j < fields; j++) {
            names[j] = name_id(b, word(b, &r));
            for (Id k = 0; k < j; k++)
                if (same(b, names[j], names[k])) reject(b, "duplicate field");
            c->field[j] = binding(b, &r, 3);
        }
        Id methods = c->methods = count(b, &r, 4);
        c->functions = allocate(b, methods, sizeof(Id));
        for (Id j = 0; j < methods; j++) {
            Id id = c->functions[j] = word(b, &r);
            if (id >= b->functions || b->fn[id].owner != i || b->fn[id].listed)
                reject(b, "invalid method membership");
            b->fn[id].listed = true;
        }
    }
    for (Id i = 0; i < b->functions; i++)
        if (b->fn[i].owner != ABSENT && !b->fn[i].listed) reject(b, "missing method");
    finish(b, r);
    r = b->sections[7];
    b->handlers = count(b, &r, 24);
    b->handler = allocate(b, b->handlers, sizeof(Handler));
    for (Id i = 0; i < b->handlers; i++) {
        Handler *h = &b->handler[i];
        h->fn = word(b, &r);
        h->start = word(b, &r);
        h->end = word(b, &r);
        h->target = word(b, &r);
        h->type = word(b, &r);
        h->dest = word(b, &r);
        if (h->fn >= b->functions || !is_error(b, h->type)) reject(b, "invalid handler");
    }
    finish(b, r);
}

static bool parse_image(BBImage *b, size_t length) {
    if (setjmp(b->failure)) return false;
    directory(b, length);
    constants(b);
    declarations(b);
    functions(b);
    classes(b);
    read_linkage(b);
    verify_code(b);
    bb_cache_constants(b);
    size_t offset = b->offset;
    bb_cache_code(b);
    b->offset = offset;
    return true;
}

BBImage *bb_load(const char *path, char *error, size_t capacity) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(error, capacity, "cannot read image: %s", strerror(errno));
        return NULL;
    }
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0) {
        if ((uint64_t)st.st_size > MAX_FILE) {
            close(fd);
            snprintf(error, capacity, "image exceeds 16 MiB");
            return NULL;
        }
        size_t total = (size_t)st.st_size;
        unsigned char *bytes = malloc(total ? total : 1);
        if (!bytes) {
            close(fd);
            snprintf(error, capacity, "out of memory");
            return NULL;
        }
        size_t length = 0;
        while (length < total) {
            ssize_t n = read(fd, bytes + length, total - length);
            if (n < 0) {
                if (errno == EINTR) continue;
                int reason = errno;
                free(bytes);
                close(fd);
                snprintf(error, capacity, "cannot read image: %s", strerror(reason));
                return NULL;
            }
            if (n == 0) break;
            length += (size_t)n;
        }
        close(fd);
        return bb_load_owned(bytes, length, error, capacity);
    }
    size_t length = 0, size = 4096;
    unsigned char *bytes = NULL;
    while (length <= MAX_FILE) {
        unsigned char *next = realloc(bytes, size);
        if (!next) {
            snprintf(error, capacity, "out of memory");
            free(bytes);
            close(fd);
            return NULL;
        }
        bytes = next;
        ssize_t n = read(fd, bytes + length, size - length);
        if (n < 0) {
            if (errno == EINTR) continue;
            int reason = errno;
            snprintf(error, capacity, "cannot read image: %s", strerror(reason));
            free(bytes);
            close(fd);
            return NULL;
        }
        if (n == 0) break;
        length += (size_t)n;
        if (length == size) size = size > MAX_FILE / 2 ? MAX_FILE + 1 : size * 2;
    }
    close(fd);
    return bb_load_owned(bytes, length, error, capacity);
}

BBImage *bb_load_owned(unsigned char *bytes, size_t length, char *error, size_t capacity) {
    if (length > MAX_FILE) {
        snprintf(error, capacity, "image exceeds 16 MiB");
        free(bytes);
        return NULL;
    }
    BBImage *b = malloc(sizeof *b);
    if (!b) {
        snprintf(error, capacity, "out of memory");
        free(bytes);
        return NULL;
    }
    memset(b, 0, offsetof(BBImage, trace));
    b->bytes = bytes;
    b->error = error;
    b->capacity = capacity;
    b->current = ABSENT;
    b->budget = 64000000;
    if (!parse_image(b, length)) {
        bb_free(b);
        return NULL;
    }
    b->error = NULL;
    return b;
}
