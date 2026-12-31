#define _XOPEN_SOURCE 700
#include "cli/loader.h"
#include "bytecode/internal.h"
#include "compiler/manifest.h"
#include "diagnostics/error.h"
#include "extensions/library.h"
#include "runtime/value.h"
#include "cli/target.h"
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

bool launch_options(int *argc, char **argv, LaunchOptions *options) {
    int dst = 1;
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], "--no-native") && !options->disabled) options->disabled = true;
        else if (!strcmp(argv[i], "--module-root") && !options->root && i+1 < *argc &&
                 *argv[i+1] && strncmp(argv[i+1], "--", 2)) options->root = argv[++i];
        else if (!strcmp(argv[i], "--module-root") || !strcmp(argv[i], "--no-native")) {
            fputs("Invalid or repeated native option\n", stderr);
            return false;
        } else argv[dst++] = argv[i];
    }
    argv[dst] = NULL;
    *argc = dst;
    return true;
}

// One launch per CLI process. Buffer addresses must remain stable until exit.
typedef struct {
    Manifest manifest;
    Buffer text, tokens, strings, signatures, params;
    char library[64];
    int fd;
} Plan;

static bool inside(const char *root, const char *path) {
    size_t n = strlen(root);
    return !strncmp(root, path, n) && (n == 1 || path[n] == '/');
}

static bool regular(const char *root, const char *relative, char *resolved) {
    char path[PATH_MAX];
    struct stat st;
    return snprintf(path, sizeof path, "%s/%s", root, relative) < (int)sizeof path &&
           realpath(path, resolved) && inside(root, resolved) &&
           !stat(resolved, &st) && S_ISREG(st.st_mode);
}

static bool valid_library(Plan *p, const char *root, const char *path) {
    p->fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (p->fd < 0) return false;
    snprintf(p->library, sizeof p->library, "/proc/self/fd/%d", p->fd);
    char resolved[PATH_MAX];
    struct stat info;
    if (fstat(p->fd, &info) || !S_ISREG(info.st_mode) ||
        !realpath(p->library, resolved) || !inside(root, resolved)) return false;
    Elf64_Ehdr h;
    bool ok = pread(p->fd, &h, sizeof h, 0) == sizeof h &&
              !memcmp(h.e_ident, ELFMAG, SELFMAG) && h.e_ident[EI_CLASS] == ELFCLASS64 &&
              h.e_ident[EI_DATA] == ELFDATA2LSB && h.e_type == ET_DYN && h.e_machine == MACHINE;
    return ok;
}

static Node *interface_file(Plan *p, const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) fail(-1, "cannot open %s", path);
    size_t size = 0;
    char *data;
    do {
        data = reserve(&p->text, size+4097, 1, -1);
        size += fread(data+size, 1, 4096, file);
        if (size > MAX_FILE || ferror(file)) fail(-1, "invalid interface %s", path);
    } while (!feof(file));
    fclose(file);
    if (memchr(data, 0, size)) fail(-1, "invalid interface %s", path);
    data[size] = 0;
    diagnostic_source(path, data);
    return parse_interface(lex(data, &p->tokens, &p->strings));
}

static bool contract(BBImage *image, Plan *p, External *first, Node *decls,
                     char *error, size_t capacity) {
    Provider *m = first->module;
    char **names = p->manifest.names.data;
    if (m->count != (Id)p->manifest.count) {
        snprintf(error, capacity, "%s: native export count mismatch", m->name);
        return false;
    }
    size_t total = 0;
    for (Id i = 0; i < m->count; i++) total += first[i].signature->arity;
    BBParam *param = reserve(&p->params, total+1, sizeof *param, -1);
    BBSignature *out = reserve(&p->signatures, m->count, sizeof *out, -1);
    for (Id i = 0; i < m->count; i++) {
        External e = first[i];
        Signature *s = e.signature;
        Node *f = decls;
        while (f && strcmp(f->token->text, e.name)) f = f->next;
        Id j = 0;
        while (j < m->count && strcmp(names[j], e.name)) j++;
        snprintf(error, capacity, "%s.%s: incompatible native declaration", m->name, e.name);
        if (!f || j == m->count) return false;
        Id result = !strcmp(f->type->text, "none") ? BB_NONE : wire_type(type_name(f->type->text));
        if (result != s->result || !!s->effect != !!f->effect) return false;
        if (s->effect == 18 && strcmp(f->effect->text, "Error")) return false;
        if (s->effect >= 256) {
            Constant c = image->pool[image->named[s->effect-256].name];
            if (strlen(f->effect->text) != c.length ||
                memcmp(f->effect->text, image->bytes+c.start, c.length)) return false;
        }
        out[i] = (BBSignature){e.name, param, s->arity, result,
                               f->effect ? f->effect->text : "Error"};
        Node *a = f->args;
        for (Id k = 0; k < s->arity; k++) {
            Parameter v = s->params[k];
            if (!a || strcmp(a->token->text, v.name) || wire_type(type_name(a->type->text)) != v.type ||
                (Id)a->through_ref != v.mode) return false;
            *param++ = (BBParam){v.name, v.type, v.mode};
            a = a->next;
        }
        if (a) return false;
    }
    return true;
}

static bool prepare(BBImage *b, Plan *p, External *first, const char *root,
                    SourceManifest source, char *error, size_t capacity) {
    Provider *m = first->module;
    char path[PATH_MAX], directory[PATH_MAX], resolved[PATH_MAX];
    snprintf(error, capacity, "%s@%s: invalid module directory for %s", m->name, m->version, TARGET);
    if (source) {
        const char *file = source(m->name);
        if (!file || !strrchr(file, '/') || strlen(file) >= sizeof path) return false;
        strcpy(path, file);
        *strrchr(path, '/') = 0;
    } else if (snprintf(path, sizeof path, "%s/%s", root, m->name) >= (int)sizeof path) return false;
    if (!realpath(path, directory) || (!source && !inside(root, directory)) ||
        !regular(directory, "bluebird.toml", resolved)) return false;
    Token name = {0};
    strcpy(name.text, m->name); // validated identifier length in read_linkage
    Manifest *manifest = &p->manifest;
    read_manifest(manifest, resolved, &name);
    if (m->abi_minor != manifest->abi_minor) {
        snprintf(error, capacity, "%s: expected ABI 0.%u, found 0.%u",
                 m->name, m->abi_minor, manifest->abi_minor);
        return false;
    }
    if (strcmp(m->version, manifest->version)) {
        snprintf(error, capacity, "%s on %s: expected %s, found %s", m->name, TARGET,
                 m->version, manifest->version);
        return false;
    }
    const char *library = MACHINE == EM_X86_64 ? manifest->linux_x86_64 :
                          MACHINE == EM_AARCH64 ? manifest->linux_arm64 : NULL;
    if (!library || !regular(directory, library, resolved) || !valid_library(p, directory, resolved)) {
        snprintf(error, capacity, "%s@%s: missing or incompatible library for %s",
                 m->name, m->version, TARGET);
        return false;
    }
    if (!regular(directory, manifest->interface, resolved)) {
        snprintf(error, capacity, "%s: missing or invalid interface %s", m->name, manifest->interface);
        return false;
    }
    return contract(b, p, first, interface_file(p, resolved), error, capacity);
}

bool load_providers(BBImage *b, LaunchOptions options, SourceManifest source,
                    char *error, size_t capacity) {
    if (options.disabled) bb_disable_native(b);
    if (!b->externals) return true;
    if (b->native_disabled) {
        snprintf(error, capacity, "native dependencies disabled");
        return false;
    }
    char root[PATH_MAX] = {0};
    if (!source && (!options.root || !realpath(options.root, root))) {
        snprintf(error, capacity, "%s requires an explicit trusted --module-root DIR",
                 b->external[0].module->name);
        return false;
    }
    // Check the entire dependency set before dlopen can run any constructors.
    static Plan plans[MAX_PROVIDERS];
    size_t n = 0;
    for (Id i = 0; i < b->externals; i += b->external[i].module->count) {
        if (n == sizeof plans / sizeof *plans) {
            snprintf(error, capacity, "too many native modules");
            goto failed;
        }
        plans[n].fd = -1;
        if (!prepare(b, &plans[n++], &b->external[i], root, source, error, capacity)) goto failed;
    }
    if (options.deployment) {
        // Preflight never loads executable code, even from a trusted root.
        for (size_t i = 0; i < n; i++) close(plans[i].fd);
        return true;
    }
    size_t next = 0;
    for (Id i = 0; i < b->externals; i += b->external[i].module->count) {
        Provider *m = b->external[i].module;
        Plan *p = &plans[next++];
        if (!open_provider(b, p->library, m->name, m->version, m->abi_minor,
                           p->signatures.data, m->count, error, capacity)) goto failed;
    }
    // Keep descriptors distinct until every dlopen has resolved its path.
    for (size_t i = 0; i < n; i++) close(plans[i].fd);
    return true;
failed:
    for (size_t i = 0; i < n; i++)
        if (plans[i].fd >= 0) close(plans[i].fd);
    return false;
}
