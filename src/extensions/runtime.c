#include "extensions/private.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct BBContext {
    BBContext *parent;
    unsigned depth;
    BBImage *image;
    BBModule *module;
    NativeFunction *fn;
    Frame *frame;
    Scalar *globals;
    Root *locals;
    size_t count;
    BBHandle *args;
    Scalar returned;
    bool completed;
    BBStatus status;
    jmp_buf trap;
};

// Check TLS before dereferencing an extension-supplied context. Outside
// this synchronous invocation no operation can use its local tokens.
static _Thread_local BBContext *active;

static BBStatus fail(BBContext *c, const char *message) {
    c->status = BB_PANIC;
    return native_fail(c->image->native, message);
}

// Each entry catches VM faults inside the API. The provider never has to
// unwind past a resource it owns. Only the current API entry can call reject.
#define ENTER(c) do { \
    if (!(c) || (c) != active) return BB_PANIC; \
    if ((c)->completed || (c)->status != BB_OK) return fail(c, "native call already completed"); \
    if (setjmp((c)->trap)) return fail(c, "native operation failed"); \
} while (0)

static _Noreturn void fault(BBContext *c, const char *message) {
    reject(c->image, message);
}

static void require(BBContext *c, const void *ptr) {
    if (!ptr) fault(c, "missing output pointer");
}

static Root *lookup_root(BBContext *c, BBHandle h) {
    for (Root *root = c->locals; root; root = root->next)
        if (h.token == root->token) return root;
    fault(c, "invalid or expired local handle");
}

static Scalar lookup(BBContext *c, BBHandle h) {
    return lookup_root(c, h)->value;
}

static uint64_t root_value(BBContext *c, Root **head, size_t *count, Scalar value) {
    if (*count >= MAX_SLOTS * 4) fault(c, "native root limit exceeded");
    uint64_t id = native_id();
    if (!id) fault(c, "native handle space exhausted");
    Root *r = malloc(sizeof *r);
    if (!r) fault(c, "native handle allocation failed");
    *r = (Root){.next=*head, .token=id, .value=value};
    bb_retain(value);
    *head = r;
    (*count)++;
    return id;
}

static BBStatus local(BBContext *c, Scalar value, BBHandle *out) {
    require(c, out);
    out->token = root_value(c, &c->locals, &c->count, value);
    return BB_OK;
}

// Each resource owns one provider payload. Closing invalidates all aliases
// immediately, but a suspended native call may still hold a borrowed pointer.
typedef struct {
    BBModule *owner;
    void *payload;
    BBShutdown destroy;
    Id kind, pins;
    bool closed;
} Resource;

static void dispose_resource(Resource *resource) {
    if (!resource->payload || resource->pins) return;
    void *payload = resource->payload;
    resource->payload = NULL;
    // A destructor can run during collect() or close(). Never lend it the
    // triggering call's API context or allow entry into its runtime.
    BBContext *saved = active;
    NativeRuntime *runtime = resource->owner->image->native;
    bool initializing = runtime->initializing;
    runtime->initializing = true;
    active = NULL;
    resource->destroy(payload);
    active = saved;
    runtime->initializing = initializing;
}

void bb_native_finalize(HeapObject *object) {
    dispose_resource((Resource *)object->items);
}

static BBStatus native_resource_adopt(BBContext *c, Id kind, void *payload, BBShutdown destroy,
                               BBHandle *out) {
    ENTER(c);
    if (!kind || !payload || !destroy || !out) return fail(c, "invalid native resource");
    HeapObject *object = bb_object(c->image, 0, sizeof(Resource));
    // Root creation can fail. Leave ownership with the provider until it succeeds.
    local(c, (Scalar){.type=RESOURCE, .owned=1, .object=object}, out);
    Resource resource = {.owner=c->module, .payload=payload, .destroy=destroy, .kind=kind};
    memcpy(object->items, &resource, sizeof resource);
    bb_set_finalizer(c->image, object, FINALIZE_RESOURCE);
    return BB_OK;
}

static Resource *checked_resource(BBContext *c, Root *root, Id kind) {
    if (root->value.type != RESOURCE) return NULL;
    Resource *resource = (Resource *)root->value.object->items;
    return resource->owner == c->module && resource->kind == kind ? resource : NULL;
}

static BBStatus native_resource_borrow(BBContext *c, BBHandle h, Id kind, void **out) {
    ENTER(c);
    require(c, out);
    *out = NULL;
    Root *root = lookup_root(c, h);
    Resource *resource = checked_resource(c, root, kind);
    if (!resource) return fail(c, "foreign resource or incorrect kind");
    if (resource->closed) return BB_OK; // Provider can raise a domain-specific error.
    if (!root->pinned) {
        root->pinned = true;
        resource->pins++;
    }
    *out = resource->payload;
    return BB_OK;
}

static BBStatus native_resource_close(BBContext *c, BBHandle h, Id kind) {
    ENTER(c);
    Resource *resource = checked_resource(c, lookup_root(c, h), kind);
    if (!resource) return fail(c, "foreign resource or incorrect kind");
    resource->closed = true;
    dispose_resource(resource);
    return BB_OK;
}

static Scalar string_value(BBContext *c, const char *data, size_t n) {
    if (!data && n) fault(c, "missing string bytes");
    HeapObject *o = bb_object(c->image, 0, n);
    if (n) memcpy(o->items, data, n);
    return (Scalar){.type=STRING, .length=(Id)n, .owned=1, .object=o};
}

static BBStatus state(BBContext *c, void **out) {
    ENTER(c);
    require(c, out);
    *out = c->module->state;
    return BB_OK;
}

static BBStatus arg(BBContext *c, size_t i, BBHandle *out) {
    ENTER(c);
    require(c, out);
    if (i >= c->fn->count) return fail(c, "argument out of bounds");
    *out = c->args[i];
    return BB_OK;
}

static BBStatus integer(BBContext *c, int64_t v, BBHandle *out) {
    ENTER(c);
    return local(c, (Scalar){.type=SIGNED, .i=v}, out);
}

static BBStatus unsigned_integer(BBContext *c, uint64_t v, BBHandle *out) {
    ENTER(c);
    return local(c, (Scalar){.type=UNSIGNED, .u=v}, out);
}

static BBStatus floating(BBContext *c, double v, BBHandle *out) {
    ENTER(c);
    if (!isfinite(v)) return fail(c, "nonfinite float");
    return local(c, (Scalar){.type=FLOATING, .real=v}, out);
}

static BBStatus boolean(BBContext *c, uint32_t v, BBHandle *out) {
    ENTER(c);
    if (v > 1) return fail(c, "invalid boolean");
    return local(c, (Scalar){.type=BOOLEAN, .i=v}, out);
}

static BBStatus string(BBContext *c, const char *data, size_t n, BBHandle *out) {
    ENTER(c);
    return local(c, string_value(c, data, n), out);
}

#define GETTER(name, type, tag, field) \
static BBStatus name(BBContext *c, BBHandle h, type *out) { \
    ENTER(c); \
    require(c, out); \
    *out = bb_constrain(c->image, tag, lookup(c, h)).field; \
    return BB_OK; \
}
GETTER(as_i64, int64_t, SIGNED, i)
GETTER(as_u64, uint64_t, UNSIGNED, u)
GETTER(as_f64, double, FLOATING, real)
GETTER(as_bool, uint32_t, BOOLEAN, i)

static BBStatus view(BBContext *c, BBHandle h, const char **data, size_t *size) {
    ENTER(c);
    require(c, data);
    require(c, size);
    Scalar v = bb_constrain(c->image, STRING, lookup(c, h));
    *data = (const char *)bb_bytes(v);
    *size = v.length;
    return BB_OK;
}

static BBStatus list(BBContext *c, BBHandle *out) {
    ENTER(c);
    return local(c, (Scalar){.type=LIST, .owned=1, .object=bb_object(c->image,0,0)}, out);
}

static BBStatus dictionary(BBContext *c, BBHandle *out) {
    ENTER(c);
    return local(c, (Scalar){.type=DICT, .owned=1, .object=bb_object(c->image,0,0)}, out);
}

static BBStatus length(BBContext *c, BBHandle h, size_t *out) {
    ENTER(c);
    require(c, out);
    Scalar v = lookup(c, h);
    *out = bb_collection(c->image, 0x75, NULL, 0, v, v, v).i;
    return BB_OK;
}

static BBStatus get(BBContext *c, BBHandle h, BBHandle key, BBHandle *out) {
    ENTER(c);
    Scalar v = lookup(c, h), k = lookup(c, key);
    return local(c, bb_collection(c->image, 0x72, NULL, 0, v, k, k), out);
}

static Scalar value(BBContext *c, BBHandle h) {
    Scalar v = lookup(c, h);
    if (v.type == ALIAS) fault(c, "read reference before passing by value");
    return v;
}

static BBStatus put(BBContext *c, BBHandle h, BBHandle key, BBHandle item, BBHandle *out) {
    ENTER(c);
    Scalar v = lookup(c, h), k = value(c, key), x = value(c, item);
    return local(c, bb_collection(c->image, 0x73, NULL, 0, v, k, x), out);
}

static BBStatus append(BBContext *c, BBHandle h, BBHandle item, BBHandle *out) {
    ENTER(c);
    Scalar v = lookup(c, h), x = value(c, item);
    return local(c, bb_collection(c->image, 0x74, NULL, 0, v, x, x), out);
}

static Scalar reference(BBContext *c, Scalar v) {
    if (v.type != ALIAS) fault(c, "expected reference");
    Scalar ref = bb_target(v);
    if (ref.readonly) fault(c, "immutable reference");
    return ref;
}

static BBStatus read_ref(BBContext *c, BBHandle h, BBHandle *out) {
    ENTER(c);
    return local(c, bb_copy(c->image, bb_read(reference(c, lookup(c,h)))), out);
}

static BBStatus write_ref(BBContext *c, BBHandle h, BBHandle item) {
    ENTER(c);
    HeapObject *o = reference(c, lookup(c,h)).object;
    bb_store(c->image, o->items, o->binding, value(c, item));
    return BB_OK;
}

static BBStatus retain(BBContext *c, BBHandle h, BBPersistent *out) {
    ENTER(c);
    require(c, out);
    NativeRuntime *r = c->image->native;
    out->token = root_value(c, &r->retained, &r->count, lookup(c, h));
    return BB_OK;
}

static BBStatus borrow(BBContext *c, BBPersistent h, BBHandle *out) {
    ENTER(c);
    for (Root *p = c->image->native->retained; p; p = p->next)
        if (p->token == h.token) return local(c, p->value, out);
    return fail(c, "invalid persistent handle");
}

static BBStatus release(BBContext *c, BBPersistent h) {
    if (!c || c != active) return BB_PANIC;
    NativeRuntime *r = c->image->native;
    for (Root **p = &r->retained; *p; p = &(*p)->next) {
        if ((*p)->token != h.token) continue;
        Root *old = *p;
        *p = old->next;
        free(old);
        r->count--;
        return BB_OK;
    }
    return fail(c, "invalid persistent handle");
}

void bb_native_mark(BBImage *b, HeapObject **gray, void (*mark)(HeapObject **, Scalar)) {
    NativeRuntime *r = b->native;
    for (Root *p = r->retained; p; p = p->next) mark(gray, p->value);
    for (BBContext *c = r->active; c; c = c->parent) {
        for (Root *p = c->locals; p; p = p->next) mark(gray, p->value);
        mark(gray, c->returned);
    }
}

static BBStatus collect(BBContext *c) {
    ENTER(c);
    bb_collect(c->image, c->frame, c->globals);
    return BB_OK;
}

static BBStatus result(BBContext *c, BBHandle h) {
    ENTER(c);
    if (c->fn->result == NONE) return fail(c, "unexpected result");
    c->returned = bb_copy(c->image, bb_constrain(c->image, c->fn->result, value(c,h)));
    c->completed = true;
    return BB_OK;
}

static BBStatus finish(BBContext *c) {
    ENTER(c);
    if (c->fn->result != NONE) return fail(c, "missing result");
    c->completed = true;
    return BB_OK;
}

static BBStatus raise_error(BBContext *c, const char *name, const char *bytes, size_t n) {
    ENTER(c);
    Id type = bb_error_type(c->image, name, c->fn->effect == 18);
    if (!type || (c->fn->effect != 18 && c->fn->effect != type))
        return fail(c, "undeclared or unknown error");
    c->returned = string_value(c, bytes, n);
    c->returned.type = type;
    c->completed = true;
    c->status = BB_THROW;
    return BB_THROW;
}

static BBStatus panic_error(BBContext *c, const char *message, size_t n) {
    ENTER(c);
    if (!message || !n) return fail(c, "native panic");
    NativeRuntime *r = c->image->native;
    size_t length = n < sizeof r->error ? n : sizeof r->error - 1;
    memcpy(r->error, message, length);
    r->error[length] = 0;
    return fail(c, "native panic");
}

// VM faults stop here. The extension that initiated this callback still
// owns its C resources and must receive control back to release them.
static BBStatus callback(BBContext *c, BBHandle function, const BBHandle *handles,
                         size_t count, BBHandle *out) {
    if (!c || c != active) return BB_PANIC;
    if (c->completed || c->status != BB_OK) return fail(c, "native call already completed");
    if (!c->frame || count > MAX_SLOTS || (count && !handles))
        return fail(c, "invalid callback arguments");
    BBImage *b = c->image;
    Block *mark = b->blocks;
    FrameSlab *saved_slab = b->frame_slab;
    size_t saved_pos = b->frame_pos;
    Frame *saved_active = b->active_frame;
    Id depth = b->trace_depth, current = b->current;
    size_t offset = b->offset;
    if (setjmp(c->trap)) {
        active = c;
        b->frame_slab = saved_slab;
        b->frame_pos = saved_pos;
        b->active_frame = saved_active;
        release_until(b, mark);
        return fail(c, "callback failed");
    }
    Scalar target = value(c, function);
    if (target.type != CALLABLE) fault(c, "expected callable");
    Scalar *args = allocate(b, count, sizeof *args);
    for (size_t i = 0; i < count; i++) args[i] = lookup(c, handles[i]);

    // TLS gates API access. The suspended context remains on the GC chain.
    active = NULL;
    Scalar result = {0};
    BBStatus status = bb_callback(b, c->frame, c->globals, target.length,
                                  args, (Id)count, out != NULL, &result);
    active = c;
    b->frame_slab = saved_slab;
    b->frame_pos = saved_pos;
    b->active_frame = saved_active;
    release_until(b, mark);
    if (status == BB_PANIC) return fail(c, "callback failed");
    b->trace_depth = depth;
    b->current = current;
    b->offset = offset;
    if (status == BB_THROW) {
        if (c->fn->effect != 18 && c->fn->effect != result.type)
            return fail(c, "undeclared callback error");
        c->returned = result;
        c->completed = true;
        c->status = BB_THROW;
        return BB_THROW;
    }
    if (out && !result.type) return fail(c, "missing callback return value");
    return out ? local(c, result, out) : BB_OK;
}

static BBStatus packed_bytes(BBContext *c, const uint8_t *data, size_t n, BBHandle *out) {
    ENTER(c);
    require(c, out);
    if (!data && n) return fail(c, "missing packed bytes");
    HeapObject *owner = bb_object(c->image, 0, n);
    if (n) memcpy(owner->items, data, n);
    Scalar v = {.type=BYTES, .length=(Id)n, .owned=1, .object=owner};
    return local(c, v, out);
}

static BBStatus packed_view(BBContext *c, BBHandle handle, const uint8_t **data, size_t *size) {
    ENTER(c);
    require(c, data);
    require(c, size);
    Scalar v = bb_constrain(c->image, BYTES, lookup(c, handle));
    *data = bb_bytes(v);
    *size = v.length;
    return BB_OK;
}

_Static_assert(BB_BYTES == BYTES, "bytes descriptor mismatch");
_Static_assert(BB_RESOURCE == RESOURCE, "resource descriptor mismatch");
#define API_FIELDS \
        native_define, state, arg, integer, unsigned_integer, floating, boolean, \
        string, as_i64, as_u64, as_f64, as_bool, view, list, dictionary, \
        length, get, put, append, read_ref, write_ref, retain, borrow, release, \
        collect, result, finish, raise_error, panic_error, callback

const BBApi *bb_native_api(void) {
    static const BBApi api = {BB_ABI_MAJOR, BB_ABI_MINOR, sizeof(BBApi), 0, API_FIELDS};
    return &api;
}

const BBApiV2 *bb_native_api_v2(void) {
    static const BBApiV2 api = {
        {BB_ABI_MAJOR, BB_ABI_V2_MINOR, sizeof(BBApiV2), 0, API_FIELDS},
        native_resource_adopt, native_resource_borrow, native_resource_close
    };
    return &api;
}
const BBApiV3 *bb_native_api_v3(void) {
    static const BBApiV3 api = {
        {{BB_ABI_MAJOR, BB_ABI_V3_MINOR, sizeof(BBApiV3), 0, API_FIELDS},
         native_resource_adopt, native_resource_borrow, native_resource_close},
        packed_bytes, packed_view
    };
    return &api;
}
#undef API_FIELDS

static BBStatus prepare(BBContext *c, const Scalar *args) {
    ENTER(c);
    for (size_t i = 0; i < c->fn->count; i++) {
        BBParam p = c->fn->params[i];
        Scalar v = args[i];
        if (p.mode == BB_REF) {
            v = reference(c, bb_argument_ref(v));
            if (v.object->binding.type != p.type)
                return fail(c, "reference type mismatch");
        } else v = bb_copy(c->image, bb_constrain(c->image, p.type, bb_read(v)));
        local(c, v, &c->args[i]);
    }
    return BB_OK;
}

BBStatus bb_native_call(BBImage *b, const char *module, const char *name,
                        const Scalar *args, size_t count, Scalar *out,
                        Frame *frame, Scalar *globals) {
    NativeRuntime *r = b->native;
    if (b->native_disabled || !r || active || r->owner != native_thread() || r->initializing) return BB_PANIC;
    r->error[0] = 0;
    if (!module || !name || !out || (count && !args)) return native_fail(r, "invalid call");
    BBModule *m = r->modules;
    while (m && strcmp(module, m->name)) m = m->next;
    if (!m) return native_fail(r, "missing native module");
    size_t i = 0;
    while (i < m->count && strcmp(name, m->functions[i].name)) i++;
    if (i == m->count) return native_fail(r, "missing native function");
    NativeFunction *fn = m->functions + i;
    if (count != fn->count) return native_fail(r, "wrong argument count");

    // Each native transition consumes host stack, unlike ordinary VM calls.
    unsigned depth = r->active ? r->active->depth + 1 : 1;
    if (depth > 64) return native_fail(r, "native callback depth exceeded");
    BBContext c = {.parent=r->active, .depth=depth, .image=b, .module=m, .fn=fn, .frame=frame, .globals=globals};
    if (count) {
        c.args = calloc(count, sizeof *c.args);
        if (!c.args) return native_fail(r, "native argument allocation failed");
    }
    char *error = b->error;
    size_t capacity = b->capacity;
    b->error = r->error;
    b->capacity = sizeof r->error;
    // Do not unwind through provider code. BlueBird callbacks establish
    // their own recovery boundary and return errors via BB_THROW.
    jmp_buf *recovery = b->recovery;
    b->recovery = NULL;
    jmp_buf *previous = b->native_trap;
    active = r->active = &c;
    b->native_trap = &c.trap;
    BBStatus status = prepare(&c, args);
    if (status == BB_OK) status = fn->function(&c);
    b->native_trap = previous;
    b->recovery = recovery;
    r->active = c.parent;
    active = NULL;
    b->error = error;
    b->capacity = capacity;
    if (c.status == BB_PANIC) status = BB_PANIC;
    else if (!c.completed || status != c.status)
        status = native_fail(r, "invalid extension completion");
    *out = status == BB_PANIC ? (Scalar){0} : c.returned;
    while (c.locals) {
        Root *p = c.locals;
        c.locals = p->next;
        if (p->pinned) {
            Resource *resource = (Resource *)p->value.object->items;
            resource->pins--;
            if (resource->closed) dispose_resource(resource);
        }
        free(p);
    }
    free(c.args);
    return status;
}
