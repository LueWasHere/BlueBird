#include "extensions/runtime.h"
#include <stdio.h>
#include <string.h>

static const BBApi *api;
static int by_ref;
static BBStatus double_value(BBContext *c) {
    BBHandle h, input;
    int64_t x;
    if (api->arg(c, 0, &input)) return BB_PANIC;
    h = input;
    if (by_ref && api->read_ref(c, input, &h)) return BB_PANIC;
    if (api->as_i64(c, h, &x)) return BB_PANIC;
    if (x < 0) return api->raise(c, "Error", "negative", 8);
    if (api->collect(c) || api->integer(c, x * 2, &h)) return BB_PANIC;
    if (by_ref && api->write_ref(c, input, h)) return BB_PANIC;
    return api->result(c, h);
}

static BBParam param = {"x", BB_INT32, BB_VALUE};
static BBSignature sig = {"twice", &param, 1, BB_INT32, "Error"};
static BBStatus init(const BBApi *table, BBModule *m) {
    api = table;
    BBExport e = {sig, double_value};
    return api->define(m, "sample", "1.0.0", &e, 1, NULL, NULL);
}

int main(int argc, char **argv) {
    char error[512] = {0};
    if (argc < 2) return 2;
    BBImage *b = bb_load(argv[1], error, sizeof error);
    if (!b) return 2;
    if (argc == 3 && !strcmp(argv[2], "disabled")) {
        bb_disable_native(b);
        int blocked = bb_native_register(b, "sample", "1.0.0", &sig, 1, init) == BB_PANIC &&
                      !api && !bb_execute(b, error, sizeof error) && strstr(error, "disabled");
        bb_free(b);
        return blocked ? 0 : 1;
    }
    if (argc == 3 && !strcmp(argv[2], "ref")) {
        by_ref = 1;
        param.mode = BB_REF;
    } else if (argc == 3) param.name = "wrong";
    int failed = bb_native_register(b, "sample", "1.0.0", &sig, 1, init) ||
                 !bb_execute(b, error, sizeof error);
    if (failed) fprintf(stderr, "%s\n", error);
    if (failed) bb_print_trace(b);
    bb_free(b);
    return failed;
}
