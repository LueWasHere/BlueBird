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

void run(const Instruction *code) {
    Cell slots[SLOTS] = {0};
    // Left-associative arithmetic needs two operands, plus one pending assignment.
    Value stack[3];
    int sp = 0, pc = 0;
    for (;;) {
        const Instruction *i = &code[pc++];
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
        case OUTPUT: display(stack[--sp]); break;
        case TEST:
            if (integer(target(c,line)->value,line) >= integer(slots[i->other].value,line))
                pc = i->jump;
            break;
        case NEXT:
            assign(c, add(integer(target(c,line)->value,line), 1, 0, line), line);
            pc = i->jump;
            break;
        case STOP: return;
        }
    }
}
