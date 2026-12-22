#ifndef BLUEBIRD_IMAGE_H
#define BLUEBIRD_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct BBImage BBImage;

/* The image owns its file bytes and decoded metadata. */
BBImage *bb_load(const char *path, char *error, size_t capacity);
void bb_free(BBImage *image);

#endif
