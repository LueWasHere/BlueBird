#include <inttypes.h>
#include <stdio.h>
#include "runtime/value.h"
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

void display(Value v) {
    if (v.type == STR) fputs(v.string, stdout);
    else if (v.type == BOOL) fputs(v.number ? "true" : "false", stdout);
    else printf("%" PRId64, v.number);
}
