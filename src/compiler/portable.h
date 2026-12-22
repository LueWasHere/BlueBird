#pragma once
#include <stdbool.h>
#include "ast/node.h"

typedef struct {
    bool strip, no_map, embed, absolute, release, check;
} BuildOptions;

int build_image(Node *root, int slots, const char *source, const char *path,
                const char *output, BuildOptions options);
