#include "runtime/class.h"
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
    v = enforce(cell->type, cell->annotation, v, line);
    cell->ref = v.type == HANDLE ? v.object : NULL;
    cell->value = cell->ref ? (Value){0} : copy_instance(v, line);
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
    if (op == '+' && (a.type == STR || a.type == ERROR_VALUE) &&
                     (b.type == STR || b.type == ERROR_VALUE))
        return string_new(a.string, b.string, line);
    if (op == EQ || op == NE || op == '<' || op == '>' || op == LE || op == GE) {
        if (a.type == LIST || a.type == DICT || a.type >= HANDLE) fail(line, "comparison unsupported");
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
    int depth, sp, resume;
} Handler;

enum { MAX_FRAMES = 256, MAX_VALUES = 8192 };
typedef struct {
    Cell slots[SLOTS];
    Value self;
    const char *effect;
    int resume, discard, constructing;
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
            for (int f = 0; f <= depth; f++) {
                mark(frames[f].self);
                for (int j = 0; j < SLOTS; j++) mark_cell(&frames[f].slots[j]);
            }
            sweep();
        }
        const Instruction *i = &code[pc++];
        Cell *slots = frames[depth].slots;
        int pushes = i->op == SELF || i->op == BASE_VIEW || i->op == ADDRESS ||
                     i->op == PUSH || i->op == LOAD ||
                     ((i->op == LIST_NEW || i->op == MAP_NEW) && !i->other);
        if (pushes && sp == MAX_VALUES) fail(i->line, "operand stack overflow");
        Cell *c = &slots[i->slot];
        int line = i->line;
        if (i->declare) *c = (Cell){.type=i->constraint, .annotation=i->annotation};
        if (i->op != ITERATE && i->op != MATCH_ERROR) c = binding(c);
        switch (i->op) {
        case SELF:
            stack[sp++] = frames[depth].self;
            break;
        case BASE_VIEW: {
            Value self = frames[depth].self;
            check(INSTANCE, self, line);
            Value base = self.object->items[0];
            if (base.type != INSTANCE) fail(line, "base not initialized");
            base.readonly |= self.readonly;
            stack[sp++] = base;
            break;
        }
        case INSTALL_BASE:
            if (frames[depth].self.object->items[0].type != ANY)
                fail(line, "base already initialized");
            frames[depth].self.object->items[0] = stack[--sp];
            break;
        case FIELD_READ: {
            Value receiver = stack[sp-1];
            stack[sp-1] = field_read(receiver, i->name, frames[depth].self.klass, line);
            break;
        }
        case FIELD_WRITE: {
            Value value = stack[--sp];
            Value receiver = stack[--sp];
            field_write(receiver, i->name, frames[depth].self.klass, value, line);
            break;
        }
        case DECLARE_EFFECT:
            frames[depth].effect = i->name;
            break;
        case ERROR_NEW:
            check(STR, stack[sp-1], line);
            stack[sp-1].type = ERROR_VALUE;
            stack[sp-1].error_name = i->name;
            break;
        case MATCH_ERROR:
            if (i->name && strcmp(i->name, "Error") && strcmp(i->name, stack[sp-1].error_name))
                pc = i->jump;
            else *c = (Cell){.value=stack[--sp]};
            break;
        case CONVERT:
            stack[sp-1] = convert(i->constraint, stack[sp-1], line);
            break;
        case PUSH:
            stack[sp++] = i->value.type == STR ? string_new(i->value.string, "", line) : i->value;
            break;
        case LOAD: {
            Cell *src = target(c, line);
            Value value = src->value;
            value.readonly |= src->immutable;
            stack[sp++] = value;
            break;
        }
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
            for (int j = 1; j < i->other; j += 2)
                stack[sp+j] = copy_instance(stack[sp+j], line);
            stack[sp] = map_new(stack + sp, i->other, line);
            sp++;
            break;
        case SET_ITEM: case EXTEND: {
            Value item = copy_instance(stack[--sp], line);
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
                *c = (Cell){.type=i->constraint, .annotation=i->annotation};
                assign(c, v.object->items[iterator->cursor], line);
                iterator->cursor += v.type == DICT ? 2 : 1;
            }
            break;
        }
        case LIST_NEW:
            sp -= i->other;
            for (int j = 0; j < i->other; j++)
                stack[sp+j] = copy_instance(stack[sp+j], line);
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
            stack[sp-1] = copy_instance(collection_get(stack[sp-1], key, line), line);
            break;
        }
        case HANDLER:
            if (active == MAX_VALUES) fail(line, "too many handlers");
            handlers[active++] = (Handler){depth, sp, i->jump};
            break;
        case POP_HANDLER:
            active--;
            break;
        case RAISE: case ABORT_VM: {
            Value error = stack[--sp];
            if (error.type == STR) {
                error.type = ERROR_VALUE;
                error.error_name = "Error";
            }
            check(ERROR_VALUE, error, line);
            if (i->op == RAISE) {
                // Only check frames the exception actually leaves. A local
                // handler may consume or translate an undeclared error.
                int destination = active ? handlers[active-1].depth : 0;
                for (int f = depth; f > destination; f--) {
                    const char *type = frames[f].effect;
                    if (type && strcmp(type, "Error") && strcmp(type, error.error_name))
                        fail(line, "undeclared error type");
                }
            }
            if (i->op == ABORT_VM || !active) {
                fprintf(stderr, "line %d: %s: %s (%s)\n", line,
                        i->op == ABORT_VM ? "panic" : "uncaught throw", error.string, error.error_name);
                exit(1);
            }
            Handler h = handlers[--active];
            depth = h.depth;
            sp = h.sp;
            pc = h.resume;
            stack[sp++] = error;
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
        case TEST: {
            Value index = target(c, line)->value, end = slots[i->other].value;
            if ((index.type != INT && index.type != U64) ||
                (end.type != INT && end.type != U64))
                fail(line, "range bounds must be integers");
            if (binary(index, end, GE, line).number) pc = i->jump;
            break;
        }
        case NEXT: {
            Value one = {.type=INT, .number=1};
            Value next = binary(target(c, line)->value, one, '+', line);
            // The exclusive endpoint need not fit the iterator's annotation.
            const Instruction *test = &code[i->jump];
            if (binary(next, slots[test->other].value, GE, line).number) pc = test->jump;
            else {
                assign(c, next, line);
                pc = i->jump;
            }
            break;
        }
        case JUMP: pc = i->jump; break;
        case BRANCH_FALSE:
            check(BOOL, stack[--sp], line);
            if (!stack[sp].number) pc = i->jump;
            break;
        case DISPATCH: case NEW_INSTANCE: case INVOKE: {
            int entry = i->jump;
            Value self = {0};
            if (i->op != INVOKE) {
                int position = sp - i->other - 1;
                self = stack[position];
                Class *caller = frames[depth].self.klass;
                Method *method;
                if (i->op == NEW_INSTANCE) {
                    check(CLASS_VALUE, self, line);
                    method = self.klass->constructor;
                    if (method && method->private_member && caller != self.klass)
                        fail(line, "private constructor");
                    entry = self.klass->entry;
                    self = instantiate(self.klass, line);
                } else {
                    method = dispatch(&self, i->name, caller, line);
                    entry = method->entry;
                }
                if (i->other != (method ? method->arity : 0)) fail(line, "wrong argument count");
                memmove(stack + position, stack + position + 1, i->other * sizeof(Value));
                sp--;
            }
            if (++depth == MAX_FRAMES) fail(line, "call stack overflow");
            Frame *frame = &frames[depth];
            memset(frame->slots, 0, sizeof frame->slots);
            frame->self = self;
            frame->effect = NULL;
            frame->constructing = i->op == NEW_INSTANCE;
            frame->resume = pc;
            frame->discard = i->discard;
            pc = entry;
            break;
        }
        case RET:
            while (active && handlers[active-1].depth == depth) active--;
            if (frames[depth].constructing) {
                Value self = frames[depth].self;
                if (self.klass->parent && self.object->items[0].type != INSTANCE)
                    fail(line, "base not initialized");
                if (i->has_value) sp--;
                if (!frames[depth].discard) stack[sp++] = frames[depth].self;
            } else if (i->has_value) {
                stack[sp-1] = enforce(i->constraint, i->annotation, stack[sp-1], line);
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
