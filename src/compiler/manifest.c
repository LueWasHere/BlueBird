#define _POSIX_C_SOURCE 200809L
#include "compiler/manifest.h"
#include "core/version.h"
#include "diagnostics/error.h"
#include <stdio.h>
#include <string.h>
#include <iconv.h>
#include <errno.h>

// Helpers parse a mutable copy while diagnostics retain the original lines.
static int field_offset;

static char *trim(char *p) {
    p += strspn(p, " \t");
    size_t n = strlen(p);
    while (n && (p[n-1] == ' ' || p[n-1] == '\t' || p[n-1] == '\r')) p[--n] = 0;
    return p;
}

static char *quoted(char *p) {
    size_t n = strlen(p);
    if (n < 3 || p[0] != '"' || p[n-1] != '"') fail(field_offset, "expected quoted value");
    p[n-1] = 0;
    for (char *s = ++p; *s; s++)
        if (*s < 32 || *s > 126 || *s == '"' || *s == 92) fail(field_offset, "invalid manifest string");
    return p;
}

static char *path_value(char *p, const char *suffix) {
    char *s = quoted(p);
    size_t n = strlen(s), k = strlen(suffix);
    if (n <= k || strcmp(s+n-k, suffix)) fail(field_offset, "invalid module file extension");
    for (char *part = s; *part;) {
        size_t len = strspn(part, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-");
        if (!len || (len <= 2 && strspn(part, ".") == len) ||
            (part[len] && part[len] != '/')) fail(field_offset, "invalid module path");
        part += len;
        if (*part) part++;
    }
    return s;
}

static void functions(Manifest *m, char *p) {
    size_t n = strlen(p);
    if (n < 4 || *p != '[' || p[n-1] != ']') fail(field_offset, "expected native function list");
    p[n-1] = 0;
    p++;
    for (;;) {
        char *end = strchr(p, ',');
        if (end) *end = 0;
        char *name = quoted(trim(p));
        char **names = reserve(&m->names, m->count+1, sizeof *names, -1);
        for (int i = 0; i < m->count; i++)
            if (!strcmp(name, names[i])) fail(field_offset, "duplicate native function");
        names[m->count++] = name;
        if (!end) break;
        p = end+1;
    }
}

void read_manifest(Manifest *m, const char *path, Token *via) {
    FILE *fp = fopen(path, "rb");
    if (!fp) fail(via->offset, "cannot read manifest");
    char *buf = reserve(&m->data, 2 * 65538, 1, -1);
    size_t n = fread(buf, 1, 65537, fp);
    int bad = ferror(fp);
    fclose(fp);
    if (bad || n > 65536 || memchr(buf, 0, n)) fail(via->offset, "invalid manifest");
    buf[n] = 0;
    char *original = buf + n + 1;
    memcpy(original, buf, n + 1);
    diagnostic_source(path, original);
    field_offset = 0;
    // Validate bytes independently of the locale used for diagnostic widths.
    iconv_t decoder = iconv_open("UTF-32LE", "UTF-8");
    if (decoder == (iconv_t)-1) fail(0, "UTF-8 decoder unavailable");
    char *cursor = buf;
    size_t remaining = n;
    while (remaining) {
        char chunk[4096], *out = chunk;
        size_t space = sizeof chunk;
        if (iconv(decoder, &cursor, &remaining, &out, &space) == (size_t)-1 && errno != E2BIG) {
            iconv_close(decoder);
            fail(cursor - buf, "invalid UTF-8 in manifest");
        }
    }
    iconv_close(decoder);
    int table = 0, seen = 0, format = 0, abi = 0, targets = 0;
    char *save;
    for (char *p = strtok_r(buf, "\n", &save); p; p = strtok_r(NULL, "\n", &save)) {
        p = trim(p);
        field_offset = (int)(p - buf);
        if (!*p || *p == '#') continue;
        if (*p == '[') {
            table = !strcmp(p, "[module]") ? 1 : !strcmp(p, "[native]") ? 2 :
                    !strcmp(p, "[native.targets]") ? 4 : 0;
            if (!table || (seen & table)) fail(field_offset, "unknown or repeated table");
            seen |= table;
            continue;
        }
        char *v = strchr(p, '=');
        if (!v) fail(field_offset, "expected assignment");
        *v++ = 0;
        v = trim(v);
        p = trim(p);
        field_offset = (int)(p - buf);
        if (!table && !strcmp(p,"format") && !strcmp(v,"1") && !format) format = 1;
        else if (table == 1 && !strcmp(p,"name") && !m->name) m->name = quoted(v);
        else if (table == 1 && !strcmp(p,"version") && !m->version) m->version = quoted(v);
        else if (table == 1 && !strcmp(p,"interface") && !m->interface) m->interface = path_value(v,".bbi");
        else if (table == 1 && !strcmp(p,"source") && !m->source) m->source = path_value(v,".bb");
        else if (table == 2 && !strcmp(p,"abi") && !abi) {
            char *actual = quoted(v);
            if (!strcmp(actual, "0.1")) m->abi_minor = 1;
            else if (!strcmp(actual, "0.2")) m->abi_minor = 2;
            else if (!strcmp(actual, "0.3")) m->abi_minor = 3;
            else fail(field_offset, "%s: unsupported ABI %s", via->text, actual);
            abi = 1;
        }
        else if (table == 2 && !strcmp(p,"functions") && !m->count) functions(m,v);
        else if (table == 4) {
            int bit = !strcmp(p,"linux-arm64") ? 1 : !strcmp(p,"linux-x86_64") ? 2 : 0;
            if (!bit || (targets & bit)) fail(field_offset, "invalid native target");
            targets |= bit;
            char **target = bit == 1 ? &m->linux_arm64 : &m->linux_x86_64;
            *target = path_value(v,".so");
        } else fail(field_offset, "invalid or repeated manifest field '%s'", p);
    }
    if (!format || !m->name || strcmp(via->text,m->name) || !m->version ||
        !valid_version(m->version) || !m->interface ||
        !(seen == 1 ? m->source != NULL : seen == 7 && targets && abi && m->count))
        fail((int)n, "invalid module manifest");
}

static int matches(Node *a, Node *b) {
    if (!b->exported || !b->type || strcmp(a->type->text,b->type->text) ||
        strcmp(a->effect ? a->effect->text : "", b->effect ? b->effect->text : "")) return 0;
    Node *p = a->args, *q = b->args;
    for (; p && q; p = p->next, q = q->next)
        if (!q->type || p->through_ref != q->through_ref ||
            strcmp(p->token->text,q->token->text) || strcmp(p->type->text,q->type->text)) return 0;
    return !p && !q;
}

Node *link_interface(Manifest *m, Node *decls, Node *source,
                     const char *interface_path, const char *interface_text,
                     const char *source_path, const char *source_text) {
    diagnostic_source(interface_path, interface_text);
    char **names = m->names.data;
    for (int i = 0; i < m->count; i++) {
        Node *f = decls;
        while (f && strcmp(f->token->text,names[i])) f = f->next;
        if (!f) fail(-1, "missing native declaration '%s'", names[i]);
        f->provider = m->name;
        f->version = m->version;
        f->abi_minor = m->abi_minor;
        if (m->abi_minor < 3) {
            if (!strcmp(f->type->text, "bytes"))
                fail(f->type->offset, "native bytes result requires ABI 0.3");
            for (Node *a = f->args; a; a = a->next)
                if (!strcmp(a->type->text, "bytes"))
                    fail(a->type->offset, "native bytes parameter requires ABI 0.3");
        }
        if (m->abi_minor == 1) {
            if (!strcmp(f->type->text, "resource"))
                fail(f->type->offset, "native resource result requires ABI 0.2");
            for (Node *a = f->args; a; a = a->next)
                if (!strcmp(a->type->text, "resource"))
                    fail(a->type->offset, "native resource parameter requires ABI 0.2");
        }
    }
    if (source) diagnostic_source(source_path, source_text);
    for (Node *b = source; b; b = b->next) {
        Node *f = decls;
        while (f && strcmp(f->token->text,b->token->text)) f = f->next;
        if (b->form != FUNCTION || (!f && b->exported))
            fail(b->token->offset, "unexpected module definition '%s'", b->token->text);
        if (!f) continue;
        if (f->provider || f->function || !matches(f,b))
            fail(b->token->offset, "conflicting definition '%s' (interface %s line %d)",
                 b->token->text, m->interface, f->token->line);
        f->function = b;
    }
    diagnostic_source(interface_path, interface_text);
    while (decls) {
        Node *f = decls;
        decls = f->next;
        if (f->provider) { f->next = source; source = f; }
        else if (!f->function) fail(f->token->offset, "missing implementation '%s'", f->token->text);
    }
    return source;
}
