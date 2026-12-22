#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "runtime/value.h"
#include "diagnostics/error.h"

Type type_name(const char *name) {
    static const char *names[] = {
        [INT]="int64", [BOOL]="bool", [STR]="string", [LIST]="list",
        [I8]="int8", [I16]="int16", [I32]="int32", [U8]="Uint8",
        [U16]="Uint16", [U32]="Uint32", [U64]="Uint64", [REAL]="float64",
        [F32]="float32", [UF32]="Ufloat32", [UF64]="Ufloat64",
        [CHAR]="char", [DICT]="dict", [CALLABLE]="callable"
    };
    for (int i = INT; i <= CALLABLE; i++)
        if (!strcmp(names[i], name)) return (Type)i;
    return ANY;
}

Number numeric_literal(const char *text, int offset) {
    char *end;
    errno = 0;
    if (strpbrk(text, ".eE")) {
        double x = strtod(text, &end);
        if (errno || *end || end == text || !isfinite(x)) fail(offset, "invalid float");
        return (Number){.type=REAL, .real=x};
    }
    uint64_t x = strtoull(text, &end, 10);
    if (errno || *end || end == text || *text == '-') fail(offset, "integer overflow");
    if (x > INT64_MAX) return (Number){.type=U64, .wide=x};
    return (Number){.type=INT, .number=(int64_t)x};
}
