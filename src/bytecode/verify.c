#include <stdlib.h>
#include "bytecode/internal.h"
#include <string.h>

/* D destination, Q discardable destination, L binding, S source.
   A is a slot window, V a service, all other letters are raw u32s. */
const Opcode bb_opcodes[256] = {
    [0x00] = {"NOP", ""},
    [0x01] = {"RET_NONE", ""},
    [0x02] = {"RET", "S"},
    [0x03] = {"RET_REF", "L"},
    [0x10] = {"RESET", "D"},
    [0x11] = {"MOV", "DS"},
    [0x12] = {"STORE_GLOBAL", "GS"},
    [0x13] = {"LINK_GLOBAL", "GL"},
    [0x20] = {"ADD", "DSS"},
    [0x21] = {"SUB", "DSS"},
    [0x22] = {"MUL", "DSS"},
    [0x23] = {"DIV", "DSS"},
    [0x24] = {"MOD", "DSS"},
    [0x25] = {"NEG", "DS"},
    [0x26] = {"POS", "DS"},
    [0x27] = {"ADD_DYNAMIC", "DSS"},
    [0x30] = {"EQ", "DSS"},
    [0x31] = {"NE", "DSS"},
    [0x32] = {"LT", "DSS"},
    [0x33] = {"LE", "DSS"},
    [0x34] = {"GT", "DSS"},
    [0x35] = {"GE", "DSS"},
    [0x36] = {"NOT", "DS"},
    [0x40] = {"JMP", "J"},
    [0x41] = {"JT", "SJ"},
    [0x42] = {"JF", "SJ"},
    [0x50] = {"CALL", "QFA"},
    [0x51] = {"INVOKE", "QLMA"},
    [0x60] = {"CLASS", "DC"},
    [0x61] = {"NEW", "DSA"},
    [0x62] = {"GET", "DSM"},
    [0x63] = {"SET", "LMS"},
    [0x64] = {"BASE", "BA"},
    [0x65] = {"SUPER", "QBMA"},
    [0x66] = {"BORROW_FIELD", "DLM"},
    [0x67] = {"BORROW_RECEIVER", "DL"},
    [0x70] = {"LIST", "DA"},
    [0x71] = {"DICT", "DA"},
    [0x72] = {"INDEX", "DSS"},
    [0x73] = {"PUT", "LSS"},
    [0x74] = {"APPEND", "LS"},
    [0x75] = {"LEN", "DS"},
    [0x76] = {"KEYS", "DS"},
    [0x77] = {"SNAPSHOT", "DS"},
    [0x78] = {"PUT_REF", "LSS"},
    [0x79] = {"APPEND_REF", "LS"},
    [0x80] = {"REF", "DL"},
    [0x81] = {"WRITE", "LS"},
    [0x82] = {"REBIND_REF", "DL"},
    [0x90] = {"ERROR", "DTS"},
    [0x91] = {"THROW", "S"},
    [0x92] = {"PANIC", "S"},
    [0xa0] = {"CAST", "DTS"},
    [0xa1] = {"FORMAT", "DS"},
    [0xa2] = {"CONCAT", "DSS"},
    [0xb0] = {"LOAD_FUNCTION", "DKF"},
    [0xb3] = {"PREP_ARG", "DS"},
    [0xb2] = {"CALL_EXTERNAL", "QEA"},
    [0xb1] = {"CALL_INDIRECT", "QSA"},
    [0xc0] = {"SERVICE", "VA"},
    [0xc1] = {"READ_FILE", "DS"},
    [0xc2] = {"WRITE_FILE", "DSS"},
    [0xc3] = {"APPEND_FILE", "DSS"},
    [0xc4] = {"OPEN_FILE", "DTSS"},
};

typedef struct {
    Id pc, op, dest, jump, base, count, reads[3], nread;
    bool reached, queued, join, scalar_move;
} Instruction;

static bool receiver(Function *f, Id slot) {
    return (f->flags & 1) && slot == f->arity;
}

static void decode(BBImage *b, Function *f, Reader *r, Instruction *in) {
    Id op = in->op = read_le(b, r, 1);
    Id modes = read_le(b, r, 1);
    const char *format = bb_opcodes[op].layout;
    if (!format || (b->minor < 2 && (op == 0xb0 || op == 0xb1 || op == 0xb2 || op == 0xb3 || op == 0xc4))) reject(b, "unknown opcode");
    in->dest = in->jump = ABSENT;
    Function *callee = NULL;
    Signature *native = NULL;
    Id external = 0;
    Id global = ABSENT;
    for (; *format; format++) {
        char kind = *format;
        Id x = read_le(b, r, kind == 'V' ? 2 : 4);
        if (strchr("DQLS", kind)) {
            Id mode = modes & 3;
            modes >>= 2;
            if (op == 0xb3 && kind == 'S' && mode > 1) reject(b, "expected argument binding");
            if (kind == 'D' || kind == 'Q') {
                if (mode || (x >= f->slots && !(kind == 'Q' && x == ABSENT)) ||
                    receiver(f, x)) reject(b, "invalid destination");
                in->dest = x;
            } else {
                if (kind == 'L' && (mode > 1 || (mode && b->current != b->entry)))
                    reject(b, "invalid binding operand");
                if ((!mode && x >= f->slots) || (mode == 1 && x >= b->globals) ||
                    (mode == 2 && x >= b->constants)) reject(b, "source out of bounds");
                if (op == 0x13) {
                    if (mode || b->current != b->entry || receiver(f, x))
                        reject(b, "expected entry local");
                    if (f->slot[x].type != b->global[global].type ||
                        f->slot[x].flags != b->global[global].flags)
                        reject(b, "global binding mismatch");
                }
                if (!mode) {
                    if ((op == 3 || op == 0x80 || op == 0x82) && receiver(f, x))
                        reject(b, "receiver reference");
                    in->reads[in->nread++] = x;
                }
                Id type = mode == 0 ? f->slot[x].type : mode == 1 ? b->global[x].type :
                          mode == 2 ? b->pool[x].tag : 5;
                // A char literal becomes a one-byte string in the VM.
                if (mode == 2 && type == 14) type = 15;
                if ((op == 0x41 || op == 0x42 || op == 0x36) && type && type != 1)
                    reject(b, "expected boolean");
                if ((op == 0x91 || op == 0x92) && type && type != 15 && !is_error(b, type))
                    reject(b, "invalid error operand");
                if ((op == 0x90 || op == 0xa2 || (op >= 0xc1 && op <= 0xc4)) && type && type != 15)
                    reject(b, "expected string");
                if (op == 0x11 && type && type != 19 && type != 20)
                    in->scalar_move = true;
                if (op == 0xb1 && type && type != 20) reject(b, "expected callable");
                if (op == 0x61 && type && type != 19) reject(b, "expected class object");
                if (op == 0x77 && type && type != 16 && type != 17 && type != 26)
                    reject(b, "expected collection");
                if (op == 0x27 && type && type != 26 && !(type >= 2 && type <= 15) && !is_error(b, type))
                    reject(b, "invalid addition operand");
                if (op >= 0x20 && op <= 0x26 && type && (type < 2 || type > 13))
                    reject(b, "expected numeric operand");
            }
            continue;
        }
        switch (kind) {
        case 'A':
            in->base = x;
            in->count = read_le(b, r, 2);
            if (x > f->slots || in->count > f->slots - x || (!in->count && x) ||
                (op == 0x71 && in->count % 2)) reject(b, "invalid argument window");
            if ((native && in->count != native->arity) || (callee && in->count != callee->arity)) reject(b, "wrong argument count");
            break;
        case 'K':
            if (x > 1) reject(b, "unsupported callable kind");
            external = x;
            break;
        case 'E':
            if (x >= b->externals) reject(b, "invalid external ID");
            native = b->external[x].signature;
            if (native->result == NONE && in->dest != ABSENT) reject(b, "capture of none");
            break;
        case 'F':
            if (external) {
                if (x >= b->externals) reject(b, "invalid external ID");
                if (f->slot[in->dest].type && f->slot[in->dest].type != 20)
                    reject(b, "expected callable destination");
                in->base = b->functions + x;
                break;
            }
            if (x >= b->functions || b->fn[x].owner != ABSENT) reject(b, "invalid callee");
            if (x == b->entry) reject(b, "entry is not callable");
            if (op == 0xb0) {
                if (f->slot[in->dest].type && f->slot[in->dest].type != 20)
                    reject(b, "expected callable destination");
                in->base = x; // LOAD_FUNCTION has no argument window.
                break;
            }
            callee = &b->fn[x];
            if (callee->result == NONE && in->dest != ABSENT) reject(b, "capture of none");
            break;
        case 'C':
            if (x >= b->classes) reject(b, "invalid class ID");
            break;
        case 'B': {
            if (!(f->flags & 1) || (op == 0x64 && !(f->flags & 4)))
                reject(b, "invalid base operation");
            Class c = b->class[f->owner];
            charge(b, c.count);
            Id i = 0;
            while (i < c.count && c.bases[i] != x) i++;
            if (i == c.count) reject(b, "expected direct base");
            break;
        }
        case 'M': name_id(b, x); break;
        case 'T':
            if (op == 0xc4) {
                if (x < 256 || !is_error(b, x)) reject(b, "expected IOError");
                Constant name = b->pool[b->named[x-256].name];
                if (name.length != 7 || memcmp(b->bytes + name.start, "IOError", 7))
                    reject(b, "expected IOError");
                break;
            }
            if (op == 0xa0 && b->minor == 2 && (x == 16 || x == 26)) break;
            if (op == 0x90 ? !is_error(b, x) : (!x || x > 15))
                reject(b, "invalid type operand");
            break;
        case 'G':
            if (x >= b->globals) reject(b, "invalid global ID");
            global = x;
            break;
        case 'V':
            if (x) reject(b, "unknown service");
            break;
        case 'J': in->jump = x; break;
        }
    }
    if ((op == 0x66 || op == 0x67 || op == 0xb3) && (f->slot[in->dest].type || f->slot[in->dest].flags))
        reject(b, op == 0xb3 ? "expected unconstrained argument temporary" : "expected unconstrained receiver temporary");
    if (op == 0x82) in->reads[in->nread++] = in->dest;
    if (modes) reject(b, "unused mode bits");
    if ((op == 1 && f->result && f->result != NONE) ||
        ((op == 2 || op == 3) && f->result == NONE) || (op == 3 && f->result))
        reject(b, "return contract mismatch");
    if (op == 0x10 && in->dest < f->arity) reject(b, "reset of parameter");
    if ((op == 0x80 || op == 0x82) && f->slot[in->dest].type) reject(b, "typed reference");
}

typedef struct {
    Instruction *ins;
    Id *index, *queue, pending, n, width;
    uint64_t *states;
} Flow;

static uint64_t bit(Id slot) { return UINT64_C(1) << (slot % 64); }

/* A read requires definite initialization. REF requires a fresh local
   on every incoming path. Track both facts by intersection. */
static void merge(BBImage *b, Flow *flow, Id i, const uint64_t *state, Id caught) {
    if (i >= flow->n) reject(b, "reachable fallthrough");
    Instruction *in = &flow->ins[i];
    bool changed = !in->reached;
    uint64_t *to = flow->states + (size_t)i * flow->width;
    charge(b, flow->width + 1);
    for (Id j = 0; j < flow->width; j++) {
        uint64_t incoming = state[j];
        if (caught != ABSENT) {
            if (caught / 64 == j) incoming |= bit(caught);
            if (caught / 64 + flow->width / 2 == j) incoming &= ~bit(caught);
        }
        uint64_t next = in->reached ? to[j] & incoming : incoming;
        if (next != to[j]) changed = true;
        to[j] = next;
    }
    in->reached = true;
    if (changed && !in->queued) {
        in->queued = true;
        flow->queue[flow->pending++] = i;
    }
}

// Track provable local targets within a straight-line block. Invalidate
// facts at joins and across possible alias writes or reentrant calls.
// Epochs keep invalidation constant-time even with thousands of slots.
static void check_targets(BBImage *b, Function *f, Flow *flow) {
    typedef struct { Id epoch, target; } Fact;
    Fact *known = allocate(b, f->slots, sizeof *known);
    Id epoch = 1;
    for (Id i = 0; i < flow->n; i++) {
        Instruction *in = flow->ins + i;
        if (in->join) epoch++;
        Id op = in->op;
        Fact src = in->nread ? known[in->reads[0]] : (Fact){0};
        if (op == 0xb1 && src.epoch == epoch) {
            b->offset = b->sections[6].pos + f->start + in->pc;
            if (src.target == ABSENT) reject(b, "expected callable");
            Signature *ext = src.target >= b->functions ?
                b->external[src.target-b->functions].signature : NULL;
            if ((ext ? ext->arity : b->fn[src.target].arity) != in->count) reject(b, "wrong argument count");
            if ((ext ? ext->result : b->fn[src.target].result) == NONE && in->dest != ABSENT) reject(b, "capture of none");
        }
        if (op == 0xb1 || op == 0xb2 || op == 0x50 || op == 0x51 || op == 0x61 ||
            op == 0x64 || op == 0x65 || op == 0x81 || op == 0x12 ||
            op == 0x78 || op == 0x79 || op == 0x40) epoch++;
        if (in->dest != ABSENT)
            known[in->dest] = op == 0xb0 ? (Fact){epoch, in->base} :
                              in->scalar_move ? (Fact){epoch, ABSENT} :
                              op == 0x11 ? src : (Fact){0};
    }
}

static void analyze(BBImage *b, Function *f, Flow *flow) {
    Id words = (f->slots + 63) / 64;
    flow->width = 2 * words;
    flow->queue = allocate(b, flow->n, sizeof(Id));
    flow->states = allocate(b, flow->n, flow->width ? flow->width * sizeof(uint64_t) : 1);
    uint64_t state[2 * MAX_SLOTS / 64] = {0};
    for (Id i = 0; i < f->arity + (f->flags & 1); i++) state[i/64] |= bit(i);
    for (Id i = 0; i < words; i++) state[words + i] = ~state[i];
    merge(b, flow, 0, state, ABSENT);
    while (flow->pending) {
        Id i = flow->queue[--flow->pending];
        Instruction *in = &flow->ins[i];
        in->queued = false;
        b->offset = b->sections[6].pos + f->start + in->pc;
        memcpy(state, flow->states + (size_t)i * flow->width, flow->width * sizeof *state);
        charge(b, in->count);
        for (Id j = 0; j < in->nread + in->count; j++) {
            Id x = j < in->nread ? in->reads[j] : in->base + j - in->nread;
            if (!(state[x/64] & bit(x))) reject(b, "uninitialized slot read");
        }
        Id op = in->op;
        if (op == 0xc4 || op == 0x91 || op == 0xb1 || op == 0xb2 || op == 0x50 || op == 0x51 || op == 0x61 || op == 0x64 || op == 0x65) {
            charge(b, b->handlers);
            for (Id j = 0; j < b->handlers; j++) {
                Handler *h = &b->handler[j];
                if (h->fn != b->current || in->pc < h->start || in->pc >= h->end) continue;
                merge(b, flow, flow->index[h->target], state, h->dest);
                if (h->type == 18) break;
            }
        }
        Id d = in->dest;
        if (d != ABSENT) {
            uint64_t *fresh = &state[words + d/64];
            if (op == 0x10) {
                state[d/64] &= ~bit(d);
                *fresh |= bit(d);
            } else {
                if ((op == 0x66 || op == 0x67 || op == 0xb3) && !(*fresh & bit(d)))
                    reject(b, op == 0xb3 ? "argument temporary already initialized" : "receiver temporary already initialized");
                if (op == 0x80 && !(*fresh & bit(d)))
                    reject(b, "reference destination already initialized");
                if ((f->slot[d].flags & 2)) reject(b, "write through reference parameter with @");
                if (f->slot[d].flags && !(*fresh & bit(d)))
                    reject(b, "write to initialized immutable slot");
                state[d/64] |= bit(d);
                *fresh &= ~bit(d);
            }
        }
        if (op >= 0x40 && op <= 0x42)
            merge(b, flow, flow->index[in->jump], state, ABSENT);
        if (!(op >= 1 && op <= 3) && op != 0x40 && op != 0x91 && op != 0x92)
            merge(b, flow, i + 1, state, ABSENT);
    }
}

static bool boundary(BBImage *b, const unsigned char *starts, Id fn, Id pc) {
    return fn < b->functions && pc < b->fn[fn].length && starts[b->fn[fn].start + pc];
}

typedef struct { Id fn, slot, start, end; } Symbol;

static int compare_symbols(const void *left, const void *right) {
    const Symbol *a = left, *b = right;
    if (a->fn != b->fn) return a->fn < b->fn ? -1 : 1;
    if (a->slot != b->slot) return a->slot < b->slot ? -1 : 1;
    return (a->start > b->start) - (a->start < b->start);
}

static void debug_info(BBImage *b, const unsigned char *starts) {
    Reader r = b->sections[8];
    if (!r.pos) return;
    Id files = word(b, &r);
    for (Id i = 0; i < files; i++) {
        name_id(b, word(b, &r));
        Id source = word(b, &r);
        if (source != ABSENT && (source >= b->constants || b->pool[source].tag != 15))
            reject(b, "invalid debug source");
    }
    Id locations = word(b, &r), last = 0;
    for (Id i = 0; i < locations; i++) {
        Id fn = word(b, &r);
        Id pc = word(b, &r);
        if (!boundary(b, starts, fn, pc) || word(b, &r) >= files ||
            !word(b, &r) || !word(b, &r)) reject(b, "invalid debug location");
        Id absolute = b->fn[fn].start + pc;
        if (i && absolute <= last) reject(b, "unsorted debug locations");
        last = absolute;
    }
    Id n = word(b, &r);
    if (n > (r.end - r.pos) / 20) reject(b, "invalid symbol count");
    Symbol *symbols = allocate(b, n, sizeof(Symbol));
    for (Id i = 0; i < n; i++) {
        Symbol *s = symbols + i;
        s->fn = word(b, &r);
        s->slot = word(b, &r);
        s->start = word(b, &r);
        s->end = word(b, &r);
        name_id(b, word(b, &r));
        if (!boundary(b, starts, s->fn, s->start) || s->slot >= b->fn[s->fn].slots ||
            s->start >= s->end || (s->end != b->fn[s->fn].length &&
            !boundary(b, starts, s->fn, s->end))) reject(b, "invalid symbol range");
    }
    if (n > 1) {
        for (Id size = n; size > 1; size >>= 1) charge(b, n);
        qsort(symbols, n, sizeof(Symbol), compare_symbols);
        for (Id i = 1; i < n; i++) {
            Symbol previous = symbols[i - 1], current = symbols[i];
            if (current.fn == previous.fn && current.slot == previous.slot &&
                current.start < previous.end) reject(b, "overlapping debug symbols");
        }
    }
    if (r.pos != r.end) reject(b, "trailing debug data");
}

void verify_code(BBImage *b) {
    Block *scratch = b->blocks;
    unsigned char *starts = allocate(b, b->sections[6].end - b->sections[6].pos, 1);
    for (Id id = 0; id < b->functions; id++) {
        Block *mark = b->blocks;
        Function *f = &b->fn[id];
        size_t start = b->sections[6].pos + f->start;
        Reader r = {start, start + f->length};
        b->current = id;
        b->offset = start;
        Flow flow = {0};
        flow.index = allocate(b, f->length, sizeof(Id));
        flow.ins = allocate(b, f->length / 2 + 1, sizeof(Instruction));
        while (r.pos < r.end) {
            Id pc = r.pos - start;
            starts[f->start + pc] = 1;
            flow.index[pc] = flow.n;
            Instruction *in = flow.ins + flow.n++;
            in->pc = pc;
            decode(b, f, &r, in);
        }
        for (Id i = 0; i < flow.n; i++) {
            Instruction *in = flow.ins + i;
            b->offset = start + in->pc;
            if (in->op >= 0x40 && in->op <= 0x42 && !boundary(b, starts, id, in->jump))
                reject(b, "invalid jump target");
            if (in->jump != ABSENT) flow.ins[flow.index[in->jump]].join = true;
        }
        charge(b, b->handlers);
        for (Id i = 0; i < b->handlers; i++) {
            Handler h = b->handler[i];
            if (h.fn != id) continue;
            b->current = ABSENT;
            b->offset = b->sections[7].pos + 4 + i * 24;
            if (h.start >= h.end || !boundary(b, starts, id, h.start) ||
                (h.end != f->length && !boundary(b, starts, id, h.end)) ||
                !boundary(b, starts, id, h.target) ||
                (h.target >= h.start && h.target < h.end) ||
                h.dest >= f->slots || f->slot[h.dest].type || f->slot[h.dest].flags ||
                h.dest < f->arity) reject(b, "invalid handler range or destination");
            flow.ins[flow.index[h.target]].join = true;
        }
        b->current = id;
        b->offset = start;
        if (b->minor == 2) check_targets(b, f, &flow);
        analyze(b, f, &flow);
        f->nins = flow.n;
        release_until(b, mark);
    }
    b->current = ABSENT;
    debug_info(b, starts);
    release_until(b, scratch);
    b->verified = true;
}

/* The same runtime representation is used when an image exceeds the
   optional cache budget. The verifier has already checked every operand. */
Id bb_decode_verified(BBImage *b, const Function *f, Id pc, DecodedIns *out) {
    size_t start = b->sections[6].pos + f->start;
    Reader r = {start + pc, start + f->length};
    Id op = read_le(b, &r, 1);
    Id modes = read_le(b, &r, 1);
    *out = (DecodedIns){.pc=pc, .op=op};
    const char *layout = bb_opcodes[op].layout;
    for (Id i = 0; layout[i]; i++) {
        char kind = layout[i];
        Id offset = r.pos - start - pc;
        Id x = out->fields[i] = read_le(b, &r, kind == 'V' ? 2 : 4);
        switch (kind) {
        case 'A': out->count = read_le(b, &r, 2); break;
        case 'J': out->jump = x; break;
        case 'L':
            out->has_link = 1;
            out->link = x;
            out->link_offset = offset;
            out->lmode = modes & 3;
            modes >>= 2;
            break;
        case 'S':
            out->src[out->nsrc] = x;
            out->src_offset[out->nsrc] = offset;
            out->src_mode[out->nsrc++] = modes & 3;
            modes >>= 2;
            break;
        case 'D': case 'Q': modes >>= 2; break;
        }
    }
    return r.pos - start;
}

static Id instruction_index(const Function *f, Id pc) {
    Id first = 0, end = f->nins;
    while (first < end) {
        Id mid = first + (end - first) / 2;
        if (f->ins[mid].pc < pc) first = mid + 1;
        else end = mid;
    }
    return first;
}

void bb_cache_code(BBImage *b) {
    for (Id i = 0; i < b->functions; i++) {
        Function *f = b->fn + i;
        f->ins = bb_cache_alloc(b, f->nins, sizeof *f->ins);
        if (!f->ins) continue;
        Id pc = 0;
        for (Id j = 0; j < f->nins; j++)
            pc = bb_decode_verified(b, f, pc, f->ins + j);
        for (Id j = 0; j < f->nins; j++) {
            DecodedIns *in = f->ins + j;
            if (in->op >= 0x40 && in->op <= 0x42)
                in->jump = instruction_index(f, in->jump);
        }
    }
    for (Id i = 0; i < b->handlers; i++) {
        Handler *h = b->handler + i;
        Function *f = b->fn + h->fn;
        h->target_ip = f->ins ? instruction_index(f, h->target) : h->target;
    }
}
