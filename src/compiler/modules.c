#define _XOPEN_SOURCE 700
#include "compiler/modules.h"
#include "core/storage.h"
#include "diagnostics/error.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    struct stat identity;
    const char *path;
    Buffer input, tokens, imports, sibling, filename;
    int count;
    Node *first, *last;
    int loaded, standard;
} Module;

// Bounded DFS keeps buffers stable for the storage registry and caps recursion.
enum { MAX_MODULES = 128 };
static Module files[MAX_MODULES];
static int total;
static Node *program, **tail = &program;
static const char *destination;

int module_count(void) { return total; }
const char *module_path(int id) { return files[id].path; }
const char *module_source(int id) { return files[id].input.data; }

void select_module(int id) {
    diagnostic_source(module_path(id), module_source(id));
}

Node *imported_function(Token *name) {
    Module *m = files + name->module;
    Node **imports = m->imports.data;
    for (int i = 0; i < m->count; i++)
        if (!strcmp(imports[i]->token->text, name->text)) return imports[i];
    return NULL;
}

static int same(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static Token *read_tokens(Module *m) {
    FILE *file = fopen(m->path, "rb");
    if (!file) { perror(m->path); exit(1); }
    enum { CHUNK = 16 * 1024 };
    size_t n = 0;
    char *source;
    do {
        source = reserve(&m->input, n + CHUNK + 1, 1, -1);
        size_t got = fread(source + n, 1, CHUNK, file);
        if (ferror(file) || memchr(source + n, 0, got)) {
            fclose(file);
            fail(-1, "expected a readable text file");
        }
        n += got;
    } while (!feof(file));
    fclose(file);
    source[n] = 0;
    select_module(m - files);
    Token *tokens = lex(source, &m->tokens);
    for (Token *t = tokens; t->kind; t++) t->module = m - files;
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
        const char suffix[] = "/../bluebird/std";
        char *path = reserve(&directory, strlen(exe) + sizeof suffix, 1, offset);
        strcpy(path, exe);
        strcat(path, suffix);
        free(exe);
    }
    return directory.data;
}

static void import_function(Module *m, Token *file, Token *name, int standard) {
    const char *root = standard ? library(file->offset) : m->path;
    const char *slash = strrchr(root, '/');
    size_t dir = standard ? strlen(root) : slash ? (size_t)(slash + 1 - root) : 0;
    char *path = reserve(&m->sibling, dir + strlen(file->text) + 5, 1, file->offset);
    memcpy(path, root, dir);
    if (standard) path[dir++] = '/';
    sprintf(path + dir, "%s.bb", file->text);
    Module *dep = load(path, file, standard);
    select_module(m - files);
    // The program list is linked in dependency order. Stop at this file's tail.
    for (Node *fn = dep->first; fn; fn = fn->next) {
        if (fn->exported && !strcmp(fn->token->text, name->text)) {
            Node **imports = reserve(&m->imports, m->count + 1u, sizeof *imports, name->offset);
            imports[m->count++] = fn;
            return;
        }
        if (fn == dep->last) break;
    }
    fail(name->offset, "module '%s' does not export '%s'", file->text, name->text);
}

static Token *import_one(Module *m, Token *t) {
    int standard = !strcmp(t[1].text, "std") && t[2].kind == '.';
    Token *file = t + (standard ? 3 : 1);
    if (t->indent || file->kind != NAME || file[1].kind != NAME ||
        strcmp(file[1].text, "import") || file[2].kind != NAME || file[2].line != t->line ||
        (file[3].kind && file[3].line == t->line))
        fail(t->offset, "expected 'from module import function' on its own line");
    Token *name = file + 2;
    if (imported_function(name)) fail(name->offset, "duplicate import '%s'", name->text);

    import_function(m, file, name, standard);
    return name + 1;
}

// Only public names in the default library belong here. An explicit import
// still works for custom modules in BLUEBIRD_STDLIB.
static const struct { const char *name, *module; } defaults[] = {
    {"contains", "collections"}, {"count", "collections"},
    {"reverse", "collections"}, {"sum", "collections"},
    {"read_text", "io"}, {"write_text", "io"}, {"append_text", "io"},
    {"min", "math"}, {"max", "math"}, {"clamp", "math"}, {"gcd", "math"},
    {"basename", "path"}, {"dirname", "path"}, {"join_path", "path"},
    {"starts_with", "string"}, {"ends_with", "string"}, {"find", "string"},
    {"trim", "string"}, {"split", "string"}, {"join", "string"},
};

static void import_defaults(Module *m, Token *tokens) {
    // Record just the first call per name. Method names, strings and
    // declarations aren't calls, even if followed by parentheses.
    enum { COUNT = sizeof defaults / sizeof defaults[0] };
    Token *calls[COUNT] = {0};
    for (Token *t = tokens; t->kind; t++) {
        if (!t->bare_call) continue;
        for (int i = 0; i < COUNT; i++)
            if (!calls[i] && !strcmp(t->text, defaults[i].name)) calls[i] = t;
    }
    for (Node *n = m->first; n; n = n->next) {
        if (n->form != FUNCTION && n->form != CLASS) continue;
        for (int i = 0; i < COUNT; i++)
            if (calls[i] && !strcmp(n->token->text, defaults[i].name)) calls[i] = NULL;
    }
    for (int i = 0; i < COUNT; i++) {
        Token *name = calls[i];
        if (!name || imported_function(name)) continue;
        Token file = *name;
        strcpy(file.text, defaults[i].module);
        import_function(m, &file, name, 1);
    }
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
    m->path = strcpy(reserve(&m->filename, strlen(path)+1, 1, -1), path);
    Token *t = read_tokens(m);
    while (t->kind == NAME && !strcmp(t->text, "from") && t[1].kind == NAME)
        t = import_one(m, t);
    m->first = parse(t);
    for (Node *n = m->first; n; n = n->next) {
        if (via && n->form != FUNCTION)
            fail(n->token->offset, "imported modules may only declare functions");
        m->last = n;
    }
    if (!standard) import_defaults(m, t);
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
