#ifndef BLUEBIRD_BYTECODE_INTERNAL_H
#define BLUEBIRD_BYTECODE_INTERNAL_H

#include "bytecode/image.h"
#include <setjmp.h>

#define ABSENT UINT32_MAX
#define NONE (UINT32_MAX - 1)
#define ABSENT16 UINT16_MAX
enum { MAX_PROVIDERS = 128, MAX_FILE = 16 << 20, MAX_MEMORY = 128 << 20, MAX_SLOTS = 4096, MAX_DEPTH = 4096 };
enum { NUM_POOL_CLASSES = 10, POOL_SLAB_BYTES = 32768, POOL_BITMAP_WORDS = 8 };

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

typedef enum {
    FOP_FALLBACK = 0,
    FOP_NOP,
    FOP_RESET,
    FOP_MOV_SS,
    FOP_MOV_SI,
    FOP_MOV_SF,
    FOP_MOV_SC,
    FOP_ADD_SS,
    FOP_SUB_SS,
    FOP_MUL_SS,
    FOP_DIV_SS,
    FOP_MOD_SS,
    FOP_ADD_DYN_SS,
    FOP_ADD_SI,
    FOP_SUB_SI,
    FOP_MUL_SI,
    FOP_DIV_SI,
    FOP_DIV2_S,
    FOP_MOD_SI,
    FOP_MOD2_S,
    FOP_MOD_POS_CONST,
    FOP_MOD2_EQ_JF,
    FOP_ADD_DYN_SI,
    FOP_ADD_DYN_STR_S,
    FOP_ADD_SF,
    FOP_SUB_SF,
    FOP_MUL_SF,
    FOP_DIV_SF,
    FOP_LT_SS,
    FOP_LE_SS,
    FOP_GT_SS,
    FOP_GE_SS,
    FOP_EQ_SS,
    FOP_NE_SS,
    FOP_LT_SI,
    FOP_LE_SI,
    FOP_GT_SI,
    FOP_GE_SI,
    FOP_EQ_SI,
    FOP_NE_SI,
    FOP_JMP,
    FOP_JF,
    FOP_JT,
    FOP_LT_SS_JF,
    FOP_LE_SS_JF,
    FOP_GT_SS_JF,
    FOP_GE_SS_JF,
    FOP_EQ_SS_JF,
    FOP_NE_SS_JF,
    FOP_LT_SI_JF,
    FOP_LE_SI_JF,
    FOP_GT_SI_JF,
    FOP_GE_SI_JF,
    FOP_EQ_SI_JF,
    FOP_NE_SI_JF,
    FOP_INC_LT_JMP,
    FOP_INC_LE_JMP,
    FOP_ADD_LT_JMP,
    FOP_ADD_LE_JMP,
    FOP_DEC_GT0_JMP,
    FOP_MUL_MOD_CONST,
    FOP_ADD_MOD_CONST,
    FOP_MADD_SSS,
    FOP_MUL_SI_ADD_S,
    FOP_MUL_SI_ADD_I,
    FOP_ADD3_SSS,
    FOP_INDEX_EQ_SI_JF,
    FOP_CALL_FAST,
    FOP_CALL_FAST_1,
    FOP_SUB_CALL_1,
    FOP_CALL_FAST_2,
    FOP_RET_FAST,
    FOP_RET_NONE_FAST,
    FOP_ADD_RET_FAST,
    FOP_INDEX_SS,
    FOP_INDEX_SI,
    FOP_PUT_SS,
    FOP_PUT_SI,
    FOP_APPEND_S,
    FOP_APPEND_I,
    FOP_LIST_FAST,
    FOP_LEN_S,
    FOP_SNAPSHOT_SELF,
    FOP_CAST_F64,
    FOP_CAST_I64,
    FOP_CLASS,
    FOP_NEW_FAST,
    FOP_SRA_NEW,
    FOP_SRA_LIST,
    FOP_GET_IC,
    FOP_SET_IC,
    FOP_COUNT
} FastOp;

/* Compact 16-byte specialized instruction for the threaded VM loop.
   Wire PCs live in a parallel cold array so hot cache lines stay dense. */
typedef struct FastIns {
    uint8_t op;
    uint8_t flags;
    uint16_t a;
    uint16_t b;
    uint16_t c;
    union {
        int64_t imm;
        double fimm;
        struct { uint32_t u0, u1; } u;
    } aux;
} FastIns;

typedef struct {
    Id type;
    Id field_idx;
    Id class_id;
    uint8_t allow_fast;
} FieldIC;

typedef struct {
    int64_t d;
    uint64_t magic;
    uint8_t shift;
    uint8_t pow2;
} ModMagic;

enum {
    FN_FAST_CALL = 1,
    FN_PLAIN_RESULT = 2,
    FN_NO_ALLOC = 4
};

enum {
    DEST_PLAIN = 0,
    DEST_I64 = 1,
    DEST_F64 = 2,
    DEST_GENERIC = 3
};

typedef struct {
    Id name, owner, flags, arity, slots, fast_slots, result, effect, start, length;
    Binding *slot;
    DecodedIns *ins;
    FastIns *fast;
    Id *fast_pc;
    FieldIC *ics;
    Id nins, nfast, nics;
    size_t frame_bytes;
    void *jit_entry;
    void *jit_i64_entry;
    void **jit_pc_map;
    uint32_t hot_count;
    uint8_t fast_flags;
    uint8_t jit_failed;
    bool listed;
} Function;
typedef struct { Id fn, start, end, target, target_ip, target_fast, type, dest; } Handler;
typedef struct { Id name, kind, owner; } Named;
typedef struct {
    Id count, *bases, type, fields, *names, methods, *functions;
    Binding *field;
    Id defaults_fn, init_fn;
    uint16_t init_arity;
    uint16_t init_map[16];
    bool defaults_empty, inline_init;
} Class;
typedef struct { Id tag, start, length; } Constant;
typedef struct Block Block;
typedef struct PoolSlab PoolSlab;
typedef struct FrameSlab FrameSlab;
typedef struct Frame Frame;
typedef struct JitArena JitArena;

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
    Id minor, features;
    Id entry, constants, types, globals, functions, classes, handlers;
    Constant *pool;
    Scalar *constant_values;
    size_t cached_bytes;
    ModMagic *mod_consts;
    Id mod_count, mod_cap;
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
    PoolSlab *slabs[NUM_POOL_CLASSES];
    PoolSlab *cur_slab[NUM_POOL_CLASSES];
    FrameSlab *frame_slab;
    size_t frame_pos;
    Frame *active_frame;
    JitArena *jit_arena;
    Id offset_delta;
    size_t live, threshold;
    bool stress, trace_gc, no_jit;
    size_t allocated, offset, budget;
    Id current;
    Id trace_depth;
    bool verified, native_disabled, has_finalizers, cli_fast_exit;
    BBSource *source;
    char *error;
    size_t capacity;
    struct NativeRuntime *native;
    jmp_buf *native_trap;
    jmp_buf *recovery;
    Id fault_type;
    char fault_message[160];
    jmp_buf failure;
    // Survives frame unwinding, including allocation failures at the depth limit.
    // Kept last so bb_load_owned can skip zeroing this 48 KiB tail on startup.
    TraceSite trace[MAX_DEPTH];
};

_Noreturn void reject(BBImage *b, const char *message);
void bb_sync_frame(BBImage *b);
Id bb_error_type(BBImage *, const char *, bool);
_Noreturn void bb_raise(BBImage *, const char *name, const char *message);
void bb_free_pools(BBImage *b);
void bb_free_frames(BBImage *b);
void bb_jit_free(BBImage *b);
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
