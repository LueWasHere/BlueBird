#include "box_exports.h"
#include <stdio.h>
#include <stdlib.h>

static _Atomic(const BBApiV2 *) resources;
static _Atomic(const BBApi *) api;
enum { BOX_KIND = 1 };

static void event(char marker) {
    const char *path = getenv("BB_TEST_MARKER");
    FILE *file = path ? fopen(path, "a") : NULL;
    if (file) { fputc(marker, file); fclose(file); }
}

static void destroy(void *payload) {
    free(payload);
    event('D');
}

static void shutdown_box(void *state) {
    (void)state;
    event('S');
}

__attribute__((destructor)) static void unloaded(void) { event('U'); }

static BBStatus bb_impl_create(BBContext *ctx) {
    BBHandle h;
    int64_t n;
    if (api->arg(ctx, 0, &h) || api->as_i64(ctx, h, &n)) return BB_PANIC;
    int64_t *payload = malloc(sizeof *payload);
    if (!payload) return BB_PANIC;
    *payload = n;
    if (resources->resource_adopt(ctx, BOX_KIND, payload, destroy, &h)) {
        free(payload);
        return BB_PANIC;
    }
    return api->result(ctx, h);
}

static BBStatus read_value(BBContext *ctx, int visit) {
    BBHandle h, callback;
    void *payload;
    if (api->arg(ctx, 0, &h) || resources->resource_borrow(ctx, h, BOX_KIND, &payload))
        return BB_PANIC;
    if (!payload) return api->raise(ctx, "ClosedError", "closed", 6);
    if (visit) {
        if (api->arg(ctx, 1, &callback)) return BB_PANIC;
        BBStatus status = api->call(ctx, callback, &h, 1, NULL);
        if (status != BB_OK) return status;
    }
    if (api->collect(ctx) || api->integer(ctx, *(int64_t *)payload, &h)) return BB_PANIC;
    return api->result(ctx, h);
}

static BBStatus bb_impl_read_box(BBContext *ctx) { return read_value(ctx, 0); }
static BBStatus bb_impl_visit(BBContext *ctx) { return read_value(ctx, 1); }

static BBStatus bb_impl_close_box(BBContext *ctx) {
    BBHandle h;
    if (api->arg(ctx, 0, &h) || resources->resource_close(ctx, h, BOX_KIND)) return BB_PANIC;
    return api->finish(ctx);
}

static BBStatus bb_impl_keep(BBContext *ctx) {
    BBPersistent saved;
    BBHandle h;
    if (api->arg(ctx, 0, &h) || api->retain(ctx, h, &saved)) return BB_PANIC;
    return api->finish(ctx);
}

BBStatus bb_module_init_v2(const BBApiV2 *table, BBModule *module) {
    if (!bb_compatible_v2(table)) return BB_PANIC;
    resources = table;
    api = &table->base;
    event('I');
    return bb_register_exports(table, module, NULL, shutdown_box);
}
