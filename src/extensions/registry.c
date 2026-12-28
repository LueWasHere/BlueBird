#include "extensions/private.h"
#include <stdatomic.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// IDs never repeat, even after an image or owning thread is gone.
uint64_t native_id(void) {
    static _Atomic uint64_t next = 1;
    uint64_t id = atomic_load(&next);
    while (id && !atomic_compare_exchange_weak(&next, &id, id + 1)) {}
    return id;
}

uint64_t native_thread(void) {
    static _Thread_local uint64_t id;
    if (!id) id = native_id();
    return id;
}

BBStatus native_fail(NativeRuntime *r, const char *message) {
    if (r && !r->error[0]) snprintf(r->error, sizeof r->error, "%s", message);
    return BB_PANIC;
}

const char *bb_native_error(BBImage *b) {
    return b->native ? b->native->error : "native runtime unavailable";
}

static char *copy_name(const char *s) {
    if (!s || !*s) return NULL;
    size_t len = strlen(s) + 1;
    char *copy = malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

Id native_error_type(BBImage *b, const char *name, bool unrestricted) {
    if (!name) return 0;
    if (!strcmp(name, "Error")) return 18;
    size_t length = strlen(name);
    for (Id i = 0; i < b->types; i++) {
        if (b->named[i].kind != 2) continue;
        Constant c = b->pool[b->named[i].name];
        if (length == c.length && !memcmp(name, b->bytes + c.start, length)) return i + 256;
    }
    // Runtime-only names follow the immutable bytecode descriptor range.
    if (!unrestricted || length <= 5 || length >= 128 ||
        name[0] < 'A' || name[0] > 'Z' || strcmp(name + length - 5, "Error") ||
        strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != length)
        return 0;
    for (Id i = 0; i < b->runtime_error_count; i++)
        if (!strcmp(name, b->runtime_errors[i])) return 256 + b->types + i;
    if (b->runtime_error_count >= MAX_SLOTS) return 0;
    if (!b->runtime_errors)
        b->runtime_errors = calloc(MAX_SLOTS, sizeof *b->runtime_errors);
    if (!b->runtime_errors) return 0;
    char *copy = copy_name(name);
    if (!copy) return 0;
    Id index = b->runtime_error_count++;
    b->runtime_errors[index] = copy;
    return 256 + b->types + index;
}

static void dispose(BBModule *m) {
    if (m->shutdown) m->shutdown(m->state);
    for (size_t i = 0; m->functions && i < m->count; i++) {
        free(m->functions[i].name);
        NativeFunction *fn = m->functions+i;
        for (size_t j = 0; fn->params && j < fn->count; j++)
            free((void *)fn->params[j].name);
        free(fn->params);
    }
    free(m->functions);
    free((void *)m->version);
    free(m->name);
    if (m->library) dlclose(m->library);
    free(m);
}

static bool supported_type(const BBModule *m, uint32_t type) {
    return (type && type <= BB_DICT) || type == BB_CALLABLE ||
           (type == BB_RESOURCE && m->abi_minor >= BB_ABI_V2_MINOR) ||
           (type == BB_BYTES && m->abi_minor == BB_ABI_V3_MINOR);
}

static bool bind_export(BBModule *m, const BBExport *entry) {
    const BBSignature *s = &entry->signature;
    if (!s->name || !entry->function || s->count > MAX_SLOTS ||
        (s->count && !s->params) || !s->effect) return false;
    size_t i = 0;
    while (i < m->count && strcmp(m->expected[i].name, s->name)) i++;
    if (i == m->count || m->functions[i].function) return false;
    const BBSignature *want = &m->expected[i];
    NativeFunction *fn = m->functions + i;
    if (s->count != want->count || s->result != want->result ||
        (s->result != BB_NONE && !supported_type(m, s->result)) ||
        strcmp(s->effect, want->effect)) return false;
    fn->effect = native_error_type(m->image, s->effect, false);
    fn->name = copy_name(s->name);
    if (!fn->effect || !fn->name) return false;
    fn->function = entry->function;
    fn->result = s->result;
    fn->count = s->count;
    if (s->count) {
        fn->params = calloc(s->count, sizeof *fn->params);
        if (!fn->params) return false;
    }
    for (size_t j = 0; j < s->count; j++) {
        BBParam a = s->params[j], p = want->params[j];
        if (!a.name || !*a.name || !p.name || strcmp(a.name,p.name) ||
            !supported_type(m, a.type) || a.type != p.type ||
            a.mode > BB_REF || a.mode != p.mode) return false;
        for (size_t k = 0; k < j; k++)
            if (!strcmp(a.name, s->params[k].name)) return false;
        fn->params[j] = (BBParam){copy_name(a.name), a.type, a.mode};
        if (!fn->params[j].name) return false;
    }
    return true;
}

static _Thread_local BBModule *builder;

BBStatus native_define(BBModule *m, const char *name, const char *version,
                       const BBExport *exports, size_t count, void *state, BBShutdown shutdown) {
    if (!m || m != builder) return BB_PANIC;
    if (m->defined) { m->failed = true; return BB_PANIC; }
    m->defined = true;
    m->state = state;
    m->shutdown = shutdown;
    m->failed = true;
    if (!name || strcmp(name, m->name) || !version || strcmp(version, m->version) ||
        !exports || count != m->count) return BB_PANIC;
    for (size_t i = 0; i < count; i++)
        if (!bind_export(m, &exports[i])) return BB_PANIC;
    m->failed = false;
    return BB_OK;
}

static BBStatus register_provider(BBImage *b, const char *name, const char *version,
                                  const BBSignature *expected, size_t count,
                                  BBInit init, BBInitV2 init_v2, BBInitV3 init_v3) {
    uint64_t owner = native_thread();
    if (!owner || builder || !b || b->native_disabled || (!init && !init_v2 && !init_v3) || !name || !version || !*version ||
        !expected || !count || count > MAX_SLOTS) return BB_PANIC;
    if (!b->native) {
        b->native = calloc(1, sizeof *b->native);
        if (!b->native) return BB_PANIC;
        b->native->owner = owner;
    }
    NativeRuntime *r = b->native;
    if (r->owner != owner || r->active || r->initializing) return BB_PANIC;
    r->error[0] = 0;
    for (BBModule *m = r->modules; m; m = m->next)
        if (!strcmp(name, m->name)) return native_fail(r, "duplicate native module");
    for (size_t i = 0; i < count; i++) {
        const BBSignature *s = expected + i;
        if (!s->name || !s->effect || (s->count && !s->params))
            return native_fail(r, "invalid native contract");
    }
    BBModule *m = calloc(1, sizeof *m);
    if (!m) return native_fail(r, "allocation failed");
    m->image = b;
    m->abi_minor = init_v3 ? BB_ABI_V3_MINOR : init_v2 ? BB_ABI_V2_MINOR : BB_ABI_MINOR;
    m->name = copy_name(name);
    m->version = copy_name(version);
    m->expected = expected;
    m->count = count;
    m->functions = calloc(count, sizeof *m->functions);
    r->initializing = true;
    builder = m;
    bool ok = m->name && m->version && m->functions &&
              (init_v3 ? init_v3(bb_native_api_v3(), m) :
               init_v2 ? init_v2(bb_native_api_v2(), m) : init(bb_native_api(), m)) == BB_OK &&
              m->defined && !m->failed;
    builder = NULL;
    if (ok) {
        m->expected = NULL;
        m->next = r->modules;
        r->modules = m;
    } else dispose(m);
    r->initializing = false;
    return ok ? BB_OK : native_fail(r, "native registration or signature mismatch");
}

BBStatus bb_native_register(BBImage *b, const char *name, const char *version,
                            const BBSignature *expected, size_t count, BBInit init) {
    return register_provider(b, name, version, expected, count, init, NULL, NULL);
}

BBStatus bb_native_register_v2(BBImage *b, const char *name, const char *version,
                               const BBSignature *expected, size_t count, BBInitV2 init) {
    return register_provider(b, name, version, expected, count, NULL, init, NULL);
}

BBStatus bb_native_register_v3(BBImage *b, const char *name, const char *version,
                               const BBSignature *expected, size_t count, BBInitV3 init) {
    return register_provider(b, name, version, expected, count, NULL, NULL, init);
}

size_t bb_native_retained(BBImage *b) {
    return b->native ? b->native->count : 0;
}

void bb_native_shutdown(BBImage *b) {
    NativeRuntime *r = b->native;
    if (!r || r->owner != native_thread() || r->active || r->initializing) return;
    r->initializing = true;
    if (r->count && b->trace_gc)
        fprintf(stderr, "gc native retained at shutdown=%zu\n", r->count);
    while (r->retained) {
        Root *root = r->retained;
        r->retained = root->next;
        free(root);
    }
    r->count = 0;
    // Resource finalizers need live provider state and mapped code.
    bb_collect(b, NULL, NULL);
    // Keep every library mapped while shutdown hooks still own native state.
    for (BBModule *m = r->modules; m; m = m->next) {
        if (m->shutdown) m->shutdown(m->state);
        m->shutdown = NULL;
    }
    while (r->modules) {
        BBModule *m = r->modules;
        r->modules = m->next;
        dispose(m);
    }
    b->native = NULL;
    free(r);
}

void bb_disable_native(BBImage *b) { b->native_disabled = true; }

// Resolve every export before running any user code, including unused ones.
void bb_link_native(BBImage *b) {
    if (!b->externals) return;
    if (b->native_disabled) reject(b, "native dependencies disabled");
    NativeRuntime *r = b->native;
    if (r && r->owner != native_thread()) reject(b, "wrong native thread");
    for (Id i = 0; i < b->externals; i++) {
        External e = b->external[i];
        Signature *s = e.signature;
        BBModule *m = r ? r->modules : NULL;
        while (m && strcmp(m->name, e.module->name)) m = m->next;
        if (m && m->abi_minor == e.module->abi_minor &&
            !strcmp(m->version, e.module->version) && m->count == e.module->count) {
            size_t j = 0;
            while (j < m->count && strcmp(m->functions[j].name, e.name)) j++;
            if (j < m->count) {
                NativeFunction *f = &m->functions[j];
                if (f->result == s->result && f->effect == (s->effect ? s->effect : 18) &&
                    f->count == s->arity) {
                    Id k = 0;
                    for (; k < s->arity; k++) {
                        BBParam a = f->params[k];
                        Parameter p = s->params[k];
                        if (a.type != p.type || a.mode != p.mode || strcmp(a.name,p.name)) break;
                    }
                    if (k == s->arity) continue;
                }
            }
        }
        char msg[384];
        snprintf(msg, sizeof msg, "missing or incompatible native provider %s@%s.%s",
                 e.module->name, e.module->version, e.name);
        reject(b, msg);
    }
}
