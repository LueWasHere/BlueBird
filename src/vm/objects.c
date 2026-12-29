#include "vm/slots.h"
#include "extensions/runtime.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

const unsigned char bb_byte_table[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,
    96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

enum { POOL_SLAB_BYTES = 65536 };

struct PoolSlab {
    struct PoolSlab *next;
    size_t pos, cap;
    max_align_t data[];
};

void bb_free_pools(BBImage *b) {
    PoolSlab *s = b->slabs;
    while (s) {
        PoolSlab *next = s->next;
        free(s);
        s = next;
    }
    b->slabs = NULL;
    memset(b->free_lists, 0, sizeof b->free_lists);
}

/* VM allocation never collects. Native providers may explicitly collect
   between API calls, when all live handles are registered as roots. */
HeapObject *bb_object_raw(BBImage *b, Id count, size_t bytes) {
    if (count > MAX_MEMORY / sizeof(Scalar) || bytes > MAX_MEMORY)
        reject(b, "object too large");
    size_t size = sizeof(HeapObject) + count * sizeof(Scalar) + bytes;
    if (size > MAX_MEMORY - b->live) reject(b, "heap limit exceeded");
    HeapObject *o;
    if (!bytes && count <= 8) {
        o = b->free_lists[count];
        if (o) {
            b->free_lists[count] = o->next;
        } else {
            size_t aligned = (size + sizeof(max_align_t) - 1) & ~(sizeof(max_align_t) - 1);
            PoolSlab *slab = b->slabs;
            if (!slab || slab->pos + aligned > slab->cap) {
                slab = malloc(sizeof(PoolSlab) + POOL_SLAB_BYTES);
                if (!slab) reject(b, "out of memory");
                slab->next = b->slabs;
                slab->pos = 0;
                slab->cap = POOL_SLAB_BYTES;
                b->slabs = slab;
            }
            o = (HeapObject *)((unsigned char *)slab->data + slab->pos);
            slab->pos += aligned;
        }
        o->gray = NULL;
        o->bytes = size;
        o->count = count;
        o->trace_depth = 0;
        o->refs = 0;
        o->binding = (Binding){0};
        o->marked = false;
        o->finalizer = FINALIZE_NONE;
        o->pool_class = (uint8_t)(count + 1);
    } else {
        o = malloc(size);
        if (!o) reject(b, "out of memory");
        o->gray = NULL;
        o->bytes = size;
        o->count = count;
        o->trace_depth = 0;
        o->refs = 0;
        o->binding = (Binding){0};
        o->marked = false;
        o->finalizer = FINALIZE_NONE;
        o->pool_class = 0;
    }
    o->next = b->heap;
    b->heap = o;
    b->live += size;
    return o;
}

HeapObject *bb_object(BBImage *b, Id count, size_t bytes) {
    HeapObject *o = bb_object_raw(b, count, bytes);
    size_t payload = count * sizeof(Scalar) + bytes;
    if (payload) memset(o->items, 0, payload);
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
        Id nslots = b->fn[f->fn].fast_slots ? b->fn[f->fn].fast_slots : b->fn[f->fn].slots;
        for (Id i = 0; i < nslots; i++) mark(&gray, f->slots[i]);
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
            if (o->pool_class) {
                o->next = b->free_lists[o->pool_class - 1];
                b->free_lists[o->pool_class - 1] = o;
            } else {
                free(o);
            }
            freed++;
        }
    }
    if (!frame && !globals && !b->live) bb_free_pools(b);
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
            return (Scalar){.type=STRING, .length=1, .text=bb_byte_table + x.text[at]};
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
    HeapObject *o = bb_object_raw(b, 0, size);
    unsigned char *p = (unsigned char *)o->items;
    if (x.length) memcpy(p, x.text, x.length);
    if (y.length) memcpy(p + x.length, y.text, y.length);
    return (Scalar){.type=x.type, .length=(Id)size, .text=p, .object=o};
}

Scalar bb_concat_cow(BBImage *b, Scalar x, Scalar y, bool unique_slot) {
    if ((x.type != STRING && x.type != BYTES) || x.type != y.type) reject(b, "expected strings");
    size_t size = (size_t)x.length + y.length;
    if (unique_slot) {
        if (x.object && x.object->refs == 1 && !x.object->count &&
            x.text == (const unsigned char *)x.object->items) {
            size_t cap = x.object->bytes - sizeof(HeapObject);
            if (size <= cap) {
                unsigned char *p = (unsigned char *)x.object->items;
                if (y.length) memmove(p + x.length, y.text, y.length);
                x.length = (Id)size;
                return x;
            }
        }
        size_t cap = size < 32 ? 32 : size;
        if (x.length && (size_t)x.length * 2 > cap) cap = (size_t)x.length * 2;
        size_t room = MAX_MEMORY - b->live;
        if (room < sizeof(HeapObject) || cap > room - sizeof(HeapObject)) cap = size;
        HeapObject *o = bb_object_raw(b, 0, cap);
        unsigned char *p = (unsigned char *)o->items;
        if (x.length) memcpy(p, x.text, x.length);
        if (y.length) memcpy(p + x.length, y.text, y.length);
        return (Scalar){.type=x.type, .length=(Id)size, .text=p, .object=o};
    }
    return bb_concat(b, x, y);
}

Scalar bb_collection(BBImage *b, Id op, Scalar *args, Id count, Scalar x, Scalar y, Scalar z) {
    return collection(b, op, args, count, x, y, z, false);
}

Scalar bb_update_collection(BBImage *b, Id op, Scalar current, Scalar key, Scalar value,
                            bool unique_slot) {
    return collection(b, op, NULL, 0, current, key, value, unique_slot);
}
