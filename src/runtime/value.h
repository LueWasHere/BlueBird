#pragma once
#include <stdint.h>

// Source type names and parsed numeric literals. Runtime values live in vm/slots.h.
typedef enum {
    ANY, INT, BOOL, STR, LIST, I8, I16, I32, U8, U16, U32, U64,
    REAL, F32, UF32, UF64, CHAR, DICT, CALLABLE, RESOURCE_TYPE, BYTES_TYPE
} Type;

typedef struct {
    Type type;
    union { int64_t number; uint64_t wide; double real; };
} Number;

Type type_name(const char *name);
Number numeric_literal(const char *text, int offset);
uint32_t wire_type(Type t);
