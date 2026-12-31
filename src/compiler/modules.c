#define _XOPEN_SOURCE 700
#include "compiler/modules.h"
#include "runtime/class.h"
#include "compiler/manifest.h"
#include <limits.h>
#include "core/storage.h"
#include "diagnostics/error.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { const char *local; Node *function; } Import;

typedef struct {
    struct stat identity;
    const char *path;
    Buffer input, tokens, strings, imports, sibling, filename;
    int count;
    Node *first, *last;
    int loaded, standard;
    Manifest manifest;
    Buffer manifest_path, interface_path, interface_input, interface_tokens, interface_strings;
} Module;

// Bounded DFS keeps buffers stable for the storage registry and caps recursion.
enum { MAX_MODULES = 128 };
static Module files[MAX_MODULES];
static int total;
static Node *program, **tail = &program;
static const char *destination;
static const char *module_root_dir;

void set_module_root(const char *root) {
    module_root_dir = (root && *root) ? root : NULL;
}

const char *source_manifest(const char *name) {
    for (int i = 0; i < total; i++) {
        Manifest *m = &files[i].manifest;
        if (m->count && !strcmp(name, m->name)) return files[i].manifest_path.data;
    }
    return NULL;
}

int module_count(void) { return total; }
const char *module_path(int id) { return files[id].path; }
const char *module_source(int id) { return files[id].input.data ? files[id].input.data : files[id].interface_input.data; }

void select_module(int id) {
    diagnostic_source(module_path(id), module_source(id));
}

Node *imported_function(Token *name) {
    Module *m = files + name->module;
    Import *imports = m->imports.data;
    for (int i = 0; i < m->count; i++)
        if (!strcmp(imports[i].local, name->text)) return imports[i].function;
    return NULL;
}

static int same(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static Token *read_tokens(Module *m, Buffer *input, Buffer *storage, Buffer *strings) {
    struct stat info;
    if (stat(m->path, &info)) { perror(m->path); exit(1); }
    if (!S_ISREG(info.st_mode)) fail(-1, "%s: expected a regular source file", m->path);
    FILE *file = fopen(m->path, "rb");
    if (!file) { perror(m->path); exit(1); }
    enum { CHUNK = 16 * 1024 };
    size_t n = 0;
    char *source;
    do {
        source = reserve(input, n + CHUNK + 1, 1, -1);
        size_t got = fread(source + n, 1, CHUNK, file);
        const char *nul = memchr(source + n, 0, got);
        if (nul) {
            fclose(file);
            fail(-1, "%s: unexpected NUL at byte %zu", m->path, (size_t)(nul - source));
        }
        if (ferror(file)) {
            fclose(file);
            fail(-1, "%s: expected a readable text file", m->path);
        }
        n += got;
    } while (!feof(file));
    fclose(file);
    source[n] = 0;
    diagnostic_source(m->path, source);
    Token *tokens = lex(source, storage, strings);
    for (Token *t = tokens; ; t++) {
        t->module = m - files;
        if (!t->kind) break;
    }
    return tokens;
}

static Module *load(const char *path, Token *via, int standard);

int standard_module(int id) { return files[id].standard; }

// Linux source layout. Relocated compilers may specify a separate library root.
static const char *library(int offset) {
    const char *root = getenv("BLUEBIRD_STDLIB");
    if (root && *root) return root;
    static Buffer directory;
    if (!directory.data) {
        char *exe = realpath("/proc/self/exe", NULL);
        if (!exe) fail(offset, "cannot locate compiler, set BLUEBIRD_STDLIB");
        *strrchr(exe, '/') = 0;
        const char installed[] = "/../share/bluebird/std";
        char *path = reserve(&directory, strlen(exe) + sizeof installed, 1, offset);
        strcpy(path, exe);
        strcat(path, installed);
        struct stat info;
        if (stat(path, &info) || !S_ISDIR(info.st_mode))
            strcpy(path + strlen(exe), "/../bluebird/std");
        free(exe);
    }
    return directory.data;
}

static Node *import_function(Module *m, Token *file, Token *name, int standard) {
    const char *root = standard ? library(file->offset) : m->path;
    const char *slash = strrchr(root, '/');
    size_t dir = standard ? strlen(root) : slash ? (size_t)(slash + 1 - root) : 0;
    char *path = reserve(&m->sibling, dir + strlen(file->text) + 24, 1, file->offset);
    memcpy(path, root, dir);
    if (standard) path[dir++] = '/';
    size_t length = strlen(file->text);
    memcpy(path + dir, file->text, length);
    memcpy(path + dir + length, ".bb", 4);
    if (!standard) {
        struct stat info;
        int sibling_bb = !stat(path, &info);
        char *suffix = path + dir + length;
        strcpy(suffix, "/bluebird.toml");
        int sibling_pkg = !stat(path, &info);
        if (sibling_bb && sibling_pkg) fail(file->offset, "ambiguous module '%s'", file->text);
        if (!sibling_pkg) {
            if (sibling_bb) strcpy(suffix, ".bb");
            else if (module_root_dir) {
                size_t rlen = strlen(module_root_dir);
                char *rpath = reserve(&m->sibling, rlen + 1 + length + 24, 1, file->offset);
                memcpy(rpath, module_root_dir, rlen);
                rpath[rlen] = '/';
                memcpy(rpath + rlen + 1, file->text, length);
                char *rsuf = rpath + rlen + 1 + length;
                strcpy(rsuf, ".bb");
                int root_bb = !stat(rpath, &info);
                strcpy(rsuf, "/bluebird.toml");
                int root_pkg = !stat(rpath, &info);
                if (root_bb && root_pkg) fail(file->offset, "ambiguous module '%s'", file->text);
                if (!root_pkg) strcpy(rsuf, ".bb");
                path = rpath;
            } else strcpy(suffix, ".bb");
        }
    }
    if (standard) {
        struct stat info;
        if (stat(path, &info) || !S_ISREG(info.st_mode))
            fail(file->offset, "missing module '%s' at %s (set BLUEBIRD_STDLIB to the standard library directory)",
                 file->text, path);
    }
    Module *dep = load(path, file, standard);
    select_module(m - files);
    // The program list is linked in dependency order. Stop at this file's tail.
    for (Node *fn = dep->first; fn; fn = fn->next) {
        if (fn->exported && !strcmp(fn->token->text, name->text)) {
            return fn;
        }
        if (fn == dep->last) break;
    }
    fail(name->offset, "module '%s' does not export '%s'", file->text, name->text);
}

static Token *import_one(Module *m, Token *t) {
    int standard = !strcmp(t[1].text, "std") && t[2].kind == '.';
    Token *file = t + (standard ? 3 : 1);
    if (file->kind == NAME && file[1].kind == '-')
        fail(file[1].offset, "module names cannot contain hyphens");
    if (file->kind == NAME && file[1].kind == NAME && file[2].kind == NAME && file[3].kind == ',')
        fail(file[3].offset, "use one import per line");
    if (t->indent || file->kind != NAME || file[1].kind != NAME ||
        strcmp(file[1].text, "import") || file[2].kind != NAME || file[2].line != t->line)
        fail(t->offset, "expected 'from module import function' on its own line");
    Token *name = file + 2;
    if (!strcmp(name->text, "true") || !strcmp(name->text, "false"))
        fail(name->offset, "boolean literal cannot be used as an import");
    Token *local = name;
    if (name[1].kind && name[1].line == t->line) {
        if (name[1].kind != NAME || strcmp(name[1].text, "as") ||
            name[2].kind != NAME || name[2].line != t->line ||
            (name[3].kind && name[3].line == t->line))
            fail(t->offset, "expected 'from module import function' on its own line");
        local = name + 2;
        if (!strcmp(local->text, "true") || !strcmp(local->text, "false") ||
            !strcmp(local->text, "len") || type_name(local->text) || error_name(local->text))
            fail(local->offset, "reserved import alias");
    }
    if (imported_function(local)) fail(local->offset, "duplicate import '%s'", local->text);
    Node *fn = import_function(m, file, name, standard);
    Import *imports = reserve(&m->imports, m->count + 1u, sizeof *imports, name->offset);
    imports[m->count++] = (Import){local->text, fn};
    return local + 1;
}

// Only public names in the default library belong here. An explicit import
// still works for custom modules in BLUEBIRD_STDLIB.
static const struct { const char *name, *module; } defaults[] = {
    {"contains", "collections"}, {"count", "collections"},
    {"reverse", "collections"}, {"sum", "collections"},
    {"open", "io"}, {"read_text", "io"}, {"write_text", "io"}, {"append_text", "io"},
    {"min", "math"}, {"max", "math"}, {"clamp", "math"}, {"gcd", "math"},
    {"sign", "math"}, {"lcm", "math"},
    {"basename", "path"}, {"dirname", "path"}, {"join_path", "path"},
    {"starts_with", "string"}, {"ends_with", "string"}, {"find", "string"},
    {"byte_slice", "string"}, {"slice_text", "string"}, {"lower", "string"},
    {"upper", "string"}, {"replace", "string"}, {"repeat", "string"},
    {"trim", "string"}, {"split", "string"}, {"join", "string"},
};

// Keep the call cache separate from each file's explicit import namespace.
static Node *resolved_defaults[MAX_MODULES][sizeof defaults / sizeof defaults[0]];

// Resolution calls this only after checking actual bindings, including
// parameters and loop variables. Newly parsed dependencies join the tail
// of the program so the same top-level resolution pass checks their bodies.
Node *default_function(Token *name) {
    Module *m = files + name->module;
    if (m->standard) return NULL;
    for (size_t i = 0; i < sizeof defaults / sizeof defaults[0]; i++) {
        if (strcmp(name->text, defaults[i].name)) continue;
        if (resolved_defaults[name->module][i]) return resolved_defaults[name->module][i];
        // A later declaration reserves this name but is not yet callable.
        for (Node *n = m->first; n; n = n->next) {
            if ((n->form == FUNCTION || n->form == CLASS) &&
                !strcmp(n->token->text, name->text)) return NULL;
            if (n == m->last) break;
        }
        Token file = *name;
        strcpy(file.text, defaults[i].module);
        // A default call must never bind the name for bare reads or declarations.
        return resolved_defaults[name->module][i] = import_function(m, &file, name, 1);
    }
    return NULL;
}

static char *module_file(const char *path, const char *relative, Buffer *buffer, Token *via) {
    char root[PATH_MAX], actual[PATH_MAX];
    size_t n = strrchr(path, '/') - path;
    char *file = reserve(buffer, n + strlen(relative) + 2, 1, via->offset);
    memcpy(file, path, n);
    file[n] = 0;
    if (!realpath(file, root)) fail(-1, "invalid module directory");
    file[n] = '/';
    strcpy(file+n+1, relative);
    struct stat info, out;
    if (!realpath(file, actual) || strncmp(root, actual, strlen(root)) ||
        actual[strlen(root)] != '/' || stat(file,&info) || !S_ISREG(info.st_mode))
        fail(-1, "invalid module file '%s'", relative);
    if (destination && !stat(destination, &out) && same(&out, &info))
        fail(-1, "output must be distinct from imported files");
    return file;
}

static Module *load(const char *path, Token *via, int standard) {
    struct stat info, out;
    if (stat(path, &info)) {
        if (via) fail(via->offset, "missing module '%s'", via->text);
        perror(path);
        exit(1);
    }
    if (via && !S_ISREG(info.st_mode)) fail(via->offset, "expected regular module file");
    for (int i = 0; i < total; i++) {
        if (!same(&files[i].identity, &info)) continue;
        if (!files[i].loaded) fail(via->offset, "cyclic import of '%s'", via->text);
        return files + i;
    }
    if (total == MAX_MODULES) fail(via->offset, "too many modules");
    if (via && destination && !stat(destination, &out) && same(&out, &info))
        fail(via->offset, "output must be distinct from imported files");

    Module *m = &files[total++];
    m->standard = standard;
    m->identity = info;
    // An importer's sibling buffer is reused for its next import.
    Node *decls = NULL;
    Manifest *pkg = &m->manifest;
    if (via && !standard && strrchr(path, '/') &&
        !strcmp(strrchr(path, '/'), "/bluebird.toml")) {
        path = strcpy(reserve(&m->manifest_path, strlen(path)+1, 1, -1), path);
        module_file(path, "bluebird.toml", &m->interface_path, via);
        read_manifest(pkg, path, via);
        m->path = module_file(path, pkg->interface, &m->interface_path, via);
        decls = parse_interface(read_tokens(m, &m->interface_input, &m->interface_tokens, &m->interface_strings));
        if (pkg->source) m->path = module_file(path, pkg->source, &m->filename, via);
    } else m->path = strcpy(reserve(&m->filename, strlen(path)+1, 1, -1), path);
    if (!decls || pkg->source) {
        Token *t = read_tokens(m, &m->input, &m->tokens, &m->strings);
        while (t->kind == NAME && !strcmp(t->text, "from") && t[1].kind == NAME)
            t = import_one(m, t);
        m->first = parse(t);
    }
    if (decls) {
        m->first = link_interface(pkg, decls, m->first, m->interface_path.data, m->interface_input.data,
                                  m->path, m->input.data);
        select_module(m - files);
    }
    for (Node *n = m->first; n; n = n->next) {
        if (via && n->form != FUNCTION)
            fail(n->token->offset, "imported modules may only declare functions");
        m->last = n;
    }
    if (m->first) {
        *tail = m->first;
        tail = &m->last->next;
    }
    m->loaded = 1;
    return m;
}

Node *load_program(const char *path, const char *output) {
    destination = output;
    load(path, NULL, 0);
    return program;
}

// Use the same manifest, interface and mixed-definition checks as imports.
static Module *load_directory(const char *directory) {
    char path[PATH_MAX];
    if (!realpath(directory, path)) fail(-1, "cannot resolve module directory");
    const char *name = strrchr(path, '/') + 1;
    Token via = {.offset=-1};
    if (!*name || strlen(name) >= sizeof via.text || (*name >= '0' && *name <= '9') ||
        strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789") != strlen(name) ||
        !strcmp(name, "init")) fail(-1, "invalid module name");
    strcpy(via.text, name);
    if (strlen(path) + sizeof "/bluebird.toml" > sizeof path) fail(-1, "module path too long");
    strcat(path, "/bluebird.toml");
    return load(path, &via, 0);
}

Node *load_package(const char *directory) {
    // Reserve the entry module so package declarations have import semantics.
    files[0].path = directory;
    files[0].loaded = 1;
    total = 1;
    load_directory(directory);
    return program;
}

Node *load_sdk_module(const char *directory) {
    Module *m = load_directory(directory);
    if (!m->manifest.count) fail(-1, "module has no native functions");
    return m->first;
}
