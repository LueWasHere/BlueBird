#include <stdlib.h>
#include <string.h>
#include "runtime/heap.h"
#include "diagnostics/error.h"

static Object *objects, *pending;
static size_t bytes, threshold = 65536;

static Object *allocate(size_t count, size_t chars, int offset) {
    if (count > (SIZE_MAX - sizeof(Object)) / sizeof(Value))
        fail(offset, "list too large");
    size_t size = sizeof(Object) + count * sizeof(Value);
    Object *o = calloc(1, size);
    if (!o) fail(offset, "out of memory");
    o->next = objects;
    objects = o;
    if (chars) {
        o->text = malloc(chars);
        if (o->binding) mark_cell(o->binding);
        if (!o->text) fail(offset, "out of memory");
    }
    bytes += size + chars;
    return o;
}

Value string_new(const char *a, const char *b, int offset) {
    size_t n = strlen(a), m = strlen(b);
    if (n > SIZE_MAX - m - 1) fail(offset, "string too large");
    Object *o = allocate(0, n + m + 1, offset);
    o->length = n + m;
    memcpy(o->text, a, n);
    memcpy(o->text + n, b, m + 1);
    return (Value){.type=STR, .object=o, .string=o->text};
}

Value list_new(const Value *items, size_t count, int offset) {
    Object *o = allocate(count, 0, offset);
    o->length = count;
    if (count) memcpy(o->items, items, count * sizeof(Value));
    return (Value){.type=LIST, .object=o};
}

Object *promote(Cell *slot, int offset) {
    if (slot->owner) return slot->owner;
    Object *o = allocate(0, 0, offset);
    o->binding = malloc(sizeof(Cell));
    if (!o->binding) fail(offset, "out of memory");
    bytes += sizeof(Cell);
    slot->owner = o;
    *o->binding = *slot;
    return o;
}

void mark_cell(Cell *cell) {
    if (cell->owner && cell != cell->owner->binding)
        mark((Value){.object=cell->owner});
    else if (cell->ref) mark((Value){.object=cell->ref});
    else mark(cell->value);
}

int collection_due(void) {
    return bytes >= threshold;
}

void mark(Value value) {
    Object *o = value.object;
    if (!o || o->marked) return;
    o->marked = 1;
    o->pending = pending;
    pending = o;
}

size_t sweep(void) {
    // Intrusive work list keeps tracing independent of C recursion depth.
    while (pending) {
        Object *o = pending;
        pending = o->pending;
        if (o->binding) mark_cell(o->binding);
        if (!o->text)
            for (size_t j = 0; j < o->length; j++) mark(o->items[j]);
    }
    size_t freed = 0;
    bytes = 0;
    Object **link = &objects;
    while (*link) {
        Object *o = *link;
        if (!o->marked) {
            *link = o->next;
            free(o->binding);
            free(o->text);
            free(o);
            freed++;
        } else {
            o->marked = 0;
            if (o->binding) bytes += sizeof(Cell);
            bytes += sizeof(Object) + (o->text ? o->length + 1 : o->length * sizeof(Value));
            link = &o->next;
        }
    }
    threshold = bytes > (SIZE_MAX - 65536) / 2 ? SIZE_MAX : bytes * 2 + 65536;
    return freed;
}

void heap_shutdown(void) {
    sweep();
}

// Dictionaries store alternating string keys and values in insertion order.
static size_t position(Value v, Value key, int offset) {
    if (v.type == DICT) {
        check(STR, key, offset);
        for (size_t j = 0; j < v.object->length; j += 2)
            if (!strcmp(key.string, v.object->items[j].string)) return j + 1;
        return v.object->length;
    }
    check(LIST, v, offset);
    check(INT, key, offset);
    if (key.number < 0 || (uint64_t)key.number >= v.object->length)
        fail(offset, "index out of range");
    return (size_t)key.number;
}

Value collection_get(Value v, Value key, int offset) {
    size_t j = position(v, key, offset);
    if (j == v.object->length) fail(offset, "missing dictionary key");
    return v.object->items[j];
}

Value map_new(Value *values, size_t count, int offset) {
    Value map = list_new(values, count, offset);
    map.type = DICT;
    for (size_t j = 0; j < count; j += 2)
        if (position(map, values[j], offset) != j + 1) fail(offset, "duplicate key");
    return map;
}

Value collection_set(Value v, Value key, Value item, int append, int offset) {
    if (append) check(LIST, v, offset);
    size_t j = append ? v.object->length : position(v, key, offset);
    size_t old = v.object->length;
    size_t size = old + (append ? 1 : j == old ? 2 : 0);
    Object *copy = allocate(size, 0, offset);
    copy->length = size;
    memcpy(copy->items, v.object->items, old * sizeof(Value));
    if (j == old && !append) copy->items[j++] = key;
    copy->items[j] = item;
    return (Value){.type=v.type, .object=copy};
}
