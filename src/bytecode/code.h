#pragma once
#include "runtime/value.h"
#include "ast/node.h"

typedef enum { FRAME, PUSH, CONVERT, LOAD, STORE, ADDRESS, READ_RESULT, LINK, INDIRECT, BINARY_OP, UNARY_OP, SHORT, REQUIRE_BOOL, LIST_NEW, MAP_NEW, SET_ITEM, EXTEND, ITERATE, GET, SIZE, OUTPUT,
               SELF, BASE_VIEW, FIELD_READ, FIELD_WRITE, DISPATCH, NEW_INSTANCE, INSTALL_BASE, ERROR_NEW, MATCH_ERROR, DECLARE_EFFECT, TEST, NEXT, STOP, HANDLER, POP_HANDLER, RAISE, PROPAGATE, ABORT_VM, BRANCH_FALSE, JUMP, INVOKE, RET } Op;
typedef struct {
    Op op;
    int offset, slot, other, jump, declare, immutable;
    int discard, has_value, through_ref, global;
    Type constraint;
    const char *name;
    const char *annotation;
    Value value;
} Instruction;
Instruction *compile(Node *root, int slots);
void run(const Instruction *code);
