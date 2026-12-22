#pragma once
#include <stdbool.h>
#include "ast/node.h"
#include "cli/loader.h"

typedef struct {
    LaunchOptions launch;
    bool strip, no_map, embed, absolute, release, check;
} BuildOptions;

int build_image(Node *root, int slots, const char *path,
                const char *output, BuildOptions options);
