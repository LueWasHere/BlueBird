#define _POSIX_C_SOURCE 200809L
#include "core/numeric.h"
#include <errno.h>
#include <float.h>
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
        [CHAR]="char", [DICT]="dict", [CALLABLE]="callable", [RESOURCE_TYPE]="resource", [BYTES_TYPE]="bytes"
    };
    for (int i = INT; i <= BYTES_TYPE; i++)
        if (!strcmp(names[i], name)) return (Type)i;
    return ANY;
}

Number numeric_literal(const char *text, int offset) {
    char *end;
    errno = 0;
    if (strpbrk(text, ".eE")) {
        double x = parse_decimal(text, &end);
        if ((errno && !(errno == ERANGE && x != 0 && fabs(x) < DBL_MIN)) ||
            *end || end == text || !isfinite(x)) fail(offset, "invalid float");
        return (Number){.type=REAL, .real=x};
    }
    uint64_t x = strtoull(text, &end, 10);
    if (errno || *end || end == text || *text == '-') fail(offset, "integer overflow");
    if (x > INT64_MAX) return (Number){.type=U64, .wide=x};
    return (Number){.type=INT, .number=(int64_t)x};
}

uint32_t wire_type(Type t) {
    static const uint32_t tags[] = {[INT]=5,[BOOL]=1,[STR]=15,[LIST]=16,[I8]=2,[I16]=3,[I32]=4,
        [U8]=6,[U16]=7,[U32]=8,[U64]=9,[REAL]=11,[F32]=10,[UF32]=12,[UF64]=13,[CHAR]=14,[DICT]=17,[CALLABLE]=20,[RESOURCE_TYPE]=25,[BYTES_TYPE]=26};
    return tags[t];
}
