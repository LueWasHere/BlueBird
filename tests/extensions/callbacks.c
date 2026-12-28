#include <bluebird.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Atomic(const BBApi *) api;
static BBContext *outer;
static BBPersistent saved_fn, saved_cell;

static void event(char ch) {
    const char *path = getenv("BB_TEST_MARKER");
    if (!path) return;
    FILE *fp = fopen(path, "a");
    if (fp) { fputc(ch, fp); fclose(fp); }
}

static BBStatus twice(BBContext *c) {
    BBHandle h;
    int64_t value;
    if (c == outer || (outer && api->arg(outer, 0, &h) != BB_PANIC)) return BB_PANIC;
    if (api->collect(c) || api->arg(c, 0, &h) || api->as_i64(c, h, &value)) return BB_PANIC;
    if (value < 0) return api->raise(c, "Error", "negative", 8);
    if (api->integer(c, value * 2, &h)) return BB_PANIC;
    return api->result(c, h);
}

static BBStatus invoke(BBContext *c, int discard) {
    BBHandle fn, arg, result, temporary;
    BBPersistent kept;
    const char *view;
    size_t length;
    if (api->arg(c, 0, &fn) || api->arg(c, 1, &arg) ||
        api->string(c, "live", 4, &temporary) || api->view(c, temporary, &view, &length) ||
        api->retain(c, arg, &kept)) return BB_PANIC;
    BBContext *parent = outer;
    outer = c;
    BBStatus status = api->call(c, fn, &arg, 1, discard ? NULL : &result);
    outer = parent;
    if (api->release(c, kept)) return BB_PANIC;
    event('C');
    if (status == BB_PANIC) {
        if (api->call(c, fn, &arg, 1, NULL) != BB_PANIC) event('X');
        return BB_OK; // a provider cannot swallow panic
    }
    if (status != BB_OK) return status;
    if (api->collect(c) || length != 4 || memcmp(view, "live", 4)) return BB_PANIC;
    return discard ? api->finish(c) : api->result(c, result);
}

static BBStatus apply(BBContext *c) { return invoke(c, 0); }
static BBStatus update(BBContext *c) { return invoke(c, 1); }

static BBStatus remember(BBContext *c) {
    BBHandle fn, cell;
    if (api->arg(c, 0, &fn) || api->arg(c, 1, &cell) ||
        api->retain(c, fn, &saved_fn) || api->retain(c, cell, &saved_cell)) return BB_PANIC;
    return api->finish(c);
}

static BBStatus resume(BBContext *c) {
    BBHandle fn, ref, out;
    if (api->collect(c) || api->borrow(c, saved_fn, &fn) || api->borrow(c, saved_cell, &ref) ||
        api->release(c, saved_fn) || api->release(c, saved_cell)) return BB_PANIC;
    for (int i = 0; i < 2; i++) {
        BBStatus status = api->call(c, fn, &ref, 1, NULL);
        if (status != BB_OK) return status;
    }
    if (api->read_ref(c, ref, &out)) return BB_PANIC;
    return api->result(c, out);
}

static BBStatus text(BBContext *c) {
    BBHandle fn, out;
    if (api->arg(c, 0, &fn)) return BB_PANIC;
    BBStatus status = api->call(c, fn, NULL, 0, &out);
    if (status != BB_OK) return status;
    if (api->collect(c)) return BB_PANIC;
    return api->result(c, out);
}

static BBStatus pair(BBContext *c) {
    BBHandle fn, args[2], out;
    if (api->arg(c, 0, &fn) || api->integer(c, 41, args) ||
        api->integer(c, 1, args+1)) return BB_PANIC;
    const char *mode = getenv("BB_TEST_PROVIDER");
    if (mode && !strcmp(mode, "noncallable")) fn = args[0];
    if (mode && !strcmp(mode, "invalid")) args[0].token = 0;
    BBStatus status = api->call(c, fn, args, 2, &out);
    return status == BB_OK ? api->result(c, out) : status;
}

BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {
    if (!bb_compatible(table)) return BB_PANIC;
    api = table;
    BBParam args[] = {{"operation", BB_CALLABLE, BB_VALUE}, {"x", BB_INT32, BB_VALUE}};
    BBParam refs[] = {args[0], {"x", BB_INT32, BB_REF}};
    BBExport entries[] = {
        {{"remember", refs, 2, BB_NONE, "Error"}, remember},
        {{"resume", NULL, 0, BB_INT32, "Error"}, resume},
        {{"text", args, 1, BB_STRING, "Error"}, text},
        {{"pair", args, 1, BB_INT32, "Error"}, pair},
        {{"apply", args, 2, BB_INT32, "Error"}, apply},
        {{"update", refs, 2, BB_NONE, "Error"}, update},
        {{"twice", args+1, 1, BB_INT32, "Error"}, twice}
    };
    return api->define(module, "sample", "1.0.0", entries, sizeof entries / sizeof *entries, NULL, NULL);
}
