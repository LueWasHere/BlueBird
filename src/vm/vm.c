#include <math.h>
#include <stdlib.h>
#include "runtime/heap.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "bytecode/code.h"
#include "diagnostics/error.h"

static Cell *binding(Cell *slot) {
    return slot->owner ? slot->owner->binding : slot;
}

static Cell *target(Cell *cell, int line) {
    Cell *slow = cell;
    while (cell->ref) {
        cell = cell->ref->binding;
        if (!cell->ref) break;
        cell = cell->ref->binding;
        slow = slow->ref->binding;
        if (slow == cell) fail(line, "reference cycle");
    }
    return cell;
}

static void assign(Cell *cell, Value v, int line) {
    if (cell->immutable) fail(line, "immutable binding");
    v = constrain(cell->type, v, line);
    cell->ref = v.type == HANDLE ? v.object : NULL;
    cell->value = cell->ref ? (Value){0} : v;
    if (cell->ref) target(cell, line);
}

static int64_t integer(Value v, int line) {
    check(INT, v, line);
    return v.number;
}

static Value add(int64_t a, int64_t b, int subtract, int line) {
    if (subtract ? ((b > 0 && a < INT64_MIN + b) || (b < 0 && a > INT64_MAX + b))
                 : ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)))
        fail(line, "integer overflow");
    return (Value){.type=INT, .number=subtract ? a-b : a+b};
}

static Value compare(Value a, Value b, int op, int line) {
    if (a.type != b.type) fail(line, "comparison type mismatch");
    if (op != EQ && op != NE && a.type != INT && a.type != REAL && a.type != U64)
        fail(line, "ordering requires integers");
    int order = a.type == REAL ? (a.real > b.real) - (a.real < b.real)
              : a.type == U64 ? (a.wide > b.wide) - (a.wide < b.wide)
              : a.type == STR ? strcmp(a.string, b.string)
                              : (a.number > b.number) - (a.number < b.number);
    int result = op == EQ ? order == 0 : op == NE ? order != 0 :
                 op == LE ? order <= 0 : op == GE ? order >= 0 :
                 op == '<' ? order < 0 : order > 0;
    return (Value){.type=BOOL, .number=result};
}

static Value binary(Value a, Value b, int op, int line) {
    if (a.type == U64 || b.type == U64) {
        a = constrain(U64, a, line);
        b = constrain(U64, b, line);
    }
    if (op == '+' && a.type == STR && b.type == STR)
        return string_new(a.string, b.string, line);
    if (op == EQ || op == NE || op == '<' || op == '>' || op == LE || op == GE) {
        if (a.type == LIST || a.type == DICT) fail(line, "list comparison unsupported");
        return compare(a, b, op, line);
    }
    if (a.type == REAL && b.type == REAL) {
        if (op == '%') fail(line, "remainder requires integers");
        if (op == '/' && b.real == 0) fail(line, "division by zero");
        double r = op == '+' ? a.real + b.real : op == '-' ? a.real - b.real :
                   op == '*' ? a.real * b.real : a.real / b.real;
        if (!isfinite(r)) fail(line, "float overflow");
        return (Value){.type=REAL, .real=r};
    }
    if (a.type == U64) {
        uint64_t x = a.wide, y = b.wide;
        if ((op == '+' && x > UINT64_MAX - y) || (op == '-' && x < y) ||
            (op == '*' && y && x > UINT64_MAX / y)) fail(line, "integer overflow");
        if ((op == '/' || op == '%') && !y) fail(line, "division by zero");
        return (Value){.type=U64, .wide=op == '+' ? x+y : op == '-' ? x-y :
                    op == '*' ? x*y : op == '/' ? x/y : x%y};
    }
    int64_t x = integer(a, line), y = integer(b, line);
    if (op == '+' || op == '-') return add(x, y, op == '-', line);
    if (op == '*') {
        if ((x > 0 && (y > INT64_MAX / x || y < INT64_MIN / x)) ||
            (x < 0 && ((y > 0 && x < INT64_MIN / y) ||
                       (y < 0 && x < INT64_MAX / y))))
            fail(line, "integer overflow");
        return (Value){.type=INT, .number=x * y};
    }
    if (!y) fail(line, "division by zero");
    if (x == INT64_MIN && y == -1) fail(line, "integer overflow");
    return (Value){.type=INT, .number=op == '/' ? x / y : x % y};
}

typedef struct {
    int depth, sp, resume, slot;
} Handler;

enum { MAX_FRAMES = 256, MAX_VALUES = 8192 };
typedef struct {
    Cell slots[SLOTS];
    int resume, discard;
} Frame;

void run(const Instruction *code) {
    static Frame frames[MAX_FRAMES];
    static Value stack[MAX_VALUES];
    static Handler handlers[MAX_VALUES];
    int active = 0;
    if (atexit(heap_shutdown)) fail(0, "cannot register heap cleanup");
    int depth = 0;
    int sp = 0, pc = 0;
    for (;;) {
        // Only collect between instructions. No temporary C values need rooting.
        if (collection_due()) {
            for (int j = 0; j < sp; j++) mark(stack[j]);
            for (int f = 0; f <= depth; f++)
                for (int j = 0; j < SLOTS; j++) mark_cell(&frames[f].slots[j]);
            sweep();
        }
        const Instruction *i = &code[pc++];
        Cell *slots = frames[depth].slots;
        if ((i->op == ADDRESS || i->op == PUSH || i->op == LOAD || ((i->op == LIST_NEW || i->op == MAP_NEW) && !i->other)) && sp == MAX_VALUES)
            fail(i->line, "operand stack overflow");
        Cell *c = &slots[i->slot];
        int line = i->line;
        if (i->declare) *c = (Cell){.type=i->constraint};
        if (i->op != ITERATE) c = binding(c);
        switch (i->op) {
        case CONVERT:
            stack[sp-1] = convert(i->constraint, stack[sp-1], line);
            break;
        case PUSH:
            stack[sp++] = i->value.type == STR ? string_new(i->value.string, "", line) : i->value;
            break;
        case LOAD: stack[sp++] = target(c, line)->value; break;
        case STORE:
            assign(c, stack[--sp], line);
            c->immutable = i->immutable;
            break;
        case INDIRECT:
            if (!c->ref) fail(line, "expected reference");
            assign(target(c, line), stack[--sp], line);
            break;
        case LINK: {
            Object *box = promote(&slots[i->other], line);
            assign(binding(c), (Value){.type=HANDLE, .object=box}, line);
            binding(c)->immutable = i->immutable;
            break;
        }
        case ADDRESS:
            stack[sp++] = (Value){.type=HANDLE, .object=promote(c, line)};
            break;
        case READ_RESULT:
            if (stack[sp-1].type == HANDLE)
                stack[sp-1] = target(stack[sp-1].object->binding, line)->value;
            break;
        case BINARY_OP: {
            Value right = stack[--sp];
            stack[sp-1] = binary(stack[sp-1], right, i->other, line);
            break;
        }
        case UNARY_OP: {
            Value *v = &stack[sp-1];
            if (i->other == '-' && v->type == REAL) v->real = -v->real;
            else if (i->other == '-' && v->type == U64 && v->wide == (UINT64_C(1) << 63))
                *v = (Value){.type=INT, .number=INT64_MIN};
            else if (i->other == '-') *v = add(0, integer(*v, line), 1, line);
            else if (i->other == '+') {
                if (v->type != REAL && v->type != U64) check(INT, *v, line);
            }
            else {
                check(BOOL, *v, line);
                v->number = !v->number;
            }
            break;
        }
        case SHORT:
            check(BOOL, stack[sp-1], line);
            if (stack[sp-1].number == i->other) pc = i->jump;
            else sp--;
            break;
        case REQUIRE_BOOL:
            check(BOOL, stack[sp-1], line);
            break;
        case MAP_NEW:
            sp -= i->other;
            stack[sp] = map_new(stack + sp, i->other, line);
            sp++;
            break;
        case SET_ITEM: case EXTEND: {
            Value item = stack[--sp];
            Value key = i->op == EXTEND ? (Value){0} : stack[--sp];
            if (i->through_ref && !c->ref) fail(line, "expected reference");
            Cell *destination = i->through_ref ? target(c, line) : c;
            Value updated = collection_set(target(c, line)->value, key, item, i->op == EXTEND, line);
            assign(destination, updated, line);
            break;
        }
        case ITERATE: {
            Cell *iterator = &slots[i->other];
            Value v = iterator->value;
            if (v.type != LIST && v.type != DICT) fail(line, "expected collection");
            if (iterator->cursor == v.object->length) pc = i->jump;
            else {
                *c = (Cell){.value=v.object->items[iterator->cursor]};
                iterator->cursor += v.type == DICT ? 2 : 1;
            }
            break;
        }
        case LIST_NEW:
            sp -= i->other;
            stack[sp] = list_new(stack + sp, i->other, line);
            sp++;
            break;
        case SIZE: {
            Value v = stack[sp-1];
            if (v.type != STR && v.type != LIST && v.type != DICT) fail(line, "expected list or string");
            stack[sp-1] = (Value){.type=INT, .number=(int64_t)v.object->length / (v.type == DICT ? 2 : 1)};
            break;
        }
        case GET: {
            Value key = stack[--sp];
            stack[sp-1] = collection_get(stack[sp-1], key, line);
            break;
        }
        case HANDLER:
            if (active == MAX_VALUES) fail(line, "too many handlers");
            handlers[active++] = (Handler){depth, sp, i->jump, i->slot};
            break;
        case POP_HANDLER:
            active--;
            break;
        case RAISE: case ABORT_VM: {
            Value error = stack[--sp];
            check(STR, error, line);
            if (i->op == ABORT_VM || !active) {
                fprintf(stderr, "line %d: %s: %s\n", line,
                        i->op == ABORT_VM ? "panic" : "uncaught throw", error.string);
                exit(1);
            }
            Handler h = handlers[--active];
            depth = h.depth;
            sp = h.sp;
            pc = h.resume;
            frames[depth].slots[h.slot] = (Cell){.value=error};
            break;
        }
        case OUTPUT:
            sp -= i->other;
            for (int k = 0; k < i->other; k++) {
                if (k) putchar(' ');
                display(stack[sp + k]);
            }
            putchar('\n');
            break;
        case TEST:
            if (integer(target(c,line)->value,line) >= integer(slots[i->other].value,line))
                pc = i->jump;
            break;
        case NEXT:
            assign(c, add(integer(target(c,line)->value,line), 1, 0, line), line);
            pc = i->jump;
            break;
        case JUMP: pc = i->jump; break;
        case BRANCH_FALSE:
            check(BOOL, stack[--sp], line);
            if (!stack[sp].number) pc = i->jump;
            break;
        case INVOKE:
            if (++depth == MAX_FRAMES) fail(line, "call stack overflow");
            // A reused frame must not expose dead heap pointers to the collector.
            memset(frames[depth].slots, 0, sizeof frames[depth].slots);
            frames[depth].resume = pc;
            frames[depth].discard = i->discard;
            pc = i->jump;
            break;
        case RET:
            while (active && handlers[active-1].depth == depth) active--;
            if (i->has_value) {
                stack[sp-1] = constrain(i->constraint, stack[sp-1], line);
                if (frames[depth].discard) sp--;
            } else if (!frames[depth].discard || i->constraint != ANY) {
                fail(line, "missing return value");
            }
            pc = frames[depth--].resume;
            break;
        case STOP: return;
        }
    }
}
