#include "packet_exports.h"
#include "bluebird_abi.h"
#include <stdlib.h>
#include <string.h>

static _Atomic(const BBApiV3 *) packed;

static BBStatus bb_impl_make_packet(BBContext *ctx) {
    uint8_t data[] = {0, 255, 128, 65};
    BBHandle result;
    const char *mode = getenv("BB_TEST_PROVIDER");
    if (mode && !strcmp(mode, "null-input")) return packed->bytes(ctx, NULL, 1, &result);
    if (mode && !strcmp(mode, "oversize")) return packed->bytes(ctx, data, SIZE_MAX, &result);
    if (mode && !strcmp(mode, "wrong-view")) {
        const uint8_t *view;
        size_t size;
        if (packed->base.base.string(ctx, "text", 4, &result)) return BB_PANIC;
        return packed->bytes_view(ctx, result, &view, &size);
    }
    if (packed->bytes(ctx, data, sizeof data, &result)) return BB_PANIC;
    data[1] = 0;
    return packed->base.base.result(ctx, result);
}

static BBStatus bb_impl_empty_packet(BBContext *ctx) {
    BBHandle result;
    if (packed->bytes(ctx, NULL, 0, &result)) return BB_PANIC;
    return packed->base.base.result(ctx, result);
}

static BBStatus bb_impl_inspect_packet(BBContext *ctx) {
    const BBApi *api = &packed->base.base;
    BBHandle data, hook, result;
    const uint8_t *view;
    size_t size;
    if (api->arg(ctx, 0, &data) || api->arg(ctx, 1, &hook) ||
        packed->bytes_view(ctx, data, &view, &size)) return BB_PANIC;
    BBStatus status = api->call(ctx, hook, NULL, 0, NULL);
    if (status != BB_OK) return status;
    if (api->collect(ctx)) return BB_PANIC;
    if (api->integer(ctx, size > 1 ? view[1] : 0, &result)) return BB_PANIC;
    return api->result(ctx, result);
}

BBStatus bb_module_init_v3(const BBApiV3 *api, BBModule *module) {
    if (!bb_compatible_v3(api)) return BB_PANIC;
    packed = api;
    return bb_register_exports(api, module, NULL, NULL);
}
