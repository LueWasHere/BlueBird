#define _POSIX_C_SOURCE 200809L
#include "core/numeric.h"
#include "vm/slots.h"
#include <errno.h>
#include <stdlib.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(float) == 4 && sizeof(double) == 8, "BBVM needs IEEE binary32/64");

static Scalar decode_constant(BBImage *b, Id id) {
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

Scalar bb_constant(BBImage *b, Id id) {
    if (b->constant_values) return b->constant_values[id];
    return decode_constant(b, id);
}

void bb_cache_constants(BBImage *b) {
    Scalar *values = bb_cache_alloc(b, b->constants, sizeof *values);
    if (!values) return;
    for (Id i = 0; i < b->constants; i++) values[i] = decode_constant(b, i);
    b->constant_values = values;
}

static const char *type_label(Id type) {
    static const char *const names[] = {
        "any", "bool", "int8", "int16", "int32", "int64", "Uint8", "Uint16",
        "Uint32", "Uint64", "float32", "float64", "Ufloat32", "Ufloat64",
        "char", "string", "list", "dict", "Error", "class", "callable",
        "cell", "alias", "argument", "file", "resource", "bytes"
    };
    return type < sizeof names / sizeof *names ? names[type] : "object";
}

static Scalar constrain(BBImage *b, Id t, Scalar v, bool cast) {
    if (!t || t == v.type || (t == 18 && is_error(b, v.type))) return v;
    if (v.type >= 256 && t >= 256 && bb_subclass(b, v.type, t)) return v;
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
        if (t >= 12 && v.real < 0) {
            if (cast) bb_raise(b, "OverflowError", "negative unsigned float");
            reject(b, "negative unsigned float");
        }
        if (!(t & 1)) {
            // The midpoint above FLT_MAX rounds to infinity under ties-to-even.
            if (fabs(v.real) >= (double)FLT_MAX + 0x1p103) {
                if (cast) bb_raise(b, "OverflowError", "float overflow");
                reject(b, "float overflow");
            }
            v.real = (float)v.real;
        }
        return v;
    }
    if (bb_instance(b, t)) reject(b, "class type mismatch");
    if (is_error(b, t)) reject(b, "error type mismatch");
    char reason[160];
    if (t >= 2 && t <= 9 && v.type == SIGNED)
        snprintf(reason, sizeof reason, "integer %" PRId64 " out of range for %s", v.i, type_label(t));
    else if (t >= 2 && t <= 5 && v.type == UNSIGNED &&
             v.u <= ((uint64_t)INT64_MAX >> (64 - (8 << (t-2)))))
        snprintf(reason, sizeof reason, "type mismatch: expected %s, got unsigned integer", type_label(t));
    else if (t >= 2 && t <= 9 && v.type == UNSIGNED)
        snprintf(reason, sizeof reason, "integer %" PRIu64 " out of range for %s", v.u, type_label(t));
    else
        snprintf(reason, sizeof reason, "type mismatch: expected %s, got %s", type_label(t), type_label(v.type));
    if (cast && t >= 2 && t <= 9 && (v.type == SIGNED || v.type == UNSIGNED))
        bb_raise(b, "OverflowError", reason);
    if (cast && t == 14 && v.type == STRING)
        bb_raise(b, "ValueError", reason);
    reject(b, reason);
}

Scalar bb_constrain(BBImage *b, Id t, Scalar v) {
    return constrain(b, t, v, false);
}

static bool integer_type(Id type) {
    return type == SIGNED || type == UNSIGNED;
}

// Compare exact integer values before converting either operand to double.
// The exclusive upper bounds keep conversions inside the C integer range.
static int compare_real(Scalar n, double real) {
    double integral;
    double fraction = modf(real, &integral);
    if (n.type == UNSIGNED) {
        if (real < 0) return 1;
        if (real >= 0x1p64) return -1;
        uint64_t other = (uint64_t)integral;
        if (n.u != other) return n.u < other ? -1 : 1;
    } else {
        if (real < -0x1p63) return 1;
        if (real >= 0x1p63) return -1;
        int64_t other = (int64_t)integral;
        if (n.i != other) return n.i < other ? -1 : 1;
    }
    return (fraction < 0) - (fraction > 0);
}

static Scalar compare(BBImage *b, Id op, Scalar x, Scalar y) {
    int order;
    if (x.type == SIGNED && y.type == UNSIGNED)
        order = x.i < 0 ? -1 : ((uint64_t)x.i > y.u) - ((uint64_t)x.i < y.u);
    else if (x.type == UNSIGNED && y.type == SIGNED)
        order = y.i < 0 ? 1 : (x.u > (uint64_t)y.i) - (x.u < (uint64_t)y.i);
    else if (op >= 0x32 && integer_type(x.type) && y.type == FLOATING)
        order = compare_real(x, y.real);
    else if (op >= 0x32 && integer_type(y.type) && x.type == FLOATING)
        order = -compare_real(y, x.real);
    else if (x.type != y.type) reject(b, "comparison type mismatch");
    else switch (x.type) {
    case BOOLEAN:
        if (op > 0x31) reject(b, "ordering requires numbers");
        /* fall through */
    case SIGNED: order = (x.i > y.i) - (x.i < y.i); break;
    case UNSIGNED: order = (x.u > y.u) - (x.u < y.u); break;
    case FLOATING: order = (x.real > y.real) - (x.real < y.real); break;
    case BYTES: case STRING: {
        if (x.type == BYTES && op > 0x31) reject(b, "ordering requires numbers or strings");
        Id prefix = x.length < y.length ? x.length : y.length;
        order = prefix ? memcmp(bb_bytes(x), bb_bytes(y), prefix) : 0;
        if (!order) order = (x.length > y.length) - (x.length < y.length);
        break;
    }
    default: reject(b, "unsupported comparison");
    }
    return (Scalar){.type=BOOLEAN, .i=op == 0x30 ? order == 0 : op == 0x31 ? order != 0 :
        op == 0x32 ? order < 0 : op == 0x33 ? order <= 0 : op == 0x34 ? order > 0 : order >= 0};
}

Scalar bb_operation(BBImage *b, Id op, Scalar x, Scalar y) {
    if (op == 0x27) {
        if (x.type == BYTES && y.type == BYTES) return bb_concat(b, x, y);
        if ((x.type == STRING || is_error(b, x.type)) &&
            (y.type == STRING || is_error(b, y.type))) {
            x.type = y.type = STRING;
            return bb_concat(b, x, y);
        }
        op = 0x20;
    }
    if (op == 0x36) return (Scalar){.type=BOOLEAN, .i=!bb_constrain(b, BOOLEAN, x).i};
    if (op == 0x25 || op == 0x26) {
        if (x.type != SIGNED && x.type != UNSIGNED && x.type != FLOATING)
            reject(b, "expected numeric operand");
        if (op == 0x26) return x;
        if (x.type == UNSIGNED) {
            if (x.u > (UINT64_C(1) << 63)) bb_raise(b, "OverflowError", "integer overflow");
            return (Scalar){.type=SIGNED, .i=x.u == (UINT64_C(1) << 63) ? INT64_MIN : -(int64_t)x.u};
        }
        if (x.type == FLOATING) return (Scalar){.type=FLOATING, .real=-x.real};
        y = x;
        x = (Scalar){.type=SIGNED, .i=0};
        op = 0x21;
    }
    if (op >= 0x30) return compare(b, op, x, y);
    if (x.type == UNSIGNED || y.type == UNSIGNED) {
        x = bb_constrain(b, UNSIGNED, x);
        y = bb_constrain(b, UNSIGNED, y);
    }
    if (x.type != y.type) {
        char reason[128];
        snprintf(reason, sizeof reason, "arithmetic type mismatch: %s and %s", type_label(x.type), type_label(y.type));
        reject(b, reason);
    }
    if (x.type == FLOATING) {
        if (op == 0x24) reject(b, "remainder requires integers");
        if (op == 0x23 && y.real == 0) bb_raise(b, "ZeroDivisionError", "division by zero");
        double n = op == 0x20 ? x.real + y.real : op == 0x21 ? x.real - y.real :
                   op == 0x22 ? x.real * y.real : x.real / y.real;
        if (!isfinite(n)) bb_raise(b, "OverflowError", "float overflow");
        return (Scalar){.type=FLOATING, .real=n};
    }
    if (x.type == UNSIGNED) {
        uint64_t a = x.u, d = y.u;
        if ((op == 0x20 && a > UINT64_MAX-d) || (op == 0x21 && a < d) ||
            (op == 0x22 && d && a > UINT64_MAX/d)) bb_raise(b, "OverflowError", "integer overflow");
        if (op >= 0x23 && !d) bb_raise(b, "ZeroDivisionError", "division by zero");
        return (Scalar){.type=UNSIGNED, .u=op == 0x20 ? a+d : op == 0x21 ? a-d :
            op == 0x22 ? a*d : op == 0x23 ? a/d : a%d};
    }
    if (x.type != SIGNED) reject(b, "expected numbers");
    int64_t a = x.i, d = y.i;
    if (op == 0x20 && (d > 0 ? a > INT64_MAX-d : a < INT64_MIN-d))
        bb_raise(b, "OverflowError", "integer overflow");
    if (op == 0x21 && (d > 0 ? a < INT64_MIN+d : a > INT64_MAX+d))
        bb_raise(b, "OverflowError", "integer overflow");
    if (op == 0x22 && ((a > 0 && (d > INT64_MAX/a || d < INT64_MIN/a)) ||
        (a < 0 && ((d > 0 && a < INT64_MIN/d) || (d < 0 && a < INT64_MAX/d)))))
        bb_raise(b, "OverflowError", "integer overflow");
    if (op >= 0x23 && !d) bb_raise(b, "ZeroDivisionError", "division by zero");
    if (op >= 0x23 && a == INT64_MIN && d == -1) bb_raise(b, "OverflowError", "integer overflow");
    return (Scalar){.type=SIGNED, .i=op == 0x20 ? a+d : op == 0x21 ? a-d :
        op == 0x22 ? a*d : op == 0x23 ? a/d : a%d};
}

typedef struct { unsigned char *data; size_t length; bool quote; } Output;

static void emit(BBImage *b, Output *out, const void *data, size_t n) {
    if (n > MAX_MEMORY - out->length) reject(b, "formatted string too large");
    if (out->data) memcpy(out->data + out->length, data, n);
    out->length += n;
}

static void quoted_text(BBImage *b, Output *out, Scalar v) {
    static const char hex[] = "0123456789abcdef";
    const unsigned char *s = bb_text(v);
    emit(b, out, "\"", 1);
    for (Id i = 0; i < v.length; i++) {
        unsigned char c = s[i];
        if (c == '"' || c == '\\') {
            emit(b, out, "\\", 1);
            emit(b, out, &c, 1);
        } else if (c == '\n') emit(b, out, "\\n", 2);
        else if (c == '\r') emit(b, out, "\\r", 2);
        else if (c == '\t') emit(b, out, "\\t", 2);
        else if (c < 32 || c >= 127) {
            char escaped[] = {'\\', 'x', hex[c >> 4], hex[c & 15]};
            emit(b, out, escaped, 4);
        } else emit(b, out, &c, 1);
    }
    emit(b, out, "\"", 1);
}

static void format(BBImage *b, Output *out, Scalar v, unsigned depth) {
    if (out->quote && v.type == STRING) {
        quoted_text(b, out, v);
        return;
    }
    char text[64];
    int n;
    switch (v.type) {
    case SIGNED: n = snprintf(text, sizeof text, "%" PRId64, v.i); break;
    case UNSIGNED: n = snprintf(text, sizeof text, "%" PRIu64, v.u); break;
    case BOOLEAN: n = snprintf(text, sizeof text, "%s", v.i ? "true" : "false"); break;
    case FLOATING:
        // Keep compact output when it already recovers the original double.
        for (int precision = 15; precision <= DBL_DECIMAL_DIG; precision++) {
            n = render_decimal(text, sizeof text, precision, v.real);
            if (n < 0 || (size_t)n >= sizeof text) reject(b, "float formatting failed");
            if (parse_decimal(text, NULL) == v.real) break;
        }
        break;
    case RESOURCE:
        emit(b, out, "<resource>", 10);
        return;
    case FILE_HANDLE:
        emit(b, out, "<file>", 6);
        return;
    case BYTES:
        emit(b, out, "<bytes>", 7);
        return;
    case LIST: case DICT:
        if (depth >= 128) {
            emit(b, out, v.type == LIST ? "[...]" : "{...}", 5);
            return;
        }
        emit(b, out, v.type == LIST ? "[" : "{", 1);
        for (Id i = 0; i < v.length; i++) {
            if (i) emit(b, out, v.type == DICT && i%2 ? ": " : ", ", 2);
            format(b, out, bb_list_get(v.object, i), depth+1);
        }
        emit(b, out, v.type == LIST ? "]" : "}", 1);
        return;
    default:
        if (v.type == CALLABLE) {
            emit(b, out, "<fn ", 4);
            if (v.length >= b->functions) {
                External e = b->external[v.length-b->functions];
                emit(b, out, e.name, strlen(e.name));
            } else {
                Scalar name = bb_constant(b, b->fn[v.length].name);
                emit(b, out, name.text, name.length);
            }
            emit(b, out, ">", 1);
        } else if (v.type == CLASS || bb_instance(b, v.type)) {
            Id t = v.type == CLASS ? b->class[v.length].type : v.type;
            Scalar name = bb_constant(b, b->named[t-256].name);
            emit(b, out, "<", 1);
            emit(b, out, name.text, name.length);
            emit(b, out, ">", 1);
        } else if (v.type == STRING || is_error(b, v.type)) emit(b, out, bb_text(v), v.length);
        else reject(b, "invalid print operand");
        return;
    }
    if (n < 0 || (size_t)n >= sizeof text) reject(b, "format failed");
    emit(b, out, text, n);
}

static Scalar render(BBImage *b, Scalar v, bool quote) {
    if (!quote && v.type == STRING) return v;
    Output out = {.quote=quote};
    format(b, &out, v, 0);
    HeapObject *o = bb_object(b, 0, out.length);
    out.data = (unsigned char *)o->items;
    out.length = 0;
    format(b, &out, v, 0);
    return (Scalar){.type=STRING, .length=out.length, .owned=1, .object=o};
}

Scalar bb_format(BBImage *b, Scalar v) { return render(b, v, false); }
Scalar bb_repr(BBImage *b, Scalar v) { return render(b, v, true); }

void bb_print(BBImage *b, Scalar v) {
    Scalar s = bb_format(b, v);
    fwrite(bb_bytes(s), 1, s.length, stdout);
}

// The grammar has already been checked. Move the decimal point logically,
// consuming only integer digits. Never allocate or iterate by exponent size.
static bool decimal_integer(const char *start, size_t whole, size_t digits,
                            int64_t exponent, Scalar *out) {
    bool negative = *start == '-';
    const char *p = start + (negative || *start == '+');
    int64_t keep = (int64_t)whole + exponent;
    uint64_t limit = negative ? UINT64_C(1) << 63 : UINT64_MAX;
    uint64_t n = 0;
    for (size_t i = 0; keep > 0 && i < digits; i++, keep--) {
        if (*p == '.') p++;
        unsigned digit = (unsigned)(*p++ - '0');
        if (n > (limit - digit) / 10) return false;
        n = n * 10 + digit;
    }
    while (keep > 0 && n) {
        if (n > limit / 10) return false;
        n *= 10;
        keep--;
    }
    if (negative)
        *out = (Scalar){.type=SIGNED, .i=n == (UINT64_C(1) << 63) ? INT64_MIN : -(int64_t)n};
    else if (n > INT64_MAX) *out = (Scalar){.type=UNSIGNED, .u=n};
    else *out = (Scalar){.type=SIGNED, .i=(int64_t)n};
    return true;
}

static Scalar parse_number(BBImage *b, Scalar value, Id target) {
    const unsigned char *s = bb_bytes(value);
    // Fast path for plain non-empty ASCII decimal integers without whitespace.
    if (value.length >= 1 && value.length <= 18) {
        Id len = value.length, i = 0;
        bool neg = false;
        if (s[0] == '-') { neg = true; i = 1; }
        else if (s[0] == '+') { i = 1; }
        if (i < len) {
            uint64_t acc = 0;
            bool ok = true;
            for (; i < len; i++) {
                unsigned c = (unsigned)(s[i] - '0');
                if (c > 9) { ok = false; break; }
                acc = acc * 10 + c;
            }
            if (ok) {
                return (Scalar){.type=SIGNED, .i=neg ? -(int64_t)acc : (int64_t)acc};
            }
        }
    }
    char stack_buf[64];
    Block *mark = NULL;
    char *text;
    if (value.length < sizeof stack_buf) {
        text = stack_buf;
    } else {
        mark = b->blocks;
        text = allocate(b, (size_t)value.length + 1, 1);
    }
    if (value.length) memcpy(text, s, value.length);
    text[value.length] = 0;
    // Validate the complete decimal grammar before choosing a libc converter.
    // In particular, an 'e' inside a hex number must never select strtod.
    const char *start = text + strspn(text, " \t\n\r\f\v");
    const char *p = start + (*start == '+' || *start == '-');
    size_t digits = strspn(p, "0123456789");
    size_t whole = digits;
    int64_t shift = 0;
    p += digits;
    bool floating = *p == '.';
    if (floating) {
        size_t fraction = strspn(++p, "0123456789");
        digits += fraction;
        p += fraction;
    }
    if (*p == 'e' || *p == 'E') {
        floating = true;
        p++;
        bool minus = *p == '-';
        if (*p == '-' || *p == '+') p++;
        size_t exponent = strspn(p, "0123456789");
        if (!exponent) goto invalid;
        for (size_t i = 0; i < exponent && shift <= (int64_t)value.length + 20; i++)
            shift = shift * 10 + (p[i] - '0');
        if (minus) shift = -shift;
        p += exponent;
    }
    if (!digits || p != text + value.length) goto invalid;
    char *end;
    Scalar result;
    if (b->features & BB_FEATURE_CHECKS) {
        if (target <= 9) {
            bool ok = decimal_integer(start, whole, digits, shift, &result);
            if (mark) release_until(b, mark);
            if (!ok) bb_raise(b, "OverflowError", "integer overflow");
            return result;
        }
        floating = true;
    }
    errno = 0;
    if (floating) {
        result = (Scalar){.type=FLOATING, .real=parse_decimal(start, &end)};
    } else if (*start == '-') {
        result = (Scalar){.type=SIGNED, .i=strtoll(start, &end, 10)};
    } else {
        uint64_t x = strtoull(start, &end, 10);
        result = x > INT64_MAX ? (Scalar){.type=UNSIGNED, .u=x} :
                                 (Scalar){.type=SIGNED, .i=(int64_t)x};
    }
    if (end == start || end != text + value.length)
        goto invalid;
    int range_error = errno;
    if (floating && range_error == ERANGE && result.real != 0 && fabs(result.real) < DBL_MIN) range_error = 0;
    if (mark) release_until(b, mark);
    if (range_error == ERANGE && !floating) bb_raise(b, "OverflowError", "integer overflow");
    if (range_error || (floating && !isfinite(result.real))) bb_raise(b, "OverflowError", "invalid float");
    return result;
invalid:
    if (mark) release_until(b, mark);
    bb_raise(b, "ValueError", "invalid numeric conversion");
}

Scalar bb_cast(BBImage *b, Id t, Scalar v) {
    if ((t == BYTES && (v.type == STRING || v.type == BYTES)) ||
        (t == STRING && v.type == BYTES)) {
        v.type = t;  // Both representations are immutable and retain their owner.
        return v;
    }
    if (t == BYTES) {
        if (v.type != LIST) reject(b, "expected string or byte list");
        HeapObject *owner = bb_object(b, 0, v.length);
        unsigned char *data = (unsigned char *)owner->items;
        for (Id i = 0; i < v.length; i++) {
            Scalar item = bb_list_get(v.object, i);
            if (item.type == SIGNED && item.i >= 0 && item.i <= 255) data[i] = (unsigned char)item.i;
            else if (item.type == UNSIGNED && item.u <= 255) data[i] = (unsigned char)item.u;
            else if (item.type == SIGNED || item.type == UNSIGNED)
                bb_raise(b, "ValueError", "expected byte in range 0..255");
            else reject(b, "expected byte in range 0..255");
        }
        return (Scalar){.type=BYTES, .length=v.length, .owned=1, .object=owner};
    }
    if (t == LIST) {
        if (v.type != BYTES) reject(b, "expected bytes");
        HeapObject *owner = bb_object(b, v.length, 0);
        const unsigned char *vp = bb_bytes(v);
        for (Id i = 0; i < v.length; i++)
            owner->items[i] = (Scalar){.type=SIGNED, .i=vp[i]};
        return (Scalar){.type=LIST, .length=v.length, .owned=1, .object=owner};
    }
    if (t == STRING) return bb_format(b, v);
    if (t == BOOLEAN && (v.type == SIGNED || v.type == UNSIGNED || v.type == FLOATING))
        return (Scalar){.type=BOOLEAN, .i=v.type == FLOATING ? v.real != 0 :
                        v.type == UNSIGNED ? v.u != 0 : v.i != 0};
    if (v.type == STRING && t >= 2 && t <= 13) v = parse_number(b, v, t);
    if (t >= 2 && t <= 9) {
        if (v.type == BOOLEAN) v.type = SIGNED;
        if (v.type == FLOATING) {
            if (t >= 6 && v.real >= 0 && v.real < 0x1p64)
                v = (Scalar){.type=UNSIGNED, .u=(uint64_t)v.real};
            else {
                if (v.real < -0x1p63 || v.real >= 0x1p63) bb_raise(b, "OverflowError", "out of range");
                v = (Scalar){.type=SIGNED, .i=(int64_t)v.real};
            }
        }
        if (t <= 5 && v.type == UNSIGNED && v.u <= INT64_MAX)
            v = (Scalar){.type=SIGNED, .i=(int64_t)v.u};
    }
    if (t >= 10 && t <= 13 && (v.type == SIGNED || v.type == UNSIGNED))
        v = (Scalar){.type=FLOATING, .real=v.type == SIGNED ? (double)v.i : (double)v.u};
    return constrain(b, t, v, true);
}
