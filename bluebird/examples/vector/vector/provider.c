#include "exports.h"
#include <math.h>

static _Atomic(const BBApi *) api;

static BBStatus bb_impl_dot_product(BBContext *ctx) {
    double v[4];
    BBHandle h;
    for (size_t i = 0; i < 4; i++) {
        if (api->arg(ctx, i, &h) || api->as_f64(ctx, h, &v[i])) return BB_PANIC;
    }
    double dot = v[0] * v[2] + v[1] * v[3];
    if (!isfinite(dot)) {
        static const char message[] = "nonfinite dot product";
        return api->raise(ctx, "Error", message, sizeof message - 1);
    }
    if (api->floating(ctx, dot, &h)) return BB_PANIC;
    return api->result(ctx, h);
}

BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {
    if (!bb_compatible(table)) return BB_PANIC;
    api = table;
    return bb_register_exports(api, module, NULL, NULL);
}
