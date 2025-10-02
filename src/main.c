#include <stdio.h>

#include "cogs/arg_parser.h"
#include "cogs/panic.h"

int main(int argc, char* argv[]) {
    args parsedArgs = ParseArgs(argc, argv);

    return 0;
}
