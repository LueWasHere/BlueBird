#pragma once
#include <stddef.h>
#include "runtime/value.h"

typedef struct Object {
    struct Object *next, *pending;
    size_t length;
    int marked;
    char *text;
    Value items[];
} Object;

Value string_new(const char *a, const char *b, int line);
Value list_new(const Value *items, size_t count, int line);
int collection_due(void);
void mark(Value value);
size_t sweep(void);
void heap_shutdown(void);
