#pragma once
#include <stddef.h>

// The CLI uses int indices for tokens, source offsets and bytecode addresses.
// Each buffer has static lifetime and is registered once for shutdown.
typedef struct Buffer {
    void *data;
    int capacity;
    struct Buffer *next;
} Buffer;

void *reserve(Buffer *buffer, size_t required, size_t width, int offset);
