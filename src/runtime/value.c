#include <inttypes.h>
#include <stdio.h>
#include "runtime/heap.h"
#include "diagnostics/error.h"

void check(Type type, Value v, int line) {
    if (type == ANY || type == v.type) return;
    int64_t x = v.number;
    if (v.type == INT) {
        if (type == I32 && x >= INT32_MIN && x <= INT32_MAX) return;
        if (type == U8 && x >= 0 && x <= UINT8_MAX) return;
        if (type == U32 && x >= 0 && x <= UINT32_MAX) return;
        if (type == U64 && x >= 0) return;
    }
    fail(line, "type mismatch or out of range");
}

static void show(Value v, unsigned depth) {
    if (v.type == LIST) {
        if (depth >= 128) {
            fputs("[...]", stdout);
            return;
        }
        putchar('[');
        for (size_t j = 0; j < v.object->length; j++) {
            if (j) fputs(", ", stdout);
            show(v.object->items[j], depth + 1);
        }
        putchar(']');
        return;
    }
    if (v.type == STR) fputs(v.string, stdout);
    else if (v.type == BOOL) fputs(v.number ? "true" : "false", stdout);
    else printf("%" PRId64, v.number);
}

void display(Value v) {
    show(v, 0);
}
