#include "vm/slots.h"
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(float) == 4 && sizeof(double) == 8, "BBVM needs IEEE binary32/64");

Scalar bb_constant(BBImage *b, Id id) {
    Constant c = b->pool[id];
    const unsigned char *p = b->bytes + c.start;
    if (c.tag >= 14)
        return (Scalar){.type=STRING, .text=p, .length=c.tag == 14 ? 1 : c.length};
    if (c.tag == 1) return (Scalar){.type=BOOLEAN, .i=*p};
    unsigned width = c.tag <= 9 ? 1u << ((c.tag-2) % 4) : (c.tag & 1 ? 8 : 4);
    uint64_t bits = 0;
    for (unsigned j = 0; j < width; j++) bits |= (uint64_t)p[j] << (8*j);
    if (c.tag <= 5) {
        if (width < 8 && (p[width-1] & 128)) bits |= UINT64_MAX << (8*width);
        int64_t n;
        memcpy(&n, &bits, sizeof n);
        return (Scalar){.type=SIGNED, .i=n};
    }
    if (c.tag <= 9) return (Scalar){.type=UNSIGNED, .u=bits};
    Scalar v = {.type=FLOATING};
    if (width == 4) {
        float x;
        uint32_t raw = (uint32_t)bits;
        memcpy(&x, &raw, sizeof x);
        v.real = x;
    } else memcpy(&v.real, &bits, sizeof bits);
    return v;
}

Scalar bb_constrain(BBImage *b, Id t, Scalar v) {
    if (!t || t == v.type || (t == 18 && is_error(b, v.type))) return v;
    if (t == 14 && v.type == STRING && v.length == 1) return v;
    if (t >= 2 && t <= 5 && v.type == SIGNED) {
        int64_t max = INT64_MAX >> (64 - (8 << (t-2)));
        if (v.i >= -max-1 && v.i <= max) return v;
    }
    if (t >= 6 && t <= 9 && (v.type == UNSIGNED || (v.type == SIGNED && v.i >= 0))) {
        uint64_t n = v.type == SIGNED ? (uint64_t)v.i : v.u;
        if (n <= (UINT64_MAX >> (64 - (8 << (t-6)))))
            return (Scalar){.type=UNSIGNED, .u=n};
    }
    if (v.type == FLOATING && t >= 10 && t <= 13) {
        if (t >= 12 && v.real < 0) reject(b, "negative unsigned float");
        if (!(t & 1)) {
            if (fabs(v.real) > FLT_MAX) reject(b, "float overflow");
            v.real = (float)v.real;
        }
        return v;
    }
    reject(b, "type mismatch or out of range");
}

static Scalar compare(BBImage *b, Id op, Scalar x, Scalar y) {
    if (x.type != y.type) reject(b, "comparison type mismatch");
    int order;
    switch (x.type) {
    case BOOLEAN:
        if (op > 0x31) reject(b, "ordering requires numbers");
        /* fall through */
    case SIGNED: order = (x.i > y.i) - (x.i < y.i); break;
    case UNSIGNED: order = (x.u > y.u) - (x.u < y.u); break;
    case FLOATING: order = (x.real > y.real) - (x.real < y.real); break;
    case STRING:
        if (op > 0x31) reject(b, "ordering requires numbers");
        order = x.length == y.length ? memcmp(x.text, y.text, x.length) : 1;
        break;
    default: reject(b, "unsupported comparison");
    }
    return (Scalar){.type=BOOLEAN, .i=op == 0x30 ? order == 0 : op == 0x31 ? order != 0 :
        op == 0x32 ? order < 0 : op == 0x33 ? order <= 0 : op == 0x34 ? order > 0 : order >= 0};
}

Scalar bb_operation(BBImage *b, Id op, Scalar x, Scalar y) {
    if (op == 0x36) return (Scalar){.type=BOOLEAN, .i=!bb_constrain(b, BOOLEAN, x).i};
    if (op == 0x25 || op == 0x26) {
        if (x.type != SIGNED && x.type != UNSIGNED && x.type != FLOATING)
            reject(b, "expected numeric operand");
        if (op == 0x26) return x;
        if (x.type == FLOATING) return (Scalar){.type=FLOATING, .real=-x.real};
        y = x;
        x = (Scalar){.type=SIGNED, .i=0};
        op = 0x21;
    }
    if (x.type == UNSIGNED || y.type == UNSIGNED) {
        x = bb_constrain(b, UNSIGNED, x);
        y = bb_constrain(b, UNSIGNED, y);
    }
    if (op >= 0x30) return compare(b, op, x, y);
    if (x.type != y.type) reject(b, "arithmetic type mismatch");
    if (x.type == FLOATING) {
        if (op == 0x24) reject(b, "remainder requires integers");
        if (op == 0x23 && y.real == 0) reject(b, "division by zero");
        double n = op == 0x20 ? x.real + y.real : op == 0x21 ? x.real - y.real :
                   op == 0x22 ? x.real * y.real : x.real / y.real;
        if (!isfinite(n)) reject(b, "float overflow");
        return (Scalar){.type=FLOATING, .real=n};
    }
    if (x.type == UNSIGNED) {
        uint64_t a = x.u, d = y.u;
        if ((op == 0x20 && a > UINT64_MAX-d) || (op == 0x21 && a < d) ||
            (op == 0x22 && d && a > UINT64_MAX/d)) reject(b, "integer overflow");
        if (op >= 0x23 && !d) reject(b, "division by zero");
        return (Scalar){.type=UNSIGNED, .u=op == 0x20 ? a+d : op == 0x21 ? a-d :
            op == 0x22 ? a*d : op == 0x23 ? a/d : a%d};
    }
    if (x.type != SIGNED) reject(b, "expected numbers");
    int64_t a = x.i, d = y.i;
    if (op == 0x20 && (d > 0 ? a > INT64_MAX-d : a < INT64_MIN-d))
        reject(b, "integer overflow");
    if (op == 0x21 && (d > 0 ? a < INT64_MIN+d : a > INT64_MAX+d))
        reject(b, "integer overflow");
    if (op == 0x22 && ((a > 0 && (d > INT64_MAX/a || d < INT64_MIN/a)) ||
        (a < 0 && ((d > 0 && a < INT64_MIN/d) || (d < 0 && a < INT64_MAX/d)))))
        reject(b, "integer overflow");
    if (op >= 0x23 && !d) reject(b, "division by zero");
    if (op >= 0x23 && a == INT64_MIN && d == -1) reject(b, "integer overflow");
    return (Scalar){.type=SIGNED, .i=op == 0x20 ? a+d : op == 0x21 ? a-d :
        op == 0x22 ? a*d : op == 0x23 ? a/d : a%d};
}

void bb_print(BBImage *b, Scalar v) {
    switch (v.type) {
    case SIGNED: printf("%" PRId64, v.i); break;
    case UNSIGNED: printf("%" PRIu64, v.u); break;
    case BOOLEAN: fputs(v.i ? "true" : "false", stdout); break;
    case FLOATING: printf("%.15g", v.real); break;
    default:
        if (v.type != STRING && !is_error(b, v.type)) reject(b, "invalid print operand");
        fwrite(v.text, 1, v.length, stdout);
    }
}
