#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "bytecode/code.h"
#include "diagnostics/error.h"

typedef struct Cell {
    Value value;
    Type type;
    int immutable;
    struct Cell *ref;
} Cell;

static Cell *target(Cell *cell, int line) {
    for (int depth = 0; cell->ref; depth++) {
        if (depth >= SLOTS) fail(line, "reference cycle");
        cell = cell->ref;
    }
    return cell;
}

static void assign(Cell *cell, Value v, int line) {
    if (cell->immutable) fail(line, "immutable binding");
    check(cell->type, v, line);
    cell->ref = NULL;
    cell->value = v;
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
    if (op != EQ && op != NE && a.type != INT)
        fail(line, "ordering requires integers");
    int order = a.type == STR ? strcmp(a.string, b.string)
                              : (a.number > b.number) - (a.number < b.number);
    int result = op == EQ ? order == 0 : op == NE ? order != 0 :
                 op == LE ? order <= 0 : op == GE ? order >= 0 :
                 op == '<' ? order < 0 : order > 0;
    return (Value){.type=BOOL, .number=result};
}

enum { MAX_FRAMES = 256, MAX_VALUES = 8192 };
typedef struct {
    Cell slots[SLOTS];
    int resume, discard;
} Frame;

void run(const Instruction *code) {
    static Frame frames[MAX_FRAMES];
    static Value stack[MAX_VALUES];
    int depth = 0;
    int sp = 0, pc = 0;
    for (;;) {
        const Instruction *i = &code[pc++];
        Cell *slots = frames[depth].slots;
        if ((i->op == PUSH || i->op == LOAD) && sp == MAX_VALUES)
            fail(i->line, "operand stack overflow");
        Cell *c = &slots[i->slot];
        int line = i->line;
        if (i->declare) *c = (Cell){.type=i->constraint};
        switch (i->op) {
        case PUSH: stack[sp++] = i->value; break;
        case LOAD: stack[sp++] = target(c, line)->value; break;
        case STORE:
            assign(c, stack[--sp], line);
            c->immutable = i->immutable;
            break;
        case INDIRECT:
            if (!c->ref) fail(line, "expected reference");
            assign(target(c, line), stack[--sp], line);
            break;
        case LINK:
            if (c->type != ANY) fail(line, "typed references unsupported");
            c->ref = &slots[i->other];
            c->immutable = i->immutable;
            target(c, line);
            break;
        case PLUS: case MINUS: {
            int64_t b = integer(stack[--sp], line);
            int64_t a = integer(stack[--sp], line);
            stack[sp++] = add(a, b, i->op == MINUS, line);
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
        case CMP: {
            Value right = stack[--sp];
            stack[sp-1] = compare(stack[sp-1], right, i->other, line);
            break;
        }
        case JUMP: pc = i->jump; break;
        case BRANCH_FALSE:
            check(BOOL, stack[--sp], line);
            if (!stack[sp].number) pc = i->jump;
            break;
        case INVOKE:
            if (++depth == MAX_FRAMES) fail(line, "call stack overflow");
            // Parameters and locals are initialized by their declaring STORE.
            frames[depth].resume = pc;
            frames[depth].discard = i->discard;
            pc = i->jump;
            break;
        case RET:
            if (i->has_value) {
                check(i->constraint, stack[sp-1], line);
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
