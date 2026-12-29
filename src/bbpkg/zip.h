#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    BBPKG_MAX_ARCHIVE_BYTES = 32u * 1024u * 1024u,
    BBPKG_MAX_ENTRY_BYTES = 16u * 1024u * 1024u,
    BBPKG_MAX_ENTRIES = 256,
    BBPKG_MAX_PATH_LEN = 255,
};

typedef struct {
    char *path;
    const uint8_t *data;
    size_t size;
    uint32_t mode;
} BbZipEntry;

typedef struct {
    BbZipEntry *entries;
    size_t count;
} BbZipArchive;

bool bb_zip_valid_entry_path(const char *path);
bool bb_zip_pack(const BbZipEntry *entries, size_t count,
                 uint8_t **out_data, size_t *out_size,
                 char *err, size_t err_cap);
bool bb_zip_parse(const uint8_t *data, size_t size, BbZipArchive *out,
                  char *err, size_t err_cap);
void bb_zip_free(BbZipArchive *archive);
