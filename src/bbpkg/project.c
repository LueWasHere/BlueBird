#define _POSIX_C_SOURCE 200809L
#include "bbpkg/project.h"
#include "bbpkg/sha256.h"
#include "core/version.h"
#include <errno.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_MANIFEST_BYTES = 65536 };

bool bb_valid_ident(const char *s) {
    if (!s || !*s) return false;
    size_t n = strlen(s);
    if (n >= 128) return false;
    if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z') || s[0] == '_'))
        return false;
    for (size_t i = 1; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    if (strcmp(s, "init") == 0 || strcmp(s, "std") == 0) return false;
    return true;
}

bool bb_valid_rel_path(const char *s, bool allow_parent) {
    if (!s || !*s) return false;
    size_t n = strlen(s);
    if (n >= 512 || s[0] == '/' || s[n - 1] == '/') return false;
    const char *p = s;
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
        if (seg == 1 && p[0] == '.') {
            if (!allow_parent) return false;
        } else if (seg == 2 && p[0] == '.' && p[1] == '.') {
            if (!allow_parent) return false;
        }
        p += seg;
        if (*p == '/') p++;
    }
    return true;
}

const char *bb_source_kind_name(BbSourceKind kind) {
    switch (kind) {
        case BBPKG_SRC_PATH: return "path";
        case BBPKG_SRC_ARCHIVE: return "archive";
        case BBPKG_SRC_URL: return "url";
        default: return "unknown";
    }
}

static bool valid_utf8(const char *text, size_t len) {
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

static char *trim_ws(char *p) {
    while (*p == ' ' || *p == '\t') p++;
    size_t n = strlen(p);
    while (n && (p[n - 1] == ' ' || p[n - 1] == '\t' || p[n - 1] == '\r')) p[--n] = '\0';
    return p;
}

static bool parse_quoted(char *v, char *dest, size_t cap, char *err, size_t err_cap) {
    size_t n = strlen(v);
    if (n < 3 || v[0] != '"' || v[n - 1] != '"') {
        snprintf(err, err_cap, "expected double-quoted non-empty string");
        return false;
    }
    size_t inner = n - 2;
    if (inner >= cap) {
        snprintf(err, err_cap, "string value exceeds maximum length");
        return false;
    }
    for (size_t i = 1; i < n - 1; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c < 32 || c > 126 || c == '"' || c == '\\') {
            snprintf(err, err_cap, "invalid character in quoted manifest string");
            return false;
        }
    }
    memcpy(dest, v + 1, inner);
    dest[inner] = '\0';
    return true;
}

static bool valid_url(const char *url) {
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) return false;
    const char *host = strstr(url, "://") + 3;
    if (!*host || *host == '/') return false;
    for (const char *p = url; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c <= 32 || c > 126) return false;
    }
    return true;
}

static int compare_dep(const void *a, const void *b) {
    return strcmp(((const BbDepSpec *)a)->name, ((const BbDepSpec *)b)->name);
}

static int compare_lock(const void *a, const void *b) {
    return strcmp(((const BbLockEntry *)a)->name, ((const BbLockEntry *)b)->name);
}

bool bb_project_parse(const char *text, size_t len, BbProjectManifest *out,
                      char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    if (!text || len == 0 || len > MAX_MANIFEST_BYTES || !valid_utf8(text, len)) {
        snprintf(err, err_cap, "invalid or oversized bbpkg.toml");
        return false;
    }

    char *copy = malloc(len + 1);
    if (!copy) {
        snprintf(err, err_cap, "out of memory");
        return false;
    }
    memcpy(copy, text, len);
    copy[len] = '\0';

    bool seen_format = false, seen_project = false;
    bool has_name = false, has_version = false, has_root = false;
    int table = 0; // 0=root, 1=project, 2=dep
    BbDepSpec *cur = NULL;
    size_t cap = 0;

    char *line = copy;
    int lineno = 0;
    while (line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        lineno++;
        char *p = trim_ws(line);
        line = nl ? nl + 1 : NULL;
        if (!*p || *p == '#') continue;

        if (*p == '[') {
            size_t n = strlen(p);
            if (n < 3 || p[n - 1] != ']') {
                snprintf(err, err_cap, "bbpkg.toml:%d: malformed table header", lineno);
                goto fail;
            }
            if (strcmp(p, "[project]") == 0) {
                if (seen_project) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: duplicate [project] table", lineno);
                    goto fail;
                }
                seen_project = true;
                table = 1;
                cur = NULL;
            } else if (strncmp(p, "[dependencies.", 14) == 0) {
                char dep_name[128];
                size_t dn = n - 15;
                if (dn == 0 || dn >= sizeof dep_name) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid dependency name", lineno);
                    goto fail;
                }
                memcpy(dep_name, p + 14, dn);
                dep_name[dn] = '\0';
                if (!bb_valid_ident(dep_name)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid dependency identifier '%s'", lineno, dep_name);
                    goto fail;
                }
                for (size_t i = 0; i < out->dep_count; i++) {
                    if (strcmp(out->deps[i].name, dep_name) == 0) {
                        snprintf(err, err_cap, "bbpkg.toml:%d: duplicate dependency '%s'", lineno, dep_name);
                        goto fail;
                    }
                }
                if (out->dep_count == BBPKG_MAX_DEPS) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: too many dependencies (max %d)", lineno, BBPKG_MAX_DEPS);
                    goto fail;
                }
                if (out->dep_count == cap) {
                    size_t ncap = cap ? cap * 2 : 8;
                    BbDepSpec *grown = realloc(out->deps, ncap * sizeof *grown);
                    if (!grown) { snprintf(err, err_cap, "out of memory"); goto fail; }
                    out->deps = grown;
                    cap = ncap;
                }
                cur = &out->deps[out->dep_count++];
                memset(cur, 0, sizeof *cur);
                strcpy(cur->name, dep_name);
                table = 2;
            } else {
                snprintf(err, err_cap, "bbpkg.toml:%d: unknown table '%s'", lineno, p);
                goto fail;
            }
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) {
            snprintf(err, err_cap, "bbpkg.toml:%d: expected key = value", lineno);
            goto fail;
        }
        *eq++ = '\0';
        char *k = trim_ws(p);
        char *v = trim_ws(eq);

        if (table == 0) {
            if (strcmp(k, "format") == 0 && !seen_format) {
                if (strcmp(v, "1") != 0) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: unsupported format '%s'", lineno, v);
                    goto fail;
                }
                seen_format = true;
            } else {
                snprintf(err, err_cap, "bbpkg.toml:%d: invalid root field '%s'", lineno, k);
                goto fail;
            }
        } else if (table == 1) {
            if (strcmp(k, "name") == 0 && !has_name) {
                if (!parse_quoted(v, out->name, sizeof out->name, err, err_cap)) goto fail;
                if (!bb_valid_ident(out->name)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid project name '%s'", lineno, out->name);
                    goto fail;
                }
                has_name = true;
            } else if (strcmp(k, "version") == 0 && !has_version) {
                if (!parse_quoted(v, out->version, sizeof out->version, err, err_cap)) goto fail;
                if (!valid_version(out->version)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid project version '%s'", lineno, out->version);
                    goto fail;
                }
                has_version = true;
            } else if (strcmp(k, "module_root") == 0 && !has_root) {
                if (!parse_quoted(v, out->module_root, sizeof out->module_root, err, err_cap)) goto fail;
                if (!bb_valid_rel_path(out->module_root, false)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid module_root '%s'", lineno, out->module_root);
                    goto fail;
                }
                has_root = true;
            } else {
                snprintf(err, err_cap, "bbpkg.toml:%d: invalid or repeated [project] field '%s'", lineno, k);
                goto fail;
            }
        } else if (table == 2 && cur) {
            if (strcmp(k, "version") == 0 && !cur->version[0]) {
                if (!parse_quoted(v, cur->version, sizeof cur->version, err, err_cap)) goto fail;
                if (!valid_version(cur->version)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid dependency version '%s'", lineno, cur->version);
                    goto fail;
                }
            } else if (strcmp(k, "path") == 0 && cur->kind == BBPKG_SRC_NONE) {
                if (!parse_quoted(v, cur->source, sizeof cur->source, err, err_cap)) goto fail;
                if (!bb_valid_rel_path(cur->source, true)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid dependency path '%s'", lineno, cur->source);
                    goto fail;
                }
                cur->kind = BBPKG_SRC_PATH;
            } else if (strcmp(k, "archive") == 0 && cur->kind == BBPKG_SRC_NONE) {
                if (!parse_quoted(v, cur->source, sizeof cur->source, err, err_cap)) goto fail;
                if (!bb_valid_rel_path(cur->source, true)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid archive path '%s'", lineno, cur->source);
                    goto fail;
                }
                cur->kind = BBPKG_SRC_ARCHIVE;
            } else if (strcmp(k, "url") == 0 && cur->kind == BBPKG_SRC_NONE) {
                if (!parse_quoted(v, cur->source, sizeof cur->source, err, err_cap)) goto fail;
                if (!valid_url(cur->source)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid dependency URL '%s'", lineno, cur->source);
                    goto fail;
                }
                cur->kind = BBPKG_SRC_URL;
            } else if (strcmp(k, "sha256") == 0 && !cur->has_sha256) {
                if (!parse_quoted(v, cur->sha256, sizeof cur->sha256, err, err_cap)) goto fail;
                if (!bb_sha256_valid_hex(cur->sha256)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid sha256 digest", lineno);
                    goto fail;
                }
                cur->has_sha256 = true;
            } else if (strcmp(k, "ca_bundle") == 0 && !cur->has_ca_bundle) {
                if (!parse_quoted(v, cur->ca_bundle, sizeof cur->ca_bundle, err, err_cap)) goto fail;
                if (!bb_valid_rel_path(cur->ca_bundle, true)) {
                    snprintf(err, err_cap, "bbpkg.toml:%d: invalid ca_bundle path", lineno);
                    goto fail;
                }
                cur->has_ca_bundle = true;
            } else {
                snprintf(err, err_cap, "bbpkg.toml:%d: invalid or conflicting dependency field '%s'", lineno, k);
                goto fail;
            }
        }
    }

    if (!seen_format || !seen_project || !has_name || !has_version) {
        snprintf(err, err_cap, "bbpkg.toml: missing required format or [project] fields");
        goto fail;
    }
    if (!has_root) strcpy(out->module_root, ".bbpkg/modules");

    for (size_t i = 0; i < out->dep_count; i++) {
        BbDepSpec *d = &out->deps[i];
        if (!d->version[0] || d->kind == BBPKG_SRC_NONE) {
            snprintf(err, err_cap, "bbpkg.toml: dependency '%s' missing version or source", d->name);
            goto fail;
        }
        if (d->has_ca_bundle && (d->kind != BBPKG_SRC_URL || strncmp(d->source, "https://", 8) != 0)) {
            snprintf(err, err_cap, "bbpkg.toml: ca_bundle on '%s' requires an https:// url", d->name);
            goto fail;
        }
    }

    if (out->dep_count > 1)
        qsort(out->deps, out->dep_count, sizeof out->deps[0], compare_dep);

    free(copy);
    return true;

fail:
    free(copy);
    bb_project_free(out);
    return false;
}

void bb_project_free(BbProjectManifest *manifest) {
    if (!manifest) return;
    free(manifest->deps);
    memset(manifest, 0, sizeof *manifest);
}

bool bb_project_format(const BbProjectManifest *manifest, char **out_text, size_t *out_len) {
    *out_text = NULL;
    *out_len = 0;

    BbDepSpec *sorted = NULL;
    if (manifest->dep_count > 0) {
        sorted = malloc(manifest->dep_count * sizeof *sorted);
        if (!sorted) return false;
        memcpy(sorted, manifest->deps, manifest->dep_count * sizeof *sorted);
        qsort(sorted, manifest->dep_count, sizeof *sorted, compare_dep);
    }

    size_t cap = 1024 + manifest->dep_count * 1536;
    char *buf = malloc(cap);
    if (!buf) { free(sorted); return false; }

    size_t used = 0;
    int w = snprintf(buf + used, cap - used,
                     "format = 1\n\n[project]\nname = \"%s\"\nversion = \"%s\"\nmodule_root = \"%s\"\n",
                     manifest->name, manifest->version, manifest->module_root);
    if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
    used += (size_t)w;

    for (size_t i = 0; i < manifest->dep_count; i++) {
        const BbDepSpec *d = &sorted[i];
        w = snprintf(buf + used, cap - used,
                     "\n[dependencies.%s]\nversion = \"%s\"\n%s = \"%s\"\n",
                     d->name, d->version, bb_source_kind_name(d->kind), d->source);
        if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
        used += (size_t)w;
        if (d->has_sha256) {
            w = snprintf(buf + used, cap - used, "sha256 = \"%s\"\n", d->sha256);
            if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
            used += (size_t)w;
        }
        if (d->has_ca_bundle) {
            w = snprintf(buf + used, cap - used, "ca_bundle = \"%s\"\n", d->ca_bundle);
            if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
            used += (size_t)w;
        }
    }

    free(sorted);
    *out_text = buf;
    *out_len = used;
    return true;
}

bool bb_lock_parse(const char *text, size_t len, BbLockfile *out,
                   char *err, size_t err_cap) {
    memset(out, 0, sizeof *out);
    if (!text || len == 0 || len > MAX_MANIFEST_BYTES || !valid_utf8(text, len)) {
        snprintf(err, err_cap, "invalid or oversized bbpkg.lock");
        return false;
    }

    char *copy = malloc(len + 1);
    if (!copy) {
        snprintf(err, err_cap, "out of memory");
        return false;
    }
    memcpy(copy, text, len);
    copy[len] = '\0';

    bool seen_format = false, seen_root = false;
    int table = 0;
    BbLockEntry *cur = NULL;
    size_t cap = 0;

    char *line = copy;
    int lineno = 0;
    while (line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        lineno++;
        char *p = trim_ws(line);
        line = nl ? nl + 1 : NULL;
        if (!*p || *p == '#') continue;

        if (*p == '[') {
            size_t n = strlen(p);
            if (n < 11 || p[n - 1] != ']' || strncmp(p, "[package.", 9) != 0) {
                snprintf(err, err_cap, "bbpkg.lock:%d: invalid table '%s'", lineno, p);
                goto fail;
            }
            char pkg_name[128];
            size_t pn = n - 10;
            if (pn == 0 || pn >= sizeof pkg_name) {
                snprintf(err, err_cap, "bbpkg.lock:%d: invalid package name", lineno);
                goto fail;
            }
            memcpy(pkg_name, p + 9, pn);
            pkg_name[pn] = '\0';
            if (!bb_valid_ident(pkg_name)) {
                snprintf(err, err_cap, "bbpkg.lock:%d: invalid package identifier '%s'", lineno, pkg_name);
                goto fail;
            }
            for (size_t i = 0; i < out->count; i++) {
                if (strcmp(out->entries[i].name, pkg_name) == 0) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: duplicate package '%s'", lineno, pkg_name);
                    goto fail;
                }
            }
            if (out->count == BBPKG_MAX_DEPS) {
                snprintf(err, err_cap, "bbpkg.lock:%d: too many locked packages", lineno);
                goto fail;
            }
            if (out->count == cap) {
                size_t ncap = cap ? cap * 2 : 8;
                BbLockEntry *grown = realloc(out->entries, ncap * sizeof *grown);
                if (!grown) { snprintf(err, err_cap, "out of memory"); goto fail; }
                out->entries = grown;
                cap = ncap;
            }
            cur = &out->entries[out->count++];
            memset(cur, 0, sizeof *cur);
            strcpy(cur->name, pkg_name);
            table = 1;
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) {
            snprintf(err, err_cap, "bbpkg.lock:%d: expected key = value", lineno);
            goto fail;
        }
        *eq++ = '\0';
        char *k = trim_ws(p);
        char *v = trim_ws(eq);

        if (table == 0) {
            if (strcmp(k, "format") == 0 && !seen_format) {
                if (strcmp(v, "1") != 0) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: unsupported format", lineno);
                    goto fail;
                }
                seen_format = true;
            } else if (strcmp(k, "module_root") == 0 && !seen_root) {
                if (!parse_quoted(v, out->module_root, sizeof out->module_root, err, err_cap)) goto fail;
                if (!bb_valid_rel_path(out->module_root, false)) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: invalid module_root", lineno);
                    goto fail;
                }
                seen_root = true;
            } else {
                snprintf(err, err_cap, "bbpkg.lock:%d: invalid root field '%s'", lineno, k);
                goto fail;
            }
        } else if (cur) {
            if (strcmp(k, "version") == 0 && !cur->version[0]) {
                if (!parse_quoted(v, cur->version, sizeof cur->version, err, err_cap)) goto fail;
                if (!valid_version(cur->version)) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: invalid version", lineno);
                    goto fail;
                }
            } else if (strcmp(k, "source_kind") == 0 && cur->kind == BBPKG_SRC_NONE) {
                char kind[32];
                if (!parse_quoted(v, kind, sizeof kind, err, err_cap)) goto fail;
                if (strcmp(kind, "path") == 0) cur->kind = BBPKG_SRC_PATH;
                else if (strcmp(kind, "archive") == 0) cur->kind = BBPKG_SRC_ARCHIVE;
                else if (strcmp(kind, "url") == 0) cur->kind = BBPKG_SRC_URL;
                else {
                    snprintf(err, err_cap, "bbpkg.lock:%d: unknown source_kind '%s'", lineno, kind);
                    goto fail;
                }
            } else if (strcmp(k, "source") == 0 && !cur->source[0]) {
                if (!parse_quoted(v, cur->source, sizeof cur->source, err, err_cap)) goto fail;
            } else if (strcmp(k, "sha256") == 0 && !cur->has_sha256) {
                if (!parse_quoted(v, cur->sha256, sizeof cur->sha256, err, err_cap)) goto fail;
                if (!bb_sha256_valid_hex(cur->sha256)) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: invalid sha256", lineno);
                    goto fail;
                }
                cur->has_sha256 = true;
            } else if (strcmp(k, "tree_sha256") == 0 && !cur->tree_sha256[0]) {
                if (!parse_quoted(v, cur->tree_sha256, sizeof cur->tree_sha256, err, err_cap)) goto fail;
                if (!bb_sha256_valid_hex(cur->tree_sha256)) {
                    snprintf(err, err_cap, "bbpkg.lock:%d: invalid tree_sha256", lineno);
                    goto fail;
                }
            } else {
                snprintf(err, err_cap, "bbpkg.lock:%d: invalid or repeated field '%s'", lineno, k);
                goto fail;
            }
        }
    }

    if (!seen_format || !seen_root) {
        snprintf(err, err_cap, "bbpkg.lock: missing format or module_root");
        goto fail;
    }

    for (size_t i = 0; i < out->count; i++) {
        BbLockEntry *e = &out->entries[i];
        if (!e->version[0] || e->kind == BBPKG_SRC_NONE || !e->source[0] || !e->tree_sha256[0]) {
            snprintf(err, err_cap, "bbpkg.lock: incomplete entry '%s'", e->name);
            goto fail;
        }
        if ((e->kind == BBPKG_SRC_ARCHIVE || e->kind == BBPKG_SRC_URL) && !e->has_sha256) {
            snprintf(err, err_cap, "bbpkg.lock: entry '%s' missing required sha256", e->name);
            goto fail;
        }
        if (e->kind == BBPKG_SRC_PATH && e->has_sha256) {
            snprintf(err, err_cap, "bbpkg.lock: path entry '%s' must not declare archive sha256", e->name);
            goto fail;
        }
    }

    if (out->count > 1)
        qsort(out->entries, out->count, sizeof out->entries[0], compare_lock);

    free(copy);
    return true;

fail:
    free(copy);
    bb_lock_free(out);
    return false;
}

bool bb_lock_format(const BbLockfile *lock, char **out_text, size_t *out_len) {
    *out_text = NULL;
    *out_len = 0;

    BbLockEntry *sorted = NULL;
    if (lock->count > 0) {
        sorted = malloc(lock->count * sizeof *sorted);
        if (!sorted) return false;
        memcpy(sorted, lock->entries, lock->count * sizeof *sorted);
        qsort(sorted, lock->count, sizeof *sorted, compare_lock);
    }

    size_t cap = 256 + lock->count * 1024;
    char *buf = malloc(cap);
    if (!buf) { free(sorted); return false; }

    size_t used = 0;
    int w = snprintf(buf + used, cap - used,
                     "format = 1\nmodule_root = \"%s\"\n", lock->module_root);
    if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
    used += (size_t)w;

    for (size_t i = 0; i < lock->count; i++) {
        const BbLockEntry *e = &sorted[i];
        w = snprintf(buf + used, cap - used,
                     "\n[package.%s]\nversion = \"%s\"\nsource_kind = \"%s\"\nsource = \"%s\"\n",
                     e->name, e->version, bb_source_kind_name(e->kind), e->source);
        if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
        used += (size_t)w;
        if (e->has_sha256) {
            w = snprintf(buf + used, cap - used, "sha256 = \"%s\"\n", e->sha256);
            if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
            used += (size_t)w;
        }
        w = snprintf(buf + used, cap - used, "tree_sha256 = \"%s\"\n", e->tree_sha256);
        if (w < 0 || (size_t)w >= cap - used) { free(buf); free(sorted); return false; }
        used += (size_t)w;
    }

    free(sorted);
    *out_text = buf;
    *out_len = used;
    return true;
}

void bb_lock_free(BbLockfile *lock) {
    if (!lock) return;
    free(lock->entries);
    memset(lock, 0, sizeof *lock);
}
