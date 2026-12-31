#include "vm/slots.h"
#include "bytecode/opcodes.h"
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

const uint16_t bb_pool_strides[NUM_POOL_CLASSES] = {
    64, 80, 96, 112, 128, 160, 192, 256, 384, 512
};

/* Maps (size + 15) >> 4 (for size in 0..512) to segregated pool class 0..9. */
const uint8_t bb_size_class[33] = {
    0, 0, 0, 0, 0, /* 0..64 */
    1,             /* 65..80 */
    2,             /* 81..96 */
    3,             /* 97..112 */
    4,             /* 113..128 */
    5, 5,          /* 129..160 */
    6, 6,          /* 161..192 */
    7, 7, 7, 7,    /* 193..256 */
    8, 8, 8, 8, 8, 8, 8, 8, /* 257..384 */
    9, 9, 9, 9, 9, 9, 9, 9  /* 385..512 */
};

#if defined(__GNUC__) || defined(__clang__)
static inline unsigned bb_ctz64(uint64_t x) { return (unsigned)__builtin_ctzll(x); }
static inline unsigned bb_popcount64(uint64_t x) { return (unsigned)__builtin_popcountll(x); }
#else
static inline unsigned bb_ctz64(uint64_t x) {
    unsigned n = 0;
    while (!(x & 1)) { x >>= 1; n++; }
    return n;
}
static inline unsigned bb_popcount64(uint64_t x) {
    x -= (x >> 1) & UINT64_C(0x5555555555555555);
    x = (x & UINT64_C(0x3333333333333333)) + ((x >> 2) & UINT64_C(0x3333333333333333));
    x = (x + (x >> 4)) & UINT64_C(0x0f0f0f0f0f0f0f0f);
    return (unsigned)((x * UINT64_C(0x0101010101010101)) >> 56);
}
#endif

void bb_free_pools(BBImage *b) {
    for (int cls = 0; cls < NUM_POOL_CLASSES; cls++) {
        PoolSlab *s = b->slabs[cls];
        while (s) {
            PoolSlab *next = s->next;
            free(s);
            s = next;
        }
        b->slabs[cls] = NULL;
        b->cur_slab[cls] = NULL;
    }
}

static PoolSlab *new_pool_slab(BBImage *b, uint8_t cls) {
    PoolSlab *s = malloc(sizeof(PoolSlab) + POOL_SLAB_BYTES);
    if (!s) reject(b, "out of memory");
    uint16_t stride = bb_pool_strides[cls];
    uint16_t cap = (uint16_t)(POOL_SLAB_BYTES / stride);
    uint16_t words = (uint16_t)((cap + 63) >> 6);
    memset(s->alloc_bits, 0, sizeof s->alloc_bits);
    memset(s->mark_bits, 0, sizeof s->mark_bits);
    s->last_mask = (cap & 63) ? ((UINT64_C(1) << (cap & 63)) - 1) : UINT64_MAX;
    s->stride = stride;
    s->capacity = cap;
    s->bump = 0;
    s->scan_word = 0;
    s->live_count = 0;
    s->words = words;
    s->cls = cls;
    s->has_finalizer = 0;
    s->next = b->slabs[cls];
    b->slabs[cls] = s;
    b->cur_slab[cls] = s;
    return s;
}

static HeapObject *alloc_pooled_slow(BBImage *b, Id count, uint8_t cls) {
    size_t stride = bb_pool_strides[cls];
    if (stride > MAX_MEMORY - b->live) reject(b, "heap limit exceeded");
    PoolSlab *s = b->cur_slab[cls];
    if (!s || s->live_count >= s->capacity) {
        s = NULL;
        for (PoolSlab *p = b->slabs[cls]; p; p = p->next) {
            if (p->live_count < p->capacity) {
                s = p;
                if (p->bump < p->capacity) break;
            }
        }
        if (!s) s = new_pool_slab(b, cls);
        else b->cur_slab[cls] = s;
    }
    uint16_t idx;
    if (s->bump < s->capacity) {
        idx = s->bump++;
        s->alloc_bits[idx >> 6] |= UINT64_C(1) << (idx & 63);
    } else {
        uint16_t w = s->scan_word;
        for (;;) {
            uint64_t valid = (w + 1 < s->words) ? UINT64_MAX : s->last_mask;
            uint64_t avail = (~s->alloc_bits[w]) & valid;
            if (avail) {
                unsigned bit = bb_ctz64(avail);
                s->alloc_bits[w] |= UINT64_C(1) << bit;
                s->scan_word = w;
                idx = (uint16_t)((w << 6) + bit);
                break;
            }
            w++;
        }
    }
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

/* VM allocation never collects. Native providers may explicitly collect
   between API calls, when all live handles are registered as roots. */
HeapObject *bb_object_raw(BBImage *b, Id count, size_t bytes) {
    if (count > MAX_MEMORY / sizeof(Scalar) || bytes > MAX_MEMORY)
        reject(b, "object too large");
    size_t size = sizeof(HeapObject) + count * sizeof(Scalar) + bytes;
    if (size <= 512) {
        uint8_t cls = bb_size_class[(size + 15) >> 4];
        HeapObject *o = bb_alloc_pooled_fast(b, count, cls);
        return o ? o : alloc_pooled_slow(b, count, cls);
    }
    if (size > MAX_MEMORY - b->live) reject(b, "heap limit exceeded");
    HeapObject *o = malloc(size);
    if (!o) reject(b, "out of memory");
    o->gray = NULL;
    o->link = b->heap;
    o->bytes = (Id)size;
    o->count = count;
    o->refs = 0;
    o->cap = 0;
    o->binding = (Binding){0};
    o->slot_idx = 0;
    o->pool_class = 0;
    o->elem_kind = ELEM_SCALAR;
    o->finalizer = FINALIZE_NONE;
    o->marked = 0;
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
    if (!v.owned) return;
    HeapObject *o = v.object;
    if (o->pool_class) {
        PoolSlab *s = (PoolSlab *)o->link;
        uint16_t idx = o->slot_idx;
        uint64_t bit = UINT64_C(1) << (idx & 63);
        uint64_t *word = s->mark_bits + (idx >> 6);
        if (*word & bit) {
            if (o->refs < UINT32_MAX) o->refs++;
            return;
        }
        *word |= bit;
        o->refs = 1;
        if (o->count) {
            o->gray = *gray;
            *gray = o;
        }
        return;
    }
    if (o->marked) {
        if (o->refs < UINT32_MAX) o->refs++;
        return;
    }
    o->marked = 1;
    o->refs = 1;
    if (o->count) {
        o->gray = *gray;
        *gray = o;
    }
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
    /* Sweep large heap objects. */
    HeapObject **link = &b->heap;
    while (*link) {
        HeapObject *o = *link;
        if (o->marked) {
            o->marked = 0;
            link = (HeapObject **)&o->link;
        } else {
            *link = (HeapObject *)o->link;
            b->live -= o->bytes;
            if (o->finalizer == FINALIZE_FILE) bb_finalize_file(o);
            else if (o->finalizer == FINALIZE_RESOURCE) bb_native_finalize(o);
            free(o);
            freed++;
        }
    }
    /* Sweep segregated non-moving pool slabs via out-of-band bitmaps. */
    for (int cls = 0; cls < NUM_POOL_CLASSES; cls++) {
        PoolSlab **ps = &b->slabs[cls];
        PoolSlab *best = NULL;
        int empty_kept = 0;
        while (*ps) {
            PoolSlab *s = *ps;
            if (s->live_count == 0) {
                if (empty_kept < 2) {
                    empty_kept++;
                    if (!best || best->live_count > 0) best = s;
                    ps = &s->next;
                } else {
                    *ps = s->next;
                    free(s);
                }
                continue;
            }
            uint64_t any_live = 0;
            for (uint16_t w = 0; w < s->words; w++) any_live |= s->mark_bits[w];
            if (!any_live && !s->has_finalizer) {
                freed += s->live_count;
                b->live -= (size_t)s->live_count * s->stride;
                if (empty_kept < 2) {
                    memset(s->alloc_bits, 0, (size_t)s->words * sizeof(uint64_t));
                    s->bump = 0;
                    s->scan_word = 0;
                    s->live_count = 0;
                    empty_kept++;
                    if (!best || best->live_count > 0) best = s;
                    ps = &s->next;
                } else {
                    *ps = s->next;
                    free(s);
                }
                continue;
            }
            uint16_t freed_slab = 0;
            if (s->has_finalizer) {
                for (uint16_t w = 0; w < s->words; w++) {
                    uint64_t dead = s->alloc_bits[w] & ~s->mark_bits[w];
                    s->alloc_bits[w] = s->mark_bits[w];
                    s->mark_bits[w] = 0;
                    while (dead) {
                        unsigned bit = bb_ctz64(dead);
                        dead &= dead - 1;
                        uint16_t idx = (uint16_t)((w << 6) + bit);
                        HeapObject *o = (HeapObject *)((unsigned char *)s->data + (size_t)idx * s->stride);
                        if (o->finalizer == FINALIZE_FILE) bb_finalize_file(o);
                        else if (o->finalizer == FINALIZE_RESOURCE) bb_native_finalize(o);
                        freed_slab++;
                    }
                }
            } else {
                for (uint16_t w = 0; w < s->words; w++) {
                    uint64_t dead = s->alloc_bits[w] & ~s->mark_bits[w];
                    if (dead) {
                        freed_slab += (uint16_t)bb_popcount64(dead);
                        s->alloc_bits[w] = s->mark_bits[w];
                    }
                    s->mark_bits[w] = 0;
                }
            }
            if (freed_slab) {
                freed += freed_slab;
                s->live_count -= freed_slab;
                b->live -= (size_t)freed_slab * s->stride;
                s->scan_word = 0;
            }
            if (s->live_count == 0) {
                s->has_finalizer = 0;
                if (empty_kept < 2) {
                    s->bump = 0;
                    s->scan_word = 0;
                    empty_kept++;
                    if (!best || best->live_count > 0) best = s;
                    ps = &s->next;
                } else {
                    *ps = s->next;
                    free(s);
                }
            } else {
                if (!best && s->live_count < s->capacity) best = s;
                ps = &s->next;
            }
        }
        b->cur_slab[cls] = best;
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
Scalar bb_prepare_argument(BBImage *b, Scalar binding, Scalar snapshot, bool immutable) {
    Scalar ref = bb_target(binding);
    if (ref.type != ALIAS) return snapshot;
    ref.readonly |= immutable;
    HeapObject *pair = bb_object(b, 2, 0);
    bb_slot_set(pair->items, bb_copy(b, snapshot));
    pair->items[1] = ref;
    return (Scalar){.type=PREPARED, .owned=1, .object=pair};
}

Scalar bb_argument_ref(Scalar v) {
    return v.type == PREPARED ? v.object->items[1] : v;
}

Scalar bb_ref(BBImage *b, Scalar *slot, Binding binding) {
    if (slot->type != BOX) {
        HeapObject *o = bb_object(b, 1, 0);
        o->binding = binding;
        o->items[0] = *slot;
        *slot = (Scalar){.type=BOX, .owned=1, .object=o};
    }
    return (Scalar){.type=ALIAS, .owned=1, .object=slot->object};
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
    return a.length == d.length && !memcmp(bb_bytes(a), bb_bytes(d), a.length);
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
        if (key.u >= v.length) bb_raise(b, "IndexError", "index out of range");
        return (Id)key.u;
    }
    if (key.type != SIGNED) reject(b, "type mismatch: collection index must be an integer");
    if (key.i < 0 || (uint64_t)key.i >= v.length)
        bb_raise(b, "IndexError", "index out of range");
    return (Id)key.i;
}

static void retain_items(HeapObject *o, Id count) {
    for (Id i = 0; i < count; i++) bb_retain(o->items[i]);
}

static HeapObject *alloc_list_unboxed(BBImage *b, Id cap, uint8_t kind) {
    if (cap > MAX_MEMORY / sizeof(int64_t)) reject(b, "object too large");
    HeapObject *o = bb_object_raw(b, 0, (size_t)cap * sizeof(int64_t));
    o->elem_kind = kind;
    o->cap = (Id)((o->bytes - sizeof(HeapObject)) / sizeof(int64_t));
    return o;
}

static Scalar collection(BBImage *b, Id op, Scalar *args, Id count,
                         Scalar x, Scalar y, Scalar z, bool unique_slot) {
    if (op == 0x70) {
        if (count == 0) {
            HeapObject *o = bb_object_raw(b, 0, 0);
            o->elem_kind = ELEM_EMPTY;
            return (Scalar){.type=LIST, .length=0, .owned=1, .object=o};
        }
        bool all_i64 = true, all_f64 = true;
        for (Id i = 0; i < count; i++) {
            Id t = bb_read(args[i]).type;
            if (t != SIGNED) all_i64 = false;
            if (t != FLOATING) all_f64 = false;
        }
        if (all_i64) {
            HeapObject *o = alloc_list_unboxed(b, count, ELEM_I64);
            int64_t *dst = (int64_t *)o->items;
            for (Id i = 0; i < count; i++) dst[i] = bb_read(args[i]).i;
            return (Scalar){.type=LIST, .length=count, .owned=1, .object=o};
        }
        if (all_f64) {
            HeapObject *o = alloc_list_unboxed(b, count, ELEM_F64);
            double *dst = (double *)o->items;
            for (Id i = 0; i < count; i++) dst[i] = bb_read(args[i]).real;
            return (Scalar){.type=LIST, .length=count, .owned=1, .object=o};
        }
        Scalar v = {.type=LIST, .owned=1, .object=bb_object(b, count, 0)};
        for (Id i = 0; i < count; i++) {
            Scalar item = bb_read(args[i]);
            if (item.type >= 256) item = bb_copy(b, item);
            bb_retain(item);
            v.object->items[i] = item;
            v.length++;
        }
        return v;
    }
    if (op == 0x71) {
        Scalar v = {.type=DICT, .owned=1, .object=bb_object(b, count, 0)};
        for (Id i = 0; i < count; i++) {
            Scalar item = bb_read(args[i]);
            if (!(i % 2) && position(b, v, item) != i)
                bb_raise(b, "KeyError", "duplicate key");
            if (item.type >= 256) item = bb_copy(b, item);
            bb_retain(item);
            v.object->items[i] = item;
            v.length++;
        }
        return v;
    }
    if (op == BB_OP_PAIRS) {
        if (x.type != DICT) reject(b, "expected dictionary");
        // Copy the alternating slots once. Repeated dictionary lookups
        // would scan earlier keys again and observe later mutations.
        Scalar pairs = {.type=LIST, .length=x.length, .owned=1, .object=bb_object(b, x.length, 0)};
        if (x.length) memcpy(pairs.object->items, x.object->items, x.length * sizeof(Scalar));
        retain_items(pairs.object, x.length);
        return pairs;
    }
    if (op == 0x74 && x.type != LIST) reject(b, "type mismatch: append requires a list");
    if (x.type != LIST && x.type != DICT && x.type != BYTES && x.type != STRING)
        reject(b, op == 0x75 ? "expected list, string, bytes or dict" : "expected collection");
    if (op == 0x75) return (Scalar){.type=SIGNED, .i=x.type == DICT ? x.length/2 : x.length};
    if (op == 0x77 && (x.type == LIST || x.type == BYTES)) return x;  // Updates replace list storage.
    if (op == 0x76 || op == 0x77) {
        if (op == 0x77 && x.type != DICT) reject(b, "expected collection");
        if (x.type != DICT) reject(b, "expected dictionary");
        Scalar keys = {.type=LIST, .length=x.length/2, .owned=1, .object=bb_object(b, x.length/2, 0)};
        for (Id i = 0; i < keys.length; i++) {
            Scalar key = x.object->items[i*2];
            bb_retain(key);
            keys.object->items[i] = key;
        }
        return keys;
    }
    Id at = op == 0x74 ? x.length : position(b, x, y);
    if (op == 0x72) {
        if (at == x.length) bb_raise(b, "KeyError", "missing dictionary key");
        if (x.type == BYTES) return (Scalar){.type=SIGNED, .i=bb_bytes(x)[at]};
        if (x.type == STRING) {
            return (Scalar){.type=STRING, .length=1, .text=bb_byte_table + bb_bytes(x)[at]};
        }
        return bb_list_get(x.object, at);
    }
    if (x.type == BYTES || x.type == STRING || (op == 0x74 && x.type != LIST)) reject(b, "invalid collection write");
    Scalar item = op == 0x74 ? y : z;
    if (x.type == LIST) {
        uint8_t ek = x.object->elem_kind;
        if (ek == ELEM_EMPTY && (item.type == SIGNED || item.type == FLOATING)) {
            uint8_t nk = item.type == SIGNED ? ELEM_I64 : ELEM_F64;
            size_t room = MAX_MEMORY - b->live;
            Id cap = (room >= sizeof(HeapObject) + 8 * sizeof(int64_t)) ? 8 : 1;
            HeapObject *o = alloc_list_unboxed(b, cap, nk);
            if (nk == ELEM_I64) ((int64_t *)o->items)[0] = item.i;
            else ((double *)o->items)[0] = item.real;
            return (Scalar){.type=LIST, .length=1, .owned=1, .object=o};
        }
        if ((ek == ELEM_I64 && item.type == SIGNED) || (ek == ELEM_F64 && item.type == FLOATING)) {
            if (unique_slot && x.object->refs == 1) {
                if (op == 0x74) {
                    if (x.length < x.object->cap) {
                        if (ek == ELEM_I64) ((int64_t *)x.object->items)[x.length++] = item.i;
                        else ((double *)x.object->items)[x.length++] = item.real;
                        return x;
                    }
                    size_t room = MAX_MEMORY - b->live;
                    size_t cap = x.length < 8 ? 8 : (size_t)x.length * 2;
                    if (room < sizeof(HeapObject) || cap > (room - sizeof(HeapObject)) / sizeof(int64_t))
                        cap = x.length + 1;
                    HeapObject *grown = alloc_list_unboxed(b, (Id)cap, ek);
                    memcpy(grown->items, x.object->items, x.length * sizeof(int64_t));
                    if (ek == ELEM_I64) ((int64_t *)grown->items)[x.length] = item.i;
                    else ((double *)grown->items)[x.length] = item.real;
                    return (Scalar){.type=LIST, .length=x.length+1, .owned=1, .object=grown};
                }
                if (ek == ELEM_I64) ((int64_t *)x.object->items)[at] = item.i;
                else ((double *)x.object->items)[at] = item.real;
                return x;
            }
            Id size = x.length + (at < x.length ? 0 : 1);
            HeapObject *o = alloc_list_unboxed(b, size, ek);
            if (x.length) memcpy(o->items, x.object->items, x.length * sizeof(int64_t));
            if (ek == ELEM_I64) ((int64_t *)o->items)[at] = item.i;
            else ((double *)o->items)[at] = item.real;
            return (Scalar){.type=LIST, .length=size, .owned=1, .object=o};
        }
        if (ek == ELEM_SCALAR && unique_slot && x.object->refs == 1 && item.type < LIST) {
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
                return (Scalar){.type=LIST, .length=x.length+1, .owned=1, .object=grown};
            }
            x.object->items[at] = item;
            return x;
        }
        Id size = x.length + (at < x.length ? 0 : 1);
        HeapObject *o = bb_object(b, size, 0);
        if (ek == ELEM_I64) {
            const int64_t *src = (const int64_t *)x.object->items;
            for (Id i = 0; i < x.length; i++) o->items[i] = (Scalar){.type=SIGNED, .i=src[i]};
        } else if (ek == ELEM_F64) {
            const double *src = (const double *)x.object->items;
            for (Id i = 0; i < x.length; i++) o->items[i] = (Scalar){.type=FLOATING, .real=src[i]};
        } else if (x.length) {
            memcpy(o->items, x.object->items, x.length * sizeof(Scalar));
            retain_items(o, x.length);
        }
        if (item.type >= 256) item = bb_copy(b, item);
        bb_retain(item);
        o->items[at] = item;
        return (Scalar){.type=LIST, .length=size, .owned=1, .object=o};
    }
    if (unique_slot && x.object->refs == 1 && item.type < LIST && op == 0x73 && at < x.length) {
        x.object->items[at] = item;
        return x;
    }
    Id size = x.length + (at < x.length ? 0 : 2);
    HeapObject *o = bb_object(b, size, 0);
    memcpy(o->items, x.object->items, x.length * sizeof(Scalar));
    retain_items(o, x.length);
    if (at == x.length) o->items[at++] = y;
    if (item.type >= 256) item = bb_copy(b, item);
    bb_retain(item);
    o->items[at] = item;
    return (Scalar){.type=DICT, .length=size, .owned=1, .object=o};
}

Scalar bb_concat(BBImage *b, Scalar x, Scalar y) {
    if ((x.type != STRING && x.type != BYTES) || x.type != y.type) reject(b, "expected strings");
    size_t size = (size_t)x.length + y.length;
    HeapObject *o = bb_object_raw(b, 0, size);
    unsigned char *p = (unsigned char *)o->items;
    if (x.length) memcpy(p, bb_text(x), x.length);
    if (y.length) memcpy(p + x.length, bb_text(y), y.length);
    return (Scalar){.type=x.type, .length=(Id)size, .owned=1, .object=o};
}

Scalar bb_concat_cow(BBImage *b, Scalar x, Scalar y, bool unique_slot) {
    if ((x.type != STRING && x.type != BYTES) || x.type != y.type) reject(b, "expected strings");
    size_t size = (size_t)x.length + y.length;
    if (unique_slot) {
        if (x.owned && x.object->refs == 1 && !x.object->count && !x.object->trace_depth) {
            size_t cap = x.object->bytes - sizeof(HeapObject);
            if (size <= cap) {
                unsigned char *p = (unsigned char *)x.object->items;
                if (y.length) memmove(p + x.length, bb_text(y), y.length);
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
        if (x.length) memcpy(p, bb_text(x), x.length);
        if (y.length) memcpy(p + x.length, bb_text(y), y.length);
        return (Scalar){.type=x.type, .length=(Id)size, .owned=1, .object=o};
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
