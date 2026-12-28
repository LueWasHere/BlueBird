#include "vm/slots.h"
#include "extensions/runtime.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* VM allocation never collects. Native providers may explicitly collect
   between API calls, when all live handles are registered as roots. */
HeapObject *bb_object(BBImage *b, Id count, size_t bytes) {
    if (count > MAX_MEMORY / sizeof(Scalar) || bytes > MAX_MEMORY)
        reject(b, "object too large");
    size_t size = sizeof(HeapObject) + count * sizeof(Scalar) + bytes;
    if (size > MAX_MEMORY - b->live) reject(b, "heap limit exceeded");
    HeapObject *o = calloc(1, size);
    if (!o) reject(b, "out of memory");
    o->bytes = size;
    o->count = count;
    o->next = b->heap;
    b->heap = o;
    b->live += size;
    return o;
}

static void mark(HeapObject **gray, Scalar v) {
    HeapObject *o = v.object;
    if (!o) return;
    if (!o->marked) o->refs = 0;
    bb_retain(v);
    if (o->marked) return;
    o->marked = true;
    o->gray = *gray;
    *gray = o;
}

size_t bb_collect(BBImage *b, Frame *frame, Scalar *globals) {
    size_t freed = 0;
    HeapObject *gray = NULL;
    if (globals)
        for (Id i = 0; i < b->globals; i++) mark(&gray, globals[i]);
    for (Frame *f = frame; f; f = f->caller) {
        mark(&gray, f->pending);
        for (Id i = 0; i < b->fn[f->fn].slots; i++) mark(&gray, f->slots[i]);
    }
    if (b->native) bb_native_mark(b, &gray, mark);
    while (gray) {
        HeapObject *o = gray;
        gray = o->gray;
        for (Id i = 0; i < o->count; i++) mark(&gray, o->items[i]);
    }
    HeapObject **link = &b->heap;
    while (*link) {
        HeapObject *o = *link;
        if (o->marked) {
            o->marked = false;
            link = &o->next;
        } else {
            *link = o->next;
            b->live -= o->bytes;
            if (o->finalizer == FINALIZE_FILE) bb_finalize_file(o);
            if (o->finalizer == FINALIZE_RESOURCE) bb_native_finalize(o);
            free(o);
            freed++;
        }
    }
    if (frame && freed && b->trace_gc)
        fprintf(stderr, "gc live=%zu freed=%zu\n", b->live, freed);
    size_t headroom = (MAX_MEMORY - b->live) / 2;
    size_t growth = b->live / 2 + 65536;
    b->threshold = b->live + (growth < headroom ? growth : headroom);
    return freed;
}

Scalar bb_read(Scalar v) {
    while (v.type == BOX || v.type == ALIAS || v.type == PREPARED) v = v.object->items[0];
    return v;
}

/* Preserve the intermediate binding when taking ref of an alias.
   Follow the chain at use time so a later ordinary rebinding is visible. */
Scalar bb_target(Scalar v) {
    if (v.type == BOX) v = v.object->items[0];
    if (v.type == ALIAS) {
        bool locked = false;
        for (;;) {
            locked |= v.readonly || (v.object->binding.flags & 1);
            Scalar next = v.object->items[0];
            if (next.type != ALIAS) break;
            v = next;
        }
        v.readonly = locked;
    }
    return v;
}

// A dynamic call chooses parameter modes only after evaluating all arguments.
// A prepared alias keeps both choices visible to the ordinary heap tracer.
Scalar bb_prepare_argument(BBImage *b, Scalar binding, Scalar snapshot) {
    Scalar ref = bb_target(binding);
    if (ref.type != ALIAS) return snapshot;
    HeapObject *pair = bb_object(b, 2, 0);
    bb_slot_set(pair->items, bb_copy(b, snapshot));
    pair->items[1] = ref;
    return (Scalar){.type=PREPARED, .object=pair};
}

Scalar bb_argument_ref(Scalar v) {
    return v.type == PREPARED ? v.object->items[1] : v;
}

Scalar bb_ref(BBImage *b, Scalar *slot, Binding binding) {
    if (slot->type != BOX) {
        HeapObject *o = bb_object(b, 1, 0);
        o->binding = binding;
        o->items[0] = *slot;
        *slot = (Scalar){.type=BOX, .object=o};
    }
    return (Scalar){.type=ALIAS, .object=slot->object};
}

/* A boxed destination can already be reachable from the incoming alias. */
void bb_store(BBImage *b, Scalar *slot, Binding binding, Scalar value) {
    if (slot->type && (binding.flags & 1)) reject(b, "immutable binding");
    if (slot->type == BOX) {
        for (Scalar v = value; v.type == ALIAS; v = v.object->items[0])
            if (v.object == slot->object) reject(b, "reference cycle");
        slot = slot->object->items;
    }
    if (value.type == ALIAS && binding.type) reject(b, "typed reference");
    Scalar v = bb_constrain(b, binding.type, value);
    if (v.type >= 256) v = bb_copy(b, v);
    bb_slot_set(slot, v);
}

static bool equal(Scalar a, Scalar d) {
    return a.length == d.length && !memcmp(a.text, d.text, a.length);
}

static Id position(BBImage *b, Scalar v, Scalar key) {
    if (v.type == DICT) {
        if (key.type != STRING) reject(b, "type mismatch: dictionary key must be a string");
        for (Id i = 0; i < v.length; i += 2)
            if (equal(v.object->items[i], key)) return i + 1;
        return v.length;
    }
    if (v.type != BYTES && v.type != LIST && v.type != STRING) reject(b, "expected collection");
    if (key.type == UNSIGNED) {
        if (key.u >= v.length) reject(b, "index out of range");
        return (Id)key.u;
    }
    if (key.type != SIGNED) reject(b, "type mismatch: collection index must be an integer");
    if (key.i < 0 || (uint64_t)key.i >= v.length)
        reject(b, "index out of range");
    return (Id)key.i;
}

static void retain_items(HeapObject *o, Id count) {
    for (Id i = 0; i < count; i++) bb_retain(o->items[i]);
}

static Scalar collection(BBImage *b, Id op, Scalar *args, Id count,
                         Scalar x, Scalar y, Scalar z, bool unique_slot) {
    if (op == 0x70 || op == 0x71) {
        Scalar v = {.type=op == 0x70 ? LIST : DICT, .object=bb_object(b, count, 0)};
        for (Id i = 0; i < count; i++) {
            Scalar item = bb_read(args[i]);
            if (v.type == DICT && !(i % 2) && position(b, v, item) != i)
                reject(b, "duplicate key");
            if (item.type >= 256) item = bb_copy(b, item);
            bb_retain(item);
            v.object->items[i] = item;
            v.length++;
        }
        return v;
    }
    if (op == 0x74 && x.type != LIST) reject(b, "type mismatch: append requires a list");
    if (x.type != LIST && x.type != DICT && x.type != BYTES && x.type != STRING)
        reject(b, op == 0x75 ? "expected list or string" : "expected collection");
    if (op == 0x75) return (Scalar){.type=SIGNED, .i=x.type == DICT ? x.length/2 : x.length};
    if (op == 0x77 && (x.type == LIST || x.type == BYTES)) return x;  // Updates replace list storage.
    if (op == 0x76 || op == 0x77) {
        if (op == 0x77 && x.type != DICT) reject(b, "expected collection");
        if (x.type != DICT) reject(b, "expected dictionary");
        Scalar keys = {.type=LIST, .length=x.length/2, .object=bb_object(b, x.length/2, 0)};
        for (Id i = 0; i < keys.length; i++) {
            Scalar key = x.object->items[i*2];
            bb_retain(key);
            keys.object->items[i] = key;
        }
        return keys;
    }
    Id at = op == 0x74 ? x.length : position(b, x, y);
    if (op == 0x72) {
        if (at == x.length) reject(b, "missing dictionary key");
        if (x.type == BYTES) return (Scalar){.type=SIGNED, .i=x.text[at]};
        if (x.type == STRING) {
            x.text += at;
            x.length = 1;
            return x;
        }
        return x.object->items[at];
    }
    if (x.type == BYTES || x.type == STRING || (op == 0x74 && x.type != LIST)) reject(b, "invalid collection write");
    Scalar item = op == 0x74 ? y : z;
    if (unique_slot && x.object->refs == 1 && item.type < LIST) {
        if (x.type == LIST) {
            if (op == 0x74) {
                if (x.length < x.object->count) {
                    x.object->items[x.length++] = item;
                    return x;
                }
                size_t room = MAX_MEMORY - b->live;
                size_t cap = x.length < 4 ? 4 : (size_t)x.length * 2;
                if (room < sizeof(HeapObject) || cap > (room - sizeof(HeapObject)) / sizeof(Scalar))
                    cap = x.length + 1;
                HeapObject *grown = bb_object(b, cap, 0);
                memcpy(grown->items, x.object->items, x.length * sizeof(Scalar));
                retain_items(grown, x.length);
                grown->items[x.length] = item;
                return (Scalar){.type=LIST, .length=x.length+1, .object=grown};
            }
            x.object->items[at] = item;
            return x;
        }
        if (op == 0x73 && at < x.length) {
            x.object->items[at] = item;
            return x;
        }
    }
    Id size = x.length + (at < x.length ? 0 : x.type == LIST ? 1 : 2);
    HeapObject *o = bb_object(b, size, 0);
    memcpy(o->items, x.object->items, x.length * sizeof(Scalar));
    retain_items(o, x.length);
    if (at == x.length && x.type == DICT) o->items[at++] = y;
    if (item.type >= 256) item = bb_copy(b, item);
    bb_retain(item);
    o->items[at] = item;
    return (Scalar){.type=x.type, .length=size, .object=o};
}

Scalar bb_concat(BBImage *b, Scalar x, Scalar y) {
    if ((x.type != STRING && x.type != BYTES) || x.type != y.type) reject(b, "expected strings");
    size_t size = (size_t)x.length + y.length;
    HeapObject *o = bb_object(b, 0, size);
    unsigned char *p = (unsigned char *)o->items;
    memcpy(p, x.text, x.length);
    memcpy(p + x.length, y.text, y.length);
    return (Scalar){.type=x.type, .length=size, .text=p, .object=o};
}

Scalar bb_collection(BBImage *b, Id op, Scalar *args, Id count, Scalar x, Scalar y, Scalar z) {
    return collection(b, op, args, count, x, y, z, false);
}

Scalar bb_update_collection(BBImage *b, Id op, Scalar current, Scalar key, Scalar value,
                            bool unique_slot) {
    return collection(b, op, NULL, 0, current, key, value, unique_slot);
}
