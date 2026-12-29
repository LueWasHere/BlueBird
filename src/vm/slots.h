#pragma once
#include "bytecode/internal.h"

/* Strings borrow image bytes or retain a heap owner.
   Type zero is an empty binding and can never be read as a value. */
enum { BOOLEAN = 1, SIGNED = 5, UNSIGNED = 9, FLOATING = 11, STRING = 15, LIST = 16, DICT = 17, CLASS = 19, CALLABLE = 20, BOX = 21, ALIAS = 22, PREPARED = 23, FILE_HANDLE = 24, RESOURCE = 25, BYTES = 26 };
struct Scalar {
    Id type, length;
    struct HeapObject *object;
    bool readonly;
    union { int64_t i; uint64_t u; double real; const unsigned char *text; };
};

Scalar bb_constant(BBImage *b, Id id);
Scalar bb_cast(BBImage *b, Id type, Scalar value);
Scalar bb_constrain(BBImage *b, Id type, Scalar value);
Scalar bb_operation(BBImage *b, Id op, Scalar left, Scalar right);
void bb_print(BBImage *b, Scalar value);

enum { FINALIZE_NONE = 0, FINALIZE_FILE = 1, FINALIZE_RESOURCE = 2 };

typedef struct HeapObject {
    struct HeapObject *next, *gray;
    size_t bytes;
    Id count, trace_depth, refs;
    Binding binding;
    bool marked;
    uint8_t finalizer;
    uint8_t pool_class;
    Scalar items[];
} HeapObject;

extern const unsigned char bb_byte_table[256];

/* Collections and heap-owned strings/bytes participate in copy-on-write
   ownership. Counts are exact after each GC and only increase between GCs,
   so refs==1 proves exclusive ownership. */
static inline void bb_retain(Scalar v) {
    if ((v.type == LIST || v.type == DICT || v.type == STRING || v.type == BYTES) &&
        v.object && v.object->refs < UINT32_MAX)
        v.object->refs++;
}

static inline void bb_slot_set(Scalar *slot, Scalar value) {
    if (slot->type != value.type || slot->object != value.object) bb_retain(value);
    *slot = value;
}

struct Frame {
    struct Frame *caller;
    Function *func;
    FrameSlab *slab;
    size_t saved_pos;
    Id fn, site, dest, depth, ip;
    uint8_t dest_kind;
    const FastIns *saved_fast;
    Scalar pending;
    Id stage;
    Scalar slots[];
};

Scalar bb_file_op(BBImage *b, Frame *frame, Scalar *globals, Id op, Scalar path, Scalar data);
Scalar bb_open_file(BBImage *b, Frame *frame, Scalar *globals, Id error, Scalar path, Scalar mode);
Scalar bb_file_method(BBImage *b, Scalar self, Id method, Scalar *args, Id count);
void bb_finalize_file(HeapObject *o);

HeapObject *bb_object(BBImage *b, Id count, size_t bytes);
HeapObject *bb_object_raw(BBImage *b, Id count, size_t bytes);
size_t bb_collect(BBImage *b, Frame *frame, Scalar *globals);
Scalar bb_read(Scalar v);
Scalar bb_prepare_argument(BBImage *b, Scalar binding, Scalar snapshot);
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
Scalar bb_format(BBImage *b, Scalar value);
bool bb_instance(BBImage *b, Id type);
bool bb_subclass(BBImage *b, Id type, Id base);
Id bb_method(BBImage *b, Scalar *receiver, Id name, Id flags);
Scalar bb_error_name(BBImage *b, Id type);
Scalar bb_field(BBImage *b, Scalar receiver, Id name, Scalar *value);
Scalar bb_field_ic(BBImage *b, Scalar receiver, Id name, Scalar *value, FieldIC *ic);
void bb_access(BBImage *b, Id owner, Id flags);
