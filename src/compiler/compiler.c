#include <string.h>
#include "bytecode/code.h"
#include "diagnostics/error.h"

static Instruction code[8192];
static int pc;

static Instruction *emit(Op op, Node *n) {
    if (pc == 8192) fail(0, "program too large");
    Instruction *i = &code[pc++];
    *i = (Instruction){.op=op, .line=n ? n->token->line : 0, .slot=n ? n->slot : 0};
    return i;
}

static Type constraint(Token *t) {
    if (!t) return ANY;
    Type type = type_name(t->text);
    if (type != ANY) return type;
    fail(t->line, "unknown type");
}

static void expr(Node *n) {
    Token *t = n->token;
    if (n->form == CALL) {
        for (Node *arg = n->args; arg; arg = arg->next) expr(arg);
        Instruction *call = emit(INVOKE, n);
        call->jump = n->function->entry;
        call->discard = n->discard;
        if (!n->discard && !n->retain_ref) emit(READ_RESULT, n);
    } else if (n->form == ADDRESS_OF) emit(ADDRESS, n);
    else if (n->form == READ) emit(LOAD, n);
    else if (n->form == LITERAL) {
        Value *v = &emit(PUSH, n)->value;
        if (t->kind == STRING) *v = (Value){.type=STR, .string=t->text};
        else if (t->kind == NAME) *v = (Value){.type=BOOL, .number=!strcmp(t->text,"true")};
        else *v = numeric_literal(t->text, t->line);
    } else if (n->form == CAST) {
        expr(n->left);
        emit(CONVERT, n)->constraint = type_name(t->text);
    } else if (n->form == ARRAY || n->form == MAP) {
        int count = 0;
        for (Node *item = n->args; item; item = item->next) {
            expr(item);
            count++;
        }
        emit(n->form == ARRAY ? LIST_NEW : MAP_NEW, n)->other = count;
    } else {
        expr(n->left);
        if (n->form == AND || n->form == OR) {
            Instruction *skip = emit(SHORT, n);
            skip->other = n->form == OR;
            expr(n->right);
            emit(REQUIRE_BOOL, n);
            skip->jump = pc;
        } else if (n->form == UNARY) emit(UNARY_OP, n)->other = t->kind;
        else if (n->form == LENGTH) emit(SIZE, n);
        else {
            expr(n->right);
            if (n->form == INDEX) emit(GET, n);
            else emit(BINARY_OP, n)->other = t->kind;
        }
    }
}

static void store(Node *n) {
    Op op = n->form == REF ? LINK : n->form == WRITE ? INDIRECT : STORE;
    Instruction *i = emit(op, n);
    i->declare = n->declaration;
    i->immutable = n->immutable;
    i->constraint = constraint(n->type);
    i->other = n->left->slot;
}

static Type result_type;
static int handlers;
typedef struct { int breaks, continues, handlers; } Loop;
static Loop *loop;

// Forward jumps temporarily link to the previous unresolved jump.
static void patch(int head, int destination) {
    while (head >= 0) {
        int previous = code[head].jump;
        code[head].jump = destination;
        head = previous;
    }
}

static void statements(Node *root) {
    for (Node *n = root; n; n = n->next) {
        if (n->form == BREAK || n->form == CONTINUE) {
            if (!loop) fail(n->token->line, "outside loop");
            for (int j = loop->handlers; j < handlers; j++) emit(POP_HANDLER, n);
            int *head = n->form == BREAK ? &loop->breaks : &loop->continues;
            emit(JUMP, n)->jump = *head;
            *head = pc - 1;
            continue;
        }
        if (n->form == UPDATE || n->form == APPEND) {
            expr(n->left);
            if (n->right) expr(n->right);
            emit(n->form == UPDATE ? SET_ITEM : EXTEND, n)->through_ref = n->through_ref;
            continue;
        }
        if (n->form == TRY) {
            Instruction *handler = emit(HANDLER, n->left);
            handlers++;
            statements(n->body);
            handlers--;
            emit(POP_HANDLER, n);
            Instruction *skip = emit(JUMP, n);
            handler->jump = pc;
            statements(n->otherwise);
            skip->jump = pc;
            continue;
        }
        if (n->form == THROW || n->form == PANIC) {
            expr(n->left);
            emit(n->form == THROW ? RAISE : ABORT_VM, n);
            continue;
        }
        if (n->form == FUNCTION) {
            Instruction *skip = emit(JUMP, n);
            n->entry = pc;
            Node *params[SLOTS];
            int count = 0;
            for (Node *p = n->args; p; p = p->next) params[count++] = p;
            while (count) {
                Node *p = params[--count];
                Instruction *param = emit(STORE, p);
                param->declare = 1;
                param->constraint = constraint(p->type);
            }
            result_type = n->type && !strcmp(n->type->text, "none") ? ANY : constraint(n->type);
            statements(n->body);
            emit(RET, n)->constraint = result_type;
            skip->jump = pc;
            continue;
        }
        if (n->form == RETURN) {
            if (n->left) expr(n->left);
            Instruction *ret = emit(RET, n);
            ret->has_value = n->left != NULL;
            ret->constraint = result_type;
            continue;
        }
        if (n->form == CALL) {
            expr(n);
            continue;
        }
        if (n->form == IF) {
            expr(n->left);
            Instruction *branch = emit(BRANCH_FALSE, n);
            statements(n->body);
            Instruction *end = emit(JUMP, n);
            branch->jump = pc;
            statements(n->otherwise);
            end->jump = pc;
            continue;
        }
        if (n->form == PRINT) {
            int count = 0;
            for (Node *arg = n->args; arg; arg = arg->next) {
                expr(arg);
                count++;
            }
            emit(OUTPUT, n)->other = count;
            continue;
        }
        if (n->form == LOOP || n->form == EACH || n->form == WHILE) {
            Loop *outer = loop;
            Loop current = {-1, -1, handlers};
            loop = &current;
            int begin = pc;
            Instruction *test;
            expr(n->left);
            if (n->form == WHILE) test = emit(BRANCH_FALSE, n);
            else {
                if (n->form == LOOP) {
                    store(n);
                    expr(n->right);
                }
                Instruction *end = emit(STORE, n);
                end->slot = n->limit;
                end->declare = 1;
                begin = pc;
                test = emit(n->form == LOOP ? TEST : ITERATE, n);
                test->other = n->limit;
            }
            statements(n->body);
            patch(current.continues, pc);
            emit(n->form == LOOP ? NEXT : JUMP, n)->jump = begin;
            test->jump = pc;
            patch(current.breaks, pc);
            loop = outer;
            continue;
        }
        // Only direct assignments can retain returned references.
        if (n->form == ASSIGN && n->left->form == CALL) n->left->retain_ref = 1;
        if (n->form != REF) expr(n->left);
        if (n->body) {
            if (n->body->left->form == CALL) n->body->left->retain_ref = 1;
            expr(n->body->left);
            store(n->body);
        }
        store(n);
    }
}

Instruction *compile(Node *root) {
    pc = 0;
    statements(root);
    emit(STOP, NULL);
    return code;
}
