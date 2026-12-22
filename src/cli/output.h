#pragma once
#include <stdio.h>

typedef struct {
    const char *output;
    char *temporary;
    FILE *stream;
} OutputFile;

int open_output(OutputFile *file, const char *input, const char *output);
int finish_output(OutputFile *file, int success);
