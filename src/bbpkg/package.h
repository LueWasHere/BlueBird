#pragma once
#include "bbpkg/project.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    BbSourceKind kind;
    const char *source;
    const char *ca_bundle;
    bool pin;
    bool no_install;
} BbAddOptions;

bool bb_pkg_init(const char *dir, const char *name_opt, char *err, size_t err_cap);
bool bb_pkg_add(const char *dir, const BbAddOptions *opts, char *err, size_t err_cap);
bool bb_pkg_remove(const char *dir, const char *name, bool no_install, char *err, size_t err_cap);
bool bb_pkg_pack(const char *module_dir, const char *out_path_opt, char *err, size_t err_cap);
bool bb_pkg_inspect(const char *archive_path, FILE *out, char *err, size_t err_cap);
bool bb_pkg_install(const char *dir, bool frozen, bool offline, char *err, size_t err_cap);
bool bb_pkg_update(const char *dir, char *err, size_t err_cap);
bool bb_pkg_verify(const char *dir, char *err, size_t err_cap);
bool bb_pkg_list(const char *dir, FILE *out, char *err, size_t err_cap);
