#pragma once
#include "bytecode/internal.h"

/* Immediate scalar payloads. Strings and error messages borrow image bytes.
   Type zero is an empty binding and can never be read as a value. */
enum { BOOLEAN = 1, SIGNED = 5, UNSIGNED = 9, FLOATING = 11, STRING = 15 };
typedef struct {
    Id type, length;
    union { int64_t i; uint64_t u; double real; const unsigned char *text; };
} Scalar;

Scalar bb_constant(BBImage *b, Id id);
Scalar bb_constrain(BBImage *b, Id type, Scalar value);
Scalar bb_operation(BBImage *b, Id op, Scalar left, Scalar right);
void bb_print(BBImage *b, Scalar value);
