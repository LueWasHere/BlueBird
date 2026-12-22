#pragma once
#include <stddef.h>
#include "runtime/value.h"

typedef struct Cell {
    Value value;
    Type type;
    const char *annotation;
    int immutable;
    size_t cursor;
    struct Object *owner, *ref;
} Cell;

typedef struct Object {
    struct Object *next, *pending;
    size_t length;
    int marked;
    char *text;
    Cell *binding;
    Value items[];
} Object;

Value string_new(const char *a, const char *b, int offset);
Value list_new(const Value *items, size_t count, int offset);
int collection_due(void);
size_t heap_bytes(void);
void mark(Value value);
size_t sweep(void);
void heap_shutdown(void);
Value collection_get(Value v, Value key, int offset);
Value collection_set(Value v, Value key, Value item, int append, int offset);
Value map_new(Value *values, size_t count, int offset);
Object *promote(Cell *slot, int offset);
void mark_cell(Cell *cell);
