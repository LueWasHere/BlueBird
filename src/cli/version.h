#pragma once
#include <stdio.h>

#ifndef BLUEBIRD_VERSION
#define BLUEBIRD_VERSION "development"
#endif

static inline int show_version(const char *tool) {
    printf("%s %s (BBVM 0.1, 0.2)\n", tool, BLUEBIRD_VERSION);
    return fflush(stdout) || ferror(stdout);
}
