#include <string.h>
#include "core/display.h"
#include "cli/loader.h"
#include <stdio.h>

int bb_file(const char *path, bool execute, LaunchOptions options) {
    char error[8192];
    BBImage *image = bb_load(path, error, sizeof error);
    bool ok = image && (!execute || (load_providers(image, options, NULL, error, sizeof error) &&
                                     bb_execute(image, error, sizeof error)));
    if (execute && (fflush(stdout) || ferror(stdout))) {
        fputs("BBVM: cannot write standard output\n", stderr);
        if (ok) { bb_free(image); return 1; }
    }
    if (!ok) {
        char label[8192];
        display_fragment(label, sizeof label, (const unsigned char *)path, strlen(path));
        fprintf(stderr, "%s: BBVM: %s\n", label, error);
    }
    if (image && !ok) bb_print_trace(image);
    bb_free(image);
    return ok ? 0 : 1;
}
