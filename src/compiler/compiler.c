#include <errno.h>
#include <stdlib.h>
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
    if (!strcmp(t->text, "list")) return LIST;
    if (!strcmp(t->text, "string")) return STR;
    if (!strcmp(t->text, "bool")) return BOOL;
    if (!strcmp(t->text, "int64")) return INT;
    if (!strcmp(t->text, "int32")) return I32;
    if (!strcmp(t->text, "Uint8")) return U8;
    if (!strcmp(t->text, "Uint32")) return U32;
    if (!strcmp(t->text, "Uint64")) return U64;
    fail(t->line, "unknown type");
}

static void expr(Node *n) {
    Token *t = n->token;
    if (n->form == CALL) {
        for (Node *arg = n->args; arg; arg = arg->next) expr(arg);
        Instruction *call = emit(INVOKE, n);
        call->jump = n->function->entry;
        call->discard = n->discard;
    } else if (n->form == READ) emit(LOAD, n);
    else if (n->form == LITERAL) {
        Value *v = &emit(PUSH, n)->value;
        if (t->kind == STRING) *v = (Value){.type=STR, .string=t->text};
        else if (t->kind == NAME) *v = (Value){.type=BOOL, .number=!strcmp(t->text,"true")};
        else {
            errno = 0;
            *v = (Value){.type=INT, .number=strtoll(t->text, NULL, 10)};
            if (errno) fail(t->line, "integer overflow");
        }
    } else if (n->form == ARRAY) {
        int count = 0;
        for (Node *item = n->args; item; item = item->next) {
            expr(item);
            count++;
        }
        emit(LIST_NEW, n)->other = count;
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

static void statements(Node *root) {
    for (Node *n = root; n; n = n->next) {
        if (n->form == TRY) {
            Instruction *handler = emit(HANDLER, n->left);
            statements(n->body);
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
        if (n->form != REF) expr(n->left);
        if (n->form == LOOP) {
            store(n);
            expr(n->right);
            Instruction *end = emit(STORE, n);
            end->slot = n->limit;
            end->declare = 1;
            int begin = pc;
            Instruction *test = emit(TEST, n);
            test->other = n->limit;
            statements(n->body);
            emit(NEXT, n)->jump = begin;
            test->jump = pc;
        } else {
            // Evaluate both expressions before changing either binding.
            if (n->body) {
                expr(n->body->left);
                store(n->body);
            }
            store(n);
        }
    }
}

Instruction *compile(Node *root) {
    pc = 0;
    statements(root);
    emit(STOP, NULL);
    return code;
}
