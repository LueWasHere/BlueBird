#pragma once
#include "ast/node.h"
#include "core/storage.h"

typedef struct {
    Buffer data, names;
    char *name, *version, *interface, *source;
    char *linux_arm64, *linux_x86_64;
    int count;
    unsigned abi_minor;
} Manifest;

void read_manifest(Manifest *, const char *path, Token *via);
Node *link_interface(Manifest *, Node *decls, Node *source,
                     const char *interface_path, const char *interface_text,
                     const char *source_path, const char *source_text);
