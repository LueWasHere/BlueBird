#include <stdlib.h>
#include <string.h>
#include "runtime/heap.h"
#include "diagnostics/error.h"

static Object *objects, *pending;
static size_t bytes, threshold = 65536;

static Object *allocate(size_t count, size_t chars, int line) {
    if (count > (SIZE_MAX - sizeof(Object)) / sizeof(Value))
        fail(line, "list too large");
    size_t size = sizeof(Object) + count * sizeof(Value);
    Object *o = calloc(1, size);
    if (!o) fail(line, "out of memory");
    o->next = objects;
    objects = o;
    if (chars) {
        o->text = malloc(chars);
        if (!o->text) fail(line, "out of memory");
    }
    bytes += size + chars;
    return o;
}

Value string_new(const char *a, const char *b, int line) {
    size_t n = strlen(a), m = strlen(b);
    if (n > SIZE_MAX - m - 1) fail(line, "string too large");
    Object *o = allocate(0, n + m + 1, line);
    o->length = n + m;
    memcpy(o->text, a, n);
    memcpy(o->text + n, b, m + 1);
    return (Value){.type=STR, .object=o, .string=o->text};
}

Value list_new(const Value *items, size_t count, int line) {
    Object *o = allocate(count, 0, line);
    o->length = count;
    if (count) memcpy(o->items, items, count * sizeof(Value));
    return (Value){.type=LIST, .object=o};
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
            free(o->text);
            free(o);
            freed++;
        } else {
            o->marked = 0;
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
