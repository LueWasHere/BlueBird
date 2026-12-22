#include "bytecode/image.h"
#include <stdio.h>

int bb_file(const char *path, bool execute) {
    char error[256];
    BBImage *image = bb_load(path, error, sizeof error);
    bool ok = image && (!execute || bb_execute(image, error, sizeof error));
    if (!ok) fprintf(stderr, "%s: BBVM: %s\n", path, error);
    bb_free(image);
    return ok ? 0 : 1;
}
