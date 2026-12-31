#include "bytecode/opcodes.h"
#include "core/display.h"
#include "extensions/runtime.h"
#include "vm/jit.h"
#include "vm/slots.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SANITIZE_ADDRESS__)
#define BB_VM_SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer)
#define BB_VM_SANITIZED 1
#endif
#endif

#if defined(__GNUC__) || defined(__clang__)
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define ADD_OVERFLOW(a, b, r) __builtin_add_overflow((a), (b), (r))
#define SUB_OVERFLOW(a, b, r) __builtin_sub_overflow((a), (b), (r))
#define MUL_OVERFLOW(a, b, r) __builtin_mul_overflow((a), (b), (r))
#define COLD_NOINLINE __attribute__((noinline, cold))
#define USE_THREADED 1
#else
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#define COLD_NOINLINE
#define USE_THREADED 0
static inline bool ADD_OVERFLOW(int64_t a, int64_t b, int64_t *r) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return true;
    *r = a + b;
    return false;
}
static inline bool SUB_OVERFLOW(int64_t a, int64_t b, int64_t *r) {
    if ((b > 0 && a < INT64_MIN + b) || (b < 0 && a > INT64_MAX + b)) return true;
    *r = a - b;
    return false;
}
static inline bool MUL_OVERFLOW(int64_t a, int64_t b, int64_t *r) {
    if ((a > 0 && (b > INT64_MAX / a || b < INT64_MIN / a)) ||
        (a < 0 && ((b > 0 && a < INT64_MIN / b) || (b < 0 && a < INT64_MAX / b)))) return true;
    *r = a * b;
    return false;
}
#endif

enum { FRAME_SLAB_INIT_BYTES = 4096, FRAME_SLAB_BYTES = 131072 };

static inline Binding slot_binding(const Function *f, Id idx) {
    return idx < f->slots ? f->slot[idx] : (Binding){0};
}

static inline Id fn_total_slots(const Function *f) {
    return f->fast_slots ? f->fast_slots : f->slots;
}

void bb_free_frames(BBImage *b) {
    FrameSlab *s = b->frame_slab;
    if (!s) return;
    while (s->prev) s = s->prev;
    while (s) {
        FrameSlab *next = s->next;
        b->allocated -= sizeof(FrameSlab) + s->cap;
        free(s);
        s = next;
    }
    b->frame_slab = NULL;
    b->frame_pos = 0;
}

static COLD_NOINLINE Frame *alloc_frame_slow(BBImage *b, size_t need) {
    FrameSlab *s = b->frame_slab;
    if (s && s->next && s->next->cap >= need) {
        s = s->next;
        b->frame_slab = s;
        b->frame_pos = need;
        Frame *fr = (Frame *)s->data;
        fr->slab = s;
        fr->saved_pos = 0;
        return fr;
    }
    size_t target = s ? FRAME_SLAB_BYTES : FRAME_SLAB_INIT_BYTES;
    size_t cap = need > target ? need : target;
    size_t bytes = sizeof(FrameSlab) + cap;
    if (bytes > MAX_MEMORY - b->allocated) reject(b, "image memory limit exceeded");
    FrameSlab *ns = calloc(1, bytes);
    if (!ns) reject(b, "out of memory");
    b->allocated += bytes;
    ns->cap = cap;
    ns->prev = s;
    ns->next = NULL;
    if (s) {
        FrameSlab *tail = s->next;
        while (tail) {
            FrameSlab *nxt = tail->next;
            b->allocated -= sizeof(FrameSlab) + tail->cap;
            free(tail);
            tail = nxt;
        }
        s->next = ns;
    }
    b->frame_slab = ns;
    b->frame_pos = need;
    Frame *fr = (Frame *)ns->data;
    fr->slab = ns;
    fr->saved_pos = 0;
    return fr;
}

static inline Frame *alloc_frame_bytes(BBImage *b, size_t need) {
    FrameSlab *s = b->frame_slab;
    if (LIKELY(s && b->frame_pos + need <= s->cap)) {
        size_t pos = b->frame_pos;
        Frame *fr = (Frame *)((unsigned char *)s->data + pos);
        fr->slab = s;
        fr->saved_pos = pos;
        b->frame_pos = pos + need;
        return fr;
    }
    return alloc_frame_slow(b, need);
}

static inline void set_i64_slot(Scalar *s, int64_t v) {
    s->type = SIGNED;
    s->length = 0;
    s->readonly = 0;
    s->owned = 0;
    s->i = v;
}

static inline void zero_slots(Scalar *slots, Id start, Id end) {
    Id n = end - start;
    if (LIKELY(n <= 8)) {
        Scalar *p = slots + start;
        /* Clear the 8-byte header (type + flags/owned) per 16-byte Scalar.
           FrameSlab is calloc-initialized so payload bytes are never indeterminate,
           and strided header writes avoid GCC emitting rep stosq on small frames. */
        for (Id i = 0; i < n; i++) {
            p[i].type = 0;
            p[i].length = 0;
            p[i].readonly = 0;
            p[i].owned = 0;
        }
    } else {
        memset(slots + start, 0, (size_t)n * sizeof(Scalar));
    }
}

static void location(BBImage *b, Id fn, Id pc) {
    b->current = fn;
    b->offset = b->sections[6].pos + b->fn[fn].start + pc;
}

static inline Id frame_wire_pc(BBImage *b, const Frame *fr) {
    if (fr->saved_fast) {
        const Function *fn = b->fn + fr->fn;
        return fn->fast_pc[fr->saved_fast - fn->fast];
    }
    return fr->site;
}

void bb_sync_frame(BBImage *b) {
    Frame *top = b->active_frame;
    if (!top) return;
    b->active_frame = NULL;
    b->trace_depth = top->depth;
    Id top_pc = frame_wire_pc(b, top);
    b->current = top->fn;
    b->offset = b->sections[6].pos + b->fn[top->fn].start + top_pc + b->offset_delta;
    b->offset_delta = 0;
    for (Frame *fr = top; fr; fr = fr->caller) {
        Id pc = frame_wire_pc(b, fr);
        fr->site = pc;
        if (fr->depth && fr->depth <= MAX_DEPTH)
            b->trace[fr->depth - 1] = (TraceSite){fr->fn, pc, 0};
    }
}

static Frame *push_args(BBImage *b, Frame *caller, Id fn, Id dest, const Scalar *args) {
    if (caller && caller->depth >= MAX_DEPTH) reject(b, "call stack overflow");
    Function *f = b->fn + fn;
    size_t need = f->frame_bytes ? f->frame_bytes :
        ((sizeof(Frame) + (size_t)fn_total_slots(f) * sizeof(Scalar) + sizeof(max_align_t) - 1) &
         ~(sizeof(max_align_t) - 1));
    Frame *frame = alloc_frame_bytes(b, need);
    frame->caller = caller;
    frame->func = f;
    frame->fn = fn;
    frame->site = 0;
    frame->dest = dest;
    frame->dest_kind = DEST_GENERIC;
    if (caller && dest != ABSENT) {
        Binding bd = b->fn[caller->fn].slot[dest];
        if (!bd.flags) {
            if (!bd.type) frame->dest_kind = DEST_PLAIN;
            else if (bd.type == SIGNED) frame->dest_kind = DEST_I64;
            else if (bd.type == FLOATING) frame->dest_kind = DEST_F64;
        }
    }
    frame->depth = caller ? caller->depth + 1 : 1;
    frame->ip = 0;
    frame->saved_fast = NULL;
    frame->pending = (Scalar){0};
    frame->stage = 0;
    zero_slots(frame->slots, 0, fn_total_slots(f));
    for (Id i = 0; i < f->arity; i++) {
        if (b->source) {
            b->source->declaration = true;
            b->source->function = fn;
            b->source->parameter = i + 1;
        }
        Scalar value = args[i];
        if (f->slot[i].flags & 2) {
            Scalar ref = bb_target(bb_argument_ref(value));
            if (ref.type != ALIAS || ref.readonly || ref.object->binding.type != f->slot[i].type)
                reject(b, "expected writable reference of declared type");
            frame->slots[i] = ref;
        } else {
            Scalar v = bb_constrain(b, f->slot[i].type, bb_read(value));
            if (v.type >= 256) v = bb_copy(b, v);
            bb_slot_set(frame->slots + i, v);
        }
        if (b->source) b->source->declaration = false;
    }
    return frame;
}

static Frame *push(BBImage *b, Frame *caller, Id fn, Id dest, Id base) {
    return push_args(b, caller, fn, dest, caller ? caller->slots + base : NULL);
}

static inline Frame *pop_frame(BBImage *b, Frame *frame) {
    Frame *caller = frame->caller;
    b->frame_slab = frame->slab;
    b->frame_pos = frame->saved_pos;
    return caller;
}

static Frame *pop(BBImage *b, Frame *frame) {
    Frame *caller = pop_frame(b, frame);
    if (caller) location(b, caller->fn, frame_wire_pc(b, caller));
    return caller;
}

static void assign(BBImage *b, Frame *frame, Id dest, Scalar value) {
    if (dest == ABSENT) return;
    if (!value.type) reject(b, "missing return value");
    bb_store_fast(b, frame->slots + dest, slot_binding(b->fn + frame->fn, dest), value);
}

static Scalar source(BBImage *b, Frame *frame, Scalar *globals, Id mode, Id x, Id offset) {
    if (mode == 2) return bb_constant(b, x);
    if (mode == 3) return (Scalar){.type=SIGNED,
        .i=x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296)};
    Scalar v = bb_read(mode ? globals[x] : frame->slots[x]);
    if (!v.type) {
        b->offset_delta = offset;
        reject(b, mode ? "uninitialized global" : "uninitialized local");
    }
    return v;
}

static _Noreturn void report(BBImage *b, const char *kind, Scalar value) {
    char msg[1024], detail[900];
    display_fragment(detail, sizeof detail, bb_text(value), value.length);
    snprintf(msg, sizeof msg, "%s: %s", kind, detail);
    if (value.type >= 256) {
        Scalar name = bb_error_name(b, value.type);
        size_t used = strlen(msg);
        snprintf(msg + used, sizeof msg - used, " (%.*s)", (int)name.length, (const char *)bb_bytes(name));
    } else {
        size_t used = strlen(msg);
        snprintf(msg + used, sizeof msg - used, " (Error)");
    }
    reject(b, msg);
}

static Scalar save_trace(BBImage *b, Scalar error) {
    if (!error.owned || !error.object->trace_depth) {
        size_t bytes = b->trace_depth * sizeof(TraceSite);
        HeapObject *saved = bb_object(b, 1, bytes);
        saved->items[0] = error;
        saved->trace_depth = b->trace_depth;
        memcpy(saved->items + 1, b->trace, bytes);
        error.owned = 1;
        error.object = saved;
    }
    return error;
}

static Frame *propagate(BBImage *b, Frame *frame, Scalar error, Frame *stop, Scalar *out) {
    if (b->active_frame) bb_sync_frame(b);
    Id origin = frame->fn, pc = frame->site;
    while (frame != stop) {
        for (Id i = 0; i < b->handlers; i++) {
            Handler *h = b->handler + i;
            if (h->fn != frame->fn || frame->site < h->start || frame->site >= h->end)
                continue;
            if (h->type != 18 && h->type != error.type) continue;
            error = save_trace(b, error);
            bb_slot_set(frame->slots + h->dest, error);
            frame->pending = (Scalar){0};
            frame->stage = 0;
            frame->ip = h->target_ip;
            Function *f = b->fn + frame->fn;
            frame->saved_fast = f->fast ? f->fast + h->target_fast : NULL;
            return frame;
        }
        Id effect = b->fn[frame->fn].effect;
        if (effect && effect != 18 && effect != error.type) reject(b, "undeclared error type");
        frame = pop(b, frame);
    }
    if (out) {
        *out = save_trace(b, error);
        return NULL;
    }
    if (error.owned && error.object->trace_depth) {
        b->trace_depth = error.object->trace_depth;
        memcpy(b->trace, error.object->items + 1, b->trace_depth * sizeof(TraceSite));
        Id source_depth = b->trace_depth;
        while (source_depth > 1 && b->trace[source_depth - 1].fn == ABSENT) source_depth--;
        TraceSite site = b->trace[source_depth - 1];
        origin = site.fn;
        pc = site.pc;
    }
    location(b, origin, pc);
    report(b, "uncaught throw", error);
}

static Scalar *base_slot(BBImage *b, Scalar self, Id id) {
    Class c = b->class[b->named[self.type - 256].owner];
    for (Id i = 0; i < c.count; i++)
        if (c.bases[i] == id) return self.object->items + c.fields + i;
    reject(b, "unknown base");
}

static Frame *dispatch_method(BBImage *b, Frame *caller, Scalar self, Id fn, Id dest, Id base, Id count) {
    Function method = b->fn[fn];
    if (count != method.arity) reject(b, "wrong argument count");
    if (method.result == NONE && dest != ABSENT) reject(b, "capture of none");
    Frame *frame = push(b, caller, fn, dest, base);
    if (method.flags & 1) bb_slot_set(frame->slots + method.arity, self);
    return frame;
}

static Frame *construct(BBImage *b, Frame *frame, Id id, Id dest, Scalar *parent,
                        Id base, Id count, Id ip) {
    Class c = b->class[id];
    if (!frame->stage) {
        if (parent && parent->type) reject(b, "base already initialized");
        bb_slot_set(&frame->pending, (Scalar){.type=c.type, .owned=1, .object=bb_object(b, c.fields + c.count, 0)});
        if (c.defaults_empty) frame->stage = 1;
    }
    while (frame->stage < 2) {
        bool init = frame->stage++ == 1;
        Id fn = init ? (c.init_fn != ABSENT ? c.init_fn : bb_method(b, &frame->pending, 0, 4))
                     : (c.defaults_fn != ABSENT ? c.defaults_fn : bb_method(b, &frame->pending, 0, 8));
        if (fn == ABSENT) {
            if (init && count) reject(b, "wrong argument count");
            continue;
        }
        if (init) {
            b->current = frame->fn;
            bb_access(b, id, b->fn[fn].flags);
        }
        frame->ip = ip;
        return dispatch_method(b, frame, frame->pending, fn, ABSENT, base, init ? count : 0);
    }
    for (Id i = 0; i < c.count; i++) {
        if (frame->pending.object->items[c.fields + i].type) continue;
        if (b->source) {
            Id init = c.init_fn != ABSENT ? c.init_fn : bb_method(b, &frame->pending, 0, 4);
            if (init != ABSENT) {
                b->source->function = init;
                b->source->parameter = 0;
                b->source->declaration = true;
            }
        }
        reject(b, "base not initialized");
    }
    if (b->features & BB_FEATURE_CHECKS) {
        for (Id i = 0; i < c.fields; i++) {
            if (frame->pending.object->items[i].type) continue;
            if (b->source && c.init_fn != ABSENT) {
                b->source->function = c.init_fn;
                b->source->parameter = 0;
                b->source->declaration = true;
            }
            Constant field = b->pool[c.names[i]];
            Constant name = b->pool[b->named[c.type - 256].name];
            char reason[320];
            snprintf(reason, sizeof reason, "uninitialized field %.*s.%.*s at constructor exit",
                     (int)name.length, b->bytes + name.start, (int)field.length, b->bytes + field.start);
            reject(b, reason);
        }
    }
    if (parent) bb_slot_set(parent, frame->pending);
    else assign(b, frame, dest, frame->pending);
    frame->pending = (Scalar){0};
    frame->stage = 0;
    return frame;
}

static COLD_NOINLINE Frame *exec_decoded(BBImage *b, Frame *frame, Scalar *globals, Frame *stop,
                                         Scalar *out, const DecodedIns *in, Id cur_ip, bool *done_callback) {
    Function *f = b->fn + frame->fn;
    b->active_frame = frame;
    frame->site = in->pc;
    b->current = frame->fn;
    Id op = in->op;
    const Id *fields = in->fields;
    Id count = in->count;
    Id d = fields[0];
    Scalar *slot = NULL;
    Binding binding = {0};
    if (in->has_link) {
        slot = in->lmode ? globals + in->link : frame->slots + in->link;
        binding = in->lmode ? b->global[in->link] : f->slot[in->link];
        if (!slot->type) {
            b->offset_delta = in->link_offset;
            reject(b, "uninitialized binding");
        }
    }
    Scalar x = {0}, y = {0};
    if (in->nsrc) {
        Id mode = in->src_mode[0], operand = in->src[0];
        x = source(b, frame, globals, mode, operand, in->src_offset[0]);
        if (op == 0xb3) {
            b->offset_delta = in->src_offset[0];
            Binding source_binding = mode ? b->global[operand] : f->slot[operand];
            x = bb_prepare_argument(b, mode ? globals[operand] : frame->slots[operand],
                                    x, source_binding.flags & 1);
            b->offset_delta = 0;
        }
    }
    if (in->nsrc > 1)
        y = source(b, frame, globals, in->src_mode[1], in->src[1], in->src_offset[1]);
    Scalar link = {0}, target = {0};
    if (slot) {
        link = bb_target(*slot);
        target = bb_read(link);
        target.readonly |= binding.flags & 1;
        if (link.type == ALIAS) target.readonly |= link.readonly;
    }
    switch (op) {
    case 0: break;
    case 1: case 2: case 3: {
        if (op == 3) x = bb_ref(b, slot, binding);
        Id dest = frame->dest;
        if (op == 2) x = bb_constrain(b, f->result, x);
        if (op == 1 && dest != ABSENT) reject(b, "missing return value");
        frame = pop_frame(b, frame);
        if (out && frame == stop) {
            *out = x;
            *done_callback = true;
            return frame;
        }
        if (frame) {
            b->active_frame = frame;
            assign(b, frame, dest, x);
        }
        return frame;
    }
    case BB_OP_RANGE_CHECK:
        if ((x.type != SIGNED && x.type != UNSIGNED) ||
            (y.type != SIGNED && y.type != UNSIGNED))
            reject(b, "range bounds must be integers");
        break;
    case BB_OP_SEARCH_EQ: {
        bool comparable = (x.type == y.type && (x.type == BOOLEAN || x.type == FLOATING ||
                           x.type == BYTES || x.type == STRING)) ||
                          ((x.type == SIGNED || x.type == UNSIGNED) &&
                           (y.type == SIGNED || y.type == UNSIGNED));
        assign(b, frame, d, comparable ? bb_operation(b, BB_OP_EQ, x, y) :
               (Scalar){.type=BOOLEAN, .i=0});
        break;
    }
    case 0x10: frame->slots[d] = (Scalar){0}; break;
    case 0xb3:
    case 0x11: assign(b, frame, d, x); break;
    case 0x12: bb_store_fast(b, globals + d, b->global[d], x); break;
    case 0x13:
        if (globals[d].type) reject(b, "global already initialized");
        bb_ref(b, slot, binding);
        bb_slot_set(globals + d, *slot);
        break;
    case 0x40:
        frame->ip = in->jump;
        break;
    case 0x41: case 0x42: {
        Scalar cond = x.type == BOOLEAN ? x : bb_constrain(b, BOOLEAN, x);
        if (cond.i == (op == 0x41)) frame->ip = in->jump;
        break;
    }
    case 0xb0:
        assign(b, frame, d, (Scalar){.type=CALLABLE, .length=fields[2] + (fields[1] ? b->functions : 0)});
        break;
    case 0xb2:
    case 0xb1:
        if (op == 0xb2 || (x.type == CALLABLE && x.length >= b->functions)) {
            Id id = op == 0xb2 ? fields[1] : x.length - b->functions;
            External e = b->external[id];
            if (frame->depth >= MAX_DEPTH) reject(b, "call stack overflow");
            bb_sync_frame(b);
            b->trace[b->trace_depth++] = (TraceSite){ABSENT, 0, id + 1};
            if (d != ABSENT && e.signature->result == NONE) reject(b, "capture of none");
            Scalar result;
            BBStatus status = bb_native_call(b, e.module->name, e.name,
                frame->slots + fields[2], count, &result, frame, globals);
            if (status == BB_PANIC) {
                if (b->native_trap) reject(b, bb_native_error(b));
                char msg[512];
                snprintf(msg, sizeof msg, "%s.%s: %.240s", e.module->name, e.name, bb_native_error(b));
                reject(b, msg);
            }
            if (status == BB_THROW) return propagate(b, frame, result, stop, out);
            b->active_frame = frame;
            assign(b, frame, d, result);
            break;
        }
        if (frame->stage || x.type == CLASS) {
            Id id = frame->stage ? b->named[frame->pending.type - 256].owner : x.length;
            return construct(b, frame, id, d, NULL, fields[2], count, cur_ip);
        }
        if (x.type != CALLABLE) reject(b, "expected callable");
        if (count != b->fn[x.length].arity) reject(b, "wrong argument count");
        if (d != ABSENT && b->fn[x.length].result == NONE) reject(b, "capture of none");
        return push(b, frame, x.length, d, fields[2]);
    case 0x50: return push(b, frame, fields[1], d, fields[2]);
    case 0x51: case 0x65: {
        if (op == 0x65) {
            Scalar self = frame->slots[f->arity];
            target = *base_slot(b, self, fields[1]);
            target.readonly |= self.readonly;
            if (!target.type) reject(b, "base not initialized");
        }
        if (target.type == FILE_HANDLE) {
            Scalar result = bb_file_method(b, target, fields[2], frame->slots + fields[3], count);
            if (is_error(b, result.type)) return propagate(b, frame, result, stop, out);
            assign(b, frame, d, result);
            break;
        }
        Id fn = bb_method(b, &target, fields[2], 0);
        return dispatch_method(b, frame, target, fn, d, fields[3], count);
    }
    case 0x60: assign(b, frame, d, (Scalar){.type=CLASS, .length=fields[1]}); break;
    case 0x61: {
        if (!frame->stage && x.type != CLASS) reject(b, "expected callable or class");
        Id id = frame->stage ? b->named[frame->pending.type - 256].owner : x.length;
        return construct(b, frame, id, d, NULL, fields[2], count, cur_ip);
    }
    case 0x62: assign(b, frame, d, bb_field(b, x, fields[2], NULL)); break;
    case 0x63: bb_field(b, target, fields[1], &x); break;
    case 0x64: {
        Scalar *base = base_slot(b, frame->slots[f->arity], d);
        return construct(b, frame, d, ABSENT, base, fields[1], count, cur_ip);
    }
    case 0x66:
        bb_slot_set(frame->slots + d, bb_field(b, target, fields[2], NULL));
        break;
    case 0x67:
        if (is_error(b, target.type)) reject(b, "error fields are read-only and have no methods");
        if (target.type == DICT) reject(b, "dictionary does not support methods or field assignment");
        if (target.type != CLASS && target.type != FILE_HANDLE && !bb_instance(b, target.type))
            reject(b, "expected instance");
        bb_slot_set(frame->slots + d, target);
        break;
    case 0x70: case 0x71:
        assign(b, frame, d, bb_collection(b, op, frame->slots + fields[1], count, x, y, x));
        break;
    case 0x72: case 0x75: case 0x76: case 0x77: case BB_OP_PAIRS:
        assign(b, frame, d, bb_collection(b, op, NULL, 0, x, y, x));
        break;
    case 0x73: case 0x74: case 0x78: case 0x79: {
        if (op == 0x78 || op == 0x79) {
            if (link.type != ALIAS) reject(b, "expected reference");
            op = op == 0x78 ? 0x73 : 0x74;
        }
        if (target.readonly) reject(b, "immutable binding");
        bool unique_slot = !in->lmode && slot->type == target.type &&
                           (!binding.type || binding.type == target.type);
        Scalar value = bb_update_collection(b, op, target, x, y, unique_slot);
        if (link.type == ALIAS) bb_store_fast(b, link.object->items, link.object->binding, value);
        else bb_store_fast(b, slot, binding, value);
        break;
    }
    case 0x80: case 0x82: assign(b, frame, d, bb_ref(b, slot, binding)); break;
    case 0x81:
        if (link.type != ALIAS) reject(b, "expected reference");
        if (target.readonly) reject(b, "immutable binding");
        bb_store_fast(b, link.object->items, link.object->binding, x);
        break;
    case 0xa0: assign(b, frame, d, bb_cast(b, fields[1], x)); break;
    case BB_OP_REPR: assign(b, frame, d, bb_repr(b, x)); break;
    case 0xa1: assign(b, frame, d, bb_format(b, x)); break;
    case 0xa2:
        if (x.type != STRING || y.type != STRING) reject(b, "expected strings");
        assign(b, frame, d, bb_concat(b, x, y));
        break;
    case 0x90:
        x = bb_constrain(b, STRING, x);
        x.type = fields[1];
        assign(b, frame, d, x);
        break;
    case 0x91: case 0x92:
        if (x.type == STRING) x.type = 18;
        if (!is_error(b, x.type)) reject(b, "expected error or message");
        if (op == 0x92) {
            bb_sync_frame(b);
            report(b, "panic", x);
        }
        return propagate(b, frame, x, stop, out);
    case 0xc4: {
        Scalar result = bb_open_file(b, frame, globals, fields[1], x, y);
        if (is_error(b, result.type)) return propagate(b, frame, result, stop, out);
        assign(b, frame, d, result);
        break;
    }
    case 0xc1: case 0xc2: case 0xc3: {
        Scalar result = bb_file_op(b, frame, globals, op, x, y);
        if (is_error(b, result.type)) return propagate(b, frame, result, stop, out);
        assign(b, frame, d, result);
        break;
    }
    case 0xc0:
        for (Id i = 0; i < count; i++) {
            if (i) putchar(' ');
            bb_print(b, bb_read(frame->slots[fields[1] + i]));
        }
        putchar('\n');
        break;
    default: assign(b, frame, d, bb_operation(b, op, x, y)); break;
    }
    return frame;
}

/* ---- Out-of-line cold slow-path helpers to keep run_frames tiny & register-resident ---- */

static COLD_NOINLINE void slow_store_i64(BBImage *b, Frame *frame, const FastIns *pc, Id d, int64_t val) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    bb_store(b, frame->slots + d, slot_binding(frame->func, d), (Scalar){.type=SIGNED, .i=val});
}

static COLD_NOINLINE void slow_store_f64(BBImage *b, Frame *frame, const FastIns *pc, Id d, double val) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    bb_store(b, frame->slots + d, slot_binding(frame->func, d), (Scalar){.type=FLOATING, .real=val});
}

static COLD_NOINLINE void slow_store_bool(BBImage *b, Frame *frame, const FastIns *pc, Id d, int64_t val) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    bb_store(b, frame->slots + d, slot_binding(frame->func, d), (Scalar){.type=BOOLEAN, .i=val});
}

static COLD_NOINLINE _Noreturn void slow_arithmetic_error(BBImage *b, Frame *frame, const FastIns *pc, const char *name, const char *msg) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    bb_raise(b, name, msg);
}

static COLD_NOINLINE void slow_mov_ss(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar r = bb_read(frame->slots[pc->b]);
    if (!r.type) reject(b, "uninitialized local");
    bb_store_fast(b, frame->slots + pc->a, slot_binding(frame->func, pc->a), r);
}

static COLD_NOINLINE void slow_add3_sss(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Id op1 = (pc->flags & 4) ? BB_OP_ADD_DYNAMIC : BB_OP_ADD;
    Id op2 = (pc->flags & 8) ? BB_OP_ADD_DYNAMIC : BB_OP_ADD;
    if ((op1 == BB_OP_ADD_DYNAMIC || op2 == BB_OP_ADD_DYNAMIC) &&
        (b->live >= b->threshold || b->stress))
        bb_collect(b, frame, globals);
    Scalar rx = bb_read(frame->slots[pc->b]);
    Scalar ry = bb_read(frame->slots[pc->c]);
    Scalar rz = bb_read(frame->slots[pc->aux.u.u0]);
    if (!rx.type || !ry.type || !rz.type) reject(b, "uninitialized local");
    Scalar t = bb_operation(b, op1, rx, ry);
    Scalar r = bb_operation(b, op2, t, rz);
    assign(b, frame, pc->a, r);
}

static COLD_NOINLINE bool slow_index_eq_si_jf(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rcol = bb_read(frame->slots[pc->a]);
    Scalar ridx = bb_read(frame->slots[pc->b]);
    if (!rcol.type || !ridx.type) reject(b, "uninitialized local");
    Scalar item = bb_collection(b, BB_OP_INDEX, NULL, 0, rcol, ridx, rcol);
    Scalar cmp = bb_operation(b, BB_OP_EQ, item, (Scalar){.type=SIGNED, .i=(int8_t)pc->flags});
    return cmp.i == 0;
}

static COLD_NOINLINE void slow_sra_new(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (b->live >= b->threshold || b->stress) bb_collect(b, frame, globals);
    const Class *c = b->class + pc->c;
    const Scalar *args = frame->slots + pc->b;
    Scalar *dst = frame->slots + pc->a;
    for (Id fi = 0; fi < c->fields; fi++) {
        Scalar r = bb_read(args[c->init_map[fi]]);
        if (!r.type) reject(b, "uninitialized local");
        if (r.type >= 256) r = bb_copy(b, r);
        bb_slot_set(dst + fi, r);
    }
}

static COLD_NOINLINE void slow_sra_list(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (b->live >= b->threshold || b->stress) bb_collect(b, frame, globals);
    const Scalar *args = frame->slots + pc->b;
    Scalar *dst = frame->slots + pc->a;
    for (Id i = 0; i < pc->c; i++) {
        Scalar r = bb_read(args[i]);
        if (!r.type) reject(b, "uninitialized local");
        if (r.type >= 256) r = bb_copy(b, r);
        bb_slot_set(dst + i, r);
    }
}

static COLD_NOINLINE void slow_binop_ss(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc, Id wop) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (wop == BB_OP_ADD_DYNAMIC && (b->live >= b->threshold || b->stress))
        bb_collect(b, frame, globals);
    Scalar rx = bb_read(frame->slots[pc->b]), ry = bb_read(frame->slots[pc->c]);
    if (!rx.type || !ry.type) reject(b, "uninitialized local");
    if (wop == BB_OP_ADD_DYNAMIC && rx.type == STRING && ry.type == STRING &&
        pc->flags == DEST_PLAIN && frame->slots[pc->a].type != BOX && pc->a == pc->b) {
        Scalar res = bb_concat_cow(b, rx, ry, true);
        bb_slot_set(frame->slots + pc->a, res);
        return;
    }
    assign(b, frame, pc->a, bb_operation(b, wop, rx, ry));
}

static COLD_NOINLINE void slow_binop_si(BBImage *b, Frame *frame, const FastIns *pc, Id wop, int64_t imm) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_operation(b, wop, rx, (Scalar){.type=SIGNED, .i=imm}));
}

static COLD_NOINLINE void slow_inc_slot(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->a]);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD, rx, (Scalar){.type=SIGNED, .i=1}));
}

static COLD_NOINLINE void slow_binop_sf(BBImage *b, Frame *frame, const FastIns *pc, Id wop, double fimm) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_operation(b, wop, rx, (Scalar){.type=FLOATING, .real=fimm}));
}

static COLD_NOINLINE bool slow_cmp_ss_jf(BBImage *b, Frame *frame, const FastIns *pc, Id wop) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->a]), ry = bb_read(frame->slots[pc->b]);
    if (!rx.type || !ry.type) reject(b, "uninitialized local");
    return bb_operation(b, wop, rx, ry).i == 0;
}

static COLD_NOINLINE bool slow_cmp_si_jf(BBImage *b, Frame *frame, const FastIns *pc, Id wop) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->a]);
    if (!rx.type) reject(b, "uninitialized local");
    return bb_operation(b, wop, rx, (Scalar){.type=SIGNED, .i=pc->aux.imm}).i == 0;
}

static COLD_NOINLINE void slow_add_str(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (b->live >= b->threshold || b->stress) bb_collect(b, frame, globals);
    Scalar x = frame->slots[pc->b];
    Scalar y = b->constant_values[pc->aux.u.u0];
    if (LIKELY(x.type == STRING && frame->slots[pc->a].type != BOX)) {
        Scalar res = bb_concat_cow(b, x, y, pc->a == pc->b);
        bb_slot_set(frame->slots + pc->a, res);
        return;
    }
    Scalar rx = bb_read(x);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD_DYNAMIC, rx, y));
}

static COLD_NOINLINE void slow_mul_mod_const(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    Scalar prod = bb_operation(b, BB_OP_MUL, rx, (Scalar){.type=SIGNED, .i=pc->aux.imm});
    assign(b, frame, pc->a, bb_operation(b, BB_OP_MOD, prod, (Scalar){.type=SIGNED, .i=b->mod_consts[pc->c].d}));
}

static COLD_NOINLINE void slow_add_mod_const(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]), ry = bb_read(frame->slots[pc->c]);
    if (!rx.type || !ry.type) reject(b, "uninitialized local");
    Scalar sum = bb_operation(b, BB_OP_ADD_DYNAMIC, rx, ry);
    assign(b, frame, pc->a, bb_operation(b, BB_OP_MOD, sum, (Scalar){.type=SIGNED, .i=b->mod_consts[pc->aux.u.u0].d}));
}

static COLD_NOINLINE void slow_madd_sss(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]), ry = bb_read(frame->slots[pc->c]), rz = bb_read(frame->slots[pc->aux.u.u0]);
    if (!rx.type || !ry.type || !rz.type) reject(b, "uninitialized local");
    Scalar prod = bb_operation(b, BB_OP_MUL, rx, ry);
    assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD_DYNAMIC, prod, rz));
}

static COLD_NOINLINE void slow_mul_si_add_s(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]), rz = bb_read(frame->slots[pc->c]);
    if (!rx.type || !rz.type) reject(b, "uninitialized local");
    Scalar prod = bb_operation(b, BB_OP_MUL, rx, (Scalar){.type=SIGNED, .i=pc->aux.imm});
    assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD_DYNAMIC, prod, rz));
}

static COLD_NOINLINE void slow_mul_si_add_i(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    Scalar prod = bb_operation(b, BB_OP_MUL, rx, (Scalar){.type=SIGNED, .i=pc->aux.imm});
    assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD, prod, (Scalar){.type=SIGNED, .i=(int16_t)pc->c}));
}

static COLD_NOINLINE bool slow_mod2_eq_jf(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->a]);
    if (!rx.type) reject(b, "uninitialized local");
    Scalar rem = bb_operation(b, BB_OP_MOD, rx, (Scalar){.type=SIGNED, .i=2});
    return bb_operation(b, BB_OP_EQ, rem, (Scalar){.type=SIGNED, .i=pc->flags}).i == 0;
}

static COLD_NOINLINE void slow_index_ss(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rcol = bb_read(frame->slots[pc->b]), ridx = bb_read(frame->slots[pc->c]);
    if (!rcol.type || !ridx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_collection(b, BB_OP_INDEX, NULL, 0, rcol, ridx, rcol));
}

static COLD_NOINLINE void slow_index_si(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rcol = bb_read(frame->slots[pc->b]);
    if (!rcol.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_collection(b, BB_OP_INDEX, NULL, 0, rcol, (Scalar){.type=SIGNED, .i=pc->aux.imm}, rcol));
}

static COLD_NOINLINE void slow_put_si(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (b->live >= b->threshold || b->stress) bb_collect(b, frame, globals);
    Scalar *col = frame->slots + pc->a;
    if (!col->type) reject(b, "uninitialized binding");
    Scalar target = bb_target(*col);
    Scalar rcol = bb_read(target);
    Scalar ridx = bb_read(frame->slots[pc->b]);
    if (!ridx.type) reject(b, "uninitialized local");
    if (target.type == ALIAS && target.readonly) reject(b, "immutable binding");
    Scalar nv = bb_update_collection(b, BB_OP_PUT, rcol, ridx, (Scalar){.type=SIGNED, .i=pc->aux.imm}, col->type == rcol.type);
    if (target.type == ALIAS) bb_store_fast(b, target.object->items, target.object->binding, nv);
    else bb_store_fast(b, col, frame->func->slot[pc->a], nv);
}

static COLD_NOINLINE void slow_append_i(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    if (b->live >= b->threshold || b->stress) bb_collect(b, frame, globals);
    Scalar *col = frame->slots + pc->a;
    if (!col->type) reject(b, "uninitialized binding");
    Scalar target = bb_target(*col);
    Scalar rcol = bb_read(target);
    if (target.type == ALIAS && target.readonly) reject(b, "immutable binding");
    Scalar val = {.type=SIGNED, .i=pc->aux.imm};
    Scalar nv = bb_update_collection(b, BB_OP_APPEND, rcol, val, val, col->type == rcol.type);
    if (target.type == ALIAS) bb_store_fast(b, target.object->items, target.object->binding, nv);
    else bb_store_fast(b, col, frame->func->slot[pc->a], nv);
}

static COLD_NOINLINE void slow_len(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_collection(b, BB_OP_LEN, NULL, 0, rx, rx, rx));
}

static COLD_NOINLINE void slow_cast(BBImage *b, Frame *frame, const FastIns *pc, Id target_type) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    Scalar rx = bb_read(frame->slots[pc->b]);
    if (!rx.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_cast(b, target_type, rx));
}

static COLD_NOINLINE void slow_get_ic(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    b->current = frame->fn;
    Scalar robj = bb_read(frame->slots[pc->b]);
    if (!robj.type) reject(b, "uninitialized local");
    assign(b, frame, pc->a, bb_field_ic(b, robj, pc->aux.u.u0, NULL, frame->func->ics + pc->c));
}

static COLD_NOINLINE void slow_set_ic(BBImage *b, Frame *frame, const FastIns *pc) {
    frame->saved_fast = pc;
    b->active_frame = frame;
    b->current = frame->fn;
    Scalar *slot = frame->slots + pc->a;
    if (!slot->type) reject(b, "uninitialized binding");
    Scalar link = bb_target(*slot);
    Scalar target = bb_read(link);
    target.readonly |= frame->func->slot[pc->a].flags & 1;
    if (link.type == ALIAS) target.readonly |= link.readonly;
    Scalar rval = bb_read(frame->slots[pc->b]);
    if (!rval.type) reject(b, "uninitialized local");
    bb_field_ic(b, target, pc->aux.u.u0, &rval, frame->func->ics + pc->c);
}

static COLD_NOINLINE void slow_gc(BBImage *b, Frame *frame, Scalar *globals, const FastIns *pc) {
    frame->saved_fast = pc;
    bb_collect(b, frame, globals);
}

static inline int64_t mod_pos_const(int64_t v, const ModMagic *mm) {
    if (LIKELY(v >= 0)) {
        if (mm->pow2) return v & (mm->d - 1);
#ifdef __SIZEOF_INT128__
        __extension__ typedef unsigned __int128 bb_u128;
        uint64_t q = (uint64_t)(((bb_u128)(uint64_t)v * mm->magic) >> (64 + mm->shift));
        return (int64_t)((uint64_t)v - q * (uint64_t)mm->d);
#else
        return v % mm->d;
#endif
    }
    return v % mm->d;
}

static inline HeapObject *alloc_small_fast(BBImage *b, Id cnt) {
    size_t size = sizeof(HeapObject) + (size_t)cnt * sizeof(Scalar);
    if (LIKELY(size <= 512)) {
        HeapObject *o = bb_alloc_pooled_fast(b, cnt, bb_size_class[(size + 15) >> 4]);
        if (LIKELY(o != NULL)) return o;
    }
    return bb_object_raw(b, cnt, 0);
}

static inline HeapObject *alloc_bytes_fast(BBImage *b, size_t bytes) {
    size_t size = sizeof(HeapObject) + bytes;
    if (LIKELY(size <= 512)) {
        HeapObject *o = bb_alloc_pooled_fast(b, 0, bb_size_class[(size + 15) >> 4]);
        if (LIKELY(o != NULL)) return o;
    }
    return bb_object_raw(b, 0, bytes);
}

#define STORE_I64(idx, dk, val) do { \
    Scalar *dst_ = slots + (idx); \
    if (LIKELY((dk) <= DEST_I64)) { \
        if (LIKELY(dst_->type == SIGNED)) { dst_->i = (val); } \
        else if (LIKELY(dst_->type != BOX)) { *dst_ = (Scalar){.type=SIGNED, .i=(val)}; } \
        else slow_store_i64(b, frame, pc, (idx), (val)); \
    } else slow_store_i64(b, frame, pc, (idx), (val)); \
} while (0)

#define STORE_F64(idx, dk, val) do { \
    Scalar *dst_ = slots + (idx); \
    if (LIKELY((dk) == DEST_PLAIN || (dk) == DEST_F64)) { \
        if (LIKELY(dst_->type == FLOATING)) { dst_->real = (val); } \
        else if (LIKELY(dst_->type != BOX)) { *dst_ = (Scalar){.type=FLOATING, .real=(val)}; } \
        else slow_store_f64(b, frame, pc, (idx), (val)); \
    } else slow_store_f64(b, frame, pc, (idx), (val)); \
} while (0)

#define STORE_BOOL(idx, val) do { \
    Scalar *dst_ = slots + (idx); \
    if (LIKELY(dst_->type == BOOLEAN)) { dst_->i = (val); } \
    else if (LIKELY(dst_->type != BOX)) { *dst_ = (Scalar){.type=BOOLEAN, .i=(val)}; } \
    else slow_store_bool(b, frame, pc, (idx), (val)); \
} while (0)

#define MAYBE_GC() do { \
    if (UNLIKELY(b->live >= b->threshold || b->stress)) slow_gc(b, frame, globals, pc); \
} while (0)

#if BB_HAS_JIT
enum { JIT_CALL_THRESHOLD = 16, JIT_LOOP_THRESHOLD = 64 };

static COLD_NOINLINE const FastIns *jit_try_enter(BBImage *b, Frame **io_frame, Frame *stop,
                                                  Function *f, Id entry_idx, bool *returned) {
    if (UNLIKELY(b->no_jit || f->jit_failed)) return NULL;
    if (!f->jit_entry && !bb_jit_compile(b, f)) return NULL;
    JitCtx ctx = { .b = b, .frame = *io_frame, .stop = stop };
    bb_jit_run(&ctx, f->jit_pc_map[entry_idx]);
    *io_frame = ctx.frame;
    if (ctx.status == JIT_RETURNED) {
        *returned = true;
        return NULL;
    }
    return ctx.resume_pc;
}

#define MAYBE_JIT_AT(entry_idx, thresh) do { \
    if (UNLIKELY(!b->no_jit && !f->jit_failed && \
                 (f->jit_entry != NULL || ++f->hot_count >= (thresh)))) { \
        bool jit_ret_ = false; \
        const FastIns *resume_ = jit_try_enter(b, &frame, stop, f, (entry_idx), &jit_ret_); \
        if (jit_ret_) { \
            f = frame->func; slots = frame->slots; \
            if (LIKELY(f->fast != NULL)) { \
                base_pc = f->fast; \
                pc = frame->stage ? frame->saved_fast : frame->saved_fast + 1; \
                VM_DISPATCH(); \
            } \
            goto enter_frame; \
        } \
        if (resume_) { \
            f = frame->func; slots = frame->slots; base_pc = f->fast; \
            pc = resume_; \
            VM_DISPATCH(); \
        } \
    } \
} while (0)
#else
#define MAYBE_JIT_AT(entry_idx, thresh) ((void)0)
#endif

#if USE_THREADED
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
static BBStatus dispatch_frames(BBImage *b, Frame *frame, Scalar *globals, Frame *stop, Scalar *out) {
#if USE_THREADED
    static const void *const dispatch[FOP_COUNT] = {
        [FOP_FALLBACK] = &&L_FOP_FALLBACK,
        [FOP_NOP] = &&L_FOP_NOP,
        [FOP_RESET] = &&L_FOP_RESET,
        [FOP_MOV_SS] = &&L_FOP_MOV_SS,
        [FOP_MOV_SI] = &&L_FOP_MOV_SI,
        [FOP_MOV_SF] = &&L_FOP_MOV_SF,
        [FOP_MOV_SC] = &&L_FOP_MOV_SC,
        [FOP_ADD_SS] = &&L_FOP_ADD_SS,
        [FOP_SUB_SS] = &&L_FOP_SUB_SS,
        [FOP_MUL_SS] = &&L_FOP_MUL_SS,
        [FOP_DIV_SS] = &&L_FOP_DIV_SS,
        [FOP_MOD_SS] = &&L_FOP_MOD_SS,
        [FOP_ADD_DYN_SS] = &&L_FOP_ADD_DYN_SS,
        [FOP_ADD_SI] = &&L_FOP_ADD_SI,
        [FOP_SUB_SI] = &&L_FOP_SUB_SI,
        [FOP_MUL_SI] = &&L_FOP_MUL_SI,
        [FOP_DIV_SI] = &&L_FOP_DIV_SI,
        [FOP_DIV2_S] = &&L_FOP_DIV2_S,
        [FOP_MOD_SI] = &&L_FOP_MOD_SI,
        [FOP_MOD2_S] = &&L_FOP_MOD2_S,
        [FOP_MOD_POS_CONST] = &&L_FOP_MOD_POS_CONST,
        [FOP_MOD2_EQ_JF] = &&L_FOP_MOD2_EQ_JF,
        [FOP_ADD_DYN_SI] = &&L_FOP_ADD_DYN_SI,
        [FOP_ADD_DYN_STR_S] = &&L_FOP_ADD_DYN_STR_S,
        [FOP_ADD_SF] = &&L_FOP_ADD_SF,
        [FOP_SUB_SF] = &&L_FOP_SUB_SF,
        [FOP_MUL_SF] = &&L_FOP_MUL_SF,
        [FOP_DIV_SF] = &&L_FOP_DIV_SF,
        [FOP_LT_SS] = &&L_FOP_LT_SS,
        [FOP_LE_SS] = &&L_FOP_LE_SS,
        [FOP_GT_SS] = &&L_FOP_GT_SS,
        [FOP_GE_SS] = &&L_FOP_GE_SS,
        [FOP_EQ_SS] = &&L_FOP_EQ_SS,
        [FOP_NE_SS] = &&L_FOP_NE_SS,
        [FOP_LT_SI] = &&L_FOP_LT_SI,
        [FOP_LE_SI] = &&L_FOP_LE_SI,
        [FOP_GT_SI] = &&L_FOP_GT_SI,
        [FOP_GE_SI] = &&L_FOP_GE_SI,
        [FOP_EQ_SI] = &&L_FOP_EQ_SI,
        [FOP_NE_SI] = &&L_FOP_NE_SI,
        [FOP_JMP] = &&L_FOP_JMP,
        [FOP_JF] = &&L_FOP_JF,
        [FOP_JT] = &&L_FOP_JT,
        [FOP_LT_SS_JF] = &&L_FOP_LT_SS_JF,
        [FOP_LE_SS_JF] = &&L_FOP_LE_SS_JF,
        [FOP_GT_SS_JF] = &&L_FOP_GT_SS_JF,
        [FOP_GE_SS_JF] = &&L_FOP_GE_SS_JF,
        [FOP_EQ_SS_JF] = &&L_FOP_EQ_SS_JF,
        [FOP_NE_SS_JF] = &&L_FOP_NE_SS_JF,
        [FOP_LT_SI_JF] = &&L_FOP_LT_SI_JF,
        [FOP_LE_SI_JF] = &&L_FOP_LE_SI_JF,
        [FOP_GT_SI_JF] = &&L_FOP_GT_SI_JF,
        [FOP_GE_SI_JF] = &&L_FOP_GE_SI_JF,
        [FOP_EQ_SI_JF] = &&L_FOP_EQ_SI_JF,
        [FOP_NE_SI_JF] = &&L_FOP_NE_SI_JF,
        [FOP_INC_LT_JMP] = &&L_FOP_INC_LT_JMP,
        [FOP_INC_LE_JMP] = &&L_FOP_INC_LE_JMP,
        [FOP_ADD_LT_JMP] = &&L_FOP_ADD_LT_JMP,
        [FOP_ADD_LE_JMP] = &&L_FOP_ADD_LE_JMP,
        [FOP_DEC_GT0_JMP] = &&L_FOP_DEC_GT0_JMP,
        [FOP_MUL_MOD_CONST] = &&L_FOP_MUL_MOD_CONST,
        [FOP_ADD_MOD_CONST] = &&L_FOP_ADD_MOD_CONST,
        [FOP_MADD_SSS] = &&L_FOP_MADD_SSS,
        [FOP_MUL_SI_ADD_S] = &&L_FOP_MUL_SI_ADD_S,
        [FOP_MUL_SI_ADD_I] = &&L_FOP_MUL_SI_ADD_I,
        [FOP_ADD3_SSS] = &&L_FOP_ADD3_SSS,
        [FOP_INDEX_EQ_SI_JF] = &&L_FOP_INDEX_EQ_SI_JF,
        [FOP_CALL_FAST] = &&L_FOP_CALL_FAST,
        [FOP_CALL_FAST_1] = &&L_FOP_CALL_FAST_1,
        [FOP_SUB_CALL_1] = &&L_FOP_SUB_CALL_1,
        [FOP_CALL_FAST_2] = &&L_FOP_CALL_FAST_2,
        [FOP_RET_FAST] = &&L_FOP_RET_FAST,
        [FOP_RET_NONE_FAST] = &&L_FOP_RET_NONE_FAST,
        [FOP_ADD_RET_FAST] = &&L_FOP_ADD_RET_FAST,
        [FOP_INDEX_SS] = &&L_FOP_INDEX_SS,
        [FOP_INDEX_SI] = &&L_FOP_INDEX_SI,
        [FOP_PUT_SS] = &&L_FOP_PUT_SS,
        [FOP_PUT_SI] = &&L_FOP_PUT_SI,
        [FOP_APPEND_S] = &&L_FOP_APPEND_S,
        [FOP_APPEND_I] = &&L_FOP_APPEND_I,
        [FOP_LIST_FAST] = &&L_FOP_LIST_FAST,
        [FOP_LEN_S] = &&L_FOP_LEN_S,
        [FOP_SNAPSHOT_SELF] = &&L_FOP_SNAPSHOT_SELF,
        [FOP_CAST_F64] = &&L_FOP_CAST_F64,
        [FOP_CAST_I64] = &&L_FOP_CAST_I64,
        [FOP_CLASS] = &&L_FOP_CLASS,
        [FOP_NEW_FAST] = &&L_FOP_NEW_FAST,
        [FOP_SRA_NEW] = &&L_FOP_SRA_NEW,
        [FOP_SRA_LIST] = &&L_FOP_SRA_LIST,
        [FOP_GET_IC] = &&L_FOP_GET_IC,
        [FOP_SET_IC] = &&L_FOP_SET_IC,
    };
#define VM_DISPATCH() do { goto *dispatch[pc->op]; } while (0)
#define VM_NEXT() do { pc++; goto *dispatch[pc->op]; } while (0)
#define VM_CASE(name) L_##name
#else
#define VM_DISPATCH() goto vm_dispatch_switch
#define VM_NEXT() do { pc++; goto vm_dispatch_switch; } while (0)
#define VM_CASE(name) case name
#endif

    Function *f;
    Scalar *slots;
    const FastIns *base_pc, *pc;

enter_frame:
    if (!frame || frame == stop) {
        b->active_frame = frame;
        return out ? BB_THROW : BB_OK;
    }
    f = frame->func;
    slots = frame->slots;
    if (LIKELY(f->fast != NULL)) {
        base_pc = f->fast;
        pc = frame->saved_fast ? frame->saved_fast : base_pc;
        VM_DISPATCH();
    }

    while (frame && frame != stop) {
        f = frame->func;
        if (f->fast) goto enter_frame;
        if (b->stress || b->live >= b->threshold) bb_collect(b, frame, globals);
        Id cur_ip = frame->ip;
        DecodedIns uncached;
        const DecodedIns *in;
        if (f->ins) {
            in = f->ins + cur_ip;
            frame->ip = cur_ip + 1;
        } else {
            in = &uncached;
            frame->ip = bb_decode_verified(b, f, cur_ip, &uncached);
        }
        bool done = false;
        Frame *next = exec_decoded(b, frame, globals, stop, out, in, cur_ip, &done);
        if (done) {
            b->active_frame = next;
            return BB_OK;
        }
        frame = next;
    }
    b->active_frame = frame;
    return out ? BB_THROW : BB_OK;

#if !USE_THREADED
vm_dispatch_switch:
    switch (pc->op) {
#endif

    VM_CASE(FOP_NOP):
        VM_NEXT();

    VM_CASE(FOP_RESET):
        slots[pc->a] = (Scalar){0};
        VM_NEXT();

    VM_CASE(FOP_MOV_SI):
        STORE_I64(pc->a, pc->flags, pc->aux.imm);
        VM_NEXT();

    VM_CASE(FOP_MOV_SF):
        STORE_F64(pc->a, pc->flags, pc->aux.fimm);
        VM_NEXT();

    VM_CASE(FOP_MOV_SC): {
        const Scalar *v = b->constant_values + pc->aux.u.u0;
        Scalar *dst = slots + pc->a;
        if (LIKELY(dst->type != BOX)) {
            bb_slot_set(dst, *v);
        } else {
            frame->saved_fast = pc; b->active_frame = frame;
            bb_store(b, dst, slot_binding(f, pc->a), *v);
        }
        VM_NEXT();
    }

    VM_CASE(FOP_MOV_SS): {
        const Scalar *v = slots + pc->b;
        if (LIKELY(v->type == SIGNED && pc->flags <= DEST_I64)) {
            STORE_I64(pc->a, pc->flags, v->i);
            VM_NEXT();
        }
        if (LIKELY(v->type == FLOATING && (pc->flags == DEST_PLAIN || pc->flags == DEST_F64))) {
            STORE_F64(pc->a, pc->flags, v->real);
            VM_NEXT();
        }
        if (LIKELY(v->type != 0 && v->type < LIST && pc->flags == DEST_PLAIN && slots[pc->a].type != BOX)) {
            slots[pc->a] = *v;
            VM_NEXT();
        }
        slow_mov_ss(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_ADD_SS):
    VM_CASE(FOP_ADD_DYN_SS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!ADD_OVERFLOW(x->i, y->i, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) {
            double r = x->real + y->real;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        if (pc->op == FOP_ADD_DYN_SS && pc->a == pc->b && pc->flags == DEST_PLAIN &&
            x->type == STRING && y->type == STRING && x->owned && x->object->refs == 1 &&
            !x->object->count && !b->stress) {
            size_t cur = x->length, rlen = y->length, need = cur + rlen;
            size_t cap = x->object->bytes - sizeof(HeapObject);
            if (LIKELY(need <= cap)) {
                if (rlen) memmove((unsigned char *)x->object->items + cur, bb_bytes(*y), rlen);
                slots[pc->a].length = (Id)need;
                VM_NEXT();
            }
        }
        slow_binop_ss(b, frame, globals, pc, pc->op == FOP_ADD_SS ? BB_OP_ADD : BB_OP_ADD_DYNAMIC);
        VM_NEXT();
    }

    VM_CASE(FOP_SUB_SS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!SUB_OVERFLOW(x->i, y->i, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) {
            double r = x->real - y->real;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_ss(b, frame, globals, pc, BB_OP_SUB);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_SS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!MUL_OVERFLOW(x->i, y->i, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) {
            double r = x->real * y->real;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_ss(b, frame, globals, pc, BB_OP_MUL);
        VM_NEXT();
    }

    VM_CASE(FOP_DIV_SS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            if (LIKELY(y->i != 0 && !(x->i == INT64_MIN && y->i == -1))) {
                STORE_I64(pc->a, pc->flags, x->i / y->i);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, y->i == 0 ? "ZeroDivisionError" : "OverflowError",
                                  y->i == 0 ? "division by zero" : "integer overflow");
        }
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) {
            if (LIKELY(y->real != 0.0)) {
                double r = x->real / y->real;
                if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
                slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
            }
            slow_arithmetic_error(b, frame, pc, "ZeroDivisionError", "division by zero");
        }
        slow_binop_ss(b, frame, globals, pc, BB_OP_DIV);
        VM_NEXT();
    }

    VM_CASE(FOP_MOD_SS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            if (LIKELY(y->i != 0 && !(x->i == INT64_MIN && y->i == -1))) {
                STORE_I64(pc->a, pc->flags, x->i % y->i);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, y->i == 0 ? "ZeroDivisionError" : "OverflowError",
                                  y->i == 0 ? "division by zero" : "integer overflow");
        }
        slow_binop_ss(b, frame, globals, pc, BB_OP_MOD);
        VM_NEXT();
    }

    VM_CASE(FOP_ADD_SI):
    VM_CASE(FOP_ADD_DYN_SI): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!ADD_OVERFLOW(x->i, pc->aux.imm, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_binop_si(b, frame, pc, pc->op == FOP_ADD_SI ? BB_OP_ADD : BB_OP_ADD_DYNAMIC, pc->aux.imm);
        VM_NEXT();
    }

    VM_CASE(FOP_ADD_DYN_STR_S): {
        if (LIKELY(pc->a == pc->b && pc->flags == DEST_PLAIN && !b->stress)) {
            Scalar *dst = slots + pc->a;
            const Scalar *rhs = b->constant_values + pc->aux.u.u0;
            if (LIKELY(dst->type == STRING && dst->owned && dst->object->refs == 1 &&
                       !dst->object->count)) {
                size_t cur = dst->length, rlen = rhs->length, need = cur + rlen;
                size_t cap = dst->object->bytes - sizeof(HeapObject);
                if (LIKELY(need <= cap)) {
                    if (rlen) memcpy((unsigned char *)dst->object->items + cur, rhs->text, rlen);
                    dst->length = (Id)need;
                    VM_NEXT();
                }
            }
        }
        slow_add_str(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_SUB_SI): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!SUB_OVERFLOW(x->i, pc->aux.imm, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_binop_si(b, frame, pc, BB_OP_SUB, pc->aux.imm);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_SI): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!MUL_OVERFLOW(x->i, pc->aux.imm, &r))) {
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_binop_si(b, frame, pc, BB_OP_MUL, pc->aux.imm);
        VM_NEXT();
    }

    VM_CASE(FOP_DIV_SI): {
        const Scalar *x = slots + pc->b;
        int64_t d = pc->aux.imm;
        if (LIKELY(x->type == SIGNED && d != 0 && !(x->i == INT64_MIN && d == -1))) {
            STORE_I64(pc->a, pc->flags, x->i / d);
            VM_NEXT();
        }
        slow_binop_si(b, frame, pc, BB_OP_DIV, d);
        VM_NEXT();
    }

    VM_CASE(FOP_DIV2_S): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t v = x->i;
            int64_t r = LIKELY(v >= 0) ? (v >> 1) : (v / 2);
            STORE_I64(pc->a, pc->flags, r);
            VM_NEXT();
        }
        slow_binop_si(b, frame, pc, BB_OP_DIV, 2);
        VM_NEXT();
    }

    VM_CASE(FOP_MOD2_EQ_JF): {
        const Scalar *x = slots + pc->a;
        if (LIKELY(x->type == SIGNED)) {
            int64_t v = x->i;
            int64_t r = LIKELY(v >= 0) ? (v & 1) : (v % 2);
            if (r != (int64_t)pc->flags) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
            VM_NEXT();
        }
        if (slow_mod2_eq_jf(b, frame, pc)) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
        VM_NEXT();
    }

    VM_CASE(FOP_MOD_SI): {
        const Scalar *x = slots + pc->b;
        int64_t d = pc->aux.imm;
        if (LIKELY(x->type == SIGNED && d != 0 && !(x->i == INT64_MIN && d == -1))) {
            STORE_I64(pc->a, pc->flags, x->i % d);
            VM_NEXT();
        }
        slow_binop_si(b, frame, pc, BB_OP_MOD, d);
        VM_NEXT();
    }

    VM_CASE(FOP_MOD2_S): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t v = x->i;
            int64_t r = LIKELY(v >= 0) ? (v & 1) : (v % 2);
            STORE_I64(pc->a, pc->flags, r);
            VM_NEXT();
        }
        slow_binop_si(b, frame, pc, BB_OP_MOD, 2);
        VM_NEXT();
    }

    VM_CASE(FOP_MOD_POS_CONST): {
        const Scalar *x = slots + pc->b;
        const ModMagic *mm = b->mod_consts + pc->c;
        if (LIKELY(x->type == SIGNED)) {
            int64_t r = mod_pos_const(x->i, mm);
            STORE_I64(pc->a, pc->flags, r);
            VM_NEXT();
        }
        slow_binop_si(b, frame, pc, BB_OP_MOD, mm->d);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_MOD_CONST): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t prod;
            if (LIKELY(!MUL_OVERFLOW(x->i, pc->aux.imm, &prod))) {
                int64_t r = mod_pos_const(prod, b->mod_consts + pc->c);
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_mul_mod_const(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_ADD_MOD_CONST): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            int64_t sum;
            if (LIKELY(!ADD_OVERFLOW(x->i, y->i, &sum))) {
                int64_t r = mod_pos_const(sum, b->mod_consts + pc->aux.u.u0);
                STORE_I64(pc->a, pc->flags, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_add_mod_const(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_MADD_SSS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c, *z = slots + pc->aux.u.u0;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED && z->type == SIGNED)) {
            int64_t prod, res;
            if (LIKELY(!MUL_OVERFLOW(x->i, y->i, &prod) && !ADD_OVERFLOW(prod, z->i, &res))) {
                STORE_I64(pc->a, pc->flags, res);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_madd_sss(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_SI_ADD_S): {
        const Scalar *x = slots + pc->b, *z = slots + pc->c;
        if (LIKELY(x->type == SIGNED && z->type == SIGNED)) {
            int64_t prod, res;
            if (LIKELY(!MUL_OVERFLOW(x->i, pc->aux.imm, &prod) && !ADD_OVERFLOW(prod, z->i, &res))) {
                STORE_I64(pc->a, pc->flags, res);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_mul_si_add_s(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_SI_ADD_I): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            int64_t prod, res;
            if (LIKELY(!MUL_OVERFLOW(x->i, pc->aux.imm, &prod) && !ADD_OVERFLOW(prod, (int16_t)pc->c, &res))) {
                STORE_I64(pc->a, pc->flags, res);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_mul_si_add_i(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_ADD3_SSS): {
        const Scalar *x = slots + pc->b, *y = slots + pc->c, *z = slots + pc->aux.u.u0;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED && z->type == SIGNED)) {
            int64_t t, r;
            if (LIKELY(!ADD_OVERFLOW(x->i, y->i, &t) && !ADD_OVERFLOW(t, z->i, &r))) {
                STORE_I64(pc->a, pc->flags & 3, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        if (LIKELY(x->type == FLOATING && y->type == FLOATING && z->type == FLOATING)) {
            double t = x->real + y->real;
            double r = t + z->real;
            if (LIKELY(isfinite(t) && isfinite(r))) {
                STORE_F64(pc->a, pc->flags & 3, r);
                VM_NEXT();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_add3_sss(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_INDEX_EQ_SI_JF): {
        const Scalar *col = slots + pc->a, *idx = slots + pc->b;
        if (LIKELY(col->type == LIST && idx->type == SIGNED && (uint64_t)idx->i < col->length)) {
            const HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64)) {
                if (((const int64_t *)o->items)[idx->i] != (int8_t)pc->flags) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR) {
                const Scalar *item = o->items + idx->i;
                if (LIKELY(item->type == SIGNED)) {
                    if (item->i != (int8_t)pc->flags) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
                    VM_NEXT();
                }
            }
        }
        if (slow_index_eq_si_jf(b, frame, pc)) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
        VM_NEXT();
    }

    VM_CASE(FOP_ADD_SF): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == FLOATING)) {
            double r = x->real + pc->aux.fimm;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_sf(b, frame, pc, BB_OP_ADD, pc->aux.fimm);
        VM_NEXT();
    }

    VM_CASE(FOP_SUB_SF): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == FLOATING)) {
            double r = x->real - pc->aux.fimm;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_sf(b, frame, pc, BB_OP_SUB, pc->aux.fimm);
        VM_NEXT();
    }

    VM_CASE(FOP_MUL_SF): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == FLOATING)) {
            double r = x->real * pc->aux.fimm;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_sf(b, frame, pc, BB_OP_MUL, pc->aux.fimm);
        VM_NEXT();
    }

    VM_CASE(FOP_DIV_SF): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == FLOATING && pc->aux.fimm != 0.0)) {
            double r = x->real / pc->aux.fimm;
            if (LIKELY(isfinite(r))) { STORE_F64(pc->a, pc->flags, r); VM_NEXT(); }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "float overflow");
        }
        slow_binop_sf(b, frame, pc, BB_OP_DIV, pc->aux.fimm);
        VM_NEXT();
    }

#define CMP_SS_CASE(fop, wop, cmp) \
    VM_CASE(fop): { \
        const Scalar *x = slots + pc->b, *y = slots + pc->c; \
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) { \
            STORE_BOOL(pc->a, (x->i cmp y->i) ? 1 : 0); \
            VM_NEXT(); \
        } \
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) { \
            STORE_BOOL(pc->a, (x->real cmp y->real) ? 1 : 0); \
            VM_NEXT(); \
        } \
        slow_binop_ss(b, frame, globals, pc, wop); \
        VM_NEXT(); \
    }

    CMP_SS_CASE(FOP_EQ_SS, BB_OP_EQ, ==)
    CMP_SS_CASE(FOP_NE_SS, BB_OP_NE, !=)
    CMP_SS_CASE(FOP_LT_SS, BB_OP_LT, <)
    CMP_SS_CASE(FOP_LE_SS, BB_OP_LE, <=)
    CMP_SS_CASE(FOP_GT_SS, BB_OP_GT, >)
    CMP_SS_CASE(FOP_GE_SS, BB_OP_GE, >=)
#undef CMP_SS_CASE

#define CMP_SI_CASE(fop, wop, cmp) \
    VM_CASE(fop): { \
        const Scalar *x = slots + pc->b; \
        if (LIKELY(x->type == SIGNED)) { \
            STORE_BOOL(pc->a, (x->i cmp pc->aux.imm) ? 1 : 0); \
            VM_NEXT(); \
        } \
        slow_binop_si(b, frame, pc, wop, pc->aux.imm); \
        VM_NEXT(); \
    }

    CMP_SI_CASE(FOP_EQ_SI, BB_OP_EQ, ==)
    CMP_SI_CASE(FOP_NE_SI, BB_OP_NE, !=)
    CMP_SI_CASE(FOP_LT_SI, BB_OP_LT, <)
    CMP_SI_CASE(FOP_LE_SI, BB_OP_LE, <=)
    CMP_SI_CASE(FOP_GT_SI, BB_OP_GT, >)
    CMP_SI_CASE(FOP_GE_SI, BB_OP_GE, >=)
#undef CMP_SI_CASE

    VM_CASE(FOP_JMP): {
        Id tgt = pc->aux.u.u0;
        if (UNLIKELY(base_pc + tgt <= pc)) MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
        pc = base_pc + tgt;
        VM_DISPATCH();
    }

    VM_CASE(FOP_JF): {
        if (LIKELY(pc->flags == 0)) {
            const Scalar *x = slots + pc->a;
            if (LIKELY(x->type == BOOLEAN)) {
                if (!x->i) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
                VM_NEXT();
            }
        }
        frame->saved_fast = pc; b->active_frame = frame;
        const DecodedIns *in = f->ins + pc->aux.u.u1;
        Scalar x = source(b, frame, globals, in->src_mode[0], in->src[0], in->src_offset[0]);
        Scalar cond = x.type == BOOLEAN ? x : bb_constrain(b, BOOLEAN, x);
        if (!cond.i) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
        VM_NEXT();
    }

    VM_CASE(FOP_JT): {
        if (LIKELY(pc->flags == 0)) {
            const Scalar *x = slots + pc->a;
            if (LIKELY(x->type == BOOLEAN)) {
                if (x->i) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
                VM_NEXT();
            }
        }
        frame->saved_fast = pc; b->active_frame = frame;
        const DecodedIns *in = f->ins + pc->aux.u.u1;
        Scalar x = source(b, frame, globals, in->src_mode[0], in->src[0], in->src_offset[0]);
        Scalar cond = x.type == BOOLEAN ? x : bb_constrain(b, BOOLEAN, x);
        if (cond.i) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); }
        VM_NEXT();
    }

#define CMP_SS_JF_CASE(fop, wop, cmp) \
    VM_CASE(fop): { \
        const Scalar *x = slots + pc->a, *y = slots + pc->b; \
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) { \
            if (!(x->i cmp y->i)) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); } \
            VM_NEXT(); \
        } \
        if (LIKELY(x->type == FLOATING && y->type == FLOATING)) { \
            if (!(x->real cmp y->real)) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); } \
            VM_NEXT(); \
        } \
        if (slow_cmp_ss_jf(b, frame, pc, wop)) { pc = base_pc + pc->aux.u.u0; VM_DISPATCH(); } \
        VM_NEXT(); \
    }

    CMP_SS_JF_CASE(FOP_EQ_SS_JF, BB_OP_EQ, ==)
    CMP_SS_JF_CASE(FOP_NE_SS_JF, BB_OP_NE, !=)
    CMP_SS_JF_CASE(FOP_LT_SS_JF, BB_OP_LT, <)
    CMP_SS_JF_CASE(FOP_LE_SS_JF, BB_OP_LE, <=)
    CMP_SS_JF_CASE(FOP_GT_SS_JF, BB_OP_GT, >)
    CMP_SS_JF_CASE(FOP_GE_SS_JF, BB_OP_GE, >=)
#undef CMP_SS_JF_CASE

#define CMP_SI_JF_CASE(fop, wop, cmp) \
    VM_CASE(fop): { \
        const Scalar *x = slots + pc->a; \
        if (LIKELY(x->type == SIGNED)) { \
            if (!(x->i cmp pc->aux.imm)) { pc = base_pc + pc->b; VM_DISPATCH(); } \
            VM_NEXT(); \
        } \
        if (slow_cmp_si_jf(b, frame, pc, wop)) { pc = base_pc + pc->b; VM_DISPATCH(); } \
        VM_NEXT(); \
    }

    CMP_SI_JF_CASE(FOP_EQ_SI_JF, BB_OP_EQ, ==)
    CMP_SI_JF_CASE(FOP_NE_SI_JF, BB_OP_NE, !=)
    CMP_SI_JF_CASE(FOP_LT_SI_JF, BB_OP_LT, <)
    CMP_SI_JF_CASE(FOP_LE_SI_JF, BB_OP_LE, <=)
    CMP_SI_JF_CASE(FOP_GT_SI_JF, BB_OP_GT, >)
    CMP_SI_JF_CASE(FOP_GE_SI_JF, BB_OP_GE, >=)
#undef CMP_SI_JF_CASE

    VM_CASE(FOP_INC_LT_JMP): {
        Scalar *idx = slots + pc->a;
        const Scalar *lim = slots + pc->b;
        if (LIKELY(idx->type == SIGNED && lim->type == SIGNED)) {
            int64_t next;
            if (LIKELY(!ADD_OVERFLOW(idx->i, 1, &next))) {
                idx->i = next;
                if (LIKELY(next < lim->i)) {
                    Id tgt = pc->aux.u.u0;
                    MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
                    pc = base_pc + tgt;
                } else {
                    pc = base_pc + pc->aux.u.u1;
                }
                VM_DISPATCH();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_inc_slot(b, frame, pc);
        pc = base_pc + pc->c;
        VM_DISPATCH();
    }

    VM_CASE(FOP_INC_LE_JMP): {
        Scalar *idx = slots + pc->a;
        const Scalar *lim = slots + pc->b;
        if (LIKELY(idx->type == SIGNED && lim->type == SIGNED)) {
            int64_t next;
            if (LIKELY(!ADD_OVERFLOW(idx->i, 1, &next))) {
                idx->i = next;
                if (LIKELY(next <= lim->i)) {
                    Id tgt = pc->aux.u.u0;
                    MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
                    pc = base_pc + tgt;
                } else {
                    pc = base_pc + pc->aux.u.u1;
                }
                VM_DISPATCH();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        slow_inc_slot(b, frame, pc);
        pc = base_pc + pc->c;
        VM_DISPATCH();
    }

    VM_CASE(FOP_ADD_LT_JMP): {
        Scalar *idx = slots + pc->a;
        const Scalar *step = slots + pc->b, *lim = slots + pc->c;
        if (LIKELY(idx->type == SIGNED && step->type == SIGNED && lim->type == SIGNED)) {
            int64_t next;
            if (LIKELY(!ADD_OVERFLOW(idx->i, step->i, &next))) {
                idx->i = next;
                if (LIKELY(next < lim->i)) {
                    Id tgt = pc->aux.u.u0;
                    MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
                    pc = base_pc + tgt;
                } else {
                    pc = base_pc + pc->aux.u.u1;
                }
                VM_DISPATCH();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        frame->saved_fast = pc; b->active_frame = frame;
        Scalar rx = bb_read(*idx), rs = bb_read(*step);
        if (!rx.type || !rs.type) reject(b, "uninitialized local");
        assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD_DYNAMIC, rx, rs));
        pc = base_pc + (pc->aux.u.u0 - 1);
        VM_DISPATCH();
    }

    VM_CASE(FOP_ADD_LE_JMP): {
        Scalar *idx = slots + pc->a;
        const Scalar *step = slots + pc->b, *lim = slots + pc->c;
        if (LIKELY(idx->type == SIGNED && step->type == SIGNED && lim->type == SIGNED)) {
            int64_t next;
            if (LIKELY(!ADD_OVERFLOW(idx->i, step->i, &next))) {
                idx->i = next;
                if (LIKELY(next <= lim->i)) {
                    Id tgt = pc->aux.u.u0;
                    MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
                    pc = base_pc + tgt;
                } else {
                    pc = base_pc + pc->aux.u.u1;
                }
                VM_DISPATCH();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        frame->saved_fast = pc; b->active_frame = frame;
        Scalar rx = bb_read(*idx), rs = bb_read(*step);
        if (!rx.type || !rs.type) reject(b, "uninitialized local");
        assign(b, frame, pc->a, bb_operation(b, BB_OP_ADD_DYNAMIC, rx, rs));
        pc = base_pc + (pc->aux.u.u0 - 1);
        VM_DISPATCH();
    }

    VM_CASE(FOP_DEC_GT0_JMP): {
        Scalar *idx = slots + pc->a;
        if (LIKELY(idx->type == SIGNED)) {
            int64_t next;
            if (LIKELY(!SUB_OVERFLOW(idx->i, 1, &next))) {
                idx->i = next;
                if (LIKELY(next > 0)) {
                    Id tgt = pc->aux.u.u0;
                    MAYBE_JIT_AT(tgt, JIT_LOOP_THRESHOLD);
                    pc = base_pc + tgt;
                } else {
                    pc = base_pc + pc->aux.u.u1;
                }
                VM_DISPATCH();
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        frame->saved_fast = pc; b->active_frame = frame;
        Scalar rx = bb_read(*idx);
        if (!rx.type) reject(b, "uninitialized local");
        assign(b, frame, pc->a, bb_operation(b, BB_OP_SUB, rx, (Scalar){.type=SIGNED, .i=1}));
        pc = base_pc + (pc->aux.u.u0 - 1);
        VM_DISPATCH();
    }

    VM_CASE(FOP_CALL_FAST_1): {
        Id callee_id = pc->aux.u.u0;
        Function *callee = b->fn + callee_id;
        const Scalar *a0 = slots + pc->b;
        if (LIKELY(frame->depth < MAX_DEPTH && a0->type != 0 && a0->type < LIST && callee->fast != NULL)) {
            frame->saved_fast = pc;
            Frame *child = alloc_frame_bytes(b, callee->frame_bytes);
            child->caller = frame;
            child->func = callee;
            child->fn = callee_id;
            child->dest = pc->a == ABSENT16 ? ABSENT : (Id)pc->a;
            child->dest_kind = pc->flags;
            child->depth = frame->depth + 1;
            child->saved_fast = NULL;
            child->pending = (Scalar){0};
            child->stage = 0;
            child->slots[0] = *a0;
            if (!(callee->fast_flags & FN_NO_ALLOC)) zero_slots(child->slots, 1, fn_total_slots(callee));
            frame = child;
            f = callee;
            slots = child->slots;
            base_pc = callee->fast;
            pc = base_pc;
            MAYBE_JIT_AT(0, JIT_CALL_THRESHOLD);
            VM_DISPATCH();
        }
        frame->saved_fast = pc; b->active_frame = frame;
        frame = push(b, frame, callee_id, pc->a == ABSENT16 ? ABSENT : (Id)pc->a, pc->b);
        goto enter_frame;
    }

    VM_CASE(FOP_SUB_CALL_1): {
        Id callee_id = pc->aux.u.u0;
        Function *callee = b->fn + callee_id;
        const Scalar *x = slots + pc->b;
        int64_t arg_val;
        if (LIKELY(frame->depth < MAX_DEPTH && x->type == SIGNED &&
                   !SUB_OVERFLOW(x->i, (int16_t)pc->c, &arg_val) && callee->fast != NULL)) {
            frame->saved_fast = pc;
            Frame *child = alloc_frame_bytes(b, callee->frame_bytes);
            child->caller = frame;
            child->func = callee;
            child->fn = callee_id;
            child->dest = pc->a == ABSENT16 ? ABSENT : (Id)pc->a;
            child->dest_kind = pc->flags;
            child->depth = frame->depth + 1;
            child->saved_fast = NULL;
            child->pending = (Scalar){0};
            child->stage = 0;
            set_i64_slot(child->slots, arg_val);
            if (!(callee->fast_flags & FN_NO_ALLOC)) zero_slots(child->slots, 1, fn_total_slots(callee));
            frame = child;
            f = callee;
            slots = child->slots;
            base_pc = callee->fast;
            pc = base_pc;
            MAYBE_JIT_AT(0, JIT_CALL_THRESHOLD);
            VM_DISPATCH();
        }
        frame->saved_fast = pc; b->active_frame = frame;
        Scalar rx = bb_read(*x);
        if (!rx.type) reject(b, "uninitialized local");
        Scalar av = bb_operation(b, BB_OP_SUB, rx, (Scalar){.type=SIGNED, .i=(int16_t)pc->c});
        frame = push_args(b, frame, callee_id, pc->a == ABSENT16 ? ABSENT : (Id)pc->a, &av);
        goto enter_frame;
    }

    VM_CASE(FOP_CALL_FAST_2): {
        Id callee_id = pc->aux.u.u0;
        Function *callee = b->fn + callee_id;
        const Scalar *a0 = slots + pc->b, *a1 = a0 + 1;
        if (LIKELY(frame->depth < MAX_DEPTH && a0->type != 0 && a0->type < LIST &&
                   a1->type != 0 && a1->type < LIST && callee->fast != NULL)) {
            frame->saved_fast = pc;
            Frame *child = alloc_frame_bytes(b, callee->frame_bytes);
            child->caller = frame;
            child->func = callee;
            child->fn = callee_id;
            child->dest = pc->a == ABSENT16 ? ABSENT : (Id)pc->a;
            child->dest_kind = pc->flags;
            child->depth = frame->depth + 1;
            child->saved_fast = NULL;
            child->pending = (Scalar){0};
            child->stage = 0;
            child->slots[0] = *a0;
            child->slots[1] = *a1;
            if (!(callee->fast_flags & FN_NO_ALLOC)) zero_slots(child->slots, 2, fn_total_slots(callee));
            frame = child;
            f = callee;
            slots = child->slots;
            base_pc = callee->fast;
            pc = base_pc;
            MAYBE_JIT_AT(0, JIT_CALL_THRESHOLD);
            VM_DISPATCH();
        }
        frame->saved_fast = pc; b->active_frame = frame;
        frame = push(b, frame, callee_id, pc->a == ABSENT16 ? ABSENT : (Id)pc->a, pc->b);
        goto enter_frame;
    }

    VM_CASE(FOP_CALL_FAST): {
        Id callee_id = pc->aux.u.u0;
        Function *callee = b->fn + callee_id;
        Id arity = pc->c;
        if (LIKELY(frame->depth < MAX_DEPTH && callee->fast != NULL)) {
            bool fast_ok = true;
            for (Id i = 0; i < arity; i++) {
                Id t = slots[pc->b + i].type;
                if (UNLIKELY(!t || t >= LIST)) { fast_ok = false; break; }
            }
            if (LIKELY(fast_ok)) {
                frame->saved_fast = pc;
                Frame *child = alloc_frame_bytes(b, callee->frame_bytes);
                child->caller = frame;
                child->func = callee;
                child->fn = callee_id;
                child->dest = pc->a == ABSENT16 ? ABSENT : (Id)pc->a;
                child->dest_kind = pc->flags;
                child->depth = frame->depth + 1;
                child->saved_fast = NULL;
                child->pending = (Scalar){0};
                child->stage = 0;
                for (Id i = 0; i < arity; i++) child->slots[i] = slots[pc->b + i];
                if (!(callee->fast_flags & FN_NO_ALLOC)) zero_slots(child->slots, arity, fn_total_slots(callee));
                frame = child;
                f = callee;
                slots = child->slots;
                base_pc = callee->fast;
                pc = base_pc;
                MAYBE_JIT_AT(0, JIT_CALL_THRESHOLD);
                VM_DISPATCH();
            }
        }
        frame->saved_fast = pc; b->active_frame = frame;
        frame = push(b, frame, callee_id, pc->a == ABSENT16 ? ABSENT : (Id)pc->a, pc->b);
        goto enter_frame;
    }

    VM_CASE(FOP_ADD_RET_FAST): {
        const Scalar *x = slots + pc->a, *y = slots + pc->b;
        if (LIKELY(x->type == SIGNED && y->type == SIGNED)) {
            int64_t r;
            if (LIKELY(!ADD_OVERFLOW(x->i, y->i, &r))) {
                Id dest = frame->dest;
                uint8_t dk = frame->dest_kind;
                Frame *caller = pop_frame(b, frame);
                if (UNLIKELY(caller == stop)) {
                    if (out) *out = (Scalar){.type=SIGNED, .i=r};
                    b->active_frame = caller;
                    return BB_OK;
                }
                frame = caller;
                f = caller->func;
                slots = caller->slots;
                if (LIKELY(dest != ABSENT)) {
                    Scalar *dst = slots + dest;
                    if (LIKELY(dk <= DEST_I64)) {
                        if (LIKELY(dst->type == SIGNED)) { dst->i = r; }
                        else if (LIKELY(dst->type != BOX)) { *dst = (Scalar){.type=SIGNED, .i=r}; }
                        else slow_store_i64(b, frame, caller->saved_fast, dest, r);
                    } else slow_store_i64(b, frame, caller->saved_fast, dest, r);
                }
                if (LIKELY(f->fast != NULL)) {
                    base_pc = f->fast;
                    pc = caller->stage ? caller->saved_fast : caller->saved_fast + 1;
                    VM_DISPATCH();
                }
                goto enter_frame;
            }
            slow_arithmetic_error(b, frame, pc, "OverflowError", "integer overflow");
        }
        if (f->fast_flags & FN_NO_ALLOC) zero_slots(slots, f->arity, fn_total_slots(f));
        MAYBE_GC();
        frame->saved_fast = pc; b->active_frame = frame;
        Scalar rx = bb_read(*x), ry = bb_read(*y);
        if (!rx.type || !ry.type) reject(b, "uninitialized local");
        Scalar res = bb_operation(b, pc->flags ? BB_OP_ADD_DYNAMIC : BB_OP_ADD, rx, ry);
        Id dest = frame->dest;
        Frame *caller = pop_frame(b, frame);
        if (UNLIKELY(caller == stop)) {
            if (out) *out = res;
            b->active_frame = caller;
            return BB_OK;
        }
        frame = caller;
        f = caller->func;
        slots = caller->slots;
        if (dest != ABSENT) { b->active_frame = frame; assign(b, frame, dest, res); }
        if (LIKELY(f->fast != NULL)) {
            base_pc = f->fast;
            pc = caller->stage ? caller->saved_fast : caller->saved_fast + 1;
            VM_DISPATCH();
        }
        goto enter_frame;
    }

    VM_CASE(FOP_RET_FAST): {
        const Scalar *v = slots + pc->a;
        if (LIKELY(v->type == SIGNED)) {
            int64_t r = v->i;
            Id dest = frame->dest;
            uint8_t dk = frame->dest_kind;
            Frame *caller = pop_frame(b, frame);
            if (UNLIKELY(caller == stop)) {
                if (out) *out = (Scalar){.type=SIGNED, .i=r};
                b->active_frame = caller;
                return BB_OK;
            }
            frame = caller;
            f = caller->func;
            slots = caller->slots;
            if (LIKELY(dest != ABSENT)) {
                Scalar *dst = slots + dest;
                if (LIKELY(dk <= DEST_I64)) {
                    if (LIKELY(dst->type == SIGNED)) { dst->i = r; }
                    else if (LIKELY(dst->type != BOX)) { *dst = (Scalar){.type=SIGNED, .i=r}; }
                    else slow_store_i64(b, frame, caller->saved_fast, dest, r);
                } else slow_store_i64(b, frame, caller->saved_fast, dest, r);
            }
            if (LIKELY(f->fast != NULL)) {
                base_pc = f->fast;
                pc = caller->stage ? caller->saved_fast : caller->saved_fast + 1;
                VM_DISPATCH();
            }
            goto enter_frame;
        }
        Scalar res = *v;
        if (UNLIKELY(!res.type || res.type >= LIST)) {
            frame->saved_fast = pc; b->active_frame = frame;
            res = bb_read(res);
            if (!res.type) reject(b, "uninitialized local");
        }
        Id dest = frame->dest;
        uint8_t dk = frame->dest_kind;
        Frame *caller = pop_frame(b, frame);
        if (UNLIKELY(caller == stop)) {
            if (out) *out = res;
            b->active_frame = caller;
            return BB_OK;
        }
        frame = caller;
        f = caller->func;
        slots = caller->slots;
        if (LIKELY(dest != ABSENT)) {
            Scalar *dst = slots + dest;
            if (LIKELY(dk == DEST_PLAIN && dst->type != BOX && res.type < LIST)) {
                *dst = res;
            } else {
                b->active_frame = frame;
                assign(b, frame, dest, res);
            }
        }
        if (LIKELY(f->fast != NULL)) {
            base_pc = f->fast;
            pc = caller->stage ? caller->saved_fast : caller->saved_fast + 1;
            VM_DISPATCH();
        }
        goto enter_frame;
    }

    VM_CASE(FOP_RET_NONE_FAST): {
        if (UNLIKELY(frame->dest != ABSENT)) {
            frame->saved_fast = pc;
            b->active_frame = frame;
            reject(b, "missing return value");
        }
        Frame *caller = pop_frame(b, frame);
        if (UNLIKELY(caller == stop)) {
            if (out) *out = (Scalar){0};
            b->active_frame = caller;
            return BB_OK;
        }
        frame = caller;
        f = caller->func;
        slots = caller->slots;
        if (LIKELY(f->fast != NULL)) {
            base_pc = f->fast;
            pc = caller->stage ? caller->saved_fast : caller->saved_fast + 1;
            VM_DISPATCH();
        }
        goto enter_frame;
    }

    VM_CASE(FOP_INDEX_SS): {
        const Scalar *col = slots + pc->b, *idx = slots + pc->c;
        if (LIKELY(col->type == LIST && idx->type == SIGNED && (uint64_t)idx->i < col->length)) {
            const HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64 && pc->flags <= DEST_I64)) {
                STORE_I64(pc->a, pc->flags, ((const int64_t *)o->items)[idx->i]);
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_F64 && (pc->flags == DEST_PLAIN || pc->flags == DEST_F64)) {
                STORE_F64(pc->a, pc->flags, ((const double *)o->items)[idx->i]);
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR) {
                const Scalar *item = o->items + idx->i;
                if (LIKELY(item->type == SIGNED && pc->flags <= DEST_I64)) {
                    STORE_I64(pc->a, pc->flags, item->i);
                    VM_NEXT();
                }
                if (LIKELY(item->type < LIST && pc->flags == DEST_PLAIN && slots[pc->a].type != BOX)) {
                    slots[pc->a] = *item;
                    VM_NEXT();
                }
            }
        } else if (col->type == STRING && idx->type == SIGNED && (uint64_t)idx->i < col->length &&
                   pc->flags == DEST_PLAIN && slots[pc->a].type != BOX) {
            const unsigned char *p = col->owned ? (const unsigned char *)col->object->items : col->text;
            Scalar *dst = slots + pc->a;
            dst->type = STRING;
            dst->length = 1;
            dst->readonly = 0;
            dst->owned = 0;
            dst->text = bb_byte_table + p[idx->i];
            VM_NEXT();
        }
        slow_index_ss(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_INDEX_SI): {
        const Scalar *col = slots + pc->b;
        int64_t idx = pc->aux.imm;
        if (LIKELY(col->type == LIST && (uint64_t)idx < col->length)) {
            const HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64 && pc->flags <= DEST_I64)) {
                STORE_I64(pc->a, pc->flags, ((const int64_t *)o->items)[idx]);
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_F64 && (pc->flags == DEST_PLAIN || pc->flags == DEST_F64)) {
                STORE_F64(pc->a, pc->flags, ((const double *)o->items)[idx]);
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR) {
                const Scalar *item = o->items + idx;
                if (LIKELY(item->type == SIGNED && pc->flags <= DEST_I64)) {
                    STORE_I64(pc->a, pc->flags, item->i);
                    VM_NEXT();
                }
                if (LIKELY(item->type < LIST && pc->flags == DEST_PLAIN && slots[pc->a].type != BOX)) {
                    slots[pc->a] = *item;
                    VM_NEXT();
                }
            }
        }
        slow_index_si(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_PUT_SS): {
        Scalar *col = slots + pc->a;
        const Scalar *idx = slots + pc->b, *val = slots + pc->c;
        if (LIKELY(col->type == LIST && col->object->refs == 1 &&
                   idx->type == SIGNED && (uint64_t)idx->i < col->length)) {
            HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64 && val->type == SIGNED)) {
                ((int64_t *)o->items)[idx->i] = val->i;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_F64 && val->type == FLOATING) {
                ((double *)o->items)[idx->i] = val->real;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR && val->type != 0 && val->type < LIST) {
                o->items[idx->i] = *val;
                VM_NEXT();
            }
        }
        MAYBE_GC();
        frame->saved_fast = pc; b->active_frame = frame;
        bool done = false;
        exec_decoded(b, frame, globals, stop, out, f->ins + pc->aux.u.u0, pc->aux.u.u0, &done);
        VM_NEXT();
    }

    VM_CASE(FOP_PUT_SI): {
        Scalar *col = slots + pc->a;
        const Scalar *idx = slots + pc->b;
        if (LIKELY(col->type == LIST && col->object->refs == 1 &&
                   idx->type == SIGNED && (uint64_t)idx->i < col->length)) {
            HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64)) {
                ((int64_t *)o->items)[idx->i] = pc->aux.imm;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR) {
                o->items[idx->i] = (Scalar){.type=SIGNED, .i=pc->aux.imm};
                VM_NEXT();
            }
        }
        slow_put_si(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_APPEND_S): {
        Scalar *col = slots + pc->a;
        const Scalar *val = slots + pc->b;
        if (LIKELY(col->type == LIST && col->object->refs == 1)) {
            HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64 && val->type == SIGNED && col->length < o->cap)) {
                ((int64_t *)o->items)[col->length++] = val->i;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_F64 && val->type == FLOATING && col->length < o->cap) {
                ((double *)o->items)[col->length++] = val->real;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR && col->length < o->count && val->type != 0 && val->type < LIST) {
                o->items[col->length++] = *val;
                VM_NEXT();
            }
        }
        MAYBE_GC();
        frame->saved_fast = pc; b->active_frame = frame;
        bool done = false;
        exec_decoded(b, frame, globals, stop, out, f->ins + pc->aux.u.u0, pc->aux.u.u0, &done);
        VM_NEXT();
    }

    VM_CASE(FOP_APPEND_I): {
        Scalar *col = slots + pc->a;
        if (LIKELY(col->type == LIST && col->object->refs == 1)) {
            HeapObject *o = col->object;
            if (LIKELY(o->elem_kind == ELEM_I64 && col->length < o->cap)) {
                ((int64_t *)o->items)[col->length++] = pc->aux.imm;
                VM_NEXT();
            }
            if (o->elem_kind == ELEM_SCALAR && col->length < o->count) {
                o->items[col->length++] = (Scalar){.type=SIGNED, .i=pc->aux.imm};
                VM_NEXT();
            }
        }
        slow_append_i(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_LIST_FAST): {
        MAYBE_GC();
        Id cnt = pc->c;
        const Scalar *src = slots + pc->b;
        Scalar *dst = slots + pc->a;
        if (LIKELY(dst->type != BOX)) {
            if (cnt == 0) {
                frame->saved_fast = pc; b->active_frame = frame;
                HeapObject *o = alloc_small_fast(b, 0);
                o->elem_kind = ELEM_EMPTY;
                o->refs = 1;
                *dst = (Scalar){.type=LIST, .length=0, .owned=1, .object=o};
                VM_NEXT();
            }
            bool all_i64 = true, all_f64 = true, all_prim = true;
            for (Id i = 0; i < cnt; i++) {
                Id t = src[i].type;
                if (t != SIGNED) all_i64 = false;
                if (t != FLOATING) all_f64 = false;
                if (UNLIKELY(!t || t >= LIST)) { all_prim = false; break; }
            }
            if (LIKELY(all_i64)) {
                frame->saved_fast = pc; b->active_frame = frame;
                HeapObject *o = alloc_bytes_fast(b, (size_t)cnt * sizeof(int64_t));
                o->elem_kind = ELEM_I64;
                o->cap = (Id)((o->bytes - sizeof(HeapObject)) / sizeof(int64_t));
                o->refs = 1;
                int64_t *items = (int64_t *)o->items;
                for (Id i = 0; i < cnt; i++) items[i] = src[i].i;
                *dst = (Scalar){.type=LIST, .length=cnt, .owned=1, .object=o};
                VM_NEXT();
            }
            if (all_f64) {
                frame->saved_fast = pc; b->active_frame = frame;
                HeapObject *o = alloc_bytes_fast(b, (size_t)cnt * sizeof(double));
                o->elem_kind = ELEM_F64;
                o->cap = (Id)((o->bytes - sizeof(HeapObject)) / sizeof(double));
                o->refs = 1;
                double *items = (double *)o->items;
                for (Id i = 0; i < cnt; i++) items[i] = src[i].real;
                *dst = (Scalar){.type=LIST, .length=cnt, .owned=1, .object=o};
                VM_NEXT();
            }
            if (LIKELY(all_prim)) {
                frame->saved_fast = pc; b->active_frame = frame;
                HeapObject *o = alloc_small_fast(b, cnt);
                for (Id i = 0; i < cnt; i++) o->items[i] = src[i];
                o->refs = 1;
                *dst = (Scalar){.type=LIST, .length=cnt, .owned=1, .object=o};
                VM_NEXT();
            }
        }
        frame->saved_fast = pc; b->active_frame = frame;
        bool done = false;
        exec_decoded(b, frame, globals, stop, out, f->ins + pc->aux.u.u0, pc->aux.u.u0, &done);
        VM_NEXT();
    }

    VM_CASE(FOP_LEN_S): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == LIST || x->type == STRING || x->type == BYTES)) {
            STORE_I64(pc->a, pc->flags, (int64_t)x->length);
            VM_NEXT();
        }
        if (x->type == DICT) {
            STORE_I64(pc->a, pc->flags, (int64_t)(x->length / 2));
            VM_NEXT();
        }
        slow_len(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_SNAPSHOT_SELF): {
        const Scalar *x = slots + pc->a;
        if (LIKELY(x->type == LIST || x->type == BYTES)) VM_NEXT();
        frame->saved_fast = pc; b->active_frame = frame;
        bool done = false;
        exec_decoded(b, frame, globals, stop, out, f->ins + pc->aux.u.u0, pc->aux.u.u0, &done);
        VM_NEXT();
    }

    VM_CASE(FOP_CAST_F64): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == SIGNED)) {
            STORE_F64(pc->a, pc->flags, (double)x->i);
            VM_NEXT();
        }
        if (LIKELY(x->type == FLOATING)) {
            STORE_F64(pc->a, pc->flags, x->real);
            VM_NEXT();
        }
        slow_cast(b, frame, pc, FLOATING);
        VM_NEXT();
    }

    VM_CASE(FOP_CAST_I64): {
        const Scalar *x = slots + pc->b;
        if (LIKELY(x->type == STRING && x->length == 1)) {
            const unsigned char *p = LIKELY(!x->owned) ? x->text : (const unsigned char *)x->object->items;
            unsigned c = (unsigned)(p[0] - '0');
            if (LIKELY(c <= 9)) {
                STORE_I64(pc->a, pc->flags, (int64_t)c);
                VM_NEXT();
            }
        } else if (LIKELY(x->type == SIGNED)) {
            STORE_I64(pc->a, pc->flags, x->i);
            VM_NEXT();
        } else if (x->type == FLOATING && x->real >= -0x1p63 && x->real < 0x1p63) {
            STORE_I64(pc->a, pc->flags, (int64_t)x->real);
            VM_NEXT();
        }
        slow_cast(b, frame, pc, SIGNED);
        VM_NEXT();
    }

    VM_CASE(FOP_CLASS): {
        Scalar *dst = slots + pc->a;
        if (LIKELY(dst->type != BOX)) {
            *dst = (Scalar){.type=CLASS, .length=pc->aux.u.u0};
            VM_NEXT();
        }
        frame->saved_fast = pc; b->active_frame = frame;
        bb_store(b, dst, f->slot[pc->a], (Scalar){.type=CLASS, .length=pc->aux.u.u0});
        VM_NEXT();
    }

    VM_CASE(FOP_NEW_FAST): {
        MAYBE_GC();
        const Scalar *cls_val = slots + pc->b;
        Scalar *dst = slots + pc->a;
        if (LIKELY(!frame->stage && cls_val->type == CLASS && dst->type != BOX)) {
            Class *c = b->class + cls_val->length;
            Id cnt = pc->flags;
            if (LIKELY(c->inline_init && cnt == c->init_arity)) {
                const Scalar *args = slots + pc->c;
                bool all_prim = true;
                for (Id i = 0; i < cnt; i++) {
                    Id t = args[i].type;
                    if (UNLIKELY(!t || t >= LIST)) { all_prim = false; break; }
                }
                if (LIKELY(all_prim)) {
                    frame->saved_fast = pc; b->active_frame = frame;
                    HeapObject *o = alloc_small_fast(b, c->fields);
                    for (Id fi = 0; fi < c->fields; fi++)
                        o->items[fi] = args[c->init_map[fi]];
                    *dst = (Scalar){.type=c->type, .owned=1, .object=o};
                    VM_NEXT();
                }
            }
        }
        frame->saved_fast = pc; b->active_frame = frame;
        bool done = false;
        Frame *next = exec_decoded(b, frame, globals, stop, out, f->ins + pc->aux.u.u0, pc->aux.u.u0, &done);
        if (done) { b->active_frame = next; return BB_OK; }
        if (next != frame) { frame = next; goto enter_frame; }
        VM_NEXT();
    }

    VM_CASE(FOP_SRA_NEW): {
        const Class *c = b->class + pc->c;
        const Scalar *args = slots + pc->b;
        Scalar *dst = slots + pc->a;
        Id nf = c->fields;
        bool all_prim = true;
        for (Id fi = 0; fi < nf; fi++) {
            const Scalar *a = args + c->init_map[fi];
            if (UNLIKELY(!a->type || a->type >= LIST)) { all_prim = false; break; }
            dst[fi] = *a;
        }
        if (LIKELY(all_prim)) VM_NEXT();
        slow_sra_new(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_SRA_LIST): {
        Id cnt = pc->c;
        const Scalar *args = slots + pc->b;
        Scalar *dst = slots + pc->a;
        bool all_prim = true;
        for (Id i = 0; i < cnt; i++) {
            Id t = args[i].type;
            if (UNLIKELY(!t || t >= LIST)) { all_prim = false; break; }
            dst[i] = args[i];
        }
        if (LIKELY(all_prim)) VM_NEXT();
        slow_sra_list(b, frame, globals, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_GET_IC): {
        const Scalar *obj = slots + pc->b;
        const FieldIC *ic = f->ics + pc->c;
        if (LIKELY(obj->type == ic->type && obj->type >= 256)) {
            const Scalar *val = obj->object->items + ic->field_idx;
            if (LIKELY(val->type == SIGNED && slots[pc->a].type != BOX)) {
                STORE_I64(pc->a, DEST_PLAIN, val->i);
                VM_NEXT();
            }
            if (LIKELY(val->type != 0 && val->type < LIST && slots[pc->a].type != BOX)) {
                slots[pc->a] = *val;
                VM_NEXT();
            }
        }
        slow_get_ic(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_SET_IC): {
        const Scalar *obj = slots + pc->a;
        const Scalar *val = slots + pc->b;
        const FieldIC *ic = f->ics + pc->c;
        if (LIKELY(obj->type == ic->type && obj->type >= 256 && !obj->readonly &&
                   ic->allow_fast && val->type != 0 && val->type < LIST)) {
            obj->object->items[ic->field_idx] = *val;
            VM_NEXT();
        }
        slow_set_ic(b, frame, pc);
        VM_NEXT();
    }

    VM_CASE(FOP_FALLBACK): {
        MAYBE_GC();
        frame->saved_fast = pc; b->active_frame = frame;
        Id j = pc->aux.u.u0;
        const DecodedIns *in = f->ins + j;
        bool done = false;
        Frame *next = exec_decoded(b, frame, globals, stop, out, in, j, &done);
        if (done) {
            b->active_frame = next;
            return BB_OK;
        }
        if (next != frame) {
            frame = next;
            if (!frame || frame == stop) {
                b->active_frame = frame;
                return out ? BB_THROW : BB_OK;
            }
            f = frame->func;
            slots = frame->slots;
            if (LIKELY(f->fast != NULL)) {
                base_pc = f->fast;
                if (in->op == BB_OP_RET || in->op == BB_OP_RET_NONE || in->op == BB_OP_RET_REF)
                    pc = frame->stage ? frame->saved_fast : frame->saved_fast + 1;
                else
                    pc = frame->saved_fast ? frame->saved_fast : base_pc;
                VM_DISPATCH();
            }
            goto enter_frame;
        }
        if (frame->saved_fast != pc) {
            pc = frame->saved_fast;
            VM_DISPATCH();
        }
        VM_NEXT();
    }

#if !USE_THREADED
    default: break;
    }
    return BB_OK;
#endif
}
#if USE_THREADED
#pragma GCC diagnostic pop
#endif

// Only explicit data failures use this path. Verification, type errors,
// resource limits and panic still call reject(), including in a try block.
_Noreturn void bb_raise(BBImage *b, const char *name, const char *message) {
    if (!b->recovery || !b->active_frame) reject(b, message);
    b->fault_type = bb_error_type(b, name, true);
    if (!b->fault_type) reject(b, "cannot register runtime error");
    snprintf(b->fault_message, sizeof b->fault_message, "%s", message);
    longjmp(*b->recovery, 1);
}

// One boundary per entry into the interpreter, not per instruction or
// BlueBird call. Dispatch stores the failing frame and PC before slow paths.
static BBStatus run_frames(BBImage *b, Frame *frame, Scalar *globals, Frame *stop, Scalar *out) {
    if (!(b->features & BB_FEATURE_RECOVERY))
        return dispatch_frames(b, frame, globals, stop, out);
    jmp_buf trap;
    jmp_buf *previous = b->recovery;
    b->recovery = &trap;
    Frame *next;
    if (setjmp(trap)) {
        size_t length = strlen(b->fault_message);
        Scalar error = {.type=b->fault_type, .length=length, .owned=1,
                        .object=bb_object(b, 0, length)};
        memcpy(error.object->items, b->fault_message, length);
        next = propagate(b, b->active_frame, error, stop, out);
        // The handler slot now roots the error. A native callback's outgoing
        // exception is rooted by the extension instead, after we return.
        if (next && (b->stress || b->live >= b->threshold))
            bb_collect(b, next, globals);
    } else {
        next = frame;
    }
    BBStatus status = dispatch_frames(b, next, globals, stop, out);
    b->recovery = previous;
    return status;
}

BBStatus bb_callback(BBImage *b, Frame *caller, Scalar *globals, Id target,
                     const Scalar *args, Id count, bool capture, Scalar *out) {
    if (b->trace_depth >= MAX_DEPTH) reject(b, "call stack overflow");
    if (target < b->functions) {
        Function *fn = b->fn + target;
        if (count != fn->arity) reject(b, "wrong argument count");
        if (capture && fn->result == NONE) reject(b, "capture of none");
        Frame *child = push_args(b, caller, target, ABSENT, args);
        child->depth = b->trace_depth + 1;
        return run_frames(b, child, globals, caller, out);
    }
    Id id = target - b->functions;
    if (id >= b->externals) reject(b, "invalid native target");
    External e = b->external[id];
    if (capture && e.signature->result == NONE) reject(b, "capture of none");
    b->trace[b->trace_depth++] = (TraceSite){ABSENT, 0, id + 1};
    BBStatus status = bb_native_call(b, e.module->name, e.name, args, count, out, caller, globals);
    if (status == BB_THROW) *out = save_trace(b, *out);
    return status;
}

static void run_entry(BBImage *b) {
    const char *trace = getenv("BLUEBIRD_GC_STATS");
    b->trace_gc = trace && !strcmp(trace, "1");
    b->threshold = 65536;
    b->stress = getenv("BBVM_GC_STRESS") != NULL;
    Scalar *globals = allocate(b, b->globals, sizeof(Scalar));
    Frame *frame = push(b, NULL, b->entry, ABSENT, 0);
    run_frames(b, frame, globals, NULL, NULL);
}

bool bb_execute(BBImage *b, char *error, size_t capacity) {
    Block *mark = b->blocks;
    b->error = error;
    b->capacity = capacity;
    b->trace_depth = 0;
    b->active_frame = NULL;
    b->offset_delta = 0;
    b->no_jit = getenv("BBVM_NO_JIT") != NULL;
    bool success;
    if (setjmp(b->failure)) success = false;
    else {
        bb_link_native(b);
        run_entry(b);
        b->trace_depth = 0;
        success = true;
    }
    b->active_frame = NULL;
    b->offset_delta = 0;
    b->recovery = NULL;
#ifndef BB_VM_SANITIZED
    if (success && b->cli_fast_exit && !b->has_finalizers &&
        !b->native && !b->trace_gc && !b->stress) {
        b->current = ABSENT;
        b->error = NULL;
        return true;
    }
#endif
    bb_collect(b, NULL, NULL);
    bb_free_frames(b);
    release_until(b, mark);
    b->current = ABSENT;
    b->error = NULL;
    return success;
}

bool bb_execute_source(BBImage *b, BBSource *context, char *error, size_t capacity) {
    b->source = context;
    bool ok = bb_execute(b, error, capacity);
    b->source = NULL;
    return ok;
}
