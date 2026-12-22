#pragma once
#include "ast/node.h"

int build_image(Node *root, int slots, const char *source, const char *path,
                const char *output, int strip);
