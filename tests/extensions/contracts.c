#include <bluebird.h>

static _Atomic(const BBApi *) api;

static BBStatus first(BBContext *c) {
    BBHandle h;
    if (api->arg(c, 0, &h) || api->collect(c)) return BB_PANIC;
    return api->result(c, h);
}

static BBStatus bump(BBContext *c) {
    BBHandle h, value;
    int64_t n;
    if (api->arg(c, 0, &h) || api->collect(c) || api->read_ref(c, h, &value) ||
        api->as_i64(c, value, &n) || api->integer(c, n+1, &value) ||
        api->write_ref(c, h, value)) return BB_PANIC;
    return api->result(c, value);
}

static BBStatus problem(BBContext *c) {
    return api->raise(c, "VectorError", "original", 8);
}

BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {
    if (!bb_compatible(table)) return BB_PANIC;
    api = table;
    BBParam values[] = {{"x", BB_INT32, BB_VALUE}, {"y", BB_INT32, BB_VALUE}};
    BBParam refs[] = {{"x", BB_INT32, BB_REF}, values[1]};
    BBExport exports[] = {
        {{"first", values, 2, BB_INT32, "Error"}, first},
        {{"bump", refs, 2, BB_INT32, "Error"}, bump},
        {{"problem", NULL, 0, BB_NONE, "Error"}, problem}
    };
    return api->define(module, "sample", "1.0.0", exports, 3, NULL, NULL);
}
