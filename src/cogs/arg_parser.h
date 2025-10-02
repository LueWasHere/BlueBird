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

typedef struct ValidArgument {
    char* helpMessage;
    char* shortForm;
    char* longForm;
    bool acceptsInput;
} ValidArgument;

args ParseArgs(int argc, char* argv[]);

#endif