#include "core/display.h"
#include "extensions/runtime.h"
#include "vm/slots.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static void location(BBImage *b, Id fn, Id pc) {
    b->current = fn;
    b->offset = b->sections[6].pos + b->fn[fn].start + pc;
}

static Frame *push_args(BBImage *b, Frame *caller, Id fn, Id dest, const Scalar *args) {
    if (caller && caller->depth >= MAX_DEPTH) reject(b, "call stack overflow");
    Function *f = b->fn + fn;
    Block *mark = b->blocks;
    Frame *frame = allocate(b, 1, sizeof(Frame) + f->slots * sizeof(Scalar));
    frame->mark = mark;
    frame->caller = caller;
    frame->fn = fn;
    frame->dest = dest;
    frame->depth = caller ? caller->depth + 1 : 1;
    for (Id i = 0; i < f->arity; i++) {
        if (b->source) {
            b->source->declaration = true;
            b->source->function = fn;
            b->source->parameter = i+1;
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
    return push_args(b, caller, fn, dest, caller ? caller->slots+base : NULL);
}

static Frame *pop(BBImage *b, Frame *frame) {
    Frame *caller = frame->caller;
    release_until(b, frame->mark);
    if (caller) location(b, caller->fn, caller->site);
    return caller;
}

static void assign(BBImage *b, Frame *frame, Id dest, Scalar value) {
    if (dest == ABSENT) return;
    if (!value.type) reject(b, "missing return value");
    bb_store_fast(b, frame->slots + dest, b->fn[frame->fn].slot[dest], value);
}

static Scalar source(BBImage *b, Frame *frame, Scalar *globals, Id mode, Id x, Id offset) {
    if (mode == 2) return bb_constant(b, x);
    if (mode == 3) return (Scalar){.type=SIGNED,
        .i=x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296)};
    Scalar v = bb_read(mode ? globals[x] : frame->slots[x]);
    if (!v.type) {
        b->offset += offset;
        reject(b, mode ? "uninitialized global" : "uninitialized local");
    }
    return v;
}

static _Noreturn void report(BBImage *b, const char *kind, Scalar value) {
    char msg[1024], detail[900];
    display_fragment(detail, sizeof detail, value.text, value.length);
    snprintf(msg, sizeof msg, "%s: %s", kind, detail);
    if (value.type >= 256) {
        Scalar name = bb_error_name(b, value.type);
        size_t used = strlen(msg);
        snprintf(msg+used, sizeof msg-used, " (%.*s)", (int)name.length, (const char *)name.text);
    }
    else {
        size_t used = strlen(msg);
        snprintf(msg+used, sizeof msg-used, " (Error)");
    }
    reject(b, msg);
}

static Scalar save_trace(BBImage *b, Scalar error) {
    if (!error.object || !error.object->trace_depth) {
        size_t bytes = b->trace_depth * sizeof(TraceSite);
        HeapObject *saved = bb_object(b, 1, bytes);
        saved->items[0] = error;
        saved->trace_depth = b->trace_depth;
        memcpy(saved->items+1, b->trace, bytes);
        error.object = saved;
    }
    return error;
}

// A callback must hand the error back to C before any suspended handler runs.
static Frame *propagate(BBImage *b, Frame *frame, Scalar error, Frame *stop, Scalar *out) {
    Id origin = frame->fn, pc = frame->site;
    while (frame != stop) {
        for (Id i = 0; i < b->handlers; i++) {
            Handler *h = b->handler + i;
            if (h->fn != frame->fn || frame->site < h->start || frame->site >= h->end)
                continue;
            if (h->type != 18 && h->type != error.type) continue;
            error = save_trace(b, error);
            // Each handler entry introduces a new binding. A previous
            // caught error may still be reachable through an escaped cell.
            bb_slot_set(frame->slots + h->dest, error);
            frame->pending = (Scalar){0};
            frame->stage = 0;
            frame->ip = h->target_ip;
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
    if (error.object && error.object->trace_depth) {
        b->trace_depth = error.object->trace_depth;
        memcpy(b->trace, error.object->items+1, b->trace_depth * sizeof(TraceSite));
        Id source_depth = b->trace_depth;
        while (source_depth > 1 && b->trace[source_depth-1].fn == ABSENT) source_depth--;
        TraceSite site = b->trace[source_depth-1];
        origin = site.fn;
        pc = site.pc;
    }
    location(b, origin, pc);
    report(b, "uncaught throw", error);
}

static Scalar *base_slot(BBImage *b, Scalar self, Id id) {
    Class c = b->class[b->named[self.type-256].owner];
    for (Id i = 0; i < c.count; i++)
        if (c.bases[i] == id) return self.object->items + c.fields + i;
    reject(b, "unknown base");
}

static Frame *dispatch(BBImage *b, Frame *caller, Scalar self, Id fn, Id dest, Id base, Id count) {
    Function method = b->fn[fn];
    if (count != method.arity) reject(b, "wrong argument count");
    if (method.result == NONE && dest != ABSENT) reject(b, "capture of none");
    Frame *frame = push(b, caller, fn, dest, base);
    if (method.flags & 1) bb_slot_set(frame->slots + method.arity, self);
    return frame;
}

/* Resume the same instruction after each initializer. Only publish the
   result after both stages and all required base constructors succeed. */
static Frame *construct(BBImage *b, Frame *frame, Id id, Id dest, Scalar *parent,
                        Id base, Id count, Id ip) {
    Class c = b->class[id];
    if (!frame->stage) {
        if (parent && parent->type) reject(b, "base already initialized");
        bb_slot_set(&frame->pending, (Scalar){.type=c.type, .object=bb_object(b, c.fields+c.count, 0)});
    }
    while (frame->stage < 2) {
        bool init = frame->stage++ == 1;
        Id fn = bb_method(b, &frame->pending, 0, init ? 4 : 8);
        if (fn == ABSENT) {
            if (init && count) reject(b, "wrong argument count");
            continue;
        }
        if (init) bb_access(b, id, b->fn[fn].flags);
        frame->ip = ip;
        return dispatch(b, frame, frame->pending, fn, ABSENT, base, init ? count : 0);
    }
    for (Id i = 0; i < c.count; i++) {
        if (frame->pending.object->items[c.fields+i].type) continue;
        if (b->source) {
            Id init = bb_method(b, &frame->pending, 0, 4);
            if (init != ABSENT) {
                b->source->function = init;
                b->source->parameter = 0;
                b->source->declaration = true;
            }
        }
        reject(b, "base not initialized");
    }
    if (parent) bb_slot_set(parent, frame->pending);
    else assign(b, frame, dest, frame->pending);
    frame->pending = (Scalar){0};
    frame->stage = 0;
    return frame;
}

static BBStatus run_frames(BBImage *b, Frame *frame, Scalar *globals, Frame *stop, Scalar *out) {
    while (frame) {
        if (b->stress || b->live >= b->threshold) bb_collect(b, frame, globals);
        Function *f = &b->fn[frame->fn];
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
        frame->site = in->pc;
        b->trace_depth = frame->depth;
        b->trace[frame->depth-1] = (TraceSite){frame->fn, frame->site, 0};
        location(b, frame->fn, frame->site);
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
                b->offset += in->link_offset;
                reject(b, "uninitialized binding");
            }
        }
        Scalar x = {0}, y = {0};
        if (in->nsrc) {
            Id mode = in->src_mode[0], operand = in->src[0];
            x = source(b, frame, globals, mode, operand, in->src_offset[0]);
            if (op == 0xb3) {
                b->offset += in->src_offset[0];
                x = bb_prepare_argument(b, mode ? globals[operand] : frame->slots[operand], x);
                b->offset -= in->src_offset[0];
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
            if (op == 1 && dest != ABSENT)
                reject(b, "missing return value");
            frame = pop(b, frame);
            if (out && frame == stop) {
                *out = x;
                return BB_OK;
            }
            if (frame) assign(b, frame, dest, x);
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
            if (cond.i == (op == 0x41)) {
                frame->ip = in->jump;
            }
            break;
        }
        case 0xb0:
            assign(b, frame, d, (Scalar){.type=CALLABLE, .length=fields[2] + (fields[1] ? b->functions : 0)});
            break;
        case 0xb2:
        case 0xb1:
            if (op == 0xb2 || (x.type == CALLABLE && x.length >= b->functions)) {
                Id id = op == 0xb2 ? fields[1] : x.length-b->functions;
                External e = b->external[id];
                if (frame->depth >= MAX_DEPTH) reject(b, "call stack overflow");
                b->trace[b->trace_depth++] = (TraceSite){ABSENT, 0, id+1};
                if (d != ABSENT && e.signature->result == NONE) reject(b, "capture of none");
                Scalar result;
                BBStatus status = bb_native_call(b, e.module->name, e.name,
                    frame->slots+fields[2], count, &result, frame, globals);
                if (status == BB_PANIC) {
                    // A nested call already recorded its diagnostic. Keep the
                    // full native chain in the trace, not in a fixed-size buffer.
                    if (b->native_trap) reject(b, bb_native_error(b));
                    char msg[512];
                    snprintf(msg, sizeof msg, "%s.%s: %.240s", e.module->name, e.name, bb_native_error(b));
                    reject(b, msg);
                }
                if (status == BB_THROW) frame = propagate(b, frame, result, stop, out);
                else assign(b, frame, d, result);
                break;
            }
            // Dynamically bound class aliases retain constructor behavior.
            if (frame->stage || x.type == CLASS) {
                Id id = frame->stage ? b->named[frame->pending.type-256].owner : x.length;
                frame = construct(b, frame, id, d, NULL, fields[2], count, cur_ip);
                break;
            }
            if (x.type != CALLABLE) reject(b, "expected callable");
            if (count != b->fn[x.length].arity) reject(b, "wrong argument count");
            if (d != ABSENT && b->fn[x.length].result == NONE) reject(b, "capture of none");
            frame = push(b, frame, x.length, d, fields[2]);
            break;
        case 0x50: frame = push(b, frame, fields[1], d, fields[2]); break;
        case 0x51: case 0x65: {
            if (op == 0x65) {
                Scalar self = frame->slots[f->arity];
                target = *base_slot(b, self, fields[1]);
                target.readonly |= self.readonly;
                if (!target.type) reject(b, "base not initialized");
            }
            if (target.type == FILE_HANDLE) {
                Scalar result = bb_file_method(b, target, fields[2], frame->slots + fields[3], count);
                if (is_error(b, result.type)) frame = propagate(b, frame, result, stop, out);
                else assign(b, frame, d, result);
                break;
            }
            Id fn = bb_method(b, &target, fields[2], 0);
            frame = dispatch(b, frame, target, fn, d, fields[3], count);
            break;
        }
        case 0x60: assign(b, frame, d, (Scalar){.type=CLASS,.length=fields[1]}); break;
        case 0x61: {
            if (!frame->stage && x.type != CLASS) reject(b, "expected class");
            Id id = frame->stage ? b->named[frame->pending.type-256].owner : x.length;
            frame = construct(b, frame, id, d, NULL, fields[2], count, cur_ip);
            break;
        }
        case 0x62: assign(b, frame, d, bb_field(b, x, fields[2], NULL)); break;
        case 0x63: bb_field(b, target, fields[1], &x); break;
        case 0x64: {
            Scalar *base = base_slot(b, frame->slots[f->arity], d);
            frame = construct(b, frame, d, ABSENT, base, fields[1], count, cur_ip);
            break;
        }
        case 0x66:
            // The verifier requires a fresh temporary. Ordinary assignment
            // would clone the receiver and lose both mutations and permissions.
            bb_slot_set(frame->slots + d, bb_field(b, target, fields[2], NULL));
            break;
        case 0x67:
            // Capture the resolved instance (including inherited permissions)
            // before an argument can replace its binding.
            if (target.type != CLASS && target.type != FILE_HANDLE && !bb_instance(b, target.type))
                reject(b, "expected instance");
            bb_slot_set(frame->slots + d, target);
            break;
        case 0x70: case 0x71:
            assign(b, frame, d, bb_collection(b, op, frame->slots+fields[1], count, x, y, x));
            break;
        case 0x72: case 0x75: case 0x76: case 0x77:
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
            if (op == 0x92) report(b, "panic", x);
            frame = propagate(b, frame, x, stop, out);
            break;
        case 0xc4: {
            Scalar result = bb_open_file(b, frame, globals, fields[1], x, y);
            if (is_error(b, result.type)) frame = propagate(b, frame, result, stop, out);
            else assign(b, frame, d, result);
            break;
        }
        case 0xc1: case 0xc2: case 0xc3: {
            Scalar result = bb_file_op(b, frame, globals, op, x, y);
            if (is_error(b, result.type)) frame = propagate(b, frame, result, stop, out);
            else assign(b, frame, d, result);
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
    }
    return out ? BB_THROW : BB_OK;
}

BBStatus bb_callback(BBImage *b, Frame *caller, Scalar *globals, Id target,
                     const Scalar *args, Id count, bool capture, Scalar *out) {
    if (b->trace_depth >= MAX_DEPTH) reject(b, "call stack overflow");
    if (target < b->functions) {
        Function *fn = b->fn+target;
        if (count != fn->arity) reject(b, "wrong argument count");
        if (capture && fn->result == NONE) reject(b, "capture of none");
        Frame *child = push_args(b, caller, target, ABSENT, args);
        child->depth = b->trace_depth + 1;
        return run_frames(b, child, globals, caller, out);
    }
    Id id = target-b->functions;
    if (id >= b->externals) reject(b, "invalid native target");
    External e = b->external[id];
    if (capture && e.signature->result == NONE) reject(b, "capture of none");
    b->trace[b->trace_depth++] = (TraceSite){ABSENT, 0, id+1};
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
    bool success;
    if (setjmp(b->failure)) success = false;
    else {
        bb_link_native(b);
        run_entry(b);
        b->trace_depth = 0;
        success = true;
    }
    bb_collect(b, NULL, NULL);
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
