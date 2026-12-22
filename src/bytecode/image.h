#ifndef BLUEBIRD_IMAGE_H
#define BLUEBIRD_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct BBImage BBImage;

/* The image owns its file bytes and decoded metadata. */
BBImage *bb_load(const char *path, char *error, size_t capacity);
/* Takes ownership of bytes, including on verification failure. */
BBImage *bb_load_owned(unsigned char *bytes, size_t length, char *error, size_t capacity);
/* Direct execution can also identify a fault at a function declaration
   or one of its parameters (one-based). */
typedef struct {
    const char *source;
    int offset;
    bool declaration;
    uint32_t function, parameter;
} BBSource;
bool bb_execute_source(BBImage *image, BBSource *context, char *error, size_t capacity);
void bb_print_trace(const BBImage *image);
void bb_free(BBImage *image);
bool bb_execute(BBImage *image, char *error, size_t capacity);
int bb_file(const char *path, bool execute);

#endif
