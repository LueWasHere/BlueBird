#pragma once
#include <stdint.h>

enum { SLOTS = 256 };
typedef enum { ANY, INT, BOOL, STR, LIST, I8, I16, I32, U8, U16, U32, U64, REAL, F32, UF32, UF64, CHAR, DICT, HANDLE, CLASS_VALUE, INSTANCE, ERROR_VALUE } Type;
typedef struct {
    Type type;
    int readonly;
    union { int64_t number; uint64_t wide; double real; };
    const char *string;
    struct Object *object;
    struct Class *klass;
    const char *error_name;
} Value;
void check(Type type, Value value, int offset);
void display(Value value);
Type type_name(const char *name);
Value constrain(Type type, Value value, int offset);
Value convert(Type type, Value value, int offset);
Value numeric_literal(const char *text, int offset);
