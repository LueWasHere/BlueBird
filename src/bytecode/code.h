#pragma once
#include "runtime/value.h"
#include "ast/node.h"

typedef enum { PUSH, CONVERT, LOAD, STORE, ADDRESS, READ_RESULT, LINK, INDIRECT, BINARY_OP, UNARY_OP, SHORT, REQUIRE_BOOL, LIST_NEW, MAP_NEW, SET_ITEM, EXTEND, ITERATE, GET, SIZE, OUTPUT,
               TEST, NEXT, STOP, HANDLER, POP_HANDLER, RAISE, ABORT_VM, BRANCH_FALSE, JUMP, INVOKE, RET } Op;
typedef struct {
    Op op;
    int line, slot, other, jump, declare, immutable;
    int discard, has_value, through_ref;
    Type constraint;
    Value value;
} Instruction;
Instruction *compile(Node *root);
void run(const Instruction *code);
