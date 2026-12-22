#include <stdio.h>
#include <stdlib.h>
#include "diagnostics/error.h"

_Noreturn void fail(int line, const char *message) {
    fprintf(stderr, "line %d: %s\n", line, message);
    exit(1);
}
