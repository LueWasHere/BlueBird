#pragma once
#include "bytecode/internal.h"

/* Strings borrow image bytes or retain a heap owner.
   Type zero is an empty binding and can never be read as a value. */
enum { BOOLEAN = 1, SIGNED = 5, UNSIGNED = 9, FLOATING = 11, STRING = 15, LIST = 16, DICT = 17, CLASS = 19, BOX = 20, ALIAS = 21 };
typedef struct Scalar {
    Id type, length;
    struct HeapObject *object;
    bool readonly;
    union { int64_t i; uint64_t u; double real; const unsigned char *text; };
} Scalar;

Scalar bb_constant(BBImage *b, Id id);
Scalar bb_cast(BBImage *b, Id type, Scalar value);
Scalar bb_constrain(BBImage *b, Id type, Scalar value);
Scalar bb_operation(BBImage *b, Id op, Scalar left, Scalar right);
void bb_print(BBImage *b, Scalar value);

typedef struct HeapObject {
    struct HeapObject *next, *gray;
    size_t bytes;
    Id count, trace_depth, refs;
    Binding binding;
    bool marked;
    Scalar items[];
} HeapObject;

/* Only collections participate in copy-on-write ownership. Counts are exact
   after each collection and only increase between collections, so refs==1
   proves that no other persistent binding or container shares the object. */
static inline void bb_retain(Scalar v) {
    if ((v.type == LIST || v.type == DICT) && v.object) v.object->refs++;
}

static inline void bb_slot_set(Scalar *slot, Scalar value) {
    if ((value.type == LIST || value.type == DICT) && value.object &&
        !(slot->type == value.type && slot->object == value.object))
        value.object->refs++;
    *slot = value;
}

typedef struct Frame {
    struct Frame *caller;
    Block *mark;
    Id fn, pc, site, dest, depth, ip;
    Scalar pending;
    Id stage;
    Scalar slots[];
} Frame;

HeapObject *bb_object(BBImage *b, Id count, size_t bytes);
size_t bb_collect(BBImage *b, Frame *frame, Scalar *globals);
Scalar bb_read(Scalar v);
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
Scalar bb_concat(BBImage *b, Scalar x, Scalar y);
Scalar bb_format(BBImage *b, Scalar value);
bool bb_instance(BBImage *b, Id type);
bool bb_subclass(BBImage *b, Id type, Id base);
Id bb_method(BBImage *b, Scalar *receiver, Id name, Id flags);
Scalar bb_field(BBImage *b, Scalar receiver, Id name, Scalar *value);
void bb_access(BBImage *b, Id owner, Id flags);
