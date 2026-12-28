#define _POSIX_C_SOURCE 200809L
#include "bbpkg/zip.h"
#include "bbpkg/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    ZIP_LOCAL_SIG = 0x04034b50u,
    ZIP_CENTRAL_SIG = 0x02014b50u,
    ZIP_EOCD_SIG = 0x06054b50u,
    ZIP_LOCAL_HDR = 30,
    ZIP_CENTRAL_HDR = 46,
    ZIP_EOCD_HDR = 22,
    ZIP_FIXED_TIME = 0x0000u,
    ZIP_FIXED_DATE = 0x0021u, // 1980-01-01
    ZIP_VERSION_MADE_UNIX = 0x0314u, // Unix + 2.0
    ZIP_VERSION_NEEDED = 0x0014u,    // 2.0
};

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void write_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

bool bb_zip_valid_entry_path(const char *path) {
    if (!path || !*path) return false;
    size_t len = strlen(path);
    if (len > BBPKG_MAX_PATH_LEN) return false;
    if (path[0] == '/' || path[len - 1] == '/') return false;
    const char *p = path;
    while (*p) {
        size_t seg = 0;
        while (p[seg] && p[seg] != '/') {
            unsigned char c = (unsigned char)p[seg];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'))
                return false;
            seg++;
        }
        if (seg == 0) return false;
        if ((seg == 1 && p[0] == '.') || (seg == 2 && p[0] == '.' && p[1] == '.'))
            return false;
        p += seg;
        if (*p == '/') p++;
    }
    return true;
}

static int compare_entry_ptr(const void *a, const void *b) {
    const BbZipEntry *ea = *(const BbZipEntry *const *)a;
    const BbZipEntry *eb = *(const BbZipEntry *const *)b;
    return strcmp(ea->path, eb->path);
}

bool bb_zip_pack(const BbZipEntry *entries, size_t count,
                 uint8_t **out_data, size_t *out_size,
                 char *err, size_t err_cap) {
    *out_data = NULL;
    *out_size = 0;
    if (count == 0 || count > BBPKG_MAX_ENTRIES) {
        snprintf(err, err_cap, "archive entry count out of range (%zu)", count);
        return false;
    }
    const BbZipEntry *sorted[BBPKG_MAX_ENTRIES];
    for (size_t i = 0; i < count; i++) {
        if (!bb_zip_valid_entry_path(entries[i].path)) {
            snprintf(err, err_cap, "invalid archive entry path '%s'",
                     entries[i].path ? entries[i].path : "");
            return false;
        }
        if (entries[i].size > BBPKG_MAX_ENTRY_BYTES) {
            snprintf(err, err_cap, "archive entry '%s' exceeds size limit", entries[i].path);
            return false;
        }
        sorted[i] = &entries[i];
    }
    qsort(sorted, count, sizeof sorted[0], compare_entry_ptr);
    for (size_t i = 1; i < count; i++) {
        if (strcmp(sorted[i - 1]->path, sorted[i]->path) == 0) {
            snprintf(err, err_cap, "duplicate archive entry '%s'", sorted[i]->path);
            return false;
        }
    }

    size_t local_total = 0;
    size_t cd_total = 0;
    size_t raw_total = 0;
    for (size_t i = 0; i < count; i++) {
        size_t nlen = strlen(sorted[i]->path);
        raw_total += sorted[i]->size;
        local_total += ZIP_LOCAL_HDR + nlen + sorted[i]->size;
        cd_total += ZIP_CENTRAL_HDR + nlen;
        if (raw_total > BBPKG_MAX_ARCHIVE_BYTES ||
            local_total + cd_total + ZIP_EOCD_HDR > BBPKG_MAX_ARCHIVE_BYTES) {
            snprintf(err, err_cap, "archive exceeds 32 MiB limit");
            return false;
        }
    }
    size_t total = local_total + cd_total + ZIP_EOCD_HDR;
    uint8_t *buf = calloc(1, total);
    if (!buf) {
        snprintf(err, err_cap, "out of memory packing archive");
        return false;
    }

    uint32_t offsets[BBPKG_MAX_ENTRIES];
    uint32_t crcs[BBPKG_MAX_ENTRIES];
    size_t pos = 0;
    for (size_t i = 0; i < count; i++) {
        const BbZipEntry *e = sorted[i];
        uint16_t nlen = (uint16_t)strlen(e->path);
        uint32_t crc = bb_crc32(e->data, e->size);
        offsets[i] = (uint32_t)pos;
        crcs[i] = crc;

        uint8_t *h = buf + pos;
        write_u32(h + 0, ZIP_LOCAL_SIG);
        write_u16(h + 4, ZIP_VERSION_NEEDED);
        write_u16(h + 6, 0); // flags
        write_u16(h + 8, 0); // method = STORE
        write_u16(h + 10, ZIP_FIXED_TIME);
        write_u16(h + 12, ZIP_FIXED_DATE);
        write_u32(h + 14, crc);
        write_u32(h + 18, (uint32_t)e->size);
        write_u32(h + 22, (uint32_t)e->size);
        write_u16(h + 26, nlen);
        write_u16(h + 28, 0); // extra length
        memcpy(h + ZIP_LOCAL_HDR, e->path, nlen);
        if (e->size > 0) memcpy(h + ZIP_LOCAL_HDR + nlen, e->data, e->size);
        pos += ZIP_LOCAL_HDR + nlen + e->size;
    }

    uint32_t cd_offset = (uint32_t)pos;
    for (size_t i = 0; i < count; i++) {
        const BbZipEntry *e = sorted[i];
        uint16_t nlen = (uint16_t)strlen(e->path);
        uint32_t perms = (e->mode & 0777u) ? (e->mode & 0777u) : 0644u;
        uint32_t ext_attr = (0100000u | perms) << 16;

        uint8_t *h = buf + pos;
        write_u32(h + 0, ZIP_CENTRAL_SIG);
        write_u16(h + 4, ZIP_VERSION_MADE_UNIX);
        write_u16(h + 6, ZIP_VERSION_NEEDED);
        write_u16(h + 8, 0);  // flags
        write_u16(h + 10, 0); // method = STORE
        write_u16(h + 12, ZIP_FIXED_TIME);
        write_u16(h + 14, ZIP_FIXED_DATE);
        write_u32(h + 16, crcs[i]);
        write_u32(h + 20, (uint32_t)e->size);
        write_u32(h + 24, (uint32_t)e->size);
        write_u16(h + 28, nlen);
        write_u16(h + 30, 0); // extra len
        write_u16(h + 32, 0); // comment len
        write_u16(h + 34, 0); // disk start
        write_u16(h + 36, 0); // internal attr
        write_u32(h + 38, ext_attr);
        write_u32(h + 42, offsets[i]);
        memcpy(h + ZIP_CENTRAL_HDR, e->path, nlen);
        pos += ZIP_CENTRAL_HDR + nlen;
    }

    uint8_t *eocd = buf + pos;
    write_u32(eocd + 0, ZIP_EOCD_SIG);
    write_u16(eocd + 4, 0);
    write_u16(eocd + 6, 0);
    write_u16(eocd + 8, (uint16_t)count);
    write_u16(eocd + 10, (uint16_t)count);
    write_u32(eocd + 12, (uint32_t)cd_total);
    write_u32(eocd + 16, cd_offset);
    write_u16(eocd + 20, 0); // comment len

    *out_data = buf;
    *out_size = total;
    return true;
}

bool bb_zip_parse(const uint8_t *data, size_t size, BbZipArchive *out,
                  char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    if (!data || size < ZIP_EOCD_HDR || size > BBPKG_MAX_ARCHIVE_BYTES) {
        snprintf(err, err_cap, "invalid or oversized archive (%zu bytes)", size);
        return false;
    }

    // Strict format: EOCD must sit at the exact end of the file (no trailing data or comment).
    const uint8_t *eocd = data + (size - ZIP_EOCD_HDR);
    if (read_u32(eocd) != ZIP_EOCD_SIG) {
        snprintf(err, err_cap, "missing or trailing-garbage ZIP end-of-central-directory");
        return false;
    }
    uint16_t disk = read_u16(eocd + 4);
    uint16_t cd_disk = read_u16(eocd + 6);
    uint16_t disk_entries = read_u16(eocd + 8);
    uint16_t total_entries = read_u16(eocd + 10);
    uint32_t cd_size = read_u32(eocd + 12);
    uint32_t cd_offset = read_u32(eocd + 16);
    uint16_t comment_len = read_u16(eocd + 20);

    if (disk != 0 || cd_disk != 0 || comment_len != 0 || disk_entries != total_entries) {
        snprintf(err, err_cap, "unsupported multi-disk or commented ZIP archive");
        return false;
    }
    if (total_entries == 0 || total_entries > BBPKG_MAX_ENTRIES) {
        snprintf(err, err_cap, "archive entry count out of range (%u)", total_entries);
        return false;
    }
    if ((uint64_t)cd_offset + (uint64_t)cd_size != (uint64_t)(size - ZIP_EOCD_HDR)) {
        snprintf(err, err_cap, "corrupt ZIP central directory bounds");
        return false;
    }

    BbZipEntry *entries = calloc(total_entries, sizeof *entries);
    if (!entries) {
        snprintf(err, err_cap, "out of memory parsing archive");
        return false;
    }

    size_t cd_pos = cd_offset;
    size_t cd_end = (size_t)cd_offset + (size_t)cd_size;
    size_t unpacked_total = 0;

    for (uint16_t i = 0; i < total_entries; i++) {
        if (cd_pos + ZIP_CENTRAL_HDR > cd_end) {
            snprintf(err, err_cap, "truncated central directory entry");
            goto fail;
        }
        const uint8_t *ch = data + cd_pos;
        if (read_u32(ch) != ZIP_CENTRAL_SIG) {
            snprintf(err, err_cap, "invalid central directory signature");
            goto fail;
        }
        uint16_t flags = read_u16(ch + 8);
        uint16_t method = read_u16(ch + 10);
        uint32_t crc = read_u32(ch + 16);
        uint32_t comp_size = read_u32(ch + 20);
        uint32_t uncomp_size = read_u32(ch + 24);
        uint16_t name_len = read_u16(ch + 28);
        uint16_t extra_len = read_u16(ch + 30);
        uint16_t cmt_len = read_u16(ch + 32);
        uint16_t entry_disk = read_u16(ch + 34);
        uint32_t ext_attr = read_u32(ch + 38);
        uint32_t local_off = read_u32(ch + 42);

        if (flags != 0 || method != 0 || entry_disk != 0 || extra_len != 0 || cmt_len != 0) {
            snprintf(err, err_cap, "unsupported ZIP entry flags, compression, or metadata");
            goto fail;
        }
        if (comp_size != uncomp_size || uncomp_size > BBPKG_MAX_ENTRY_BYTES) {
            snprintf(err, err_cap, "invalid or oversized ZIP entry");
            goto fail;
        }
        if (comp_size == 0xffffffffu || local_off == 0xffffffffu) {
            snprintf(err, err_cap, "ZIP64 archives are not supported");
            goto fail;
        }
        if (name_len == 0 || name_len > BBPKG_MAX_PATH_LEN ||
            cd_pos + ZIP_CENTRAL_HDR + name_len > cd_end) {
            snprintf(err, err_cap, "invalid ZIP entry filename length");
            goto fail;
        }

        // Reject Unix symlinks, FIFOs, devices, and directories.
        uint32_t unix_mode = (ext_attr >> 16) & 0xffffu;
        uint32_t file_type = unix_mode & 0170000u;
        if (file_type != 0 && file_type != 0100000u) {
            snprintf(err, err_cap, "archive contains non-regular file entry");
            goto fail;
        }

        char *path = malloc((size_t)name_len + 1);
        if (!path) {
            snprintf(err, err_cap, "out of memory");
            goto fail;
        }
        memcpy(path, ch + ZIP_CENTRAL_HDR, name_len);
        path[name_len] = '\0';
        if (memchr(path, '\0', name_len) != NULL || !bb_zip_valid_entry_path(path)) {
            snprintf(err, err_cap, "invalid archive entry path '%s'", path);
            free(path);
            goto fail;
        }
        for (uint16_t j = 0; j < i; j++) {
            if (strcmp(entries[j].path, path) == 0) {
                snprintf(err, err_cap, "duplicate archive entry '%s'", path);
                free(path);
                goto fail;
            }
        }

        // Verify matching local file header.
        if ((uint64_t)local_off + ZIP_LOCAL_HDR + name_len + uncomp_size > cd_offset) {
            snprintf(err, err_cap, "local header out of bounds for '%s'", path);
            free(path);
            goto fail;
        }
        const uint8_t *lh = data + local_off;
        if (read_u32(lh) != ZIP_LOCAL_SIG ||
            read_u16(lh + 6) != 0 ||
            read_u16(lh + 8) != 0 ||
            read_u32(lh + 14) != crc ||
            read_u32(lh + 18) != comp_size ||
            read_u32(lh + 22) != uncomp_size ||
            read_u16(lh + 26) != name_len ||
            read_u16(lh + 28) != 0 ||
            memcmp(lh + ZIP_LOCAL_HDR, path, name_len) != 0) {
            snprintf(err, err_cap, "local/central header mismatch for '%s'", path);
            free(path);
            goto fail;
        }

        const uint8_t *payload = lh + ZIP_LOCAL_HDR + name_len;
        if (bb_crc32(payload, uncomp_size) != crc) {
            snprintf(err, err_cap, "CRC-32 mismatch for '%s'", path);
            free(path);
            goto fail;
        }

        unpacked_total += uncomp_size;
        if (unpacked_total > BBPKG_MAX_ARCHIVE_BYTES) {
            snprintf(err, err_cap, "archive exceeds unpacked size limit");
            free(path);
            goto fail;
        }

        uint32_t perm = unix_mode & 0777u;
        entries[i].path = path;
        entries[i].data = payload;
        entries[i].size = uncomp_size;
        entries[i].mode = (perm & 0111u) ? 0755u : 0644u;
        out->count = i + 1;
        out->entries = entries;

        cd_pos += ZIP_CENTRAL_HDR + name_len;
    }

    if (cd_pos != cd_end) {
        snprintf(err, err_cap, "trailing bytes in central directory");
        goto fail;
    }

    return true;

fail:
    out->entries = entries;
    bb_zip_free(out);
    return false;
}

void bb_zip_free(BbZipArchive *archive) {
    if (!archive) return;
    for (size_t i = 0; i < archive->count; i++) free(archive->entries[i].path);
    free(archive->entries);
    archive->entries = NULL;
    archive->count = 0;
}
