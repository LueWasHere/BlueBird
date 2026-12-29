#pragma once

#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>

// Each conversion restores the caller's thread locale and conversion errno.
// Providers may run BlueBird code inside a host with a different radix.
static inline double parse_decimal(const char *input, char **end) {
    locale_t numeric = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (!numeric) {
        if (end) *end = (char *)input;
        return 0;
    }
    locale_t previous = uselocale(numeric);
    errno = 0;
    double value = strtod(input, end);
    int status = errno;
    uselocale(previous);
    freelocale(numeric);
    errno = status;
    return value;
}

static inline int render_decimal(char *out, size_t size, int precision, double value) {
    locale_t numeric = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (!numeric) return -1;
    locale_t previous = uselocale(numeric);
    int n = snprintf(out, size, "%.*g", precision, value);
    uselocale(previous);
    freelocale(numeric);
    return n;
}
