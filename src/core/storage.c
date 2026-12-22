#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include "core/storage.h"
#include "diagnostics/error.h"

static Buffer *buffers;

static void release_buffers(void) {
    while (buffers) {
        free(buffers->data);
        buffers = buffers->next;
    }
}

void *reserve(Buffer *buffer, size_t required, size_t width, int offset) {
    if (required <= (size_t)buffer->capacity) return buffer->data;
    if (required > INT_MAX || required > SIZE_MAX / width)
        fail(offset, "program exceeds addressable storage");
    size_t capacity = buffer->capacity ? (size_t)buffer->capacity : 16;
    while (capacity < required) {
        if (capacity > INT_MAX / 2 || capacity > SIZE_MAX / width / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if (!buffer->data) {
        if (!buffers && atexit(release_buffers)) fail(offset, "cannot register cleanup");
        buffer->next = buffers;
        buffers = buffer;
    }
    void *data = realloc(buffer->data, capacity * width);
    if (!data) fail(offset, "out of memory");
    buffer->capacity = (int)capacity;
    return buffer->data = data;
}
