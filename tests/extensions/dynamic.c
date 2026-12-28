#include <bluebird.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void record(char event) {
    const char *path = getenv("BB_TEST_MARKER");
    FILE *file = path ? fopen(path, "a") : NULL;
    if (file) { fputc(event, file); fclose(file); }
}

__attribute__((constructor)) static void loaded(void) { record('L'); }
__attribute__((destructor)) static void unloaded(void) { record('U'); }

#ifndef NO_INIT
static _Atomic(const BBApi *) api;

static void shutdown_provider(void *state) {
    (void)state;
    record('S');
}

static BBStatus twice(BBContext *c) {
    BBHandle h;
    int64_t x;
    if (api->arg(c, 0, &h) || api->as_i64(c, h, &x)) return BB_PANIC;
    if (x < 0) return api->raise(c, "Error", "negative", 8);
    if (api->collect(c) || api->integer(c, x*2, &h)) return BB_PANIC;
    return api->result(c, h);
}

BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {
    record('I');
    if (!bb_compatible(table)) return BB_PANIC;
    api = table;
    const char *mode = getenv("BB_TEST_PROVIDER");
    BBParam p = {"x", BB_INT32, BB_VALUE};
    if (mode && !strcmp(mode, "mismatch")) p.type = BB_INT64;
    BBExport e = {{"twice", &p, 1, BB_INT32, "Error"}, twice};
    BBStatus status = api->define(module, "sample", "1.0.0", &e, 1, NULL, shutdown_provider);
    return mode && !strcmp(mode, "fail") ? BB_PANIC : status;
}
#endif
