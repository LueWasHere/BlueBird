#include "vm/slots.h"
#include <stdio.h>
#include <string.h>

enum { MAX_DEPTH = 4096 };
typedef struct Frame {
    struct Frame *caller;
    Block *mark;
    Id fn, pc, site, dest, depth;
    Scalar slots[];
} Frame;

bool bb_supported(Id op) {
    return op <= 2 || (op >= 0x10 && op <= 0x12) || (op >= 0x20 && op <= 0x26) ||
           (op >= 0x30 && op <= 0x36) || (op >= 0x40 && op <= 0x42) ||
           op == 0x50 || (op >= 0x90 && op <= 0x92) || op == 0xc0;
}

static void location(BBImage *b, Id fn, Id pc) {
    b->current = fn;
    b->offset = b->sections[6].pos + b->fn[fn].start + pc;
}

static Frame *push(BBImage *b, Frame *caller, Id fn, Id dest, Id base) {
    if (caller && caller->depth >= MAX_DEPTH) reject(b, "call depth exceeded");
    Function *f = b->fn + fn;
    Block *mark = b->blocks;
    Frame *frame = allocate(b, 1, sizeof(Frame) + f->slots * sizeof(Scalar));
    frame->mark = mark;
    frame->caller = caller;
    frame->fn = fn;
    frame->dest = dest;
    frame->depth = caller ? caller->depth + 1 : 1;
    for (Id i = 0; i < f->arity; i++)
        frame->slots[i] = bb_constrain(b, f->slot[i].type, caller->slots[base + i]);
    return frame;
}

static Frame *pop(BBImage *b, Frame *frame) {
    Frame *caller = frame->caller;
    release_until(b, frame->mark);
    if (caller) location(b, caller->fn, caller->site);
    return caller;
}

static void store(BBImage *b, Scalar *dst, Binding binding, Scalar value) {
    if (dst->type && binding.flags) reject(b, "immutable binding");
    *dst = bb_constrain(b, binding.type, value);
}

static void assign(BBImage *b, Frame *frame, Id dest, Scalar value) {
    if (dest == ABSENT) return;
    if (!value.type) reject(b, "missing result");
    store(b, frame->slots + dest, b->fn[frame->fn].slot[dest], value);
}

static Scalar source(BBImage *b, Frame *frame, Scalar *globals, Id mode, Id x) {
    if (mode == 2) return bb_constant(b, x);
    if (mode == 3) return (Scalar){.type=SIGNED,
        .i=x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296)};
    Scalar v = mode ? globals[x] : frame->slots[x];
    if (!v.type) reject(b, mode ? "uninitialized global" : "uninitialized local");
    return v;
}

static _Noreturn void report(BBImage *b, const char *kind, Scalar value) {
    char msg[192];
    snprintf(msg, sizeof msg, "%s: %.*s", kind, (int)value.length, (const char *)value.text);
    reject(b, msg);
}

static Frame *propagate(BBImage *b, Frame *frame, Scalar error) {
    Id origin = frame->fn, pc = frame->site;
    while (frame) {
        for (Id i = 0; i < b->handlers; i++) {
            Handler *h = b->handler + i;
            if (h->fn != frame->fn || frame->site < h->start || frame->site >= h->end)
                continue;
            if (h->type != 18 && h->type != error.type) continue;
            assign(b, frame, h->dest, error);
            frame->pc = h->target;
            return frame;
        }
        Id effect = b->fn[frame->fn].effect;
        if (effect && effect != 18 && effect != error.type) reject(b, "error contract violation");
        frame = pop(b, frame);
    }
    location(b, origin, pc);
    report(b, "uncaught error", error);
}

static void run_frames(BBImage *b) {
    if (b->unsupported_fn != ABSENT) {
        location(b, b->unsupported_fn, b->unsupported_pc);
        reject(b, "opcode not implemented by this runner");
    }
    Scalar *globals = allocate(b, b->globals, sizeof(Scalar));
    Frame *frame = push(b, NULL, b->entry, ABSENT, 0);
    while (frame) {
        Function *f = &b->fn[frame->fn];
        size_t start = b->sections[6].pos + f->start;
        frame->site = frame->pc;
        location(b, frame->fn, frame->site);
        Reader r = {start + frame->pc, start + f->length};
        Id op = read_le(b, &r, 1);
        Id modes = read_le(b, &r, 1);
        Id fields[4] = {0}, count = 0, n = 0;
        Scalar operands[2] = {0};
        const char *layout = bb_layout[op];
        for (Id i = 0; layout[i]; i++) {
            char kind = layout[i];
            Id x = fields[i] = read_le(b, &r, kind == 'V' ? 2 : 4);
            if (kind == 'A') count = read_le(b, &r, 2);
            if (kind == 'S') operands[n++] = source(b, frame, globals, modes & 3, x);
            if (strchr("DQS", kind)) modes >>= 2;
        }
        frame->pc = r.pos - start;
        location(b, frame->fn, frame->site);
        Id d = fields[0];
        Scalar x = operands[0], y = operands[1];
        switch (op) {
        case 0: break;
        case 1: case 2: {
            Id dest = frame->dest;
            if (op == 2) x = bb_constrain(b, f->result, x);
            frame = pop(b, frame);
            if (frame) assign(b, frame, dest, x);
            break;
        }
        case 0x10: frame->slots[d] = (Scalar){0}; break;
        case 0x11: assign(b, frame, d, x); break;
        case 0x12: store(b, globals + d, b->global[d], x); break;
        case 0x40: frame->pc = d; break;
        case 0x41: case 0x42:
            if (bb_constrain(b, BOOLEAN, x).i == (op == 0x41)) frame->pc = fields[1];
            break;
        case 0x50: frame = push(b, frame, fields[1], d, fields[2]); break;
        case 0x90:
            x = bb_constrain(b, STRING, x);
            x.type = fields[1];
            assign(b, frame, d, x);
            break;
        case 0x91: case 0x92:
            if (x.type == STRING) x.type = 18;
            if (!is_error(b, x.type)) reject(b, "expected error or message");
            if (op == 0x92) report(b, "panic", x);
            frame = propagate(b, frame, x);
            break;
        case 0xc0:
            for (Id i = 0; i < count; i++) {
                if (i) putchar(' ');
                bb_print(b, frame->slots[fields[1] + i]);
            }
            putchar('\n');
            break;
        default: assign(b, frame, d, bb_operation(b, op, x, y)); break;
        }
    }
}

bool bb_execute(BBImage *b, char *error, size_t capacity) {
    Block *mark = b->blocks;
    b->error = error;
    b->capacity = capacity;
    bool success;
    if (setjmp(b->failure)) success = false;
    else {
        run_frames(b);
        success = true;
    }
    release_until(b, mark);
    b->current = ABSENT;
    b->error = NULL;
    return success;
}
