#ifndef BLUEBIRD_BYTECODE_INTERNAL_H
#define BLUEBIRD_BYTECODE_INTERNAL_H

#include "bytecode/image.h"
#include <setjmp.h>

#define ABSENT UINT32_MAX
#define NONE (UINT32_MAX - 1)
enum { MAX_PROVIDERS = 128, MAX_FILE = 16 << 20, MAX_MEMORY = 128 << 20, MAX_SLOTS = 4096, MAX_DEPTH = 4096 };

typedef uint32_t Id;
typedef struct Scalar Scalar;
typedef struct { size_t pos, end; } Reader;
typedef struct { Id type, flags; } Binding;

/* Runtime view of a verified instruction. Operand modes are resolved once so
   the dispatch loop never re-parses bytecode layouts or mode bits. */
typedef struct {
    Id pc, fields[4], jump, link, count, src[2];
    uint8_t op, lmode, nsrc, has_link, src_mode[2], link_offset, src_offset[2];
} DecodedIns;
typedef struct {
    Id name, owner, flags, arity, slots, result, effect, start, length;
    Binding *slot;
    DecodedIns *ins;
    Id nins;
    bool listed;
} Function;
typedef struct { Id fn, start, end, target, target_ip, type, dest; } Handler;
typedef struct { Id name, kind, owner; } Named;
typedef struct {
    Id count, *bases, type, fields, *names, methods, *functions;
    Binding *field;
} Class;
typedef struct { Id tag, start, length; } Constant;
typedef struct Block Block;

typedef struct { Id fn, pc, external_plus_one; } TraceSite;

typedef struct { char *name; Id type, mode; } Parameter;
typedef struct { Id arity, result, effect; Parameter *params; } Signature;
typedef struct { char *name, *version; Id count, abi_minor; } Provider;
typedef struct { char *name; Provider *module; Signature *signature; } External;

void read_linkage(BBImage *b);
struct BBImage {
    Id externals;
    External *external;
    unsigned char *bytes;
    Reader sections[12];
    Id minor;
    Id entry, constants, types, globals, functions, classes, handlers;
    Constant *pool;
    Scalar *constant_values;
    size_t cached_bytes;
    Named *named;
    char **runtime_errors;
    Id runtime_error_count;
    Binding *global;
    Id *global_names;
    Function *fn;
    Class *class;
    Handler *handler;
    Block *blocks;
    struct HeapObject *heap;
    size_t live, threshold;
    bool stress, trace_gc;
    size_t allocated, offset, budget;
    Id current;
    // Survives frame unwinding, including allocation failures at the depth limit.
    TraceSite trace[MAX_DEPTH];
    Id trace_depth;
    bool verified, native_disabled;
    BBSource *source;
    char *error;
    size_t capacity;
    struct NativeRuntime *native;
    jmp_buf *native_trap;
    jmp_buf failure;
};

_Noreturn void reject(BBImage *b, const char *message);
void charge(BBImage *b, size_t work);
void *allocate(BBImage *b, size_t count, size_t size);
void release_until(BBImage *b, Block *mark);
Id read_le(BBImage *b, Reader *r, unsigned width);
Id word(BBImage *b, Reader *r);
Id name_id(BBImage *b, Id id);
bool is_error(BBImage *b, Id type);
typedef struct { const char *name, *layout; } Opcode;
extern const Opcode bb_opcodes[256];
void verify_code(BBImage *b);
void *bb_cache_alloc(BBImage *b, size_t count, size_t size);
void bb_cache_constants(BBImage *b);
void bb_cache_code(BBImage *b);
Id bb_decode_verified(BBImage *b, const Function *f, Id pc, DecodedIns *out);
#endif
