#pragma once
#include "ast/node.h"

// File zero is the entry point. IDs also index the bytecode debug file table.
void set_module_root(const char *root);
Node *load_program(const char *path, const char *output);
const char *source_manifest(const char *name);
int module_count(void);
const char *module_path(int id);
const char *module_source(int id);
void select_module(int id);
Node *imported_function(Token *name);
Node *default_function(Token *name);
int standard_module(int id);
Node *load_package(const char *directory);
Node *load_sdk_module(const char *directory);
