#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime/heap.h"
#include "runtime/class.h"
#include "diagnostics/error.h"

Type type_name(const char *name) {
    static const char *names[] = {
        [INT]="int64", [BOOL]="bool", [STR]="string", [LIST]="list",
        [I8]="int8", [I16]="int16", [I32]="int32", [U8]="Uint8",
        [U16]="Uint16", [U32]="Uint32", [U64]="Uint64", [REAL]="float64",
        [F32]="float32", [UF32]="Ufloat32", [UF64]="Ufloat64",
        [CHAR]="char", [DICT]="dict"
    };
    for (int i = INT; i <= DICT; i++)
        if (!strcmp(names[i], name)) return (Type)i;
    return ANY;
}

Value numeric_literal(const char *text, int offset) {
    char *end;
    errno = 0;
    if (strpbrk(text, ".eE")) {
        double x = strtod(text, &end);
        if (errno || *end || end == text || !isfinite(x)) fail(offset, "invalid float");
        return (Value){.type=REAL, .real=x};
    }
    uint64_t x = strtoull(text, &end, 10);
    if (errno || *end || end == text || *text == '-') fail(offset, "integer overflow");
    if (x > INT64_MAX) return (Value){.type=U64, .wide=x};
    return (Value){.type=INT, .number=(int64_t)x};
}

Value constrain(Type type, Value v, int offset) {
    if (type == ANY || type == v.type) return v;
    if (type == CHAR && v.type == STR && strlen(v.string) == 1) return v;
    if (v.type == REAL) {
        if ((type == UF32 || type == UF64) && v.real < 0) fail(offset, "negative unsigned float");
        if (type == UF64) return v;
        if ((type == F32 || type == UF32) && fabs(v.real) <= FLT_MAX) {
            v.real = (float)v.real;
            return v;
        }
    }
    if (v.type == INT) {
        int64_t x = v.number;
        if (type == I8 && x >= INT8_MIN && x <= INT8_MAX) return v;
        if (type == I16 && x >= INT16_MIN && x <= INT16_MAX) return v;
        if (type == I32 && x >= INT32_MIN && x <= INT32_MAX) return v;
        if (type == U8 && x >= 0 && x <= UINT8_MAX) return v;
        if (type == U16 && x >= 0 && x <= UINT16_MAX) return v;
        if (type == U32 && x >= 0 && x <= UINT32_MAX) return v;
        if (type == U64 && x >= 0) return (Value){.type=U64, .wide=(uint64_t)x};
    }
    fail(offset, "type mismatch or out of range");
}

void check(Type type, Value v, int offset) {
    (void)constrain(type, v, offset);
}

static void show(FILE *out, Value v, unsigned depth) {
    if (v.type == LIST || v.type == DICT) {
        if (depth >= 128) {
            fputs("[...]", out);
            return;
        }
        fputc(v.type == LIST ? '[' : '{', out);
        for (size_t j = 0; j < v.object->length; j++) {
            if (j) fputs(v.type == DICT && j % 2 ? ": " : ", ", out);
            show(out, v.object->items[j], depth + 1);
        }
        fputc(v.type == LIST ? ']' : '}', out);
        return;
    }
    if (v.type == STR || v.type == ERROR_VALUE) fputs(v.string, out);
    else if (v.type == CLASS_VALUE || v.type == INSTANCE) fprintf(out, "<%s>", v.klass->name);
    else if (v.type == BOOL) fputs(v.number ? "true" : "false", out);
    else if (v.type == REAL) fprintf(out, "%.15g", v.real);
    else if (v.type == U64) fprintf(out, "%" PRIu64, v.wide);
    else fprintf(out, "%" PRId64, v.number);
}

void display(Value v) {
    show(stdout, v, 0);
}

Value convert(Type type, Value v, int offset) {
    if (type == STR && v.type != STR) {
        char *buffer = NULL;
        size_t length;
        FILE *out = open_memstream(&buffer, &length);
        if (!out) fail(offset, "cannot format value");
        show(out, v, 0);
        if (fclose(out)) fail(offset, "cannot format value");
        Value text = string_new(buffer, "", offset);
        free(buffer);
        return text;
    }
    if (v.type == STR && (type == INT || (type >= I8 && type <= UF64))) {
        if (v.string[0] == '-' && !strpbrk(v.string, ".eE")) {
            char *end;
            errno = 0;
            int64_t x = strtoll(v.string, &end, 10);
            if (errno || *end) fail(offset, "invalid integer");
            v = (Value){.type=INT, .number=x};
        } else v = numeric_literal(v.string, offset);
    }
    if (type == BOOL && (v.type == INT || v.type == U64 || v.type == REAL))
        return (Value){.type=BOOL, .number=v.type == REAL ? v.real != 0 :
                         v.type == U64 ? v.wide != 0 : v.number != 0};
    if (type == INT || (type >= I8 && type <= U64)) {
        if (v.type == BOOL) v.type = INT;
        if (v.type == REAL) {
            if (type == U64 && v.real >= 0 && v.real < 0x1p64)
                return (Value){.type=U64, .wide=(uint64_t)v.real};
            if (v.real < -0x1p63 || v.real >= 0x1p63) fail(offset, "out of range");
            v = (Value){.type=INT, .number=(int64_t)v.real};
        }
        if (type != U64 && v.type == U64 && v.wide <= INT64_MAX)
            v = (Value){.type=INT, .number=(int64_t)v.wide};
    }
    if (type >= REAL && type <= UF64 && (v.type == INT || v.type == U64))
        v = (Value){.type=REAL, .real=v.type == INT ? (double)v.number : (double)v.wide};
    return constrain(type, v, offset);
}
