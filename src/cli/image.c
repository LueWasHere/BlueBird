#include "cli/loader.h"
#include <stdio.h>

int bb_file(const char *path, bool execute, LaunchOptions options) {
    char error[256];
    BBImage *image = bb_load(path, error, sizeof error);
    bool ok = image && (!execute || (load_providers(image, options, NULL, error, sizeof error) &&
                                     bb_execute(image, error, sizeof error)));
    if (!ok) fprintf(stderr, "%s: BBVM: %s\n", path, error);
    if (image && !ok) bb_print_trace(image);
    bb_free(image);
    return ok ? 0 : 1;
}
