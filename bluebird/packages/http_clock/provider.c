#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <stdatomic.h>
#include "http_clock_exports.h"

static _Atomic(const BBApi *) clock_api;

static BBStatus bb_impl_monotonic_ms(BBContext *ctx) {
    const BBApi *api = clock_api;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return BB_PANIC;
    BBHandle value;
    int64_t ms = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
    if (api->integer(ctx, ms, &value) != BB_OK) return BB_PANIC;
    return api->result(ctx, value);
}

BBStatus bb_module_init_v3(const BBApiV3 *table, BBModule *module) {
    if (!bb_compatible_v3(table)) return BB_PANIC;
    clock_api = &table->base.base;
    return bb_register_exports(table, module, NULL, NULL);
}
