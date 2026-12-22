#pragma once
#include "runtime/value.h"
#include "ast/node.h"

typedef enum { PUSH, LOAD, STORE, LINK, INDIRECT, PLUS, MINUS, OUTPUT,
               TEST, NEXT, STOP } Op;
typedef struct {
    Op op;
    int line, slot, other, jump, declare, immutable;
    Type constraint;
    Value value;
} Instruction;
Instruction *compile(Node *root);
void run(const Instruction *code);
