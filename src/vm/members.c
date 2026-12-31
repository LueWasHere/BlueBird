#include "vm/slots.h"
#include <string.h>

bool bb_instance(BBImage *b, Id t) {
    return t >= 256 && t-256 < b->types && b->named[t-256].kind == 1;
}

static Id owner(BBImage *b, Scalar v) {
    if (v.type == CLASS) return v.length;
    if (!bb_instance(b, v.type)) reject(b, "expected instance");
    return b->named[v.type-256].owner;
}

bool bb_subclass(BBImage *b, Id type, Id base) {
    if (!bb_instance(b, type) || !bb_instance(b, base)) return false;
    Id derived = b->named[type-256].owner;
    Id target = b->named[base-256].owner;
    if (derived < target) return false;
    Block *mark = b->blocks;
    bool *seen = allocate(b, derived+1, sizeof(bool));
    seen[derived] = true;
    for (Id i = derived; i > target; i--) {
        if (!seen[i]) continue;
        Class c = b->class[i];
        for (Id j = 0; j < c.count; j++) seen[c.bases[j]] = true;
    }
    bool found = seen[target];
    release_until(b, mark);
    return found;
}

static Scalar clone(BBImage *b, Scalar v, unsigned depth) {
    if (!bb_instance(b, v.type)) return v;
    if (depth >= 128) reject(b, "instance nesting limit");
    HeapObject *o = bb_object(b, v.object->count, 0);
    for (Id i = 0; i < o->count; i++) {
        Scalar item = clone(b, v.object->items[i], depth+1);
        bb_retain(item);
        o->items[i] = item;
    }
    v.owned = 1;
    v.object = o;
    v.readonly = 0;
    return v;
}

Scalar bb_copy(BBImage *b, Scalar v) { return clone(b, v, 0); }

void bb_access(BBImage *b, Id id, Id flags) {
    if ((flags & 2) && b->fn[b->current].owner != id) reject(b, "private constructor");
}

static bool same(BBImage *b, Id a, Id d) {
    Constant x = b->pool[a], y = b->pool[d];
    return x.length == y.length && !memcmp(b->bytes+x.start, b->bytes+y.start, x.length);
}

/* Bases follow fields in the instance. Dispatch returns the actual owner
   subobject so inherited methods operate on their own receiver state. */
static Id lookup(BBImage *b, Scalar *v, Id name, bool method, unsigned depth, size_t *budget) {
    if (depth >= 128 || !*budget) reject(b, "member lookup limit");
    (*budget)--;
    Id id = owner(b, *v);
    Class c = b->class[id];
    if (method) {
        for (Id i = 0; i < c.methods; i++) {
            Id fn = c.functions[i];
            if (!(b->fn[fn].flags & 12) && same(b, b->fn[fn].name, name)) return fn;
        }
    } else {
        for (Id i = 0; i < c.fields; i++)
            if (same(b, c.names[i], name)) return i;
    }
    for (Id i = 0; i < c.count; i++) {
        Scalar base = v->type == CLASS ? (Scalar){.type=CLASS, .length=c.bases[i]} :
                      v->object->items[c.fields+i];
        if (!base.type) continue;
        base.readonly |= v->readonly;
        Id found = lookup(b, &base, name, method, depth+1, budget);
        if (found != ABSENT) {
            *v = base;
            return found;
        }
    }
    return ABSENT;
}

Id bb_method(BBImage *b, Scalar *receiver, Id name, Id flags) {
    if (receiver->type == DICT) reject(b, "dictionary does not support methods");
    Class c = b->class[owner(b, *receiver)];
    if (flags) {
        for (Id i = 0; i < c.methods; i++)
            if (b->fn[c.functions[i]].flags & flags) return c.functions[i];
        return ABSENT;
    }
    size_t budget = 65536;
    Id id = lookup(b, receiver, name, true, 0, &budget);
    if (id == ABSENT) reject(b, "unknown method");
    Function f = b->fn[id];
    if ((f.flags & 1) && receiver->type == CLASS) reject(b, "panic: instance required");
    if ((f.flags & 2) && b->fn[b->current].owner != f.owner) reject(b, "private method");
    return id;
}

Scalar bb_error_name(BBImage *b, Id type) {
    if (!is_error(b, type)) reject(b, "invalid error type");
    if (type >= 256 && type - 256 < b->types)
        return bb_constant(b, b->named[type - 256].name);
    const char *name = type == 18 ? "Error" : b->runtime_errors[type - 256 - b->types];
    return (Scalar){.type=STRING, .length=strlen(name), .text=(const unsigned char *)name};
}

Scalar bb_field_ic(BBImage *b, Scalar receiver, Id name, Scalar *value, FieldIC *ic) {
    if (is_error(b, receiver.type)) {
        if (value) reject(b, "error fields are read-only");
        Constant c = b->pool[name];
        const unsigned char *s = b->bytes+c.start;
        if (c.length == 4 && !memcmp(s, "type", 4))
            return bb_error_name(b, receiver.type);
        if (c.length == 7 && !memcmp(s, "message", 7)) {
            if (receiver.owned && receiver.object->trace_depth)
                receiver = receiver.object->items[0];
            receiver.type = STRING;
            receiver.readonly = 0;
            return receiver;
        }
    }
    if (!bb_instance(b, receiver.type)) reject(b, "expected instance");
    Id orig_type = receiver.type;
    Id orig_owner = b->named[orig_type - 256].owner;
    size_t budget = 65536;
    Id at = lookup(b, &receiver, name, false, 0, &budget);
    if (at == ABSENT) {
        if (!value && lookup(b, &receiver, name, true, 0, &budget) != ABSENT)
            reject(b, "method must be called, cannot read it as a field");
        reject(b, "unknown field");
    }
    Id id = owner(b, receiver);
    Binding binding = b->class[id].field[at];
    if ((binding.flags & 2) && b->fn[b->current].owner != id)
        reject(b, "private field");
    Scalar *field = receiver.object->items + at;
    if (value) {
        if (receiver.readonly) reject(b, "immutable instance");
        if (field->type && (binding.flags & 1)) reject(b, "immutable field");
        bb_store_fast(b, field, binding, *value);
    }
    if (!field->type) reject(b, "uninitialized field");
    if (ic && id == orig_owner) {
        ic->type = orig_type;
        ic->field_idx = at;
        ic->class_id = id;
        ic->allow_fast = (!binding.type && !(binding.flags & 1)) ? 1 : 0;
    }
    Scalar result = *field;
    if (bb_instance(b, result.type))
        result.readonly |= receiver.readonly || (binding.flags & 1);
    return result;
}

Scalar bb_field(BBImage *b, Scalar receiver, Id name, Scalar *value) {
    return bb_field_ic(b, receiver, name, value, NULL);
}
