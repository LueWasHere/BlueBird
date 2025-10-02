#ifndef ARGPARSER_H
#define ARGPARSER_H
#pragma once

#include <stdbool.h>
#include <stdlib.h>

typedef struct args {
    bool helpMessage;
    bool versionMessage;

    char* inputPath;
    char* outputPath;

    bool verbose;
} args;

enum ARG_NUMBER {
    HELP_MESSAGE,
    VERSION_MESSAGE,

    INPUT_PATH,
    OUTPUT_PATH,

    VERBOSE,

    INVALID
};

typedef struct ValidArgument {
    char* helpMessage;
    char* shortForm;
    char* longForm;
    bool acceptsInput;
    int arg_number; // ARG_NUMBER enum
} ValidArgument;

args ParseArgs(int argc, char* argv[]);

#endif