#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include "extensions/runtime.h"

// Exercise runtime ownership independently of the future .bbi type encoding.
static const BBApi *api;
static const BBApiV2 *resources;
static BBPersistent saved;
static int finalized, stopped;
static BBContext *during;
enum { KIND = 7 };

static void cleanup(void *data) {
    assert(!stopped && *(int *)data == 42);
    if (during) assert(api->collect(during) == BB_PANIC);
    free(data);
    finalized++;
}

static void shutdown_provider(void *state) {
    assert(state == &finalized && finalized == 7);
    stopped++;
}

static BBStatus adopt(BBContext *c, BBHandle *out) {
    int *data = malloc(sizeof *data);
    assert(data);
    *data = 42;
    BBStatus status = resources->resource_adopt(c, KIND, data, cleanup, out);
    if (status != BB_OK) free(data);
    return status;
}

static BBStatus create(BBContext *c) {
    BBHandle h;
    assert(adopt(c, &h) == BB_OK);
    assert(api->retain(c, h, &saved) == BB_OK);
    assert(api->collect(c) == BB_OK);
    return api->finish(c);
}

static BBStatus close_saved(BBContext *c) {
    BBHandle h;
    assert(api->borrow(c, saved, &h) == BB_OK);
    during = c;
    assert(resources->resource_close(c, h, KIND) == BB_OK);
    during = NULL;
    assert(resources->resource_close(c, h, KIND) == BB_OK);
    void *data = &finalized;
    assert(resources->resource_borrow(c, h, KIND, &data) == BB_OK && !data);
    assert(api->release(c, saved) == BB_OK);
    return api->finish(c);
}

static BBStatus nested(BBContext *c) {
    BBHandle h, callback;
    void *ptr;
    assert(api->borrow(c, saved, &h) == BB_OK);
    assert(resources->resource_borrow(c, h, KIND, &ptr) == BB_OK && ptr);
    assert(resources->resource_borrow(c, h, KIND, &ptr) == BB_OK && ptr);
    int before = finalized;
    assert(api->arg(c, 0, &callback) == BB_OK);
    assert(api->call(c, callback, NULL, 0, NULL) == BB_OK);
    assert(api->collect(c) == BB_OK && finalized == before);
    assert(*(int *)ptr == 42);
    assert(resources->resource_borrow(c, h, KIND, &ptr) == BB_OK && !ptr);
    return api->finish(c);
}

static BBStatus wrong_kind(BBContext *c) {
    BBHandle h;
    assert(api->borrow(c, saved, &h) == BB_OK);
    return resources->resource_close(c, h, KIND + 1);
}

static BBStatus foreign(BBContext *c) {
    BBHandle h;
    void *data;
    assert(api->borrow(c, saved, &h) == BB_OK);
    return resources->resource_borrow(c, h, KIND, &data);
}

static BBStatus drop(BBContext *c) {
    BBHandle h, list, copy;
    assert(api->borrow(c, saved, &h) == BB_OK);
    assert(api->release(c, saved) == BB_OK);
    assert(api->list(c, &list) == BB_OK);
    assert(api->append(c, list, h, &copy) == BB_OK);
    return api->result(c, copy);
}

static BBStatus abort_call(BBContext *c) {
    BBHandle h;
    assert(adopt(c, &h) == BB_OK);
    return api->panic(c, "stop", 4);
}

static BBStatus throw_call(BBContext *c) {
    BBHandle h;
    assert(adopt(c, &h) == BB_OK);
    return api->raise(c, "Error", "stop", 4);
}

static BBStatus bad_adoption(BBContext *c) {
    return adopt(c, NULL);
}

static BBStatus collect_inside(BBContext *c) {
    during = c;
    assert(api->collect(c) == BB_OK);
    during = NULL;
    return api->finish(c);
}

static BBParam callback = {"callback", BB_CALLABLE, BB_VALUE};
#define PROC(name) {{#name, NULL, 0, BB_NONE, "Error"}, name}
static BBExport exports[] = {
    PROC(create), PROC(close_saved), PROC(wrong_kind), PROC(abort_call),
    PROC(throw_call), PROC(bad_adoption), PROC(collect_inside),
    {{"nested", &callback, 1, BB_NONE, "Error"}, nested},
    {{"drop", NULL, 0, BB_LIST, "Error"}, drop}
};
enum { COUNT = sizeof exports / sizeof *exports };
static BBExport other[] = {PROC(foreign)};

static BBStatus init(const BBApiV2 *table, BBModule *module) {
    assert(bb_compatible_v2(table));
    resources = table;
    api = &table->base;
    return api->define(module, "demo", "1.0.0", exports, COUNT, &finalized, shutdown_provider);
}

static BBStatus other_init(const BBApiV2 *table, BBModule *module) {
    return table->base.define(module, "other", "1.0.0", other, 1, NULL, NULL);
}

int main(void) {
    BBApiV2 probe = *bb_native_api_v2();
    assert(bb_compatible_v2(&probe) && !bb_compatible(&probe.base));
    probe.base.struct_size--;
    assert(!bb_compatible_v2(&probe));
    probe.base.struct_size++;
    probe.base.abi_minor = 1;
    assert(!bb_compatible_v2(&probe));
    BBImage *b = calloc(1, sizeof *b);
    assert(b);
    BBSignature signatures[COUNT];
    for (int i = 0; i < COUNT; i++) signatures[i] = exports[i].signature;
    assert(bb_native_register_v2(b, "demo", "1.0.0", signatures, COUNT, init) == BB_OK);
    assert(bb_native_register_v2(b, "other", "1.0.0", &other->signature, 1, other_init) == BB_OK);
    Scalar out = {0};
#define CALL(name) bb_native_call(b, "demo", name, NULL, 0, &out, NULL, NULL)
    assert(CALL("bad_adoption") == BB_PANIC);
    bb_collect(b, NULL, NULL);
    assert(!finalized);
    assert(CALL("create") == BB_OK);
    bb_collect(b, NULL, NULL);
    assert(CALL("wrong_kind") == BB_PANIC);
    assert(bb_native_call(b, "other", "foreign", NULL, 0, &out, NULL, NULL) == BB_PANIC);
    assert(!finalized);
    assert(CALL("close_saved") == BB_OK && finalized == 1);
    assert(CALL("create") == BB_OK);
    assert(CALL("drop") == BB_OK);
    b->globals = 1;
    bb_collect(b, NULL, &out);
    assert(finalized == 1);
    b->globals = 0;
    assert(CALL("collect_inside") == BB_OK && finalized == 2);

    // Simulate a callback into the provider with the outer context suspended.
    Provider module = {.name="demo"};
    Signature signature = {.result=NONE};
    External external = {.name="close_saved", .module=&module, .signature=&signature};
    Function fn = {0};
    Frame frame = {0};
    b->functions = b->externals = 1;
    b->fn = &fn;
    b->external = &external;
    Scalar target = {.type=CALLABLE, .length=1};
    assert(CALL("create") == BB_OK);
    assert(bb_native_call(b, "demo", "nested", &target, 1, &out, &frame, NULL) == BB_OK);
    assert(finalized == 3);
    assert(CALL("throw_call") == BB_THROW);
    bb_collect(b, NULL, NULL);
    assert(finalized == 4);
    assert(CALL("abort_call") == BB_PANIC);
    bb_collect(b, NULL, NULL);
    assert(finalized == 5);
    assert(CALL("create") == BB_OK);
    assert(CALL("close_saved") == BB_OK && finalized == 6);
    assert(CALL("create") == BB_OK);
    bb_free(b);
    assert(stopped == 1 && finalized == 7);
}
