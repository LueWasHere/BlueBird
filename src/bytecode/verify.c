#include "bytecode/opcodes.h"
#include <stdlib.h>
#include "vm/slots.h"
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
    [BB_OP_RANGE_CHECK] = {"RANGE_CHECK", "SS"},
    [BB_OP_SEARCH_EQ] = {"SEARCH_EQ", "DSS"},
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
    [BB_OP_PAIRS] = {"PAIRS", "DS"},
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
    [BB_OP_REPR] = {"REPR", "DS"},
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
    if ((op == BB_OP_RANGE_CHECK || op == BB_OP_SEARCH_EQ || op == BB_OP_REPR) && !(b->features & BB_FEATURE_CHECKS))
        reject(b, "missing checked operations feature");
    if (op == BB_OP_PAIRS && !(b->features & BB_FEATURE_PAIRS)) reject(b, "missing dictionary pairs feature");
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
                    if ((op == BB_OP_KEYS || op == BB_OP_PAIRS) && type != BB_TYPE_DICT) reject(b, "expected dictionary");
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

static bool same_const_bytes(BBImage *b, Id a, Id d) {
    Constant x = b->pool[a], y = b->pool[d];
    return x.length == y.length && !memcmp(b->bytes + x.start, b->bytes + y.start, x.length);
}

static uint8_t dest_kind(const Function *f, Id d) {
    if (d == ABSENT || d >= f->slots) return DEST_GENERIC;
    Binding bd = f->slot[d];
    if (bd.flags) return DEST_GENERIC;
    if (!bd.type) return DEST_PLAIN;
    if (bd.type == SIGNED) return DEST_I64;
    if (bd.type == FLOATING) return DEST_F64;
    return DEST_GENERIC;
}

static bool get_int_const(BBImage *b, uint8_t mode, Id x, int64_t *out) {
    if (mode == 3) {
        *out = x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296);
        return true;
    }
    if (mode == 2 && b->constant_values && b->constant_values[x].type == SIGNED) {
        *out = b->constant_values[x].i;
        return true;
    }
    return false;
}

static bool get_float_const(BBImage *b, uint8_t mode, Id x, double *out) {
    if (mode == 2 && b->constant_values && b->constant_values[x].type == FLOATING) {
        *out = b->constant_values[x].real;
        return true;
    }
    return false;
}

static bool get_string_const(BBImage *b, uint8_t mode, Id x) {
    return mode == 2 && b->constant_values && b->constant_values[x].type == STRING;
}

static Id add_mod_magic(BBImage *b, int64_t d) {
    for (Id i = 0; i < b->mod_count; i++)
        if (b->mod_consts[i].d == d) return i;
    if (b->mod_count >= 65535) return ABSENT;
    if (b->mod_count == b->mod_cap) {
        Id next = b->mod_cap ? b->mod_cap * 2 : 16;
        ModMagic *arr = realloc(b->mod_consts, (size_t)next * sizeof *arr);
        if (!arr) return ABSENT;
        b->mod_consts = arr;
        b->mod_cap = next;
    }
    ModMagic entry = {.d = d};
    uint64_t ud = (uint64_t)d;
    if ((ud & (ud - 1)) == 0) {
        entry.pow2 = 1;
    } else {
#ifdef __SIZEOF_INT128__
        __extension__ typedef unsigned __int128 bb_u128;
        unsigned s = 0;
        for (uint64_t t = ud >> 1; t; t >>= 1) s++;
        entry.shift = (uint8_t)s;
        entry.magic = (uint64_t)((((bb_u128)1 << (64 + s)) + ud - 1) / ud);
#else
        return ABSENT;
#endif
    }
    b->mod_consts[b->mod_count] = entry;
    return b->mod_count++;
}

static bool ins_reads_slot(const Function *f, const DecodedIns *in, Id s) {
    if (in->has_link && !in->lmode && in->link == s) return true;
    for (uint8_t k = 0; k < in->nsrc; k++)
        if (!in->src_mode[k] && in->src[k] == s) return true;
    Id op = in->op;
    if (op == BB_OP_REBIND_REF && in->fields[0] == s) return true;
    if ((op == BB_OP_SUPER || op == BB_OP_BASE) && (f->flags & 1) && f->arity == s) return true;
    if (in->count) {
        const char *layout = bb_opcodes[op].layout;
        for (Id k = 0; layout[k]; k++) {
            if (layout[k] == 'A') {
                Id base = in->fields[k];
                if (s >= base && s < base + in->count) return true;
                break;
            }
        }
    }
    return false;
}

static bool ins_overwrites_slot_only(const Function *f, const DecodedIns *in, Id s) {
    if (ins_reads_slot(f, in, s)) return false;
    const char *layout = bb_opcodes[in->op].layout;
    return (layout[0] == 'D' || layout[0] == 'Q') && in->fields[0] == s;
}

/* Prove that slot s is dead along every path out of branch instruction j+1
   (fallthrough after_idx and branch target_idx) before any read of s. */
static bool slot_dead_after(const Function *f, Id after_idx, Id target_idx, Id s, bool has_handlers) {
    if (has_handlers || !f->nins) return false;
    Id queue[256];
    uint8_t seen[256];
    Id qhead = 0, qtail = 0;
    // Use small stack-allocated worklist; bail out conservatively for huge functions.
    if (f->nins > 256) {
        // Fast straight-line check for large functions.
        Id starts[2] = {after_idx, target_idx};
        for (int k = 0; k < 2; k++) {
            Id cur = starts[k];
            bool ok = false;
            for (int step = 0; step < 8 && cur < f->nins; step++) {
                const DecodedIns *in = f->ins + cur;
                if (ins_reads_slot(f, in, s)) return false;
                if (ins_overwrites_slot_only(f, in, s)) { ok = true; break; }
                Id op = in->op;
                if (op == BB_OP_RET_NONE || op == BB_OP_RET || op == BB_OP_RET_REF ||
                    op == BB_OP_THROW || op == BB_OP_PANIC) { ok = true; break; }
                if (op == BB_OP_JMP) { cur = in->jump; continue; }
                if (op == BB_OP_JT || op == BB_OP_JF) break;
                cur++;
            }
            if (!ok) return false;
        }
        return true;
    }
    memset(seen, 0, f->nins);
    if (after_idx < f->nins) { seen[after_idx] = 1; queue[qtail++] = after_idx; }
    if (target_idx < f->nins && !seen[target_idx]) { seen[target_idx] = 1; queue[qtail++] = target_idx; }
    while (qhead < qtail) {
        Id cur = queue[qhead++];
        const DecodedIns *in = f->ins + cur;
        if (ins_reads_slot(f, in, s)) return false;
        if (ins_overwrites_slot_only(f, in, s)) continue;
        Id op = in->op;
        if (op == BB_OP_RET_NONE || op == BB_OP_RET || op == BB_OP_RET_REF ||
            op == BB_OP_THROW || op == BB_OP_PANIC) continue;
        if (op == BB_OP_JMP) {
            Id nxt = in->jump;
            if (nxt < f->nins && !seen[nxt]) { seen[nxt] = 1; queue[qtail++] = nxt; }
            continue;
        }
        if (op == BB_OP_JT || op == BB_OP_JF) {
            Id nxt = in->jump;
            if (nxt < f->nins && !seen[nxt]) { seen[nxt] = 1; queue[qtail++] = nxt; }
        }
        if (cur + 1 < f->nins && !seen[cur + 1]) { seen[cur + 1] = 1; queue[qtail++] = cur + 1; }
    }
    return true;
}

static void prepare_class_metadata(BBImage *b) {
    for (Id ci = 0; ci < b->classes; ci++) {
        Class *c = b->class + ci;
        c->defaults_fn = ABSENT;
        c->init_fn = ABSENT;
        c->defaults_empty = false;
        c->inline_init = false;
        c->init_arity = 0;
        for (Id mi = 0; mi < c->methods; mi++) {
            Id fid = c->functions[mi];
            if (b->fn[fid].flags & 8) c->defaults_fn = fid;
            if (b->fn[fid].flags & 4) c->init_fn = fid;
        }
        if (c->defaults_fn == ABSENT) {
            c->defaults_empty = true;
        } else {
            Function *df = b->fn + c->defaults_fn;
            if (df->ins && df->nins == 1 && df->ins[0].op == BB_OP_RET_NONE)
                c->defaults_empty = true;
        }
        if (c->count != 0 || !c->defaults_empty || c->fields > 8) continue;
        if (c->init_fn == ABSENT) {
            if (c->fields == 0) { c->inline_init = true; c->init_arity = 0; }
            continue;
        }
        Function *init = b->fn + c->init_fn;
        if (!init->ins || (init->flags & 2) || init->arity > 16 || !init->nins) continue;
        bool has_handler = false;
        for (Id hi = 0; hi < b->handlers; hi++)
            if (b->handler[hi].fn == c->init_fn) { has_handler = true; break; }
        if (has_handler) continue;
        bool params_ok = true;
        for (Id p = 0; p < init->arity; p++)
            if (init->slot[p].type || init->slot[p].flags) { params_ok = false; break; }
        if (!params_ok) continue;
        if (init->ins[init->nins - 1].op != BB_OP_RET_NONE) continue;
        uint32_t mask = 0;
        bool body_ok = (init->nins - 1 == c->fields);
        for (Id k = 0; body_ok && k + 1 < init->nins; k++) {
            const DecodedIns *in = init->ins + k;
            if (in->op != BB_OP_SET || in->lmode != 0 || in->link != init->arity ||
                in->src_mode[0] != 0 || in->src[0] >= init->arity) {
                body_ok = false;
                break;
            }
            Id fi = ABSENT;
            for (Id fidx = 0; fidx < c->fields; fidx++) {
                if (same_const_bytes(b, c->names[fidx], in->fields[1])) { fi = fidx; break; }
            }
            if (fi == ABSENT || c->field[fi].type || (c->field[fi].flags & 1) || (mask & (1u << fi))) {
                body_ok = false;
                break;
            }
            mask |= (1u << fi);
            c->init_map[fi] = (uint16_t)in->src[0];
        }
        if (body_ok && mask == ((1u << c->fields) - 1u)) {
            c->inline_init = true;
            c->init_arity = (uint16_t)init->arity;
        }
    }
}

static Id find_class_field(BBImage *b, Id cid, Id name_const) {
    const Class *c = b->class + cid;
    for (Id fi = 0; fi < c->fields; fi++)
        if (same_const_bytes(b, c->names[fi], name_const)) return fi;
    return ABSENT;
}

static bool sra_val_mode_ok(BBImage *b, uint8_t mode, Id x) {
    int64_t imm;
    double fimm;
    return mode == 0 || mode == 2 || get_int_const(b, mode, x, &imm) || get_float_const(b, mode, x, &fimm);
}

static bool ins_has_heap_effect_or_call(Id op) {
    switch (op) {
    case BB_OP_CALL: case BB_OP_INVOKE: case BB_OP_CALL_EXTERNAL: case BB_OP_CALL_INDIRECT:
    case BB_OP_SERVICE: case BB_OP_READ_FILE: case BB_OP_WRITE_FILE: case BB_OP_APPEND_FILE:
    case BB_OP_OPEN_FILE: case BB_OP_SET: case BB_OP_PUT: case BB_OP_APPEND:
    case BB_OP_PUT_REF: case BB_OP_APPEND_REF: case BB_OP_REF: case BB_OP_WRITE:
    case BB_OP_REBIND_REF: case BB_OP_BORROW_FIELD: case BB_OP_BORROW_RECEIVER:
    case BB_OP_STORE_GLOBAL: case BB_OP_LINK_GLOBAL:
        return true;
    default:
        return false;
    }
}

static bool ins_writes_slot(const DecodedIns *in, Id s) {
    const char *layout = bb_opcodes[in->op].layout;
    if ((layout[0] == 'D' || layout[0] == 'Q') && in->fields[0] == s) return true;
    if (in->has_link && !in->lmode && in->link == s) return true;
    if (in->op == BB_OP_REBIND_REF && in->fields[0] == s) return true;
    return false;
}

/* Try to fuse the just-emitted FOP_ADD_SS/FOP_ADD_DYN_SS at fast[out-1] with
   the immediately preceding FOP_ADD_SS/FOP_ADD_DYN_SS at fast[out-2]. */
static Id try_fuse_add3(const Function *f, FastIns *fast, const uint8_t *fast_bar, Id out,
                        Id next_wire, bool has_handlers) {
    if (out < 2 || fast_bar[out - 1]) return out;
    FastIns *p = fast + out - 2;
    FastIns *c = fast + out - 1;
    if ((p->op != FOP_ADD_SS && p->op != FOP_ADD_DYN_SS) ||
        (c->op != FOP_ADD_SS && c->op != FOP_ADD_DYN_SS))
        return out;
    if (p->flags != DEST_PLAIN || c->flags > DEST_F64) return out;
    if (c->b != p->a || c->c == p->a) return out;
    if (p->a != c->a && !slot_dead_after(f, next_wire, f->nins, p->a, has_handlers)) return out;
    uint8_t fl = (uint8_t)(c->flags | (p->op == FOP_ADD_DYN_SS ? 4 : 0) | (c->op == FOP_ADD_DYN_SS ? 8 : 0));
    p->op = FOP_ADD3_SSS;
    p->flags = fl;
    p->a = c->a;
    p->aux.u.u0 = c->c;
    return out - 1;
}

static void compile_fast_function(BBImage *b, Id fid) {
    Function *f = b->fn + fid;
    f->fast_slots = f->slots;
    if (!f->ins || !f->nins) return;
    bool has_handlers = false;
    uint8_t *barrier = calloc(f->nins, 1);
    Id *map = malloc((size_t)f->nins * sizeof *map);
    if (!barrier || !map) { free(barrier); free(map); return; }
    for (Id j = 0; j < f->nins; j++) {
        DecodedIns *in = f->ins + j;
        if (in->op >= BB_OP_JMP && in->op <= BB_OP_JF && in->jump < f->nins)
            barrier[in->jump] = 1;
    }
    for (Id hi = 0; hi < b->handlers; hi++) {
        Handler *h = b->handler + hi;
        if (h->fn != fid) continue;
        has_handlers = true;
        Id s = instruction_index(f, h->start);
        Id e = h->end < f->length ? instruction_index(f, h->end) : f->nins;
        if (s < f->nins) barrier[s] = 1;
        if (e < f->nins) barrier[e] = 1;
        if (h->target_ip < f->nins) barrier[h->target_ip] = 1;
    }

    // Intraprocedural Escape Analysis for Scalar Replacement of Aggregates (SRA).
    // Proves non-escaping local NEW instances (with inline_init) and fixed-size LISTs
    // so their fields/elements can live directly in frame slots without heap allocation.
    enum { SRA_NONE = 0, SRA_CLASS = 1, SRA_LIST = 2 };
    uint8_t *sra_kind = NULL, *sra_escaped = NULL, *def_in_blk = NULL;
    uint8_t *sra_mutated = NULL, *sra_ro = NULL, *dead_ins = NULL, *fast_bar = NULL;
    Id *sra_meta = NULL, *sra_base = NULL, *known_cls = NULL;
    Id (*sra_alias)[8] = NULL;
    if (!has_handlers && f->slots > 0 && f->slots <= MAX_SLOTS) {
        sra_kind = calloc(f->slots, 1);
        sra_escaped = calloc(f->slots, 1);
        def_in_blk = calloc(f->slots, 1);
        sra_mutated = calloc(f->slots, 1);
        sra_ro = calloc(f->slots, 1);
        dead_ins = calloc(f->nins, 1);
        sra_meta = malloc((size_t)f->slots * sizeof *sra_meta);
        sra_base = malloc((size_t)f->slots * sizeof *sra_base);
        known_cls = malloc((size_t)f->slots * sizeof *known_cls);
        sra_alias = malloc((size_t)f->slots * sizeof *sra_alias);
        if (sra_kind && sra_escaped && def_in_blk && sra_mutated && sra_ro &&
            dead_ins && sra_meta && sra_base && known_cls && sra_alias) {
            Id param_end = f->arity + ((f->flags & 1) ? 1 : 0);
            for (Id s = 0; s < f->slots; s++) {
                sra_meta[s] = ABSENT;
                sra_base[s] = ABSENT;
                known_cls[s] = ABSENT;
                if (s < param_end || f->slot[s].type || f->slot[s].flags)
                    sra_escaped[s] = 1;
            }
            // Pass A: classify definitions and mark any escaping uses.
            for (Id j = 0; j < f->nins; j++) {
                const DecodedIns *in = f->ins + j;
                Id op = in->op;
                if (barrier[j])
                    for (Id s = 0; s < f->slots; s++) known_cls[s] = ABSENT;
                const char *layout = bb_opcodes[op].layout;
                // Any slot inside an argument range escapes.
                if (in->count) {
                    for (Id k = 0; layout[k]; k++) {
                        if (layout[k] == 'A') {
                            Id base = in->fields[k];
                            for (Id a = 0; a < in->count && base + a < f->slots; a++)
                                sra_escaped[base + a] = 1;
                            break;
                        }
                    }
                }
                if (op == BB_OP_REBIND_REF && in->fields[0] < f->slots) sra_escaped[in->fields[0]] = 1;
                if ((op == BB_OP_SUPER || op == BB_OP_BASE) && (f->flags & 1)) sra_escaped[f->arity] = 1;
                // Linked mutation target.
                if (in->has_link && !in->lmode && in->link < f->slots) {
                    Id ls = in->link;
                    if (op == BB_OP_SET) {
                        if (in->src_mode[0] == 0 && in->src[0] == ls) sra_escaped[ls] = 1;
                    } else if (op == BB_OP_PUT) {
                        if ((in->src_mode[0] == 0 && in->src[0] == ls) ||
                            (in->src_mode[1] == 0 && in->src[1] == ls))
                            sra_escaped[ls] = 1;
                    } else {
                        sra_escaped[ls] = 1;
                    }
                }
                // Source operands.
                for (uint8_t k = 0; k < in->nsrc; k++) {
                    if (in->src_mode[k]) continue;
                    Id ss = in->src[k];
                    if (ss >= f->slots) continue;
                    bool ok_read = (k == 0 && op == BB_OP_GET && in->fields[0] != ss) ||
                                   (k == 0 && op == BB_OP_INDEX && in->fields[0] != ss);
                    if (!ok_read) sra_escaped[ss] = 1;
                }
                // Destination writes.
                if ((layout[0] == 'D' || layout[0] == 'Q') && in->fields[0] < f->slots) {
                    Id d = in->fields[0];
                    if (op == BB_OP_NEW) {
                        Id cid = (in->src_mode[0] == 0 && in->src[0] < f->slots && in->src[0] != d)
                                     ? known_cls[in->src[0]] : ABSENT;
                        if (cid != ABSENT && b->class[cid].inline_init &&
                            b->class[cid].fields >= 1 && b->class[cid].fields <= 8 &&
                            in->count == b->class[cid].init_arity &&
                            b->class[cid].init_arity == b->class[cid].fields) {
                            if (sra_kind[d] == SRA_NONE) { sra_kind[d] = SRA_CLASS; sra_meta[d] = cid; }
                            else if (sra_kind[d] != SRA_CLASS || sra_meta[d] != cid) sra_escaped[d] = 1;
                        } else {
                            sra_escaped[d] = 1;
                        }
                    } else if (op == BB_OP_LIST) {
                        if (in->count >= 1 && in->count <= 8) {
                            if (sra_kind[d] == SRA_NONE) { sra_kind[d] = SRA_LIST; sra_meta[d] = in->count; }
                            else if (sra_kind[d] != SRA_LIST || sra_meta[d] != in->count) sra_escaped[d] = 1;
                        } else {
                            sra_escaped[d] = 1;
                        }
                    } else {
                        sra_escaped[d] = 1;
                    }
                    known_cls[d] = (op == BB_OP_CLASS) ? in->fields[1] : ABSENT;
                }
                if (op == BB_OP_REF || op == BB_OP_WRITE || op == BB_OP_REBIND_REF)
                    for (Id s = 0; s < f->slots; s++) known_cls[s] = ABSENT;
                if (op == BB_OP_JMP || op == BB_OP_JT || op == BB_OP_JF)
                    for (Id s = 0; s < f->slots; s++) known_cls[s] = ABSENT;
            }
            // Pass B: validate all GET/SET/INDEX/PUT against resolved kind/class/length.
            for (Id j = 0; j < f->nins; j++) {
                const DecodedIns *in = f->ins + j;
                Id op = in->op;
                if (barrier[j]) memset(def_in_blk, 0, f->slots);
                if (op == BB_OP_NEW && in->fields[0] < f->slots &&
                    !sra_escaped[in->fields[0]] && sra_kind[in->fields[0]] == SRA_CLASS)
                    def_in_blk[in->fields[0]] = 1;
                else if (op == BB_OP_LIST && in->fields[0] < f->slots &&
                         !sra_escaped[in->fields[0]] && sra_kind[in->fields[0]] == SRA_LIST)
                    def_in_blk[in->fields[0]] = 1;
                if (op == BB_OP_GET && !in->src_mode[0] && in->src[0] < f->slots) {
                    Id s = in->src[0];
                    if (!sra_escaped[s] && sra_kind[s] != SRA_NONE) {
                        if (sra_kind[s] != SRA_CLASS || !def_in_blk[s] ||
                            find_class_field(b, sra_meta[s], in->fields[2]) == ABSENT)
                            sra_escaped[s] = 1;
                    }
                } else if (op == BB_OP_SET && !in->lmode && in->link < f->slots) {
                    Id s = in->link;
                    sra_mutated[s] = 1;
                    if (!sra_escaped[s] && sra_kind[s] != SRA_NONE) {
                        if (sra_kind[s] != SRA_CLASS || !def_in_blk[s] ||
                            find_class_field(b, sra_meta[s], in->fields[1]) == ABSENT ||
                            !sra_val_mode_ok(b, in->src_mode[0], in->src[0]))
                            sra_escaped[s] = 1;
                    }
                } else if (op == BB_OP_INDEX && !in->src_mode[0] && in->src[0] < f->slots) {
                    Id s = in->src[0];
                    if (!sra_escaped[s] && sra_kind[s] != SRA_NONE) {
                        int64_t idx = -1;
                        if (sra_kind[s] != SRA_LIST || !def_in_blk[s] ||
                            !get_int_const(b, in->src_mode[1], in->src[1], &idx) ||
                            idx < 0 || (uint64_t)idx >= sra_meta[s])
                            sra_escaped[s] = 1;
                    }
                } else if (op == BB_OP_PUT && !in->lmode && in->link < f->slots) {
                    Id s = in->link;
                    sra_mutated[s] = 1;
                    if (!sra_escaped[s] && sra_kind[s] != SRA_NONE) {
                        int64_t idx = -1;
                        if (sra_kind[s] != SRA_LIST || !def_in_blk[s] ||
                            !get_int_const(b, in->src_mode[0], in->src[0], &idx) ||
                            idx < 0 || (uint64_t)idx >= sra_meta[s] ||
                            !sra_val_mode_ok(b, in->src_mode[1], in->src[1]))
                            sra_escaped[s] = 1;
                    }
                }
                if (op == BB_OP_JMP || op == BB_OP_JT || op == BB_OP_JF)
                    memset(def_in_blk, 0, f->slots);
            }
            // Pass C: for single-def read-only basic-block-local SRA slots with zero
            // intervening mutations/calls before their reads, alias fields directly to
            // initializer source slots and elide the copy + dead arg-MOVs.
            for (Id s = 0; s < f->slots; s++) {
                if (sra_escaped[s] || sra_kind[s] == SRA_NONE || sra_mutated[s]) continue;
                Id def_cnt = 0, j_def = ABSENT, last_use = 0;
                uint32_t read_mask = 0;
                for (Id j = 0; j < f->nins; j++) {
                    const DecodedIns *in = f->ins + j;
                    if ((in->op == BB_OP_NEW || in->op == BB_OP_LIST) && in->fields[0] == s) {
                        def_cnt++; j_def = j;
                    } else if (in->op == BB_OP_GET && !in->src_mode[0] && in->src[0] == s) {
                        Id fi = find_class_field(b, sra_meta[s], in->fields[2]);
                        read_mask |= 1u << fi;
                        last_use = j;
                    } else if (in->op == BB_OP_INDEX && !in->src_mode[0] && in->src[0] == s) {
                        int64_t idx = 0;
                        get_int_const(b, in->src_mode[1], in->src[1], &idx);
                        read_mask |= 1u << (Id)idx;
                        last_use = j;
                    }
                }
                if (def_cnt != 1 || j_def == ABSENT || j_def + 1 >= f->nins) continue;
                if (last_use <= j_def) last_use = j_def;
                bool clean = true;
                for (Id k = j_def + 1; k <= last_use; k++) {
                    if (barrier[k] || ins_has_heap_effect_or_call(f->ins[k].op) ||
                        (f->ins[k].op >= BB_OP_JMP && f->ins[k].op <= BB_OP_JF)) {
                        clean = false; break;
                    }
                }
                if (!clean) continue;
                // Find start of j_def's basic block.
                Id blk_start = j_def;
                while (blk_start > 0 && !barrier[blk_start]) {
                    Id pop = f->ins[blk_start - 1].op;
                    if ((pop >= BB_OP_JMP && pop <= BB_OP_JF) || pop == BB_OP_RET ||
                        pop == BB_OP_RET_NONE || pop == BB_OP_RET_REF ||
                        pop == BB_OP_THROW || pop == BB_OP_PANIC)
                        break;
                    blk_start--;
                }
                const DecodedIns *din = f->ins + j_def;
                Id nf = sra_kind[s] == SRA_CLASS ? b->class[sra_meta[s]].fields : sra_meta[s];
                Id arg_base = sra_kind[s] == SRA_CLASS ? din->fields[2] : din->fields[1];
                Id tmp_alias[8], mov_to_kill[8];
                Id nkill = 0;
                bool ok_ro = true;
                for (Id fi = 0; fi < nf; fi++) {
                    Id aidx = sra_kind[s] == SRA_CLASS ? b->class[sra_meta[s]].init_map[fi] : fi;
                    Id aslot = arg_base + aidx;
                    Id j_arg = ABSENT;
                    for (Id k = j_def; k > blk_start; k--) {
                        if (ins_writes_slot(f->ins + k - 1, aslot)) { j_arg = k - 1; break; }
                    }
                    if (j_arg == ABSENT) { ok_ro = false; break; }
                    if (!(read_mask & (1u << fi))) { tmp_alias[fi] = aslot; continue; }
                    const DecodedIns *ain = f->ins + j_arg;
                    Id src = aslot, check_from = j_def;
                    bool can_kill_mov = false;
                    if (ain->op == BB_OP_MOV && ain->fields[0] == aslot && ain->src_mode[0] == 0 &&
                        dest_kind(f, aslot) == DEST_PLAIN) {
                        Id orig = ain->src[0];
                        bool orig_clob = false;
                        for (Id k = j_arg + 1; k <= last_use; k++) {
                            if (ins_writes_slot(f->ins + k, orig)) { orig_clob = true; break; }
                        }
                        if (!orig_clob) {
                            src = orig;
                            check_from = j_arg;
                            // Check if aslot is dead except at j_def.
                            bool aslot_used = false;
                            for (Id k = j_arg + 1; k < j_def; k++)
                                if (ins_reads_slot(f, f->ins + k, aslot)) { aslot_used = true; break; }
                            if (!aslot_used && slot_dead_after(f, j_def + 1, f->nins, aslot, has_handlers))
                                can_kill_mov = true;
                        }
                    }
                    if (src == aslot) {
                        for (Id k = check_from + 1; k <= last_use; k++) {
                            if (ins_writes_slot(f->ins + k, src)) { ok_ro = false; break; }
                        }
                        if (!ok_ro) break;
                    }
                    tmp_alias[fi] = src;
                    if (can_kill_mov) mov_to_kill[nkill++] = j_arg;
                }
                if (ok_ro) {
                    sra_ro[s] = 1;
                    for (Id fi = 0; fi < nf; fi++) sra_alias[s][fi] = tmp_alias[fi];
                    dead_ins[j_def] = 1;
                    for (Id k = 0; k < nkill; k++) dead_ins[mov_to_kill[k]] = 1;
                }
            }
            Id total_slots = f->slots;
            for (Id s = 0; s < f->slots; s++) {
                if (sra_escaped[s] || sra_kind[s] == SRA_NONE || sra_ro[s]) continue;
                Id nf = sra_kind[s] == SRA_CLASS ? b->class[sra_meta[s]].fields : sra_meta[s];
                if (total_slots + nf <= MAX_SLOTS) {
                    sra_base[s] = total_slots;
                    total_slots += nf;
                } else {
                    sra_escaped[s] = 1;
                }
            }
            f->fast_slots = total_slots;
        }
    }

    Id ic_count = 0;
    for (Id j = 0; j < f->nins; j++) {
        Id op = f->ins[j].op;
        if (op == BB_OP_GET || op == BB_OP_SET) ic_count++;
    }
    FastIns *fast = bb_cache_alloc(b, f->nins, sizeof *fast);
    Id *fast_pc = bb_cache_alloc(b, f->nins, sizeof *fast_pc);
    FieldIC *ics = ic_count ? bb_cache_alloc(b, ic_count, sizeof *ics) : NULL;
    fast_bar = calloc(f->nins + 1, 1);
    if (!fast || !fast_pc || !fast_bar || (ic_count && !ics)) {
        free(sra_kind); free(sra_escaped); free(def_in_blk);
        free(sra_mutated); free(sra_ro); free(dead_ins); free(fast_bar);
        free(sra_meta); free(sra_base); free(known_cls); free(sra_alias);
        free(barrier); free(map);
        f->fast_slots = f->slots;
        return;
    }
    if (ics) memset(ics, 0, ic_count * sizeof *ics);

    Id out = 0, ic_next = 0;
    bool small_fn = f->nins < 65535;
    for (Id j = 0; j < f->nins; j++) {
        const DecodedIns *in = f->ins + j;
        map[j] = out;
        if (barrier[j]) fast_bar[out] = 1;
        if (dead_ins && dead_ins[j]) continue;
        fast_pc[out] = in->pc;
        FastIns fi = {0};
        Id op = in->op;
        Id d = in->fields[0];
        uint8_t dk = dest_kind(f, d);
        int64_t imm = 0;
        double fimm = 0.0;

        // Pattern 0b: Fused `INDEX @t, @col, @idx; EQ @c, @t, #K; JF @c, :target` (when @t,@c dead).
        if (op == BB_OP_INDEX && dk == DEST_PLAIN && in->src_mode[0] == 0 && in->src_mode[1] == 0 &&
            !(sra_base && in->src[0] < f->slots && (sra_base[in->src[0]] != ABSENT || (sra_ro && sra_ro[in->src[0]]))) &&
            j + 2 < f->nins && !barrier[j + 1] && !barrier[j + 2] &&
            f->ins[j + 1].op == BB_OP_EQ && f->ins[j + 2].op == BB_OP_JF) {
            const DecodedIns *in1 = f->ins + j + 1;
            const DecodedIns *in2 = f->ins + j + 2;
            Id d1 = in1->fields[0];
            int64_t kval = 0;
            bool k_ok = false;
            if (in1->src_mode[0] == 0 && in1->src[0] == d &&
                get_int_const(b, in1->src_mode[1], in1->src[1], &kval) && kval >= INT8_MIN && kval <= INT8_MAX)
                k_ok = true;
            else if (in1->src_mode[1] == 0 && in1->src[1] == d &&
                get_int_const(b, in1->src_mode[0], in1->src[0], &kval) && kval >= INT8_MIN && kval <= INT8_MAX)
                k_ok = true;
            if (k_ok && dest_kind(f, d1) == DEST_PLAIN &&
                in2->src_mode[0] == 0 && in2->src[0] == d1 &&
                slot_dead_after(f, j + 3, in2->jump, d1, has_handlers) &&
                (d == d1 || slot_dead_after(f, j + 3, in2->jump, d, has_handlers))) {
                fi.op = FOP_INDEX_EQ_SI_JF;
                fi.flags = (uint8_t)(int8_t)kval;
                fi.a = (uint16_t)in->src[0];
                fi.b = (uint16_t)in->src[1];
                fi.aux.u.u0 = in2->jump;
                fi.aux.u.u1 = j;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                map[j + 2] = out - 1;
                j += 2;
                continue;
            }
        }

        // Pattern 0: Fused `MOD @t, @x, #2; EQ @c, @t, #(0|1); JF @c, :target` (mod2 parity branch).
        if (op == BB_OP_MOD && dk == DEST_PLAIN && in->src_mode[0] == 0 &&
            get_int_const(b, in->src_mode[1], in->src[1], &imm) && imm == 2 &&
            j + 2 < f->nins && !barrier[j + 1] && !barrier[j + 2] &&
            f->ins[j + 1].op == BB_OP_EQ && f->ins[j + 2].op == BB_OP_JF) {
            const DecodedIns *in1 = f->ins + j + 1;
            const DecodedIns *in2 = f->ins + j + 2;
            Id d1 = in1->fields[0];
            int64_t par = 0;
            bool par_ok = false;
            if (in1->src_mode[0] == 0 && in1->src[0] == d &&
                get_int_const(b, in1->src_mode[1], in1->src[1], &par) && (par == 0 || par == 1))
                par_ok = true;
            else if (in1->src_mode[1] == 0 && in1->src[1] == d &&
                get_int_const(b, in1->src_mode[0], in1->src[0], &par) && (par == 0 || par == 1))
                par_ok = true;
            if (par_ok && dest_kind(f, d1) == DEST_PLAIN &&
                in2->src_mode[0] == 0 && in2->src[0] == d1 &&
                slot_dead_after(f, j + 3, in2->jump, d1, has_handlers) &&
                (d == d1 || slot_dead_after(f, j + 3, in2->jump, d, has_handlers))) {
                fi.op = FOP_MOD2_EQ_JF;
                fi.flags = (uint8_t)par;
                fi.a = (uint16_t)in->src[0];
                fi.aux.u.u0 = in2->jump;
                fi.aux.u.u1 = j;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                map[j + 2] = out - 1;
                j += 2;
                continue;
            }
        }

        // Pattern 1: Fused Compare + JF (when compare result slot is dead after branch).
        if (op >= BB_OP_EQ && op <= BB_OP_GE && dk == DEST_PLAIN &&
            j + 1 < f->nins && !barrier[j + 1] &&
            f->ins[j + 1].op == BB_OP_JF &&
            f->ins[j + 1].src_mode[0] == 0 && f->ins[j + 1].src[0] == d &&
            slot_dead_after(f, j + 2, f->ins[j + 1].jump, d, has_handlers)) {
            Id target = f->ins[j + 1].jump;
            if (in->src_mode[0] == 0 && in->src_mode[1] == 0) {
                static const uint8_t ss_jf[6] = {
                    FOP_EQ_SS_JF, FOP_NE_SS_JF, FOP_LT_SS_JF,
                    FOP_LE_SS_JF, FOP_GT_SS_JF, FOP_GE_SS_JF
                };
                fi.op = ss_jf[op - BB_OP_EQ];
                fi.a = (uint16_t)in->src[0];
                fi.b = (uint16_t)in->src[1];
                fi.aux.u.u0 = target; // remapped in pass 2
                fi.aux.u.u1 = j;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                j++;
                continue;
            }
            if (small_fn && in->src_mode[0] == 0 && get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                static const uint8_t si_jf[6] = {
                    FOP_EQ_SI_JF, FOP_NE_SI_JF, FOP_LT_SI_JF,
                    FOP_LE_SI_JF, FOP_GT_SI_JF, FOP_GE_SI_JF
                };
                fi.op = si_jf[op - BB_OP_EQ];
                fi.a = (uint16_t)in->src[0];
                fi.b = (uint16_t)target; // remapped in pass 2
                fi.c = (uint16_t)j;
                fi.aux.imm = imm;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                j++;
                continue;
            }
            if (small_fn && in->src_mode[1] == 0 && get_int_const(b, in->src_mode[0], in->src[0], &imm)) {
                static const uint8_t si_jf_rev[6] = {
                    FOP_EQ_SI_JF, FOP_NE_SI_JF, FOP_GT_SI_JF,
                    FOP_GE_SI_JF, FOP_LT_SI_JF, FOP_LE_SI_JF
                };
                fi.op = si_jf_rev[op - BB_OP_EQ];
                fi.a = (uint16_t)in->src[1];
                fi.b = (uint16_t)target;
                fi.c = (uint16_t)j;
                fi.aux.imm = imm;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                j++;
                continue;
            }
        }

        // Pattern 1b: Fused `SUB @arg, @src, #K; CALL @dest, fn, @arg, 1` where @arg is dead.
        if (op == BB_OP_SUB && dk == DEST_PLAIN && in->src_mode[0] == 0 &&
            get_int_const(b, in->src_mode[1], in->src[1], &imm) &&
            imm >= INT16_MIN && imm <= INT16_MAX &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_CALL &&
            f->ins[j + 1].count == 1 && f->ins[j + 1].fields[2] == d) {
            const DecodedIns *in2 = f->ins + j + 1;
            Id callee_id = in2->fields[1];
            Function *callee = b->fn + callee_id;
            Id d2 = in2->fields[0];
            if ((callee->fast_flags & FN_FAST_CALL) && callee->ins &&
                (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers))) {
                fi.op = FOP_SUB_CALL_1;
                fi.flags = d2 == ABSENT ? DEST_PLAIN : dest_kind(f, d2);
                fi.a = d2 == ABSENT ? ABSENT16 : (uint16_t)d2;
                fi.b = (uint16_t)in->src[0];
                fi.c = (uint16_t)(int16_t)imm;
                fi.aux.u.u0 = callee_id;
                fi.aux.u.u1 = j + 1;
                fast[out++] = fi;
                map[j + 1] = out - 1;
                j++;
                continue;
            }
        }

        // Pattern 2: Fused Loop Backedge `ADD d, d, #1; JMP :head` where :head is LT/LE_SS_JF d, limit, :exit.
        if ((op == BB_OP_ADD || op == BB_OP_ADD_DYNAMIC) && dk <= DEST_I64 &&
            in->src_mode[0] == 0 && in->src[0] == d &&
            get_int_const(b, in->src_mode[1], in->src[1], &imm) && imm == 1 &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_JMP) {
            Id head = f->ins[j + 1].jump;
            if (head < j) {
                Id hfast = map[head];
                if ((fast[hfast].op == FOP_LT_SS_JF || fast[hfast].op == FOP_LE_SS_JF) &&
                    fast[hfast].a == (uint16_t)d && hfast < 65535 && hfast + 1 <= out) {
                    fi.op = fast[hfast].op == FOP_LT_SS_JF ? FOP_INC_LT_JMP : FOP_INC_LE_JMP;
                    fi.flags = dk;
                    fi.a = (uint16_t)d;
                    fi.b = fast[hfast].b;
                    fi.c = (uint16_t)hfast;
                    fi.aux.u.u0 = hfast + 1; // already a FastIns index (loop body)
                    fi.aux.u.u1 = fast[hfast].aux.u.u0; // wire index of exit, remapped in pass 2
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }
            }
        }

        // Pattern 2b: Fused strided loop backedge `ADD d, d, step; JMP :head` where :head is LT/LE_SS_JF d, limit, :exit.
        if ((op == BB_OP_ADD || op == BB_OP_ADD_DYNAMIC) && dk <= DEST_I64 &&
            in->src_mode[0] == 0 && in->src[0] == d && in->src_mode[1] == 0 &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_JMP) {
            Id head = f->ins[j + 1].jump;
            if (head < j) {
                Id hfast = map[head];
                if ((fast[hfast].op == FOP_LT_SS_JF || fast[hfast].op == FOP_LE_SS_JF) &&
                    fast[hfast].a == (uint16_t)d && hfast + 1 <= out) {
                    fi.op = fast[hfast].op == FOP_LT_SS_JF ? FOP_ADD_LT_JMP : FOP_ADD_LE_JMP;
                    fi.flags = dk;
                    fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[1];
                    fi.c = fast[hfast].b;
                    fi.aux.u.u0 = hfast + 1;
                    fi.aux.u.u1 = fast[hfast].aux.u.u0;
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }
            }
        }

        // Pattern 2c: Fused countdown backedge `SUB d, d, #1; JMP :head` where :head is GT_SI_JF d, #0, :exit.
        if (op == BB_OP_SUB && dk <= DEST_I64 &&
            in->src_mode[0] == 0 && in->src[0] == d &&
            get_int_const(b, in->src_mode[1], in->src[1], &imm) && imm == 1 &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_JMP) {
            Id head = f->ins[j + 1].jump;
            if (head < j) {
                Id hfast = map[head];
                if (fast[hfast].op == FOP_GT_SI_JF && fast[hfast].a == (uint16_t)d &&
                    fast[hfast].aux.imm == 0 && hfast + 1 <= out) {
                    fi.op = FOP_DEC_GT0_JMP;
                    fi.flags = dk;
                    fi.a = (uint16_t)d;
                    fi.aux.u.u0 = hfast + 1;
                    fi.aux.u.u1 = fast[hfast].b;
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }
            }
        }

        // Pattern 3: Fused `ADD/ADD_DYNAMIC @d, @x, @y; RET @d` in plain-result function.
        if ((op == BB_OP_ADD || op == BB_OP_ADD_DYNAMIC) && (f->fast_flags & FN_PLAIN_RESULT) &&
            dk == DEST_PLAIN && in->src_mode[0] == 0 && in->src_mode[1] == 0 &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_RET &&
            f->ins[j + 1].src_mode[0] == 0 && f->ins[j + 1].src[0] == d) {
            fi.op = FOP_ADD_RET_FAST;
            fi.flags = op == BB_OP_ADD_DYNAMIC ? 1 : 0;
            fi.a = (uint16_t)in->src[0];
            fi.b = (uint16_t)in->src[1];
            fi.aux.u.u0 = j;
            fast[out++] = fi;
            map[j + 1] = out - 1;
            j++;
            continue;
        }

        // Pattern 4: Fused `MUL @t, @x, #K; MOD @d2, @t, #M` (M > 2).
        if (op == BB_OP_MUL && dk == DEST_PLAIN && in->src_mode[0] == 0 &&
            get_int_const(b, in->src_mode[1], in->src[1], &imm) &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_MOD &&
            f->ins[j + 1].src_mode[0] == 0 && f->ins[j + 1].src[0] == d) {
            const DecodedIns *in2 = f->ins + j + 1;
            int64_t mod_d = 0;
            Id d2 = in2->fields[0];
            uint8_t dk2 = dest_kind(f, d2);
            if (dk2 <= DEST_I64 && get_int_const(b, in2->src_mode[1], in2->src[1], &mod_d) && mod_d > 2 &&
                (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers))) {
                Id mid = add_mod_magic(b, mod_d);
                if (mid != ABSENT) {
                    fi.op = FOP_MUL_MOD_CONST;
                    fi.flags = dk2;
                    fi.a = (uint16_t)d2;
                    fi.b = (uint16_t)in->src[0];
                    fi.c = (uint16_t)mid;
                    fi.aux.imm = imm;
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }
            }
        }

        // Pattern 5: Fused `ADD/ADD_DYNAMIC @t, @x, @y; MOD @d2, @t, #M` (M > 2).
        if ((op == BB_OP_ADD || op == BB_OP_ADD_DYNAMIC) && dk == DEST_PLAIN &&
            in->src_mode[0] == 0 && in->src_mode[1] == 0 &&
            j + 1 < f->nins && !barrier[j + 1] && f->ins[j + 1].op == BB_OP_MOD &&
            f->ins[j + 1].src_mode[0] == 0 && f->ins[j + 1].src[0] == d) {
            const DecodedIns *in2 = f->ins + j + 1;
            int64_t mod_d = 0;
            Id d2 = in2->fields[0];
            uint8_t dk2 = dest_kind(f, d2);
            if (dk2 <= DEST_I64 && get_int_const(b, in2->src_mode[1], in2->src[1], &mod_d) && mod_d > 2 &&
                (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers))) {
                Id mid = add_mod_magic(b, mod_d);
                if (mid != ABSENT) {
                    fi.op = FOP_ADD_MOD_CONST;
                    fi.flags = dk2;
                    fi.a = (uint16_t)d2;
                    fi.b = (uint16_t)in->src[0];
                    fi.c = (uint16_t)in->src[1];
                    fi.aux.u.u0 = mid;
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }
            }
        }

        // Pattern 6, 7 & 8: Fused `MUL @t, (@x, @y | @x, #K | #K, @x); ADD/ADD_DYNAMIC @d2, ...`.
        if (op == BB_OP_MUL && dk == DEST_PLAIN &&
            j + 1 < f->nins && !barrier[j + 1] &&
            (f->ins[j + 1].op == BB_OP_ADD || f->ins[j + 1].op == BB_OP_ADD_DYNAMIC)) {
            const DecodedIns *in2 = f->ins + j + 1;
            Id d2 = in2->fields[0];
            uint8_t dk2 = dest_kind(f, d2);
            bool dead_t = (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers));
            if (dead_t && dk2 <= DEST_I64) {
                Id mul_slot = ABSENT;
                int64_t mul_k = 0;
                if (in->src_mode[0] == 0 && get_int_const(b, in->src_mode[1], in->src[1], &mul_k))
                    mul_slot = in->src[0];
                else if (in->src_mode[1] == 0 && get_int_const(b, in->src_mode[0], in->src[0], &mul_k))
                    mul_slot = in->src[1];

                int64_t add_c = 0;
                bool add_const_ok = false;
                if (in2->src_mode[0] == 0 && in2->src[0] == d &&
                    get_int_const(b, in2->src_mode[1], in2->src[1], &add_c))
                    add_const_ok = true;
                else if (in2->src_mode[1] == 0 && in2->src[1] == d &&
                    get_int_const(b, in2->src_mode[0], in2->src[0], &add_c))
                    add_const_ok = true;

                if (mul_slot != ABSENT && add_const_ok && add_c >= INT16_MIN && add_c <= INT16_MAX) {
                    fi.op = FOP_MUL_SI_ADD_I;
                    fi.flags = dk2;
                    fi.a = (uint16_t)d2;
                    fi.b = (uint16_t)mul_slot;
                    fi.c = (uint16_t)(int16_t)add_c;
                    fi.aux.imm = mul_k;
                    fast[out++] = fi;
                    map[j + 1] = out - 1;
                    j++;
                    continue;
                }

                if (in2->src_mode[0] == 0 && in2->src_mode[1] == 0) {
                    Id z = ABSENT;
                    if (in2->src[0] == d && in2->src[1] != d) z = in2->src[1];
                    else if (in2->src[1] == d && in2->src[0] != d) z = in2->src[0];
                    if (z != ABSENT) {
                        if (in->src_mode[0] == 0 && in->src_mode[1] == 0) {
                            fi.op = FOP_MADD_SSS;
                            fi.flags = dk2;
                            fi.a = (uint16_t)d2;
                            fi.b = (uint16_t)in->src[0];
                            fi.c = (uint16_t)in->src[1];
                            fi.aux.u.u0 = z;
                            fast[out++] = fi;
                            map[j + 1] = out - 1;
                            j++;
                            continue;
                        }
                        if (mul_slot != ABSENT) {
                            fi.op = FOP_MUL_SI_ADD_S;
                            fi.flags = dk2;
                            fi.a = (uint16_t)d2;
                            fi.b = (uint16_t)mul_slot;
                            fi.c = (uint16_t)z;
                            fi.aux.imm = mul_k;
                            fast[out++] = fi;
                            map[j + 1] = out - 1;
                            j++;
                            continue;
                        }
                    }
                }
            }
        }

        // Single-instruction specializations.
        switch (op) {
        case BB_OP_NOP:
            fi.op = FOP_NOP;
            break;
        case BB_OP_RESET:
            fi.op = FOP_RESET;
            fi.a = (uint16_t)d;
            break;
        case BB_OP_MOV:
            if (dk <= DEST_F64) {
                if (in->src_mode[0] == 0) {
                    fi.op = FOP_MOV_SS; fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                    fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[0], in->src[0], &imm) && dk <= DEST_I64) {
                    fi.op = FOP_MOV_SI; fi.flags = dk; fi.a = (uint16_t)d; fi.aux.imm = imm;
                } else if (get_float_const(b, in->src_mode[0], in->src[0], &fimm) && (dk == DEST_PLAIN || dk == DEST_F64)) {
                    fi.op = FOP_MOV_SF; fi.flags = dk; fi.a = (uint16_t)d; fi.aux.fimm = fimm;
                } else if (in->src_mode[0] == 2 && b->constant_values && dk == DEST_PLAIN) {
                    fi.op = FOP_MOV_SC; fi.flags = dk; fi.a = (uint16_t)d; fi.aux.u.u0 = in->src[0];
                    fi.aux.u.u1 = j;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_ADD: case BB_OP_SUB: case BB_OP_MUL: case BB_OP_DIV: case BB_OP_MOD: case BB_OP_ADD_DYNAMIC:
            if (dk <= DEST_F64 && in->src_mode[0] == 0) {
                if (in->src_mode[1] == 0) {
                    fi.op = op == BB_OP_ADD ? FOP_ADD_SS : op == BB_OP_SUB ? FOP_SUB_SS :
                            op == BB_OP_MUL ? FOP_MUL_SS : op == BB_OP_DIV ? FOP_DIV_SS :
                            op == BB_OP_MOD ? FOP_MOD_SS : FOP_ADD_DYN_SS;
                    fi.flags = dk;
                    fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)in->src[1];
                    fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                    if (op == BB_OP_MOD && imm == 2) {
                        fi.op = FOP_MOD2_S; fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                        fi.aux.u.u0 = j;
                    } else if (op == BB_OP_MOD && imm > 2) {
                        Id mid = add_mod_magic(b, imm);
                        if (mid != ABSENT) {
                            fi.op = FOP_MOD_POS_CONST; fi.flags = dk; fi.a = (uint16_t)d;
                            fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)mid; fi.aux.u.u0 = j;
                        } else {
                            fi.op = FOP_MOD_SI; fi.flags = dk; fi.a = (uint16_t)d;
                            fi.b = (uint16_t)in->src[0]; fi.aux.imm = imm;
                        }
                    } else if (op == BB_OP_DIV && imm == 2) {
                        fi.op = FOP_DIV2_S; fi.flags = dk; fi.a = (uint16_t)d;
                        fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
                    } else {
                        fi.op = op == BB_OP_ADD ? FOP_ADD_SI : op == BB_OP_SUB ? FOP_SUB_SI :
                                op == BB_OP_MUL ? FOP_MUL_SI : op == BB_OP_DIV ? FOP_DIV_SI :
                                op == BB_OP_MOD ? FOP_MOD_SI : FOP_ADD_DYN_SI;
                        fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                        fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                        fi.aux.imm = imm;
                    }
                } else if (op != BB_OP_MOD && get_float_const(b, in->src_mode[1], in->src[1], &fimm)) {
                    fi.op = (op == BB_OP_ADD || op == BB_OP_ADD_DYNAMIC) ? FOP_ADD_SF :
                            op == BB_OP_SUB ? FOP_SUB_SF : op == BB_OP_MUL ? FOP_MUL_SF : FOP_DIV_SF;
                    fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                    fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.fimm = fimm;
                } else if (op == BB_OP_ADD_DYNAMIC && dk == DEST_PLAIN &&
                           get_string_const(b, in->src_mode[1], in->src[1])) {
                    fi.op = FOP_ADD_DYN_STR_S; fi.flags = dk; fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = in->src[1]; fi.aux.u.u1 = j;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else if (dk <= DEST_F64 && in->src_mode[1] == 0 && (op == BB_OP_ADD || op == BB_OP_MUL)) {
                if (get_int_const(b, in->src_mode[0], in->src[0], &imm)) {
                    fi.op = op == BB_OP_ADD ? FOP_ADD_SI : FOP_MUL_SI;
                    fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[1];
                    fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.imm = imm;
                } else if (get_float_const(b, in->src_mode[0], in->src[0], &fimm)) {
                    fi.op = op == BB_OP_ADD ? FOP_ADD_SF : FOP_MUL_SF;
                    fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[1];
                    fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.fimm = fimm;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_EQ: case BB_OP_NE: case BB_OP_LT: case BB_OP_LE: case BB_OP_GT: case BB_OP_GE:
            if (dk == DEST_PLAIN && in->src_mode[0] == 0) {
                if (in->src_mode[1] == 0) {
                    static const uint8_t ss[6] = {FOP_EQ_SS,FOP_NE_SS,FOP_LT_SS,FOP_LE_SS,FOP_GT_SS,FOP_GE_SS};
                    fi.op = ss[op - BB_OP_EQ]; fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)in->src[1]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                    static const uint8_t si[6] = {FOP_EQ_SI,FOP_NE_SI,FOP_LT_SI,FOP_LE_SI,FOP_GT_SI,FOP_GE_SI};
                    fi.op = si[op - BB_OP_EQ]; fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.imm = imm;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_JMP:
            fi.op = FOP_JMP; fi.aux.u.u0 = in->jump; // remapped in pass 2
            break;
        case BB_OP_JF: case BB_OP_JT:
            fi.op = op == BB_OP_JF ? FOP_JF : FOP_JT;
            fi.flags = in->src_mode[0];
            fi.a = in->src_mode[0] == 0 ? (uint16_t)in->src[0] : 0;
            fi.aux.u.u0 = in->jump; // remapped in pass 2
            fi.aux.u.u1 = j;
            break;
        case BB_OP_CALL: {
            Id callee_id = in->fields[1];
            Function *callee = b->fn + callee_id;
            if ((callee->fast_flags & FN_FAST_CALL) && callee->ins) {
                fi.a = d == ABSENT ? ABSENT16 : (uint16_t)d;
                fi.b = (uint16_t)in->fields[2]; // arg base
                fi.c = (uint16_t)in->count;
                fi.flags = d == ABSENT ? DEST_PLAIN : dk;
                fi.aux.u.u0 = callee_id;
                fi.aux.u.u1 = j;
                fi.op = in->count == 1 ? FOP_CALL_FAST_1 :
                        in->count == 2 ? FOP_CALL_FAST_2 : FOP_CALL_FAST;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        }
        case BB_OP_RET:
            if ((f->fast_flags & FN_PLAIN_RESULT) && in->src_mode[0] == 0) {
                fi.op = FOP_RET_FAST; fi.a = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_RET_NONE:
            fi.op = FOP_RET_NONE_FAST; fi.aux.u.u0 = j;
            break;
        case BB_OP_INDEX:
            if (sra_base && !in->src_mode[0] && in->src[0] < f->slots &&
                (sra_base[in->src[0]] != ABSENT || (sra_ro && sra_ro[in->src[0]]))) {
                int64_t idx = 0;
                get_int_const(b, in->src_mode[1], in->src[1], &idx);
                Id es = (sra_ro && sra_ro[in->src[0]])
                            ? sra_alias[in->src[0]][(Id)idx]
                            : sra_base[in->src[0]] + (Id)idx;
                // General peephole: forward scalar-replaced read directly into a binary op if temp d is dead.
                if (dk == DEST_PLAIN && j + 1 < f->nins && !barrier[j + 1]) {
                    const DecodedIns *in2 = f->ins + j + 1;
                    Id op2 = in2->op, d2 = in2->fields[0];
                    uint8_t dk2 = dest_kind(f, d2);
                    if ((op2 == BB_OP_ADD || op2 == BB_OP_ADD_DYNAMIC || op2 == BB_OP_SUB ||
                         op2 == BB_OP_MUL || op2 == BB_OP_DIV || op2 == BB_OP_MOD) &&
                        dk2 <= DEST_F64 && in2->src_mode[0] == 0 && in2->src_mode[1] == 0 &&
                        (in2->src[0] == d || in2->src[1] == d) &&
                        (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers))) {
                        fi.op = op2 == BB_OP_ADD ? FOP_ADD_SS :
                                op2 == BB_OP_ADD_DYNAMIC ? FOP_ADD_DYN_SS :
                                op2 == BB_OP_SUB ? FOP_SUB_SS :
                                op2 == BB_OP_MUL ? FOP_MUL_SS :
                                op2 == BB_OP_DIV ? FOP_DIV_SS : FOP_MOD_SS;
                        fi.flags = dk2;
                        fi.a = (uint16_t)d2;
                        fi.b = (uint16_t)(in2->src[0] == d ? es : in2->src[0]);
                        fi.c = (uint16_t)(in2->src[1] == d ? es : in2->src[1]);
                        fi.aux.u.u0 = j + 1;
                        fast_pc[out] = in2->pc;
                        fast[out++] = fi;
                        out = try_fuse_add3(f, fast, fast_bar, out, j + 2, has_handlers);
                        map[j] = out - 1;
                        map[j + 1] = out - 1;
                        j++;
                        continue;
                    }
                }
                fi.op = FOP_MOV_SS; fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)es; fi.aux.u.u0 = j;
                break;
            }
            if (dk <= DEST_F64 && in->src_mode[0] == 0) {
                if (in->src_mode[1] == 0) {
                    fi.op = FOP_INDEX_SS; fi.flags = dk; fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)in->src[1]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                    fi.op = FOP_INDEX_SI; fi.flags = dk; fi.a = (uint16_t)d;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.imm = imm;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_PUT:
            if (sra_base && !in->lmode && in->link < f->slots && sra_base[in->link] != ABSENT) {
                int64_t idx = 0;
                get_int_const(b, in->src_mode[0], in->src[0], &idx);
                Id es = sra_base[in->link] + (Id)idx;
                if (in->src_mode[1] == 0) {
                    fi.op = FOP_MOV_SS; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.b = (uint16_t)in->src[1]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                    fi.op = FOP_MOV_SI; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.imm = imm;
                } else if (get_float_const(b, in->src_mode[1], in->src[1], &fimm)) {
                    fi.op = FOP_MOV_SF; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.fimm = fimm;
                } else {
                    fi.op = FOP_MOV_SC; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.u.u0 = in->src[1];
                }
                break;
            }
            if (!in->lmode && dest_kind(f, in->link) == DEST_PLAIN && in->src_mode[0] == 0) {
                if (in->src_mode[1] == 0) {
                    fi.op = FOP_PUT_SS; fi.a = (uint16_t)in->link;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)in->src[1]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[1], in->src[1], &imm)) {
                    fi.op = FOP_PUT_SI; fi.a = (uint16_t)in->link;
                    fi.b = (uint16_t)in->src[0]; fi.c = (uint16_t)(j < 65535 ? j : ABSENT16);
                    fi.aux.imm = imm;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_APPEND:
            if (!in->lmode && dest_kind(f, in->link) == DEST_PLAIN) {
                if (in->src_mode[0] == 0) {
                    fi.op = FOP_APPEND_S; fi.a = (uint16_t)in->link;
                    fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[0], in->src[0], &imm)) {
                    fi.op = FOP_APPEND_I; fi.a = (uint16_t)in->link;
                    fi.c = (uint16_t)(j < 65535 ? j : ABSENT16); fi.aux.imm = imm;
                } else {
                    fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
                }
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_LIST:
            if (sra_base && d < f->slots && sra_base[d] != ABSENT) {
                fi.op = FOP_SRA_LIST; fi.a = (uint16_t)sra_base[d];
                fi.b = (uint16_t)in->fields[1]; fi.c = (uint16_t)in->count; fi.aux.u.u0 = j;
            } else if (dk == DEST_PLAIN && in->count <= 8) {
                fi.op = FOP_LIST_FAST; fi.a = (uint16_t)d;
                fi.b = (uint16_t)in->fields[1]; fi.c = (uint16_t)in->count; fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_LEN:
            if (dk <= DEST_I64 && in->src_mode[0] == 0) {
                fi.op = FOP_LEN_S; fi.flags = dk; fi.a = (uint16_t)d;
                fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_SNAPSHOT:
            if (dk == DEST_PLAIN && in->src_mode[0] == 0 && d == in->src[0]) {
                fi.op = FOP_SNAPSHOT_SELF; fi.a = (uint16_t)d; fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_CAST:
            if (in->src_mode[0] == 0 && dk <= DEST_F64 &&
                (in->fields[1] == FLOATING || in->fields[1] == SIGNED)) {
                fi.op = in->fields[1] == FLOATING ? FOP_CAST_F64 : FOP_CAST_I64;
                fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_CLASS:
            if (sra_base && dk == DEST_PLAIN && j + 1 < f->nins) {
                // Elide CLASS load when only consumed by scalar-replaced NEWs before overwrite/return.
                bool dead_cls = false;
                for (Id k = j + 1; k < f->nins && !barrier[k]; k++) {
                    const DecodedIns *ik = f->ins + k;
                    if (ik->op == BB_OP_NEW && ik->fields[0] < f->slots &&
                        (sra_base[ik->fields[0]] != ABSENT || (sra_ro && sra_ro[ik->fields[0]]))) {
                        if (ik->count && d >= ik->fields[2] && d < ik->fields[2] + ik->count) break;
                        continue;
                    }
                    if (ins_reads_slot(f, ik, d)) break;
                    if (ins_overwrites_slot_only(f, ik, d) || ik->op == BB_OP_RET_NONE ||
                        ik->op == BB_OP_RET || ik->op == BB_OP_RET_REF) {
                        dead_cls = true;
                        break;
                    }
                    if (ik->op == BB_OP_JMP || ik->op == BB_OP_JT || ik->op == BB_OP_JF) break;
                }
                if (dead_cls) continue;
            }
            if (dk == DEST_PLAIN) {
                fi.op = FOP_CLASS; fi.a = (uint16_t)d; fi.aux.u.u0 = in->fields[1]; fi.aux.u.u1 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_NEW:
            if (sra_base && d < f->slots && sra_base[d] != ABSENT) {
                fi.op = FOP_SRA_NEW; fi.a = (uint16_t)sra_base[d];
                fi.b = (uint16_t)in->fields[2]; fi.c = (uint16_t)sra_meta[d]; fi.aux.u.u0 = j;
            } else if (dk == DEST_PLAIN && in->src_mode[0] == 0 && in->count <= 16) {
                fi.op = FOP_NEW_FAST; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                fi.c = (uint16_t)in->fields[2]; fi.flags = (uint8_t)in->count;
                fi.aux.u.u0 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_GET:
            if (sra_base && !in->src_mode[0] && in->src[0] < f->slots &&
                (sra_base[in->src[0]] != ABSENT || (sra_ro && sra_ro[in->src[0]]))) {
                Id fidx = find_class_field(b, sra_meta[in->src[0]], in->fields[2]);
                Id es = (sra_ro && sra_ro[in->src[0]])
                            ? sra_alias[in->src[0]][fidx]
                            : sra_base[in->src[0]] + fidx;
                if (dk == DEST_PLAIN && j + 1 < f->nins && !barrier[j + 1]) {
                    const DecodedIns *in2 = f->ins + j + 1;
                    Id op2 = in2->op, d2 = in2->fields[0];
                    uint8_t dk2 = dest_kind(f, d2);
                    if ((op2 == BB_OP_ADD || op2 == BB_OP_ADD_DYNAMIC || op2 == BB_OP_SUB ||
                         op2 == BB_OP_MUL || op2 == BB_OP_DIV || op2 == BB_OP_MOD) &&
                        dk2 <= DEST_F64 && in2->src_mode[0] == 0 && in2->src_mode[1] == 0 &&
                        (in2->src[0] == d || in2->src[1] == d) &&
                        (d == d2 || slot_dead_after(f, j + 2, f->nins, d, has_handlers))) {
                        fi.op = op2 == BB_OP_ADD ? FOP_ADD_SS :
                                op2 == BB_OP_ADD_DYNAMIC ? FOP_ADD_DYN_SS :
                                op2 == BB_OP_SUB ? FOP_SUB_SS :
                                op2 == BB_OP_MUL ? FOP_MUL_SS :
                                op2 == BB_OP_DIV ? FOP_DIV_SS : FOP_MOD_SS;
                        fi.flags = dk2;
                        fi.a = (uint16_t)d2;
                        fi.b = (uint16_t)(in2->src[0] == d ? es : in2->src[0]);
                        fi.c = (uint16_t)(in2->src[1] == d ? es : in2->src[1]);
                        fi.aux.u.u0 = j + 1;
                        fast_pc[out] = in2->pc;
                        fast[out++] = fi;
                        out = try_fuse_add3(f, fast, fast_bar, out, j + 2, has_handlers);
                        map[j] = out - 1;
                        map[j + 1] = out - 1;
                        j++;
                        continue;
                    }
                }
                fi.op = FOP_MOV_SS; fi.flags = dk; fi.a = (uint16_t)d; fi.b = (uint16_t)es; fi.aux.u.u0 = j;
                break;
            }
            if (dk == DEST_PLAIN && in->src_mode[0] == 0 && ic_next < 65535) {
                fi.op = FOP_GET_IC; fi.a = (uint16_t)d; fi.b = (uint16_t)in->src[0];
                fi.c = (uint16_t)ic_next++; fi.aux.u.u0 = in->fields[2]; fi.aux.u.u1 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        case BB_OP_SET:
            if (sra_base && !in->lmode && in->link < f->slots && sra_base[in->link] != ABSENT) {
                Id fidx = find_class_field(b, sra_meta[in->link], in->fields[1]);
                Id es = sra_base[in->link] + fidx;
                if (in->src_mode[0] == 0) {
                    fi.op = FOP_MOV_SS; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.b = (uint16_t)in->src[0]; fi.aux.u.u0 = j;
                } else if (get_int_const(b, in->src_mode[0], in->src[0], &imm)) {
                    fi.op = FOP_MOV_SI; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.imm = imm;
                } else if (get_float_const(b, in->src_mode[0], in->src[0], &fimm)) {
                    fi.op = FOP_MOV_SF; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.fimm = fimm;
                } else {
                    fi.op = FOP_MOV_SC; fi.flags = DEST_PLAIN; fi.a = (uint16_t)es; fi.aux.u.u0 = in->src[0];
                }
                break;
            }
            if (!in->lmode && in->src_mode[0] == 0 && ic_next < 65535) {
                fi.op = FOP_SET_IC; fi.a = (uint16_t)in->link; fi.b = (uint16_t)in->src[0];
                fi.c = (uint16_t)ic_next++; fi.aux.u.u0 = in->fields[1]; fi.aux.u.u1 = j;
            } else {
                fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            }
            break;
        default:
            fi.op = FOP_FALLBACK; fi.aux.u.u0 = j;
            break;
        }
        fast[out++] = fi;
        if (fi.op == FOP_ADD_SS || fi.op == FOP_ADD_DYN_SS) {
            Id prev_out = out;
            out = try_fuse_add3(f, fast, fast_bar, out, j + 1, has_handlers);
            if (out < prev_out) map[j] = out - 1;
        }
    }

    // Pass 2: remap wire instruction jump targets to FastIns indices.
    for (Id k = 0; k < out; k++) {
        FastIns *fi = fast + k;
        switch (fi->op) {
        case FOP_JMP: case FOP_JF: case FOP_JT:
        case FOP_MOD2_EQ_JF: case FOP_INDEX_EQ_SI_JF:
        case FOP_LT_SS_JF: case FOP_LE_SS_JF: case FOP_GT_SS_JF:
        case FOP_GE_SS_JF: case FOP_EQ_SS_JF: case FOP_NE_SS_JF:
            fi->aux.u.u0 = map[fi->aux.u.u0];
            break;
        case FOP_LT_SI_JF: case FOP_LE_SI_JF: case FOP_GT_SI_JF:
        case FOP_GE_SI_JF: case FOP_EQ_SI_JF: case FOP_NE_SI_JF:
            fi->b = (uint16_t)map[fi->b];
            break;
        case FOP_INC_LT_JMP: case FOP_INC_LE_JMP:
        case FOP_ADD_LT_JMP: case FOP_ADD_LE_JMP:
        case FOP_DEC_GT0_JMP:
            fi->aux.u.u1 = map[fi->aux.u.u1];
            break;
        default: break;
        }
    }
    for (Id hi = 0; hi < b->handlers; hi++) {
        Handler *h = b->handler + hi;
        if (h->fn == fid) h->target_fast = map[h->target_ip];
    }

    f->fast = fast;
    f->fast_pc = fast_pc;
    f->ics = ics;
    f->nfast = out;
    f->nics = ic_next;
    // Mark leaf non-allocating functions so calls can skip zeroing uninitialized temps.
    // A caught fault allocates a trace and can collect while the frame is live.
    bool no_alloc = !has_handlers;
    for (Id k = 0; k < out; k++) {
        FastOp fo = (FastOp)fast[k].op;
        if (fo == FOP_FALLBACK || fo == FOP_CALL_FAST || fo == FOP_CALL_FAST_1 ||
            fo == FOP_SUB_CALL_1 || fo == FOP_CALL_FAST_2 || fo == FOP_LIST_FAST || fo == FOP_NEW_FAST ||
            fo == FOP_SRA_NEW || fo == FOP_SRA_LIST ||
            fo == FOP_PUT_SS || fo == FOP_PUT_SI || fo == FOP_APPEND_S ||
            fo == FOP_APPEND_I || fo == FOP_ADD_DYN_STR_S || fo == FOP_ADD_DYN_SS ||
            (fo == FOP_ADD3_SSS && (fast[k].flags & 12))) {
            no_alloc = false; break;
        }
    }
    if (no_alloc) f->fast_flags |= FN_NO_ALLOC;
    free(sra_kind); free(sra_escaped); free(def_in_blk);
    free(sra_mutated); free(sra_ro); free(dead_ins); free(fast_bar);
    free(sra_meta); free(sra_base); free(known_cls); free(sra_alias);
    free(barrier);
    free(map);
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
    // Precompute function fast-call flags and class metadata, then lower to FastIns.
    for (Id i = 0; i < b->functions; i++) {
        Function *f = b->fn + i;
        f->fast_slots = f->slots;
        uint8_t ff = 0;
        bool fast_call = !(f->flags & 1) && f->ins != NULL &&
                         (f->result == 0 || f->result == NONE);
        for (Id p = 0; fast_call && p < f->arity; p++)
            if (f->slot[p].type || f->slot[p].flags) fast_call = false;
        if (fast_call) ff |= FN_FAST_CALL;
        if (f->result == 0) ff |= FN_PLAIN_RESULT;
        f->fast_flags = ff;
    }
    prepare_class_metadata(b);
    for (Id i = 0; i < b->functions; i++) {
        compile_fast_function(b, i);
        Function *f = b->fn + i;
        Id nslots = f->fast_slots ? f->fast_slots : f->slots;
        f->frame_bytes = (sizeof(Frame) + (size_t)nslots * sizeof(Scalar) + sizeof(max_align_t) - 1) &
                         ~(sizeof(max_align_t) - 1);
    }
}
