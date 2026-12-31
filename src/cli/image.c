#include <string.h>
#include "bytecode/internal.h"
#include "core/display.h"
#include "cli/loader.h"
#include <stdio.h>

#if defined(__SANITIZE_ADDRESS__)
#define BB_SANITIZED_BUILD 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer)
#define BB_SANITIZED_BUILD 1
#endif
#endif

int bb_file(const char *path, bool execute, LaunchOptions options) {
    char error[8192];
    BBImage *image = bb_load(path, error, sizeof error);
#ifndef BB_SANITIZED_BUILD
    if (image && execute) image->cli_fast_exit = true;
#endif
    bool ok = image && (!(execute || options.deployment) ||
                       load_providers(image, options, NULL, error, sizeof error));
    if (ok && execute) ok = bb_execute(image, error, sizeof error);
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
#ifndef BB_SANITIZED_BUILD
    if (ok && image && image->cli_fast_exit && !image->has_finalizers &&
        !image->native && !image->trace_gc && !image->stress)
        return 0;
#endif
    bb_free(image);
    return ok ? 0 : 1;
}
