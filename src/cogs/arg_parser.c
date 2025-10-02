// ---- Include main header ----
#include "arg_parser.h"

// ---- Global includes ----
#include <stdlib.h>
#include <string.h>

// ---- Local includes ----
#include "panic.h"

// ---- Helpers (Not defined in header) ----
ValidArgument validArgs[] = { (ValidArgument){ "-h/--help: Prints the help message", "-h", "--help", false },
                              (ValidArgument){ "-v/--version: Prints the version number", "-v", "--version", false },
                              (ValidArgument){ "-vb/--verbose: Enables verbose output", "-vb", "--verbose", false }, 
                              (ValidArgument){ "-f/--file: Specifies input file", "-f", "-file", false}, 
                              (ValidArgument){ "-o/--output: Specifies output file for JIT with the BlueBird virtual machine", "-o", "--output", false } };
size_t numberOfValidArgs = sizeof(validArgs) / sizeof(validArgs[0]);

bool CheckIsValidArg(char* argument) {
    for (size_t i = 0; i < numberOfValidArgs; i++) { 
        if (!strcmp(argument, validArgs[i].longForm) || !strcmp(argument, validArgs[i].shortForm)) return true;
    }

    return false;
}

// ---- Header definitions ----
args ParseArgs(int argc, char* argv[]) {
    args resArgs = (args){ false, false, NULL, NULL, false };

    for (int i = 1; i < argc; i++) {
        if (!CheckIsValidArg(argv[i])) BB_Panic((PanicData){  });
    }

    return resArgs;
}