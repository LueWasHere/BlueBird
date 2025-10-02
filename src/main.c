#include <stdio.h>

#include "cogs/arg_parser.h"
#include "cogs/panic.h"

int main(int argc, char* argv[]) {
    printf("Hello, Codespaces!\n");

    ParseArgs(argc, argv);

    return 0;
}
