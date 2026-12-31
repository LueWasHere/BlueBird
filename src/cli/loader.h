#pragma once
#include "bytecode/image.h"

typedef struct {
    const char *root;
    bool disabled, deployment;
} LaunchOptions;

typedef const char *(*SourceManifest)(const char *name);

int bb_file(const char *path, bool execute, LaunchOptions options);
bool launch_options(int *argc, char **argv, LaunchOptions *options);
bool load_providers(BBImage *image, LaunchOptions options, SourceManifest source,
                    char *error, size_t capacity);
