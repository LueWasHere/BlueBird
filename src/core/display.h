#pragma once
#include <stddef.h>
#include <stdio.h>

// Keep diagnostic fragments on one terminal line. Never split an escape
// sequence at the output boundary. Ordinary program stdout stays byte-exact.
static inline void display_fragment(char *dest, size_t capacity,
                                    const unsigned char *text, size_t length) {
    static const char hex[] = "0123456789abcdef";
    size_t used = 0;
    if (!capacity) return;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = text[i];
        if (c < 32 || c == 127) {
            if (capacity - used <= 4) break;
            dest[used++] = 92;
            dest[used++] = 'x';
            dest[used++] = hex[c >> 4];
            dest[used++] = hex[c & 15];
        } else {
            if (capacity - used <= 1) break;
            dest[used++] = (char)c;
        }
    }
    dest[used] = 0;
}
