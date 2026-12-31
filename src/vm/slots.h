#pragma once
#include "bytecode/internal.h"

/* Strings borrow image bytes or retain a heap owner.
   Type zero is an empty binding and can never be read as a value. */
enum { BOOLEAN = 1, SIGNED = 5, UNSIGNED = 9, FLOATING = 11, STRING = 15, LIST = 16, DICT = 17, CLASS = 19, CALLABLE = 20, BOX = 21, ALIAS = 22, PREPARED = 23, FILE_HANDLE = 24, RESOURCE = 25, BYTES = 26 };
struct Scalar {
    Id type;
    uint32_t length : 30;
    uint32_t readonly : 1;
    uint32_t owned : 1;
    union {
        int64_t i;
        uint64_t u;
        double real;
        const unsigned char *text;
        struct HeapObject *object;
    };
};
_Static_assert(sizeof(struct Scalar) == 16, "Scalar must be 16 bytes");

Scalar bb_constant(BBImage *b, Id id);
Scalar bb_cast(BBImage *b, Id type, Scalar value);
Scalar bb_constrain(BBImage *b, Id type, Scalar value);
Scalar bb_operation(BBImage *b, Id op, Scalar left, Scalar right);
void bb_print(BBImage *b, Scalar value);

enum { FINALIZE_NONE = 0, FINALIZE_FILE = 1, FINALIZE_RESOURCE = 2 };
enum { ELEM_SCALAR = 0, ELEM_I64 = 1, ELEM_F64 = 2, ELEM_EMPTY = 3 };

struct PoolSlab {
    struct PoolSlab *next;
    uint64_t alloc_bits[POOL_BITMAP_WORDS];
    uint64_t mark_bits[POOL_BITMAP_WORDS];
    uint64_t last_mask;
    uint16_t stride;
    uint16_t capacity;
    uint16_t bump;
    uint16_t scan_word;
    uint16_t live_count;
    uint16_t words;
    uint8_t cls;
    uint8_t has_finalizer;
    max_align_t data[];
};

typedef struct HeapObject {
    struct HeapObject *gray;
    void *link; /* next in b->heap when pool_class == 0; owning PoolSlab * when pooled */
    Id bytes;
    Id count;
    Id refs;
    union {
        Id cap;
        Id trace_depth;
    };
    Binding binding;
    uint16_t slot_idx;
    uint8_t pool_class;
    uint8_t elem_kind;
    uint8_t finalizer;
    uint8_t marked;
    uint16_t pad_;
    Scalar items[];
} HeapObject;
_Static_assert(sizeof(HeapObject) == 48, "HeapObject must be 48 bytes");

extern const unsigned char bb_byte_table[256];
extern const uint16_t bb_pool_strides[NUM_POOL_CLASSES];
extern const uint8_t bb_size_class[33];

static inline void bb_set_finalizer(BBImage *b, HeapObject *o, uint8_t kind) {
    o->finalizer = kind;
    b->has_finalizers = true;
    if (o->pool_class) ((PoolSlab *)o->link)->has_finalizer = 1;
}

static inline HeapObject *bb_alloc_pooled_fast(BBImage *b, Id count, uint8_t cls) {
    PoolSlab *s = b->cur_slab[cls];
    if (s && s->bump < s->capacity) {
        size_t stride = s->stride;
        if (stride <= MAX_MEMORY - b->live) {
            uint16_t idx = s->bump++;
            s->alloc_bits[idx >> 6] |= UINT64_C(1) << (idx & 63);
            s->live_count++;
            HeapObject *o = (HeapObject *)((unsigned char *)s->data + (size_t)idx * stride);
            o->gray = NULL;
            o->link = s;
            o->bytes = (Id)stride;
            o->count = count;
            o->refs = 0;
            o->cap = 0;
            o->binding = (Binding){0};
            o->slot_idx = idx;
            o->pool_class = (uint8_t)(cls + 1);
            o->elem_kind = ELEM_SCALAR;
            o->finalizer = FINALIZE_NONE;
            o->marked = 0;
            b->live += stride;
            return o;
        }
    }
    return NULL;
}

static inline Scalar bb_list_get(const HeapObject *o, Id idx) {
    if (o->elem_kind == ELEM_I64) return (Scalar){.type=SIGNED, .i=((const int64_t *)o->items)[idx]};
    if (o->elem_kind == ELEM_F64) return (Scalar){.type=FLOATING, .real=((const double *)o->items)[idx]};
    return o->items[idx];
}

static inline const unsigned char *bb_bytes(Scalar v) {
    return v.owned ? (const unsigned char *)v.object->items : v.text;
}

static inline const unsigned char *bb_text(Scalar v) {
    if (!v.owned) return v.text;
    if (v.object->trace_depth) v = v.object->items[0];
    return v.owned ? (const unsigned char *)v.object->items : v.text;
}

/* Collections and heap-owned buffers participate in copy-on-write ownership.
   Counts are exact after each GC and only increase between GCs, so refs==1
   proves exclusive ownership. */
static inline void bb_retain(Scalar v) {
    if (v.owned && v.object->refs < UINT32_MAX)
        v.object->refs++;
}

static inline void bb_slot_set(Scalar *slot, Scalar value) {
    if (slot->type != value.type || slot->owned != value.owned ||
        (value.owned && slot->object != value.object))
        bb_retain(value);
    *slot = value;
}

struct FrameSlab {
    struct FrameSlab *prev, *next;
    size_t cap;
    max_align_t data[];
};

struct Frame {
    struct Frame *caller;
    Function *func;
    FrameSlab *slab;
    size_t saved_pos;
    Id fn, site, dest, depth, ip;
    uint8_t dest_kind;
    uint16_t stage;
    const FastIns *saved_fast;
    Scalar pending;
    Scalar slots[];
};
_Static_assert(offsetof(struct Frame, slots) % 16 == 0, "Frame.slots must be 16-byte aligned");

Scalar bb_file_op(BBImage *b, Frame *frame, Scalar *globals, Id op, Scalar path, Scalar data);
Scalar bb_open_file(BBImage *b, Frame *frame, Scalar *globals, Id error, Scalar path, Scalar mode);
Scalar bb_file_method(BBImage *b, Scalar self, Id method, Scalar *args, Id count);
void bb_finalize_file(HeapObject *o);

HeapObject *bb_object(BBImage *b, Id count, size_t bytes);
HeapObject *bb_object_raw(BBImage *b, Id count, size_t bytes);
size_t bb_collect(BBImage *b, Frame *frame, Scalar *globals);
Scalar bb_read(Scalar v);
Scalar bb_prepare_argument(BBImage *b, Scalar binding, Scalar snapshot, bool immutable);
Scalar bb_argument_ref(Scalar v);
Scalar bb_target(Scalar v);
Scalar bb_copy(BBImage *b, Scalar v);
Scalar bb_ref(BBImage *b, Scalar *slot, Binding binding);
void bb_store(BBImage *b, Scalar *slot, Binding binding, Scalar value);
/* Fast path for the common untyped/same-type primitive store. Anything that
   might convert, clone, reject, or update a boxed binding takes bb_store. */
static inline void bb_store_fast(BBImage *b, Scalar *slot, Binding binding, Scalar value) {
    if (slot->type == BOX || value.type >= 256 ||
        (binding.type && value.type == ALIAS) ||
        (binding.type && binding.type != value.type) ||
        (slot->type && (binding.flags & 1))) {
        bb_store(b, slot, binding, value);
        return;
    }
    bb_slot_set(slot, value);
}
Scalar bb_collection(BBImage *b, Id op, Scalar *args, Id count, Scalar x, Scalar y, Scalar z);
Scalar bb_update_collection(BBImage *b, Id op, Scalar current, Scalar key, Scalar value,
                            bool unique_slot);
Scalar bb_concat(BBImage *b, Scalar x, Scalar y);
Scalar bb_concat_cow(BBImage *b, Scalar x, Scalar y, bool unique_slot);
Scalar bb_repr(BBImage *b, Scalar value);
Scalar bb_format(BBImage *b, Scalar value);
bool bb_instance(BBImage *b, Id type);
bool bb_subclass(BBImage *b, Id type, Id base);
Id bb_method(BBImage *b, Scalar *receiver, Id name, Id flags);
Scalar bb_error_name(BBImage *b, Id type);
Scalar bb_field(BBImage *b, Scalar receiver, Id name, Scalar *value);
Scalar bb_field_ic(BBImage *b, Scalar receiver, Id name, Scalar *value, FieldIC *ic);
void bb_access(BBImage *b, Id owner, Id flags);
