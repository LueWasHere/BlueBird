#pragma once
#include <stdint.h>

enum { SLOTS = 256 };
typedef enum { ANY, INT, BOOL, STR, LIST, I32, U8, U32, U64 } Type;
typedef struct {
    Type type;
    int64_t number;
    const char *string;
    struct Object *object;
} Value;
void check(Type type, Value value, int line);
void display(Value value);
