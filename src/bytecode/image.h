#ifndef BLUEBIRD_IMAGE_H
#define BLUEBIRD_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct BBImage BBImage;

// Required wire features. Bit zero is reserved by the legacy rejection vectors.
enum { BB_FEATURE_RECOVERY = 1u << 1, BB_FEATURE_PAIRS = 1u << 2,
       BB_FEATURE_CHECKS = 1u << 3 };

/* The image owns its file bytes and decoded metadata. */
BBImage *bb_load(const char *path, char *error, size_t capacity);
/* Takes ownership of bytes, including on verification failure. */
BBImage *bb_load_owned(unsigned char *bytes, size_t length, char *error, size_t capacity);
/* Direct execution can also identify a fault at a function declaration
   or one of its parameters (one-based). */
typedef struct {
    uint32_t file, line, column;
    bool declaration;
    uint32_t function, parameter;
} BBSource;
bool bb_execute_source(BBImage *image, BBSource *context, char *error, size_t capacity);
void bb_print_trace(const BBImage *image);
void bb_free(BBImage *image);
bool bb_execute(BBImage *image, char *error, size_t capacity);
void bb_disable_native(BBImage *image);

#endif
