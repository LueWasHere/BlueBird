#pragma once
#include <stdbool.h>
#include <stddef.h>

enum { BBPKG_MAX_DEPS = 128 };

typedef enum {
    BBPKG_SRC_NONE = 0,
    BBPKG_SRC_PATH = 1,
    BBPKG_SRC_ARCHIVE = 2,
    BBPKG_SRC_URL = 3,
} BbSourceKind;

typedef struct {
    char name[128];
    char version[32];
    BbSourceKind kind;
    char source[512];
    char sha256[65];
    char ca_bundle[512];
    bool has_sha256;
    bool has_ca_bundle;
} BbDepSpec;

typedef struct {
    char name[128];
    char version[32];
    char module_root[512];
    BbDepSpec *deps;
    size_t dep_count;
} BbProjectManifest;

typedef struct {
    char name[128];
    char version[32];
    BbSourceKind kind;
    char source[512];
    char sha256[65];
    char tree_sha256[65];
    bool has_sha256;
} BbLockEntry;

typedef struct {
    char module_root[512];
    BbLockEntry *entries;
    size_t count;
} BbLockfile;

bool bb_valid_ident(const char *s);
bool bb_valid_rel_path(const char *s, bool allow_parent);
const char *bb_source_kind_name(BbSourceKind kind);
bool bb_project_parse(const char *text, size_t len, BbProjectManifest *out,
                      char *err, size_t err_cap);
bool bb_project_format(const BbProjectManifest *manifest, char **out_text, size_t *out_len);
void bb_project_free(BbProjectManifest *manifest);
bool bb_lock_parse(const char *text, size_t len, BbLockfile *out,
                   char *err, size_t err_cap);
bool bb_lock_format(const BbLockfile *lock, char **out_text, size_t *out_len);
void bb_lock_free(BbLockfile *lock);
