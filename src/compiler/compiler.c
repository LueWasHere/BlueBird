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
    if (n->form == READ) emit(LOAD, n);
    else if (n->form == LITERAL) {
        Value *v = &emit(PUSH, n)->value;
        if (t->kind == STRING) *v = (Value){.type=STR, .string=t->text};
        else if (t->kind == NAME) *v = (Value){.type=BOOL, .number=!strcmp(t->text,"true")};
        else {
            errno = 0;
            *v = (Value){.type=INT, .number=strtoll(t->text, NULL, 10)};
            if (errno) fail(t->line, "integer overflow");
        }
    } else {
        expr(n->left);
        expr(n->right);
        emit(n->form == ADD ? PLUS : MINUS, n);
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

static void statements(Node *root) {
    for (Node *n = root; n; n = n->next) {
        if (n->form != REF) expr(n->left);
        if (n->form == PRINT) emit(OUTPUT, n);
        else if (n->form == LOOP) {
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
