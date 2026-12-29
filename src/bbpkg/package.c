#define _XOPEN_SOURCE 700
#include "bbpkg/package.h"
#include "bbpkg/fetch.h"
#include "bbpkg/project.h"
#include "bbpkg/sha256.h"
#include "bbpkg/zip.h"
#include "core/version.h"
#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <iconv.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    MAX_MODULE_FILES = 8,
    TARGET_MASK_X86_64 = 1u,
    TARGET_MASK_ARM64 = 2u,
};

typedef struct {
    char name[128];
    char version[32];
    char interface_path[256];
    char source_path[256];
    char linux_x86_64[256];
    char linux_arm64[256];
    unsigned abi_minor;
    int native_fn_count;
    bool has_source;
    bool has_native;
} ModuleMeta;

typedef struct {
    char rel[256];
    uint8_t *data;
    size_t size;
    uint32_t mode;
} PkgFile;

typedef struct {
    ModuleMeta meta;
    PkgFile files[MAX_MODULE_FILES];
    size_t file_count;
    char tree_sha256[65];
} LoadedPkg;

static void free_loaded_pkg(LoadedPkg *pkg) {
    if (!pkg) return;
    for (size_t i = 0; i < pkg->file_count; i++) free(pkg->files[i].data);
    memset(pkg, 0, sizeof *pkg);
}

static bool valid_utf8_bytes(const char *text, size_t len) {
    if (memchr(text, '\0', len) != NULL) return false;
    iconv_t dec = iconv_open("UTF-32LE", "UTF-8");
    if (dec == (iconv_t)-1) return false;
    char *in = (char *)text;
    size_t left = len;
    while (left > 0) {
        char chunk[1024], *out = chunk;
        size_t space = sizeof chunk;
        if (iconv(dec, &in, &left, &out, &space) == (size_t)-1 && errno != E2BIG) {
            iconv_close(dec);
            return false;
        }
    }
    iconv_close(dec);
    return true;
}

static char *trim_line(char *p) {
    while (*p == ' ' || *p == '\t') p++;
    size_t n = strlen(p);
    while (n && (p[n - 1] == ' ' || p[n - 1] == '\t' || p[n - 1] == '\r')) p[--n] = '\0';
    return p;
}

static bool unquote_ascii(char *v, char *dest, size_t cap) {
    size_t n = strlen(v);
    if (n < 3 || v[0] != '"' || v[n - 1] != '"' || n - 2 >= cap) return false;
    for (size_t i = 1; i < n - 1; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c < 32 || c > 126 || c == '"' || c == '\\') return false;
    }
    memcpy(dest, v + 1, n - 2);
    dest[n - 2] = '\0';
    return true;
}

static bool valid_module_rel_with_suffix(const char *s, const char *suffix) {
    if (!bb_valid_rel_path(s, false)) return false;
    size_t n = strlen(s), k = strlen(suffix);
    return n > k && strcmp(s + n - k, suffix) == 0;
}

static bool parse_module_manifest(const uint8_t *raw, size_t len, ModuleMeta *out,
                                  char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    if (!raw || len == 0 || len > 65536 || !valid_utf8_bytes((const char *)raw, len)) {
        snprintf(err, err_cap, "invalid or oversized bluebird.toml");
        return false;
    }
    char *copy = malloc(len + 1);
    if (!copy) { snprintf(err, err_cap, "out of memory"); return false; }
    memcpy(copy, raw, len);
    copy[len] = '\0';

    int table = 0, seen = 0, format = 0, abi = 0, targets = 0;
    char *line = copy;
    while (line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char *p = trim_line(line);
        line = nl ? nl + 1 : NULL;
        if (!*p || *p == '#') continue;

        if (*p == '[') {
            table = !strcmp(p, "[module]") ? 1 :
                    !strcmp(p, "[native]") ? 2 :
                    !strcmp(p, "[native.targets]") ? 4 : 0;
            if (!table || (seen & table)) {
                snprintf(err, err_cap, "bluebird.toml: unknown or repeated table '%s'", p);
                goto fail;
            }
            seen |= table;
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) { snprintf(err, err_cap, "bluebird.toml: expected assignment"); goto fail; }
        *eq++ = '\0';
        char *k = trim_line(p);
        char *v = trim_line(eq);

        if (table == 0 && !strcmp(k, "format") && !strcmp(v, "1") && !format) {
            format = 1;
        } else if (table == 1 && !strcmp(k, "name") && !out->name[0]) {
            if (!unquote_ascii(v, out->name, sizeof out->name) || !bb_valid_ident(out->name)) {
                snprintf(err, err_cap, "bluebird.toml: invalid module name");
                goto fail;
            }
        } else if (table == 1 && !strcmp(k, "version") && !out->version[0]) {
            if (!unquote_ascii(v, out->version, sizeof out->version) || !valid_version(out->version)) {
                snprintf(err, err_cap, "bluebird.toml: invalid module version");
                goto fail;
            }
        } else if (table == 1 && !strcmp(k, "interface") && !out->interface_path[0]) {
            if (!unquote_ascii(v, out->interface_path, sizeof out->interface_path) ||
                !valid_module_rel_with_suffix(out->interface_path, ".bbi")) {
                snprintf(err, err_cap, "bluebird.toml: invalid interface path");
                goto fail;
            }
        } else if (table == 1 && !strcmp(k, "source") && !out->has_source) {
            if (!unquote_ascii(v, out->source_path, sizeof out->source_path) ||
                !valid_module_rel_with_suffix(out->source_path, ".bb")) {
                snprintf(err, err_cap, "bluebird.toml: invalid source path");
                goto fail;
            }
            out->has_source = true;
        } else if (table == 2 && !strcmp(k, "abi") && !abi) {
            char actual[16];
            if (!unquote_ascii(v, actual, sizeof actual)) {
                snprintf(err, err_cap, "bluebird.toml: invalid ABI value");
                goto fail;
            }
            if (!strcmp(actual, "0.1")) out->abi_minor = 1;
            else if (!strcmp(actual, "0.2")) out->abi_minor = 2;
            else if (!strcmp(actual, "0.3")) out->abi_minor = 3;
            else {
                snprintf(err, err_cap, "bluebird.toml: unsupported ABI '%s'", actual);
                goto fail;
            }
            abi = 1;
        } else if (table == 2 && !strcmp(k, "functions") && !out->native_fn_count) {
            size_t vn = strlen(v);
            if (vn < 4 || v[0] != '[' || v[vn - 1] != ']') {
                snprintf(err, err_cap, "bluebird.toml: invalid native functions list");
                goto fail;
            }
            v[vn - 1] = '\0';
            char *item = v + 1;
            char seen_names[128][128];
            for (;;) {
                char *comma = strchr(item, ',');
                if (comma) *comma = '\0';
                char fn_name[128];
                if (!unquote_ascii(trim_line(item), fn_name, sizeof fn_name) ||
                    !bb_valid_ident(fn_name)) {
                    snprintf(err, err_cap, "bluebird.toml: invalid native function name");
                    goto fail;
                }
                if (out->native_fn_count >= 128) {
                    snprintf(err, err_cap, "bluebird.toml: too many native functions");
                    goto fail;
                }
                for (int j = 0; j < out->native_fn_count; j++) {
                    if (strcmp(seen_names[j], fn_name) == 0) {
                        snprintf(err, err_cap, "bluebird.toml: duplicate native function '%s'", fn_name);
                        goto fail;
                    }
                }
                strcpy(seen_names[out->native_fn_count++], fn_name);
                if (!comma) break;
                item = comma + 1;
            }
        } else if (table == 4) {
            int bit = !strcmp(k, "linux-arm64") ? 1 : !strcmp(k, "linux-x86_64") ? 2 : 0;
            if (!bit || (targets & bit)) {
                snprintf(err, err_cap, "bluebird.toml: invalid native target '%s'", k);
                goto fail;
            }
            targets |= bit;
            char *dest = bit == 1 ? out->linux_arm64 : out->linux_x86_64;
            if (!unquote_ascii(v, dest, 256) || !valid_module_rel_with_suffix(dest, ".so")) {
                snprintf(err, err_cap, "bluebird.toml: invalid native target path for '%s'", k);
                goto fail;
            }
        } else {
            snprintf(err, err_cap, "bluebird.toml: invalid or repeated field '%s'", k);
            goto fail;
        }
    }

    if (!format || !out->name[0] || !out->version[0] || !out->interface_path[0] ||
        !(seen == 1 ? out->has_source : (seen == 7 && targets && abi && out->native_fn_count > 0))) {
        snprintf(err, err_cap, "bluebird.toml: incomplete or invalid module manifest");
        goto fail;
    }
    out->has_native = (seen == 7);
    free(copy);
    return true;

fail:
    free(copy);
    return false;
}

static bool validate_elf_target(const uint8_t *data, size_t size, unsigned mask) {
    if (size < sizeof(Elf64_Ehdr)) return false;
    Elf64_Ehdr h;
    memcpy(&h, data, sizeof h);
    if (memcmp(h.e_ident, ELFMAG, SELFMAG) != 0 ||
        h.e_ident[EI_CLASS] != ELFCLASS64 ||
        h.e_ident[EI_DATA] != ELFDATA2LSB ||
        h.e_type != ET_DYN)
        return false;
    if ((mask & TARGET_MASK_X86_64) && h.e_machine == EM_X86_64) return true;
    if ((mask & TARGET_MASK_ARM64) && h.e_machine == EM_AARCH64) return true;
    return false;
}

static int compare_pkg_file(const void *a, const void *b) {
    return strcmp(((const PkgFile *)a)->rel, ((const PkgFile *)b)->rel);
}

static void compute_tree_sha256(LoadedPkg *pkg) {
    qsort(pkg->files, pkg->file_count, sizeof pkg->files[0], compare_pkg_file);
    BbSha256 ctx;
    bb_sha256_init(&ctx);
    for (size_t i = 0; i < pkg->file_count; i++) {
        const PkgFile *f = &pkg->files[i];
        bb_sha256_update(&ctx, f->rel, strlen(f->rel) + 1);
        char size_str[32];
        int sn = snprintf(size_str, sizeof size_str, "%zu", f->size);
        bb_sha256_update(&ctx, size_str, (size_t)sn + 1);
        if (f->size > 0) bb_sha256_update(&ctx, f->data, f->size);
    }
    uint8_t digest[32];
    bb_sha256_final(&ctx, digest);
    bb_sha256_hex(digest, pkg->tree_sha256);
}

static bool path_inside(const char *root, const char *candidate) {
    size_t n = strlen(root);
    return strncmp(root, candidate, n) == 0 && candidate[n] == '/';
}

static bool read_regular_file(const char *path, size_t max_bytes,
                              uint8_t **out_data, size_t *out_size,
                              char *err, size_t err_cap) {
    *out_data = NULL;
    *out_size = 0;
    struct stat st;
    if (lstat(path, &st) != 0) {
        snprintf(err, err_cap, "cannot access '%s': %s", path, strerror(errno));
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        snprintf(err, err_cap, "'%s' is not a regular file", path);
        return false;
    }
    if ((uint64_t)st.st_size > max_bytes) {
        snprintf(err, err_cap, "'%s' exceeds size limit", path);
        return false;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        snprintf(err, err_cap, "cannot open '%s': %s", path, strerror(errno));
        return false;
    }
    size_t sz = (size_t)st.st_size;
    uint8_t *buf = malloc(sz + 1);
    if (!buf) { fclose(fp); snprintf(err, err_cap, "out of memory"); return false; }
    size_t got = sz > 0 ? fread(buf, 1, sz, fp) : 0;
    int bad = ferror(fp);
    fclose(fp);
    if (bad || got != sz) {
        free(buf);
        snprintf(err, err_cap, "failed reading '%s'", path);
        return false;
    }
    buf[sz] = 0;
    *out_data = buf;
    *out_size = sz;
    return true;
}

static bool read_confined_file(const char *dir_real, const char *rel, size_t max_bytes,
                               uint8_t **out_data, size_t *out_size,
                               char *err, size_t err_cap) {
    char joined[PATH_MAX], resolved[PATH_MAX];
    int n = snprintf(joined, sizeof joined, "%s/%s", dir_real, rel);
    if (n <= 0 || (size_t)n >= sizeof joined) {
        snprintf(err, err_cap, "path too long: '%s'", rel);
        return false;
    }
    if (!realpath(joined, resolved) || !path_inside(dir_real, resolved)) {
        snprintf(err, err_cap, "file '%s' missing or resolves outside module directory", rel);
        return false;
    }
    return read_regular_file(resolved, max_bytes, out_data, out_size, err, err_cap);
}

static bool add_declared_rel(char list[MAX_MODULE_FILES][256], uint32_t modes[MAX_MODULE_FILES],
                             unsigned masks[MAX_MODULE_FILES], size_t *count,
                             const char *rel, uint32_t mode, unsigned mask) {
    for (size_t i = 0; i < *count; i++) {
        if (strcmp(list[i], rel) == 0) {
            if (masks[i] != 0 && mask != 0) {
                masks[i] |= mask;
                return true;
            }
            return false;
        }
    }
    if (*count >= MAX_MODULE_FILES) return false;
    strcpy(list[*count], rel);
    modes[*count] = mode;
    masks[*count] = mask;
    (*count)++;
    return true;
}

static bool collect_declared_spec(const ModuleMeta *meta,
                                  char list[MAX_MODULE_FILES][256],
                                  uint32_t modes[MAX_MODULE_FILES],
                                  unsigned masks[MAX_MODULE_FILES],
                                  size_t *count, char *err, size_t err_cap) {
    *count = 0;
    if (!add_declared_rel(list, modes, masks, count, "bluebird.toml", 0644, 0) ||
        !add_declared_rel(list, modes, masks, count, meta->interface_path, 0644, 0) ||
        (meta->has_source && !add_declared_rel(list, modes, masks, count, meta->source_path, 0644, 0)) ||
        (meta->linux_x86_64[0] && !add_declared_rel(list, modes, masks, count, meta->linux_x86_64, 0755, TARGET_MASK_X86_64)) ||
        (meta->linux_arm64[0] && !add_declared_rel(list, modes, masks, count, meta->linux_arm64, 0755, TARGET_MASK_ARM64))) {
        snprintf(err, err_cap, "module '%s' declares conflicting file paths", meta->name);
        return false;
    }
    return true;
}

static void format_native_targets(char rels[MAX_MODULE_FILES][256],
                                  const unsigned masks[MAX_MODULE_FILES], size_t count,
                                  char *out, size_t cap) {
    size_t used = 0;
    out[0] = '\0';
    for (size_t i = 0; i < count; i++) {
        if (masks[i] == 0) continue;
        int w = snprintf(out + used, cap - used, "%s%s", used ? ", " : "", rels[i]);
        if (w < 0 || (size_t)w >= cap - used) break;
        used += (size_t)w;
    }
}

static bool load_pkg_from_dir(const char *dir_path, const char *expected_name,
                              LoadedPkg *out, char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    char dir_real[PATH_MAX];
    if (!realpath(dir_path, dir_real)) {
        snprintf(err, err_cap, "cannot resolve module directory '%s': %s", dir_path, strerror(errno));
        return false;
    }
    struct stat st;
    if (stat(dir_real, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, err_cap, "'%s' is not a directory", dir_path);
        return false;
    }
    const char *base = strrchr(dir_real, '/');
    base = base ? base + 1 : dir_real;

    uint8_t *mdata = NULL;
    size_t msize = 0;
    if (!read_confined_file(dir_real, "bluebird.toml", 65536, &mdata, &msize, err, err_cap))
        return false;
    bool ok = parse_module_manifest(mdata, msize, &out->meta, err, err_cap);
    free(mdata);
    if (!ok) return false;

    if (expected_name && strcmp(out->meta.name, expected_name) != 0) {
        snprintf(err, err_cap, "module name mismatch: expected '%s', found '%s'",
                 expected_name, out->meta.name);
        return false;
    }
    if (!expected_name && strcmp(out->meta.name, base) != 0) {
        snprintf(err, err_cap, "module name '%s' must match directory name '%s'",
                 out->meta.name, base);
        return false;
    }

    char rels[MAX_MODULE_FILES][256];
    uint32_t modes[MAX_MODULE_FILES];
    unsigned masks[MAX_MODULE_FILES];
    size_t count = 0;
    if (!collect_declared_spec(&out->meta, rels, modes, masks, &count, err, err_cap))
        return false;

    size_t native_found = 0;
    for (size_t i = 0; i < count; i++) {
        if (masks[i] != 0) {
            char probe[PATH_MAX];
            if (snprintf(probe, sizeof probe, "%s/%s", dir_real, rels[i]) >= (int)sizeof probe) {
                free_loaded_pkg(out);
                snprintf(err, err_cap, "path too long: '%s'", rels[i]);
                return false;
            }
            struct stat pst;
            if (lstat(probe, &pst) != 0 && errno == ENOENT) continue;
        }
        uint8_t *fdata = NULL;
        size_t fsize = 0;
        if (!read_confined_file(dir_real, rels[i], BBPKG_MAX_ENTRY_BYTES,
                                &fdata, &fsize, err, err_cap)) {
            free_loaded_pkg(out);
            return false;
        }
        if (masks[i] != 0) {
            if (!validate_elf_target(fdata, fsize, masks[i])) {
                free(fdata);
                free_loaded_pkg(out);
                snprintf(err, err_cap, "invalid ELF64 shared library for target in '%s'", rels[i]);
                return false;
            }
            native_found++;
        }
        strcpy(out->files[out->file_count].rel, rels[i]);
        out->files[out->file_count].data = fdata;
        out->files[out->file_count].size = fsize;
        out->files[out->file_count].mode = modes[i];
        out->file_count++;
    }
    if (out->meta.has_native && native_found == 0) {
        char checked[512];
        format_native_targets(rels, masks, count, checked, sizeof checked);
        snprintf(err, err_cap, "module '%s' has no built native library for any declared target (checked: %s)",
                 out->meta.name, checked);
        free_loaded_pkg(out);
        return false;
    }
    compute_tree_sha256(out);
    return true;
}

static bool load_pkg_from_archive_bytes(const uint8_t *bytes, size_t size,
                                        const char *expected_name, LoadedPkg *out,
                                        char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    BbZipArchive arc = {0};
    if (!bb_zip_parse(bytes, size, &arc, err, err_cap)) return false;

    // Determine common top-level directory prefix "<name>/".
    const char *slash = strchr(arc.entries[0].path, '/');
    if (!slash) {
        snprintf(err, err_cap, "archive entries must live inside '<module>/'");
        bb_zip_free(&arc);
        return false;
    }
    size_t prefix_len = (size_t)(slash - arc.entries[0].path);
    if (prefix_len == 0 || prefix_len >= 128) {
        snprintf(err, err_cap, "invalid archive root directory");
        bb_zip_free(&arc);
        return false;
    }
    char root_name[128];
    memcpy(root_name, arc.entries[0].path, prefix_len);
    root_name[prefix_len] = '\0';
    if (!bb_valid_ident(root_name)) {
        snprintf(err, err_cap, "invalid archive module directory '%s'", root_name);
        bb_zip_free(&arc);
        return false;
    }
    if (expected_name && strcmp(root_name, expected_name) != 0) {
        snprintf(err, err_cap, "archive module '%s' does not match expected '%s'",
                 root_name, expected_name);
        bb_zip_free(&arc);
        return false;
    }

    const BbZipEntry *manifest_entry = NULL;
    for (size_t i = 0; i < arc.count; i++) {
        if (strncmp(arc.entries[i].path, root_name, prefix_len) != 0 ||
            arc.entries[i].path[prefix_len] != '/') {
            snprintf(err, err_cap, "archive entry '%s' escapes module root '%s/'",
                     arc.entries[i].path, root_name);
            bb_zip_free(&arc);
            return false;
        }
        if (strcmp(arc.entries[i].path + prefix_len + 1, "bluebird.toml") == 0)
            manifest_entry = &arc.entries[i];
    }
    if (!manifest_entry) {
        snprintf(err, err_cap, "archive missing '%s/bluebird.toml'", root_name);
        bb_zip_free(&arc);
        return false;
    }

    if (!parse_module_manifest(manifest_entry->data, manifest_entry->size, &out->meta, err, err_cap)) {
        bb_zip_free(&arc);
        return false;
    }
    if (strcmp(out->meta.name, root_name) != 0) {
        snprintf(err, err_cap, "manifest name '%s' does not match archive directory '%s'",
                 out->meta.name, root_name);
        bb_zip_free(&arc);
        return false;
    }

    char rels[MAX_MODULE_FILES][256];
    uint32_t modes[MAX_MODULE_FILES];
    unsigned masks[MAX_MODULE_FILES];
    size_t declared_count = 0;
    if (!collect_declared_spec(&out->meta, rels, modes, masks, &declared_count, err, err_cap)) {
        bb_zip_free(&arc);
        return false;
    }

    // Reject any archive entry not declared by bluebird.toml.
    for (size_t j = 0; j < arc.count; j++) {
        const char *entry_rel = arc.entries[j].path + prefix_len + 1;
        bool known = false;
        for (size_t i = 0; i < declared_count; i++) {
            if (strcmp(entry_rel, rels[i]) == 0) { known = true; break; }
        }
        if (!known) {
            snprintf(err, err_cap, "archive contains undeclared file '%s'", entry_rel);
            bb_zip_free(&arc);
            return false;
        }
    }

    size_t native_found = 0;
    for (size_t i = 0; i < declared_count; i++) {
        const BbZipEntry *found = NULL;
        for (size_t j = 0; j < arc.count; j++) {
            if (strcmp(arc.entries[j].path + prefix_len + 1, rels[i]) == 0) {
                found = &arc.entries[j];
                break;
            }
        }
        if (!found) {
            if (masks[i] != 0) continue;
            snprintf(err, err_cap, "archive missing declared file '%s'", rels[i]);
            bb_zip_free(&arc);
            free_loaded_pkg(out);
            return false;
        }
        if (masks[i] != 0) {
            if (!validate_elf_target(found->data, found->size, masks[i])) {
                snprintf(err, err_cap, "invalid ELF64 shared library for target in '%s'", rels[i]);
                bb_zip_free(&arc);
                free_loaded_pkg(out);
                return false;
            }
            native_found++;
        }
        uint8_t *copy = malloc(found->size + 1);
        if (!copy) {
            snprintf(err, err_cap, "out of memory");
            bb_zip_free(&arc);
            free_loaded_pkg(out);
            return false;
        }
        if (found->size > 0) memcpy(copy, found->data, found->size);
        copy[found->size] = 0;
        strcpy(out->files[out->file_count].rel, rels[i]);
        out->files[out->file_count].data = copy;
        out->files[out->file_count].size = found->size;
        out->files[out->file_count].mode = modes[i];
        out->file_count++;
    }

    bb_zip_free(&arc);
    if (out->meta.has_native && native_found == 0) {
        char expected[512];
        format_native_targets(rels, masks, declared_count, expected, sizeof expected);
        snprintf(err, err_cap, "archive for '%s' contains no native library for any declared target (expected: %s)",
                 out->meta.name, expected);
        free_loaded_pkg(out);
        return false;
    }
    compute_tree_sha256(out);
    return true;
}

static bool write_file_atomic(const char *path, const void *data, size_t size,
                              mode_t mode, char *err, size_t err_cap) {
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n <= 0 || (size_t)n >= sizeof tmp) {
        snprintf(err, err_cap, "output path too long");
        return false;
    }
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, mode);
    if (fd < 0) {
        snprintf(err, err_cap, "cannot create '%s': %s", tmp, strerror(errno));
        return false;
    }
    const uint8_t *p = data;
    size_t left = size;
    while (left > 0) {
        ssize_t w = write(fd, p, left);
        if (w < 0) {
            if (errno == EINTR) continue;
            snprintf(err, err_cap, "write failed for '%s': %s", tmp, strerror(errno));
            close(fd);
            unlink(tmp);
            return false;
        }
        p += w;
        left -= (size_t)w;
    }
    if (fchmod(fd, mode) != 0 || close(fd) != 0) {
        snprintf(err, err_cap, "failed closing '%s': %s", tmp, strerror(errno));
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        snprintf(err, err_cap, "failed replacing '%s': %s", path, strerror(errno));
        unlink(tmp);
        return false;
    }
    return true;
}

static bool mkdir_p_confined(const char *base_real, const char *rel,
                             char *out_real, size_t out_cap, char *err, size_t err_cap) {
    char cur[PATH_MAX];
    if (strlen(base_real) >= sizeof cur) {
        snprintf(err, err_cap, "path too long");
        return false;
    }
    strcpy(cur, base_real);
    const char *p = rel;
    while (*p) {
        const char *slash = strchr(p, '/');
        size_t slen = slash ? (size_t)(slash - p) : strlen(p);
        size_t clen = strlen(cur);
        if (clen + 1 + slen >= sizeof cur) {
            snprintf(err, err_cap, "path too long");
            return false;
        }
        cur[clen] = '/';
        memcpy(cur + clen + 1, p, slen);
        cur[clen + 1 + slen] = '\0';
        struct stat st;
        if (lstat(cur, &st) != 0) {
            if (mkdir(cur, 0755) != 0 && errno != EEXIST) {
                snprintf(err, err_cap, "cannot create directory '%s': %s", cur, strerror(errno));
                return false;
            }
        } else if (!S_ISDIR(st.st_mode)) {
            snprintf(err, err_cap, "'%s' is not a directory", cur);
            return false;
        }
        p = slash ? slash + 1 : p + slen;
    }
    char resolved[PATH_MAX];
    if (!realpath(cur, resolved) || !path_inside(base_real, resolved)) {
        snprintf(err, err_cap, "directory '%s' escapes project root", rel);
        return false;
    }
    if (strlen(resolved) >= out_cap) {
        snprintf(err, err_cap, "resolved path too long");
        return false;
    }
    strcpy(out_real, resolved);
    return true;
}

static bool rm_rf(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return errno == ENOENT;
    if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;
    DIR *d = opendir(path);
    if (!d) return false;
    struct dirent *ent;
    bool ok = true;
    while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char child[PATH_MAX];
        int n = snprintf(child, sizeof child, "%s/%s", path, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof child || !rm_rf(child)) ok = false;
    }
    closedir(d);
    return rmdir(path) == 0 && ok;
}

static bool materialize_pkg(const char *module_root_real, const LoadedPkg *pkg,
                            char *err, size_t err_cap) {
    char stage[PATH_MAX], dest[PATH_MAX], backup[PATH_MAX];
    long pid = (long)getpid();
    if (snprintf(stage, sizeof stage, "%s/.stage.%s.%ld", module_root_real, pkg->meta.name, pid) >= (int)sizeof stage ||
        snprintf(dest, sizeof dest, "%s/%s", module_root_real, pkg->meta.name) >= (int)sizeof dest ||
        snprintf(backup, sizeof backup, "%s/.old.%s.%ld", module_root_real, pkg->meta.name, pid) >= (int)sizeof backup) {
        snprintf(err, err_cap, "module path too long");
        return false;
    }
    rm_rf(stage);
    rm_rf(backup);
    if (mkdir(stage, 0755) != 0) {
        snprintf(err, err_cap, "cannot create staging directory '%s': %s", stage, strerror(errno));
        return false;
    }
    for (size_t i = 0; i < pkg->file_count; i++) {
        const PkgFile *f = &pkg->files[i];
        const char *slash = strrchr(f->rel, '/');
        if (slash) {
            char sub[256];
            size_t slen = (size_t)(slash - f->rel);
            memcpy(sub, f->rel, slen);
            sub[slen] = '\0';
            char dummy[PATH_MAX];
            if (!mkdir_p_confined(stage, sub, dummy, sizeof dummy, err, err_cap)) {
                rm_rf(stage);
                return false;
            }
        }
        char fpath[PATH_MAX];
        if (snprintf(fpath, sizeof fpath, "%s/%s", stage, f->rel) >= (int)sizeof fpath) {
            snprintf(err, err_cap, "file path too long");
            rm_rf(stage);
            return false;
        }
        if (!write_file_atomic(fpath, f->data, f->size, (mode_t)f->mode, err, err_cap)) {
            rm_rf(stage);
            return false;
        }
    }

    struct stat st;
    bool had_dest = (lstat(dest, &st) == 0);
    if (had_dest && rename(dest, backup) != 0) {
        snprintf(err, err_cap, "cannot replace existing '%s': %s", dest, strerror(errno));
        rm_rf(stage);
        return false;
    }
    if (rename(stage, dest) != 0) {
        snprintf(err, err_cap, "cannot install '%s': %s", dest, strerror(errno));
        if (had_dest) (void)rename(backup, dest);
        rm_rf(stage);
        return false;
    }
    if (had_dest) rm_rf(backup);
    return true;
}

static bool count_tree_files(const char *dir, size_t *count, char *err, size_t err_cap) {
    DIR *d = opendir(dir);
    if (!d) {
        snprintf(err, err_cap, "cannot open directory '%s': %s", dir, strerror(errno));
        return false;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char child[PATH_MAX];
        if (snprintf(child, sizeof child, "%s/%s", dir, ent->d_name) >= (int)sizeof child) {
            closedir(d);
            snprintf(err, err_cap, "path too long during verify");
            return false;
        }
        struct stat st;
        if (lstat(child, &st) != 0) {
            closedir(d);
            snprintf(err, err_cap, "cannot stat '%s'", child);
            return false;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!count_tree_files(child, count, err, err_cap)) { closedir(d); return false; }
        } else if (S_ISREG(st.st_mode)) {
            (*count)++;
        } else {
            closedir(d);
            snprintf(err, err_cap, "unexpected non-regular entry '%s' in installed package", child);
            return false;
        }
    }
    closedir(d);
    return true;
}

static bool load_project_files(const char *dir, char proj_real[PATH_MAX],
                               BbProjectManifest *pm, BbLockfile *lock, bool *has_lock,
                               char *err, size_t err_cap) {
    if (!realpath(dir ? dir : ".", proj_real)) {
        snprintf(err, err_cap, "cannot resolve project directory '%s': %s",
                 dir ? dir : ".", strerror(errno));
        return false;
    }
    char mpath[PATH_MAX], lpath[PATH_MAX];
    if (snprintf(mpath, sizeof mpath, "%s/bbpkg.toml", proj_real) >= (int)sizeof mpath ||
        snprintf(lpath, sizeof lpath, "%s/bbpkg.lock", proj_real) >= (int)sizeof lpath) {
        snprintf(err, err_cap, "project path too long");
        return false;
    }
    uint8_t *mdata = NULL;
    size_t msize = 0;
    if (!read_regular_file(mpath, 65536, &mdata, &msize, err, err_cap)) return false;
    bool ok = bb_project_parse((const char *)mdata, msize, pm, err, err_cap);
    free(mdata);
    if (!ok) return false;

    *has_lock = false;
    memset(lock, 0, sizeof *lock);
    struct stat st;
    if (lstat(lpath, &st) == 0) {
        uint8_t *ldata = NULL;
        size_t lsize = 0;
        if (!read_regular_file(lpath, 65536, &ldata, &lsize, err, err_cap)) {
            bb_project_free(pm);
            return false;
        }
        ok = bb_lock_parse((const char *)ldata, lsize, lock, err, err_cap);
        free(ldata);
        if (!ok) {
            bb_project_free(pm);
            return false;
        }
        *has_lock = true;
    }
    return true;
}

static const BbLockEntry *find_lock_entry(const BbLockfile *lock, const char *name) {
    for (size_t i = 0; i < lock->count; i++) {
        if (strcmp(lock->entries[i].name, name) == 0) return &lock->entries[i];
    }
    return NULL;
}

static bool lock_matches_manifest(const BbProjectManifest *pm, const BbLockfile *lock,
                                  char *err, size_t err_cap) {
    if (strcmp(pm->module_root, lock->module_root) != 0) {
        snprintf(err, err_cap, "bbpkg.lock module_root '%s' does not match bbpkg.toml '%s'",
                 lock->module_root, pm->module_root);
        return false;
    }
    if (pm->dep_count != lock->count) {
        snprintf(err, err_cap, "bbpkg.lock dependency count (%zu) does not match bbpkg.toml (%zu)",
                 lock->count, pm->dep_count);
        return false;
    }
    for (size_t i = 0; i < pm->dep_count; i++) {
        const BbDepSpec *d = &pm->deps[i];
        const BbLockEntry *e = &lock->entries[i];
        if (strcmp(d->name, e->name) != 0 ||
            strcmp(d->version, e->version) != 0 ||
            d->kind != e->kind ||
            strcmp(d->source, e->source) != 0) {
            snprintf(err, err_cap, "bbpkg.lock entry for '%s' is out of sync with bbpkg.toml", d->name);
            return false;
        }
        if (d->has_sha256) {
            const char *pinned = (d->kind == BBPKG_SRC_PATH) ? e->tree_sha256 : e->sha256;
            if (strcmp(d->sha256, pinned) != 0) {
                snprintf(err, err_cap, "bbpkg.lock digest for '%s' conflicts with bbpkg.toml sha256", d->name);
                return false;
            }
        }
    }
    return true;
}

static int fetch_timeout_ms(void) {
    const char *env = getenv("BBPKG_TIMEOUT_MS");
    if (!env || !*env) return 15000;
    char *end = NULL;
    long v = strtol(env, &end, 10);
    if (!end || *end != '\0' || v < 1 || v > 300000) return 15000;
    return (int)v;
}

bool bb_pkg_init(const char *dir, const char *name_opt, char *err, size_t err_cap) {
    char proj_real[PATH_MAX];
    if (!realpath(dir ? dir : ".", proj_real)) {
        snprintf(err, err_cap, "cannot resolve directory '%s': %s", dir ? dir : ".", strerror(errno));
        return false;
    }
    char mpath[PATH_MAX];
    if (snprintf(mpath, sizeof mpath, "%s/bbpkg.toml", proj_real) >= (int)sizeof mpath) {
        snprintf(err, err_cap, "path too long");
        return false;
    }
    struct stat st;
    if (lstat(mpath, &st) == 0) {
        snprintf(err, err_cap, "%s already exists", mpath);
        return false;
    }
    char name[128];
    if (name_opt && *name_opt) {
        if (!bb_valid_ident(name_opt)) {
            snprintf(err, err_cap, "invalid project name '%s'", name_opt);
            return false;
        }
        strcpy(name, name_opt);
    } else {
        const char *base = strrchr(proj_real, '/');
        base = base ? base + 1 : proj_real;
        if (bb_valid_ident(base)) strcpy(name, base);
        else strcpy(name, "app");
    }

    char content[512];
    int n = snprintf(content, sizeof content,
        "format = 1\n\n"
        "[project]\n"
        "name = \"%s\"\n"
        "version = \"0.1.0\"\n"
        "module_root = \".bbpkg/modules\"\n",
        name);
    if (n <= 0 || (size_t)n >= sizeof content) {
        snprintf(err, err_cap, "failed formatting starter manifest");
        return false;
    }
    return write_file_atomic(mpath, content, (size_t)n, 0644, err, err_cap);
}

bool bb_pkg_pack(const char *module_dir, const char *out_path_opt, char *err, size_t err_cap) {
    LoadedPkg pkg;
    if (!load_pkg_from_dir(module_dir, NULL, &pkg, err, err_cap)) return false;

    BbZipEntry entries[MAX_MODULE_FILES];
    char full_paths[MAX_MODULE_FILES][384];
    for (size_t i = 0; i < pkg.file_count; i++) {
        if (snprintf(full_paths[i], sizeof full_paths[i], "%s/%s",
                     pkg.meta.name, pkg.files[i].rel) >= (int)sizeof full_paths[i]) {
            free_loaded_pkg(&pkg);
            snprintf(err, err_cap, "archive entry path too long");
            return false;
        }
        entries[i].path = full_paths[i];
        entries[i].data = pkg.files[i].data;
        entries[i].size = pkg.files[i].size;
        entries[i].mode = pkg.files[i].mode;
    }

    uint8_t *zip_bytes = NULL;
    size_t zip_size = 0;
    if (!bb_zip_pack(entries, pkg.file_count, &zip_bytes, &zip_size, err, err_cap)) {
        free_loaded_pkg(&pkg);
        return false;
    }

    char default_out[256];
    const char *dest = out_path_opt;
    if (!dest) {
        snprintf(default_out, sizeof default_out, "%s-%s.bbpkg", pkg.meta.name, pkg.meta.version);
        dest = default_out;
    }
    bool ok = write_file_atomic(dest, zip_bytes, zip_size, 0644, err, err_cap);
    free(zip_bytes);
    free_loaded_pkg(&pkg);
    return ok;
}

bool bb_pkg_inspect(const char *archive_path, FILE *out, char *err, size_t err_cap) {
    uint8_t *bytes = NULL;
    size_t size = 0;
    if (!read_regular_file(archive_path, BBPKG_MAX_ARCHIVE_BYTES, &bytes, &size, err, err_cap))
        return false;

    char archive_sha[65];
    bb_sha256_bytes_hex(bytes, size, archive_sha);

    LoadedPkg pkg;
    bool ok = load_pkg_from_archive_bytes(bytes, size, NULL, &pkg, err, err_cap);
    free(bytes);
    if (!ok) return false;

    fprintf(out, "module: %s %s\n", pkg.meta.name, pkg.meta.version);
    fprintf(out, "sha256: %s\n", archive_sha);
    fprintf(out, "tree_sha256: %s\n", pkg.tree_sha256);
    fprintf(out, "native: %s\n", pkg.meta.has_native ? "yes" : "no");
    fprintf(out, "files:\n");
    for (size_t i = 0; i < pkg.file_count; i++) {
        fprintf(out, "  %s/%s (%zu bytes, %04o)\n",
                pkg.meta.name, pkg.files[i].rel, pkg.files[i].size, pkg.files[i].mode);
    }
    free_loaded_pkg(&pkg);
    return true;
}

typedef struct {
    const char *name;
    const LoadedPkg *pkg;
    const char *archive_sha;
    bool has_archive_sha;
} PreloadedPkg;

static bool install_internal(const char *dir, bool frozen, bool offline, bool force_update,
                             const PreloadedPkg *preloaded, char *err, size_t err_cap) {
    char proj_real[PATH_MAX];
    BbProjectManifest pm = {0};
    BbLockfile existing_lock = {0};
    bool has_lock = false;
    if (!load_project_files(dir, proj_real, &pm, &existing_lock, &has_lock, err, err_cap))
        return false;

    if (frozen) {
        if (!has_lock) {
            snprintf(err, err_cap, "--frozen requires an existing bbpkg.lock");
            bb_project_free(&pm);
            return false;
        }
        if (!lock_matches_manifest(&pm, &existing_lock, err, err_cap)) {
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
    }

    char mod_root_real[PATH_MAX];
    if (!mkdir_p_confined(proj_real, pm.module_root, mod_root_real, sizeof mod_root_real, err, err_cap)) {
        bb_project_free(&pm);
        bb_lock_free(&existing_lock);
        return false;
    }

    BbLockfile next_lock = {0};
    strcpy(next_lock.module_root, pm.module_root);
    if (pm.dep_count > 0) {
        next_lock.entries = calloc(pm.dep_count, sizeof *next_lock.entries);
        if (!next_lock.entries) {
            snprintf(err, err_cap, "out of memory");
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
        next_lock.count = pm.dep_count;
    }

    LoadedPkg *resolved = pm.dep_count ? calloc(pm.dep_count, sizeof *resolved) : NULL;
    bool *skip_materialize = pm.dep_count ? calloc(pm.dep_count, sizeof *skip_materialize) : NULL;
    if (pm.dep_count && (!resolved || !skip_materialize)) {
        snprintf(err, err_cap, "out of memory");
        goto fail;
    }

    for (size_t i = 0; i < pm.dep_count; i++) {
        const BbDepSpec *d = &pm.deps[i];
        BbLockEntry *le = &next_lock.entries[i];
        strcpy(le->name, d->name);
        strcpy(le->version, d->version);
        le->kind = d->kind;
        strcpy(le->source, d->source);

        const BbLockEntry *prev = (!force_update && has_lock) ? find_lock_entry(&existing_lock, d->name) : NULL;
        bool use_prev_digest = prev &&
                               strcmp(prev->version, d->version) == 0 &&
                               prev->kind == d->kind &&
                               strcmp(prev->source, d->source) == 0;

        if (preloaded && strcmp(preloaded->name, d->name) == 0) {
            // Reuse already-fetched and validated package without a second read/fetch.
            resolved[i].meta = preloaded->pkg->meta;
            resolved[i].file_count = preloaded->pkg->file_count;
            strcpy(resolved[i].tree_sha256, preloaded->pkg->tree_sha256);
            for (size_t f = 0; f < preloaded->pkg->file_count; f++) {
                resolved[i].files[f] = preloaded->pkg->files[f];
                resolved[i].files[f].data = malloc(preloaded->pkg->files[f].size + 1);
                if (!resolved[i].files[f].data) {
                    resolved[i].file_count = f;
                    snprintf(err, err_cap, "out of memory");
                    goto fail;
                }
                if (preloaded->pkg->files[f].size > 0)
                    memcpy(resolved[i].files[f].data, preloaded->pkg->files[f].data,
                           preloaded->pkg->files[f].size);
                resolved[i].files[f].data[preloaded->pkg->files[f].size] = 0;
            }
            strcpy(le->tree_sha256, preloaded->pkg->tree_sha256);
            le->has_sha256 = preloaded->has_archive_sha;
            if (preloaded->has_archive_sha) strcpy(le->sha256, preloaded->archive_sha);
            continue;
        }

        if (d->kind == BBPKG_SRC_PATH) {
            char src_path[PATH_MAX];
            if (snprintf(src_path, sizeof src_path, "%s/%s", proj_real, d->source) >= (int)sizeof src_path) {
                snprintf(err, err_cap, "dependency '%s' path too long", d->name);
                goto fail;
            }
            if (!load_pkg_from_dir(src_path, d->name, &resolved[i], err, err_cap)) goto fail;
            if (strcmp(resolved[i].meta.version, d->version) != 0) {
                snprintf(err, err_cap, "dependency '%s' version mismatch: expected %s, got %s",
                         d->name, d->version, resolved[i].meta.version);
                goto fail;
            }
            if (d->has_sha256 && strcmp(resolved[i].tree_sha256, d->sha256) != 0) {
                snprintf(err, err_cap, "dependency '%s' tree digest mismatch against bbpkg.toml", d->name);
                goto fail;
            }
            if (use_prev_digest && strcmp(resolved[i].tree_sha256, prev->tree_sha256) != 0) {
                snprintf(err, err_cap, "dependency '%s' tree digest mismatch against bbpkg.lock", d->name);
                goto fail;
            }
            strcpy(le->tree_sha256, resolved[i].tree_sha256);
            le->has_sha256 = false;
        } else {
            uint8_t *arc_bytes = NULL;
            size_t arc_size = 0;

            if (d->kind == BBPKG_SRC_ARCHIVE) {
                char arc_path[PATH_MAX];
                if (snprintf(arc_path, sizeof arc_path, "%s/%s", proj_real, d->source) >= (int)sizeof arc_path) {
                    snprintf(err, err_cap, "archive path too long for '%s'", d->name);
                    goto fail;
                }
                if (!read_regular_file(arc_path, BBPKG_MAX_ARCHIVE_BYTES,
                                       &arc_bytes, &arc_size, err, err_cap))
                    goto fail;
            } else {
                // URL source
                if (offline) {
                    if (!use_prev_digest) {
                        snprintf(err, err_cap, "offline mode forbids fetching '%s' from %s",
                                 d->name, d->source);
                        goto fail;
                    }
                    // Verify already-materialized package against bbpkg.lock.
                    char installed_dir[PATH_MAX];
                    if (snprintf(installed_dir, sizeof installed_dir, "%s/%s",
                                 mod_root_real, d->name) >= (int)sizeof installed_dir) {
                        snprintf(err, err_cap, "installed path too long");
                        goto fail;
                    }
                    LoadedPkg check = {0};
                    if (!load_pkg_from_dir(installed_dir, d->name, &check, err, err_cap)) {
                        snprintf(err, err_cap, "offline mode: '%s' is not installed in %s",
                                 d->name, pm.module_root);
                        goto fail;
                    }
                    size_t disk_files = 0;
                    bool verified = strcmp(check.meta.version, d->version) == 0 &&
                                    strcmp(check.tree_sha256, prev->tree_sha256) == 0 &&
                                    count_tree_files(installed_dir, &disk_files, err, err_cap) &&
                                    disk_files == check.file_count;
                    free_loaded_pkg(&check);
                    if (!verified) {
                        snprintf(err, err_cap, "offline mode: installed '%s' failed lock verification", d->name);
                        goto fail;
                    }
                    strcpy(le->sha256, prev->sha256);
                    strcpy(le->tree_sha256, prev->tree_sha256);
                    le->has_sha256 = true;
                    skip_materialize[i] = true;
                    continue;
                }
                char ca_path[PATH_MAX];
                const char *ca_arg = NULL;
                if (d->has_ca_bundle) {
                    if (snprintf(ca_path, sizeof ca_path, "%s/%s", proj_real, d->ca_bundle) >= (int)sizeof ca_path) {
                        snprintf(err, err_cap, "ca_bundle path too long");
                        goto fail;
                    }
                    ca_arg = ca_path;
                }
                if (!bb_http_fetch(d->source, ca_arg, fetch_timeout_ms(),
                                   &arc_bytes, &arc_size, err, err_cap))
                    goto fail;
            }

            char arc_sha[65];
            bb_sha256_bytes_hex(arc_bytes, arc_size, arc_sha);
            if (d->has_sha256 && strcmp(arc_sha, d->sha256) != 0) {
                free(arc_bytes);
                snprintf(err, err_cap, "dependency '%s' archive sha256 mismatch against bbpkg.toml", d->name);
                goto fail;
            }
            if (use_prev_digest && strcmp(arc_sha, prev->sha256) != 0) {
                free(arc_bytes);
                snprintf(err, err_cap, "dependency '%s' archive sha256 mismatch against bbpkg.lock", d->name);
                goto fail;
            }

            bool loaded = load_pkg_from_archive_bytes(arc_bytes, arc_size, d->name,
                                                      &resolved[i], err, err_cap);
            free(arc_bytes);
            if (!loaded) goto fail;
            if (strcmp(resolved[i].meta.version, d->version) != 0) {
                snprintf(err, err_cap, "dependency '%s' version mismatch: expected %s, got %s",
                         d->name, d->version, resolved[i].meta.version);
                goto fail;
            }
            if (use_prev_digest && strcmp(resolved[i].tree_sha256, prev->tree_sha256) != 0) {
                snprintf(err, err_cap, "dependency '%s' tree digest mismatch against bbpkg.lock", d->name);
                goto fail;
            }
            strcpy(le->sha256, arc_sha);
            strcpy(le->tree_sha256, resolved[i].tree_sha256);
            le->has_sha256 = true;
        }
    }

    // Materialize every package into module_root.
    for (size_t i = 0; i < pm.dep_count; i++) {
        if (skip_materialize[i]) continue;
        if (!materialize_pkg(mod_root_real, &resolved[i], err, err_cap)) goto fail;
    }

    // Remove stale packages under module_root not in bbpkg.toml.
    DIR *md = opendir(mod_root_real);
    if (md) {
        struct dirent *ent;
        while ((ent = readdir(md)) != NULL) {
            if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
            bool wanted = false;
            for (size_t i = 0; i < pm.dep_count; i++) {
                if (strcmp(pm.deps[i].name, ent->d_name) == 0) { wanted = true; break; }
            }
            if (!wanted) {
                char stale[PATH_MAX];
                if (snprintf(stale, sizeof stale, "%s/%s", mod_root_real, ent->d_name) < (int)sizeof stale)
                    rm_rf(stale);
            }
        }
        closedir(md);
    }

    if (!frozen) {
        char *lock_text = NULL;
        size_t lock_len = 0;
        if (!bb_lock_format(&next_lock, &lock_text, &lock_len)) {
            snprintf(err, err_cap, "failed formatting bbpkg.lock");
            goto fail;
        }
        char lpath[PATH_MAX];
        if (snprintf(lpath, sizeof lpath, "%s/bbpkg.lock", proj_real) >= (int)sizeof lpath) {
            free(lock_text);
            snprintf(err, err_cap, "lockfile path too long");
            goto fail;
        }
        bool wrote = write_file_atomic(lpath, lock_text, lock_len, 0644, err, err_cap);
        free(lock_text);
        if (!wrote) goto fail;
    }

    for (size_t i = 0; i < pm.dep_count; i++) free_loaded_pkg(&resolved[i]);
    free(resolved);
    free(skip_materialize);
    bb_lock_free(&next_lock);
    bb_lock_free(&existing_lock);
    bb_project_free(&pm);
    return true;

fail:
    if (resolved) {
        for (size_t i = 0; i < pm.dep_count; i++) free_loaded_pkg(&resolved[i]);
        free(resolved);
    }
    free(skip_materialize);
    bb_lock_free(&next_lock);
    bb_lock_free(&existing_lock);
    bb_project_free(&pm);
    return false;
}

bool bb_pkg_install(const char *dir, bool frozen, bool offline, char *err, size_t err_cap) {
    return install_internal(dir, frozen, offline, false, NULL, err, err_cap);
}

bool bb_pkg_update(const char *dir, char *err, size_t err_cap) {
    return install_internal(dir, false, false, true, NULL, err, err_cap);
}

static bool make_relative_path(const char *from_dir, const char *to_path,
                               char *out, size_t out_cap) {
    const char *f_seg[256], *t_seg[256];
    size_t f_len[256], t_len[256];
    size_t f_cnt = 0, t_cnt = 0;

    const char *p = from_dir;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != '/') p++;
        if (f_cnt >= 256) return false;
        f_seg[f_cnt] = s;
        f_len[f_cnt++] = (size_t)(p - s);
    }
    p = to_path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != '/') p++;
        if (t_cnt >= 256) return false;
        t_seg[t_cnt] = s;
        t_len[t_cnt++] = (size_t)(p - s);
    }

    size_t common = 0;
    while (common < f_cnt && common < t_cnt &&
           f_len[common] == t_len[common] &&
           memcmp(f_seg[common], t_seg[common], f_len[common]) == 0)
        common++;

    size_t used = 0;
    out[0] = '\0';
    for (size_t i = common; i < f_cnt; i++) {
        if (used + (used ? 1 : 0) + 2 >= out_cap) return false;
        if (used) out[used++] = '/';
        out[used++] = '.';
        out[used++] = '.';
    }
    for (size_t i = common; i < t_cnt; i++) {
        if (used + (used ? 1 : 0) + t_len[i] >= out_cap) return false;
        if (used) out[used++] = '/';
        memcpy(out + used, t_seg[i], t_len[i]);
        used += t_len[i];
    }
    if (used == 0) {
        if (out_cap < 2) return false;
        out[used++] = '.';
    }
    out[used] = '\0';
    return true;
}

static bool normalize_cli_path(const char *proj_real, const char *input,
                               char out[512], char *err, size_t err_cap) {
    if (!input || !*input) {
        snprintf(err, err_cap, "empty path");
        return false;
    }
    if (bb_valid_rel_path(input, true)) {
        strcpy(out, input);
        return true;
    }
    char candidate[PATH_MAX], resolved[PATH_MAX];
    if (input[0] == '/') {
        if (strlen(input) >= sizeof candidate) {
            snprintf(err, err_cap, "path too long");
            return false;
        }
        strcpy(candidate, input);
    } else if (snprintf(candidate, sizeof candidate, "%s/%s", proj_real, input) >= (int)sizeof candidate) {
        snprintf(err, err_cap, "path too long");
        return false;
    }
    if (!realpath(candidate, resolved)) {
        snprintf(err, err_cap, "cannot resolve '%s': %s", input, strerror(errno));
        return false;
    }
    if (!make_relative_path(proj_real, resolved, out, 512) || !bb_valid_rel_path(out, true)) {
        snprintf(err, err_cap, "cannot represent '%s' as a portable relative path", input);
        return false;
    }
    return true;
}

bool bb_pkg_add(const char *dir, const BbAddOptions *opts, char *err, size_t err_cap) {
    if (!opts || opts->kind == BBPKG_SRC_NONE || !opts->source || !opts->source[0]) {
        snprintf(err, err_cap, "missing package source");
        return false;
    }

    char proj_real[PATH_MAX];
    BbProjectManifest pm = {0};
    BbLockfile existing_lock = {0};
    bool has_lock = false;
    if (!load_project_files(dir, proj_real, &pm, &existing_lock, &has_lock, err, err_cap))
        return false;

    char norm_source[512] = {0};
    char norm_ca[512] = {0};
    bool has_norm_ca = false;

    if (opts->kind == BBPKG_SRC_PATH || opts->kind == BBPKG_SRC_ARCHIVE) {
        if (opts->ca_bundle) {
            snprintf(err, err_cap, "--ca-bundle is only valid with --url https://...");
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
        if (!normalize_cli_path(proj_real, opts->source, norm_source, err, err_cap)) {
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
    } else if (opts->kind == BBPKG_SRC_URL) {
        if (strlen(opts->source) >= sizeof norm_source) {
            snprintf(err, err_cap, "dependency URL too long");
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
        bool is_https = strncmp(opts->source, "https://", 8) == 0;
        bool is_http = strncmp(opts->source, "http://", 7) == 0;
        if (!is_https && !is_http) {
            snprintf(err, err_cap, "URL must begin with http:// or https://");
            bb_project_free(&pm);
            bb_lock_free(&existing_lock);
            return false;
        }
        strcpy(norm_source, opts->source);
        if (opts->ca_bundle) {
            if (!is_https) {
                snprintf(err, err_cap, "--ca-bundle requires an https:// URL");
                bb_project_free(&pm);
                bb_lock_free(&existing_lock);
                return false;
            }
            if (!normalize_cli_path(proj_real, opts->ca_bundle, norm_ca, err, err_cap)) {
                bb_project_free(&pm);
                bb_lock_free(&existing_lock);
                return false;
            }
            has_norm_ca = true;
        }
    }

    if (pm.dep_count >= BBPKG_MAX_DEPS) {
        snprintf(err, err_cap, "too many dependencies (max %d)", BBPKG_MAX_DEPS);
        bb_project_free(&pm);
        bb_lock_free(&existing_lock);
        return false;
    }

    LoadedPkg loaded = {0};
    char arc_sha[65] = {0};
    bool has_arc_sha = false;
    bool ok = false;

    if (opts->kind == BBPKG_SRC_PATH) {
        char src_path[PATH_MAX];
        if (snprintf(src_path, sizeof src_path, "%s/%s", proj_real, norm_source) >= (int)sizeof src_path) {
            snprintf(err, err_cap, "dependency path too long");
            goto done;
        }
        if (!load_pkg_from_dir(src_path, NULL, &loaded, err, err_cap)) goto done;
    } else {
        uint8_t *bytes = NULL;
        size_t size = 0;
        if (opts->kind == BBPKG_SRC_ARCHIVE) {
            char arc_path[PATH_MAX];
            if (snprintf(arc_path, sizeof arc_path, "%s/%s", proj_real, norm_source) >= (int)sizeof arc_path) {
                snprintf(err, err_cap, "archive path too long");
                goto done;
            }
            if (!read_regular_file(arc_path, BBPKG_MAX_ARCHIVE_BYTES, &bytes, &size, err, err_cap))
                goto done;
        } else {
            char ca_path[PATH_MAX];
            const char *ca_arg = NULL;
            if (has_norm_ca) {
                if (snprintf(ca_path, sizeof ca_path, "%s/%s", proj_real, norm_ca) >= (int)sizeof ca_path) {
                    snprintf(err, err_cap, "ca_bundle path too long");
                    goto done;
                }
                ca_arg = ca_path;
            }
            if (!bb_http_fetch(norm_source, ca_arg, fetch_timeout_ms(), &bytes, &size, err, err_cap))
                goto done;
        }
        bb_sha256_bytes_hex(bytes, size, arc_sha);
        has_arc_sha = true;
        bool parsed = load_pkg_from_archive_bytes(bytes, size, NULL, &loaded, err, err_cap);
        free(bytes);
        if (!parsed) goto done;
    }

    for (size_t i = 0; i < pm.dep_count; i++) {
        if (strcmp(pm.deps[i].name, loaded.meta.name) == 0) {
            snprintf(err, err_cap, "dependency '%s' already exists in bbpkg.toml", loaded.meta.name);
            goto done;
        }
    }

    bool prev_locked_and_synced = false;
    if (has_lock) {
        char dummy[128];
        prev_locked_and_synced = lock_matches_manifest(&pm, &existing_lock, dummy, sizeof dummy);
    } else if (pm.dep_count == 0) {
        prev_locked_and_synced = true;
        strcpy(existing_lock.module_root, pm.module_root);
    }

    BbDepSpec *grown = realloc(pm.deps, (pm.dep_count + 1) * sizeof *grown);
    if (!grown) {
        snprintf(err, err_cap, "out of memory");
        goto done;
    }
    pm.deps = grown;
    BbDepSpec *added = &pm.deps[pm.dep_count++];
    memset(added, 0, sizeof *added);
    strcpy(added->name, loaded.meta.name);
    strcpy(added->version, loaded.meta.version);
    added->kind = opts->kind;
    strcpy(added->source, norm_source);
    if (has_arc_sha) {
        strcpy(added->sha256, arc_sha);
        added->has_sha256 = true;
    } else if (opts->pin) {
        strcpy(added->sha256, loaded.tree_sha256);
        added->has_sha256 = true;
    }
    if (has_norm_ca) {
        strcpy(added->ca_bundle, norm_ca);
        added->has_ca_bundle = true;
    }

    char *manifest_text = NULL;
    size_t manifest_len = 0;
    if (!bb_project_format(&pm, &manifest_text, &manifest_len)) {
        snprintf(err, err_cap, "failed formatting bbpkg.toml");
        goto done;
    }
    char mpath[PATH_MAX];
    if (snprintf(mpath, sizeof mpath, "%s/bbpkg.toml", proj_real) >= (int)sizeof mpath) {
        free(manifest_text);
        snprintf(err, err_cap, "manifest path too long");
        goto done;
    }

    if (opts->no_install) {
        ok = write_file_atomic(mpath, manifest_text, manifest_len, 0644, err, err_cap);
        free(manifest_text);
        goto done;
    }

    if (prev_locked_and_synced) {
        // Fast path: materialize only the newly added package and append it to bbpkg.lock.
        char mod_root_real[PATH_MAX];
        if (!mkdir_p_confined(proj_real, pm.module_root, mod_root_real, sizeof mod_root_real, err, err_cap) ||
            !materialize_pkg(mod_root_real, &loaded, err, err_cap)) {
            free(manifest_text);
            goto done;
        }
        BbLockEntry *lgrown = realloc(existing_lock.entries, (existing_lock.count + 1) * sizeof *lgrown);
        if (!lgrown) {
            free(manifest_text);
            snprintf(err, err_cap, "out of memory");
            goto done;
        }
        existing_lock.entries = lgrown;
        BbLockEntry *le = &existing_lock.entries[existing_lock.count++];
        memset(le, 0, sizeof *le);
        strcpy(le->name, loaded.meta.name);
        strcpy(le->version, loaded.meta.version);
        le->kind = opts->kind;
        strcpy(le->source, norm_source);
        strcpy(le->tree_sha256, loaded.tree_sha256);
        le->has_sha256 = has_arc_sha;
        if (has_arc_sha) strcpy(le->sha256, arc_sha);

        char *lock_text = NULL;
        size_t lock_len = 0;
        char lpath[PATH_MAX];
        if (!bb_lock_format(&existing_lock, &lock_text, &lock_len) ||
            snprintf(lpath, sizeof lpath, "%s/bbpkg.lock", proj_real) >= (int)sizeof lpath) {
            free(lock_text);
            free(manifest_text);
            snprintf(err, err_cap, "failed formatting bbpkg.lock");
            goto done;
        }
        ok = write_file_atomic(mpath, manifest_text, manifest_len, 0644, err, err_cap) &&
             write_file_atomic(lpath, lock_text, lock_len, 0644, err, err_cap);
        free(lock_text);
        free(manifest_text);
    } else {
        // Pre-existing manifest had unlocked edits: write manifest and run full install
        // reusing the already-fetched package so it is not downloaded twice.
        if (!write_file_atomic(mpath, manifest_text, manifest_len, 0644, err, err_cap)) {
            free(manifest_text);
            goto done;
        }
        free(manifest_text);
        PreloadedPkg pre = {
            .name = loaded.meta.name,
            .pkg = &loaded,
            .archive_sha = arc_sha,
            .has_archive_sha = has_arc_sha,
        };
        ok = install_internal(dir, false, false, false, &pre, err, err_cap);
    }

done:
    free_loaded_pkg(&loaded);
    bb_project_free(&pm);
    bb_lock_free(&existing_lock);
    return ok;
}

bool bb_pkg_remove(const char *dir, const char *name, bool no_install, char *err, size_t err_cap) {
    if (!bb_valid_ident(name)) {
        snprintf(err, err_cap, "invalid dependency name '%s'", name ? name : "");
        return false;
    }
    char proj_real[PATH_MAX];
    BbProjectManifest pm = {0};
    BbLockfile lock = {0};
    bool has_lock = false;
    if (!load_project_files(dir, proj_real, &pm, &lock, &has_lock, err, err_cap))
        return false;

    size_t idx = pm.dep_count;
    for (size_t i = 0; i < pm.dep_count; i++) {
        if (strcmp(pm.deps[i].name, name) == 0) { idx = i; break; }
    }
    if (idx == pm.dep_count) {
        snprintf(err, err_cap, "dependency '%s' not found in bbpkg.toml", name);
        bb_project_free(&pm);
        bb_lock_free(&lock);
        return false;
    }

    for (size_t i = idx + 1; i < pm.dep_count; i++) pm.deps[i - 1] = pm.deps[i];
    pm.dep_count--;

    char *manifest_text = NULL;
    size_t manifest_len = 0;
    char mpath[PATH_MAX];
    if (!bb_project_format(&pm, &manifest_text, &manifest_len) ||
        snprintf(mpath, sizeof mpath, "%s/bbpkg.toml", proj_real) >= (int)sizeof mpath) {
        free(manifest_text);
        snprintf(err, err_cap, "failed formatting bbpkg.toml");
        bb_project_free(&pm);
        bb_lock_free(&lock);
        return false;
    }

    bool ok = write_file_atomic(mpath, manifest_text, manifest_len, 0644, err, err_cap);
    free(manifest_text);

    if (ok && !no_install) {
        char mod_root_joined[PATH_MAX], mod_root_real[PATH_MAX];
        if (snprintf(mod_root_joined, sizeof mod_root_joined, "%s/%s", proj_real, pm.module_root) < (int)sizeof mod_root_joined &&
            realpath(mod_root_joined, mod_root_real) && path_inside(proj_real, mod_root_real)) {
            char pkg_dir[PATH_MAX];
            if (snprintf(pkg_dir, sizeof pkg_dir, "%s/%s", mod_root_real, name) < (int)sizeof pkg_dir)
                rm_rf(pkg_dir);
        }
        if (has_lock) {
            for (size_t i = 0; i < lock.count; i++) {
                if (strcmp(lock.entries[i].name, name) == 0) {
                    for (size_t j = i + 1; j < lock.count; j++) lock.entries[j - 1] = lock.entries[j];
                    lock.count--;
                    break;
                }
            }
            char *lock_text = NULL;
            size_t lock_len = 0;
            char lpath[PATH_MAX];
            if (!bb_lock_format(&lock, &lock_text, &lock_len) ||
                snprintf(lpath, sizeof lpath, "%s/bbpkg.lock", proj_real) >= (int)sizeof lpath) {
                free(lock_text);
                snprintf(err, err_cap, "failed formatting bbpkg.lock");
                ok = false;
            } else {
                ok = write_file_atomic(lpath, lock_text, lock_len, 0644, err, err_cap);
                free(lock_text);
            }
        }
    }

    bb_project_free(&pm);
    bb_lock_free(&lock);
    return ok;
}

bool bb_pkg_verify(const char *dir, char *err, size_t err_cap) {
    char proj_real[PATH_MAX];
    BbProjectManifest pm = {0};
    BbLockfile lock = {0};
    bool has_lock = false;
    if (!load_project_files(dir, proj_real, &pm, &lock, &has_lock, err, err_cap))
        return false;
    if (!has_lock) {
        snprintf(err, err_cap, "missing bbpkg.lock (run 'bbpkg install' first)");
        bb_project_free(&pm);
        return false;
    }
    if (!lock_matches_manifest(&pm, &lock, err, err_cap)) {
        bb_project_free(&pm);
        bb_lock_free(&lock);
        return false;
    }

    char mod_root_joined[PATH_MAX], mod_root_real[PATH_MAX];
    if (snprintf(mod_root_joined, sizeof mod_root_joined, "%s/%s", proj_real, pm.module_root) >= (int)sizeof mod_root_joined ||
        !realpath(mod_root_joined, mod_root_real) || !path_inside(proj_real, mod_root_real)) {
        snprintf(err, err_cap, "module_root '%s' missing or outside project", pm.module_root);
        bb_project_free(&pm);
        bb_lock_free(&lock);
        return false;
    }

    // Reject unexpected entries in module_root.
    DIR *md = opendir(mod_root_real);
    if (!md) {
        snprintf(err, err_cap, "cannot open module_root '%s'", pm.module_root);
        bb_project_free(&pm);
        bb_lock_free(&lock);
        return false;
    }
    struct dirent *ent;
    while ((ent = readdir(md)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        if (!find_lock_entry(&lock, ent->d_name)) {
            snprintf(err, err_cap, "unexpected entry '%s' in %s", ent->d_name, pm.module_root);
            closedir(md);
            bb_project_free(&pm);
            bb_lock_free(&lock);
            return false;
        }
    }
    closedir(md);

    for (size_t i = 0; i < lock.count; i++) {
        const BbLockEntry *e = &lock.entries[i];
        char pkg_dir[PATH_MAX];
        if (snprintf(pkg_dir, sizeof pkg_dir, "%s/%s", mod_root_real, e->name) >= (int)sizeof pkg_dir) {
            snprintf(err, err_cap, "package path too long");
            bb_project_free(&pm);
            bb_lock_free(&lock);
            return false;
        }
        LoadedPkg pkg = {0};
        if (!load_pkg_from_dir(pkg_dir, e->name, &pkg, err, err_cap)) {
            bb_project_free(&pm);
            bb_lock_free(&lock);
            return false;
        }
        size_t disk_files = 0;
        bool ok = true;
        if (strcmp(pkg.meta.version, e->version) != 0) {
            snprintf(err, err_cap, "installed '%s' version %s does not match lock %s",
                     e->name, pkg.meta.version, e->version);
            ok = false;
        } else if (strcmp(pkg.tree_sha256, e->tree_sha256) != 0) {
            snprintf(err, err_cap, "installed '%s' digest mismatch (expected %s, got %s)",
                     e->name, e->tree_sha256, pkg.tree_sha256);
            ok = false;
        } else if (!count_tree_files(pkg_dir, &disk_files, err, err_cap)) {
            ok = false;
        } else if (disk_files != pkg.file_count) {
            snprintf(err, err_cap, "installed '%s' contains unexpected extra files", e->name);
            ok = false;
        }
        free_loaded_pkg(&pkg);
        if (!ok) {
            bb_project_free(&pm);
            bb_lock_free(&lock);
            return false;
        }
    }

    bb_project_free(&pm);
    bb_lock_free(&lock);
    return true;
}

bool bb_pkg_list(const char *dir, FILE *out, char *err, size_t err_cap) {
    char proj_real[PATH_MAX];
    BbProjectManifest pm = {0};
    BbLockfile lock = {0};
    bool has_lock = false;
    if (!load_project_files(dir, proj_real, &pm, &lock, &has_lock, err, err_cap))
        return false;

    fprintf(out, "project: %s %s (module_root: %s)\n", pm.name, pm.version, pm.module_root);
    for (size_t i = 0; i < pm.dep_count; i++) {
        const BbDepSpec *d = &pm.deps[i];
        const BbLockEntry *e = has_lock ? find_lock_entry(&lock, d->name) : NULL;
        fprintf(out, "%s %s (%s: %s) [%s]\n",
                d->name, d->version, bb_source_kind_name(d->kind), d->source,
                e ? "locked" : "unlocked");
    }

    bb_project_free(&pm);
    bb_lock_free(&lock);
    return true;
}
