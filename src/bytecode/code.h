#pragma once
#include "runtime/value.h"
#include "ast/node.h"

typedef enum { PUSH, LOAD, STORE, LINK, INDIRECT, PLUS, MINUS, OUTPUT,
               TEST, NEXT, STOP, CMP, BRANCH_FALSE, JUMP, INVOKE, RET } Op;
typedef struct {
    Op op;
    int line, slot, other, jump, declare, immutable;
    int discard, has_value;
    Type constraint;
    Value value;
} Instruction;
Instruction *compile(Node *root);
void run(const Instruction *code);
