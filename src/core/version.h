#pragma once
#include <stdbool.h>

static inline bool valid_version(const char *s) {
    for (int i = 0; i < 3; i++) {
        if (*s < '0' || *s > '9') return false;
        if (*s == '0' && s[1] >= '0' && s[1] <= '9') return false;
        unsigned value = 0;
        do {
            value = value * 10 + *s++ - '0';
            if (value > 65535) return false;
        } while (*s >= '0' && *s <= '9');
        if (i < 2 && *s++ != '.') return false;
    }
    return !*s;
}
