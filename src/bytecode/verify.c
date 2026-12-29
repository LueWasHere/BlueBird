#include "bytecode/opcodes.h"
#include <stdlib.h>
#include "bytecode/internal.h"
#include <string.h>

/* D destination, Q discardable destination, L binding, S source.
   A is a slot window, V a service, all other letters are raw u32s. */
const Opcode bb_opcodes[256] = {
    [BB_OP_NOP] = {"NOP", ""},
    [BB_OP_RET_NONE] = {"RET_NONE", ""},
    [BB_OP_RET] = {"RET", "S"},
    [BB_OP_RET_REF] = {"RET_REF", "L"},
    [BB_OP_RESET] = {"RESET", "D"},
    [BB_OP_MOV] = {"MOV", "DS"},
    [BB_OP_STORE_GLOBAL] = {"STORE_GLOBAL", "GS"},
    [BB_OP_LINK_GLOBAL] = {"LINK_GLOBAL", "GL"},
    [BB_OP_ADD] = {"ADD", "DSS"},
    [BB_OP_SUB] = {"SUB", "DSS"},
    [BB_OP_MUL] = {"MUL", "DSS"},
    [BB_OP_DIV] = {"DIV", "DSS"},
    [BB_OP_MOD] = {"MOD", "DSS"},
    [BB_OP_NEG] = {"NEG", "DS"},
    [BB_OP_POS] = {"POS", "DS"},
    [BB_OP_ADD_DYNAMIC] = {"ADD_DYNAMIC", "DSS"},
    [BB_OP_EQ] = {"EQ", "DSS"},
    [BB_OP_NE] = {"NE", "DSS"},
    [BB_OP_LT] = {"LT", "DSS"},
    [BB_OP_LE] = {"LE", "DSS"},
    [BB_OP_GT] = {"GT", "DSS"},
    [BB_OP_GE] = {"GE", "DSS"},
    [BB_OP_NOT] = {"NOT", "DS"},
    [BB_OP_JMP] = {"JMP", "J"},
    [BB_OP_JT] = {"JT", "SJ"},
    [BB_OP_JF] = {"JF", "SJ"},
    [BB_OP_CALL] = {"CALL", "QFA"},
    [BB_OP_INVOKE] = {"INVOKE", "QLMA"},
    [BB_OP_CLASS] = {"CLASS", "DC"},
    [BB_OP_NEW] = {"NEW", "DSA"},
    [BB_OP_GET] = {"GET", "DSM"},
    [BB_OP_SET] = {"SET", "LMS"},
    [BB_OP_BASE] = {"BASE", "BA"},
    [BB_OP_SUPER] = {"SUPER", "QBMA"},
    [BB_OP_BORROW_FIELD] = {"BORROW_FIELD", "DLM"},
    [BB_OP_BORROW_RECEIVER] = {"BORROW_RECEIVER", "DL"},
    [BB_OP_LIST] = {"LIST", "DA"},
    [BB_OP_DICT] = {"DICT", "DA"},
    [BB_OP_INDEX] = {"INDEX", "DSS"},
    [BB_OP_PUT] = {"PUT", "LSS"},
    [BB_OP_APPEND] = {"APPEND", "LS"},
    [BB_OP_LEN] = {"LEN", "DS"},
    [BB_OP_KEYS] = {"KEYS", "DS"},
    [BB_OP_SNAPSHOT] = {"SNAPSHOT", "DS"},
    [BB_OP_PUT_REF] = {"PUT_REF", "LSS"},
    [BB_OP_APPEND_REF] = {"APPEND_REF", "LS"},
    [BB_OP_REF] = {"REF", "DL"},
    [BB_OP_WRITE] = {"WRITE", "LS"},
    [BB_OP_REBIND_REF] = {"REBIND_REF", "DL"},
    [BB_OP_ERROR] = {"ERROR", "DTS"},
    [BB_OP_THROW] = {"THROW", "S"},
    [BB_OP_PANIC] = {"PANIC", "S"},
    [BB_OP_CAST] = {"CAST", "DTS"},
    [BB_OP_FORMAT] = {"FORMAT", "DS"},
    [BB_OP_CONCAT] = {"CONCAT", "DSS"},
    [BB_OP_LOAD_FUNCTION] = {"LOAD_FUNCTION", "DKF"},
    [BB_OP_PREP_ARG] = {"PREP_ARG", "DS"},
    [BB_OP_CALL_EXTERNAL] = {"CALL_EXTERNAL", "QEA"},
    [BB_OP_CALL_INDIRECT] = {"CALL_INDIRECT", "QSA"},
    [BB_OP_SERVICE] = {"SERVICE", "VA"},
    [BB_OP_READ_FILE] = {"READ_FILE", "DS"},
    [BB_OP_WRITE_FILE] = {"WRITE_FILE", "DSS"},
    [BB_OP_APPEND_FILE] = {"APPEND_FILE", "DSS"},
    [BB_OP_OPEN_FILE] = {"OPEN_FILE", "DTSS"},
};

typedef struct {
    Id pc, op, dest, jump, base, count, reads[3], nread;
    Id state_index;
    bool reached, queued, join, scalar_move;
} Instruction;

// Check descriptor families only. Runtime values determine narrowing,
// class ancestry, alias targets and the length of a char conversion.
static bool compatible(BBImage *b, Id dest, Id src) {
    if (!dest || !src || dest == src) return true;
    if (dest >= BB_TYPE_I8 && dest <= BB_TYPE_U64) return src >= BB_TYPE_I8 && src <= BB_TYPE_U64;
    if (dest >= BB_TYPE_F32 && dest <= BB_TYPE_UF64) return src >= BB_TYPE_F32 && src <= BB_TYPE_UF64;
    if (dest == BB_TYPE_CHAR || dest == BB_TYPE_STRING)
        return src == BB_TYPE_STRING || src == BB_TYPE_CHAR;
    if (dest == BB_TYPE_ERROR) return is_error(b, src);
    if (src == BB_TYPE_ERROR) return is_error(b, dest);
    return dest >= BB_TYPE_NAMED && src >= BB_TYPE_NAMED;
}

static bool receiver(Function *f, Id slot) {
    return (f->flags & 1) && slot == f->arity;
}

static void decode(BBImage *b, Function *f, Reader *r, Instruction *in) {
    Id op = in->op = read_le(b, r, 1);
    Id modes = read_le(b, r, 1);
    const char *format = bb_opcodes[op].layout;
    if (!format || (b->minor < 2 && (op == BB_OP_LOAD_FUNCTION || op == BB_OP_CALL_INDIRECT || op == BB_OP_CALL_EXTERNAL || op == BB_OP_PREP_ARG || op == BB_OP_OPEN_FILE))) reject(b, "unknown opcode");
    in->dest = in->jump = ABSENT;
    Function *callee = NULL;
    Signature *native = NULL;
    Id operand = 0;
    Id external = 0;
    Id global = ABSENT;
    for (; *format; format++) {
        char kind = *format;
        Id x = read_le(b, r, kind == 'V' ? 2 : 4);
        if (strchr("DQLS", kind)) {
            Id mode = modes & 3;
            modes >>= 2;
            if (op == BB_OP_PREP_ARG && kind == 'S' && mode > 1) reject(b, "expected argument binding");
            if (kind == 'D' || kind == 'Q') {
                if (mode || (x >= f->slots && !(kind == 'Q' && x == ABSENT)) ||
                    receiver(f, x)) reject(b, "invalid destination");
                in->dest = x;
            } else {
                if (kind == 'L' && (mode > 1 || (mode && b->current != b->entry)))
                    reject(b, "invalid binding operand");
                if ((!mode && x >= f->slots) || (mode == 1 && x >= b->globals) ||
                    (mode == 2 && x >= b->constants)) reject(b, "source out of bounds");
                if (op == BB_OP_LINK_GLOBAL) {
                    if (mode || b->current != b->entry || receiver(f, x))
                        reject(b, "expected entry local");
                    if (f->slot[x].type != b->global[global].type ||
                        f->slot[x].flags != b->global[global].flags)
                        reject(b, "global binding mismatch");
                }
                if (!mode) {
                    if ((op == BB_OP_RET_REF || op == BB_OP_REF || op == BB_OP_REBIND_REF) && receiver(f, x))
                        reject(b, "receiver reference");
                    in->reads[in->nread++] = x;
                }
                Id type = mode == 0 ? f->slot[x].type : mode == 1 ? b->global[x].type :
                          mode == 2 ? b->pool[x].tag : 5;
                // A char literal becomes a one-byte string in the VM.
                if (mode == 2 && type == BB_TYPE_CHAR) type = 15;
                if ((op == BB_OP_JT || op == BB_OP_JF || op == BB_OP_NOT) && type && type != BB_TYPE_BOOL)
                    reject(b, "expected boolean");
                if ((op == BB_OP_THROW || op == BB_OP_PANIC) && type && type != BB_TYPE_STRING && !is_error(b, type))
                    reject(b, "invalid error operand");
                if ((op == BB_OP_ERROR || op == BB_OP_CONCAT || (op >= BB_OP_READ_FILE && op <= BB_OP_OPEN_FILE)) && type && type != BB_TYPE_STRING)
                    reject(b, "expected string");
                if (op == BB_OP_MOV && type) {
                    if (!compatible(b, f->slot[in->dest].type, type))
                        reject(b, "type mismatch: incompatible move");
                }
                if (op == BB_OP_STORE_GLOBAL && !compatible(b, b->global[global].type, type))
                    reject(b, "type mismatch: incompatible global store");
                if (op == BB_OP_RET && !compatible(b, f->result, type))
                    reject(b, "type mismatch: incompatible return");
                if (!operand++ && type) {
                    if ((op == BB_OP_LEN || op == BB_OP_INDEX) &&
                        type != BB_TYPE_LIST && type != BB_TYPE_DICT &&
                        type != BB_TYPE_STRING && type != BB_TYPE_BYTES)
                        reject(b, "expected collection");
                    if (op == BB_OP_KEYS && type != BB_TYPE_DICT) reject(b, "expected dictionary");
                    if ((op == BB_OP_GET || op == BB_OP_SET) &&
                        type < BB_TYPE_NAMED && type != BB_TYPE_ERROR)
                        reject(b, "expected instance");
                }
                if (op == BB_OP_MOV && type && type != BB_TYPE_CLASS && type != BB_TYPE_CALLABLE)
                    in->scalar_move = true;
                if (op == BB_OP_CALL_INDIRECT && type && type != BB_TYPE_CALLABLE) reject(b, "expected callable");
                if (op == BB_OP_NEW && type && type != BB_TYPE_CLASS) reject(b, "expected class object");
                if (op == BB_OP_SNAPSHOT && type && type != BB_TYPE_LIST && type != BB_TYPE_DICT && type != BB_TYPE_BYTES)
                    reject(b, "expected collection");
                if (op == BB_OP_ADD_DYNAMIC && type && type != BB_TYPE_BYTES && !(type >= BB_TYPE_I8 && type <= BB_TYPE_STRING) && !is_error(b, type))
                    reject(b, "invalid addition operand");
                if (op >= BB_OP_ADD && op <= BB_OP_POS && type && (type < BB_TYPE_I8 || type > BB_TYPE_UF64))
                    reject(b, "expected numeric operand");
            }
            continue;
        }
        switch (kind) {
        case 'A':
            in->base = x;
            in->count = read_le(b, r, 2);
            if (x > f->slots || in->count > f->slots - x || (!in->count && x) ||
                (op == BB_OP_DICT && in->count % 2)) reject(b, "invalid argument window");
            if ((native && in->count != native->arity) || (callee && in->count != callee->arity)) reject(b, "wrong argument count");
            if (callee || native) {
                for (Id j = 0; j < in->count; j++) {
                    Id expected = native ? native->params[j].type : callee->slot[j].type;
                    if (!compatible(b, expected, f->slot[x+j].type)) reject(b, "type mismatch: call argument");
                }
            }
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
                if (f->slot[in->dest].type && f->slot[in->dest].type != BB_TYPE_CALLABLE)
                    reject(b, "expected callable destination");
                in->base = b->functions + x;
                break;
            }
            if (x >= b->functions || b->fn[x].owner != ABSENT) reject(b, "invalid callee");
            if (x == b->entry) reject(b, "entry is not callable");
            if (op == BB_OP_LOAD_FUNCTION) {
                if (f->slot[in->dest].type && f->slot[in->dest].type != BB_TYPE_CALLABLE)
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
            if (!(f->flags & 1) || (op == BB_OP_BASE && !(f->flags & 4)))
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
            if (op == BB_OP_OPEN_FILE) {
                if (x < 256 || !is_error(b, x)) reject(b, "expected IOError");
                Constant name = b->pool[b->named[x-256].name];
                if (name.length != 7 || memcmp(b->bytes + name.start, "IOError", 7))
                    reject(b, "expected IOError");
                break;
            }
            if (op == BB_OP_CAST && b->minor == 2 && (x == 16 || x == 26)) break;
            if (op == BB_OP_ERROR ? !is_error(b, x) : (!x || x > 15))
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
    if ((op == BB_OP_BORROW_FIELD || op == BB_OP_BORROW_RECEIVER || op == BB_OP_PREP_ARG) && (f->slot[in->dest].type || f->slot[in->dest].flags))
        reject(b, op == BB_OP_PREP_ARG ? "expected unconstrained argument temporary" : "expected unconstrained receiver temporary");
    if (op == BB_OP_REBIND_REF) in->reads[in->nread++] = in->dest;
    if (modes) reject(b, "unused mode bits");
    if ((op == BB_OP_RET_NONE && f->result && f->result != NONE) ||
        ((op == BB_OP_RET || op == BB_OP_RET_REF) && f->result == NONE) || (op == BB_OP_RET_REF && f->result))
        reject(b, "return contract mismatch");
    if (op == BB_OP_RESET && in->dest < f->arity) reject(b, "reset of parameter");
    if ((op == BB_OP_REF || op == BB_OP_REBIND_REF) && f->slot[in->dest].type) reject(b, "typed reference");
}

typedef struct {
    Instruction *ins;
    Id *index, *queue, pending, n, width;
    uint64_t *states;
    Id *handler_index, handler_count;
} Flow;

static uint64_t bit(Id slot) { return UINT64_C(1) << (slot % 64); }

/* A read requires definite initialization. REF requires a fresh local
   on every incoming path. Track both facts by intersection. */
static void merge(BBImage *b, Flow *flow, Id i, const uint64_t *state, Id caught) {
    if (i >= flow->n) reject(b, "reachable fallthrough");
    Instruction *in = &flow->ins[i];
    bool changed = !in->reached;
    uint64_t *to = flow->states + (size_t)in->state_index * flow->width;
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
        if (op == BB_OP_CALL_INDIRECT && src.epoch == epoch) {
            b->offset = b->sections[6].pos + f->start + in->pc;
            if (src.target == ABSENT) reject(b, "expected callable");
            Signature *ext = src.target >= b->functions ?
                b->external[src.target-b->functions].signature : NULL;
            if ((ext ? ext->arity : b->fn[src.target].arity) != in->count) reject(b, "wrong argument count");
            if ((ext ? ext->result : b->fn[src.target].result) == NONE && in->dest != ABSENT) reject(b, "capture of none");
        }
        if (op == BB_OP_CALL_INDIRECT || op == BB_OP_CALL_EXTERNAL || op == BB_OP_CALL || op == BB_OP_INVOKE || op == BB_OP_NEW ||
            op == BB_OP_BASE || op == BB_OP_SUPER || op == BB_OP_WRITE || op == BB_OP_STORE_GLOBAL ||
            op == BB_OP_PUT_REF || op == BB_OP_APPEND_REF || op == BB_OP_JMP) epoch++;
        if (in->dest != ABSENT)
            known[in->dest] = op == BB_OP_LOAD_FUNCTION ? (Fact){epoch, in->base} :
                              in->scalar_move ? (Fact){epoch, ABSENT} :
                              op == BB_OP_MOV ? src : (Fact){0};
    }
}

static void analyze(BBImage *b, Function *f, Flow *flow) {
    Id words = (f->slots + 63) / 64;
    flow->width = 2 * words;
    // Only the entry and branch/handler targets merge incoming facts.
    // Straight-line code advances in the current state without a snapshot.
    Id blocks = 0;
    for (Id i = 0; i < flow->n; i++) {
        if (!i || flow->ins[i].join) flow->ins[i].state_index = blocks++;
        else flow->ins[i].state_index = ABSENT;
    }
    flow->queue = allocate(b, blocks, sizeof(Id));
    flow->states = allocate(b, blocks, flow->width ? flow->width * sizeof(uint64_t) : 1);
    uint64_t state[2 * MAX_SLOTS / 64] = {0};
    for (Id i = 0; i < f->arity + (f->flags & 1); i++) state[i/64] |= bit(i);
    for (Id i = 0; i < words; i++) state[words + i] = ~state[i];
    merge(b, flow, 0, state, ABSENT);
    while (flow->pending) {
        Id i = flow->queue[--flow->pending];
        Instruction *in = &flow->ins[i];
        in->queued = false;
        memcpy(state, flow->states + (size_t)in->state_index * flow->width, flow->width * sizeof *state);
        for (;;) {
            b->offset = b->sections[6].pos + f->start + in->pc;
            charge(b, 1);
            charge(b, in->count);
            for (Id j = 0; j < in->nread + in->count; j++) {
                Id x = j < in->nread ? in->reads[j] : in->base + j - in->nread;
                if (!(state[x/64] & bit(x))) reject(b, "uninitialized slot read");
            }
            Id op = in->op;
            if (op == BB_OP_OPEN_FILE || op == BB_OP_THROW || op == BB_OP_CALL_INDIRECT || op == BB_OP_CALL_EXTERNAL || op == BB_OP_CALL || op == BB_OP_INVOKE || op == BB_OP_NEW || op == BB_OP_BASE || op == BB_OP_SUPER) {
                charge(b, flow->handler_count);
                for (Id j = 0; j < flow->handler_count; j++) {
                    Handler *h = &b->handler[flow->handler_index[j]];
                    if (in->pc < h->start || in->pc >= h->end) continue;
                    merge(b, flow, flow->index[h->target], state, h->dest);
                    if (h->type == BB_TYPE_ERROR) break;
                }
            }
            Id d = in->dest;
            if (d != ABSENT) {
                uint64_t *fresh = &state[words + d/64];
                if (op == BB_OP_RESET) {
                    state[d/64] &= ~bit(d);
                    *fresh |= bit(d);
                } else {
                    if ((op == BB_OP_BORROW_FIELD || op == BB_OP_BORROW_RECEIVER || op == BB_OP_PREP_ARG) && !(*fresh & bit(d)))
                        reject(b, op == BB_OP_PREP_ARG ? "argument temporary already initialized" : "receiver temporary already initialized");
                    if (op == BB_OP_REF && !(*fresh & bit(d)))
                        reject(b, "reference destination already initialized");
                    if ((f->slot[d].flags & 2)) reject(b, "write through reference parameter with @");
                    if (f->slot[d].flags && !(*fresh & bit(d)))
                        reject(b, "write to initialized immutable slot");
                    state[d/64] |= bit(d);
                    *fresh &= ~bit(d);
                }
            }
            if (op >= BB_OP_JMP && op <= BB_OP_JF)
                merge(b, flow, flow->index[in->jump], state, ABSENT);
            if ((op >= BB_OP_RET_NONE && op <= BB_OP_RET_REF) || op == BB_OP_JMP || op == BB_OP_THROW || op == BB_OP_PANIC) break;
            if (++i >= flow->n) reject(b, "reachable fallthrough");
            in++;
            if (in->join) {
                merge(b, flow, i, state, ABSENT);
                break;
            }
        }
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
    // Preserve declaration order within each function, including catch-all.
    Id *begin = allocate(b, b->functions + 1, sizeof(Id));
    Id *by_function = allocate(b, b->handlers + 1, sizeof(Id));
    for (Id i = 0; i < b->handlers; i++) begin[b->handler[i].fn]++;
    for (Id i = 1; i <= b->functions; i++) begin[i] += begin[i-1];
    for (Id i = b->handlers; i; i--) by_function[--begin[b->handler[i-1].fn]] = i-1;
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
            if (in->op >= BB_OP_JMP && in->op <= BB_OP_JF && !boundary(b, starts, id, in->jump))
                reject(b, "invalid jump target");
            if (in->jump != ABSENT) flow.ins[flow.index[in->jump]].join = true;
        }
        flow.handler_index = by_function + begin[id];
        flow.handler_count = begin[id+1] - begin[id];
        charge(b, flow.handler_count);
        for (Id j = 0; j < flow.handler_count; j++) {
            Id i = flow.handler_index[j];
            Handler h = b->handler[i];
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
            if (in->op >= BB_OP_JMP && in->op <= BB_OP_JF)
                in->jump = instruction_index(f, in->jump);
        }
    }
    for (Id i = 0; i < b->handlers; i++) {
        Handler *h = b->handler + i;
        Function *f = b->fn + h->fn;
        h->target_ip = f->ins ? instruction_index(f, h->target) : h->target;
    }
}
