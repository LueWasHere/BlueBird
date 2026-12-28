// Compiled against the public header alone.
#include <bluebird.h>
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

_Static_assert(offsetof(BBApi, flags) == 12, "fixed prefix");
_Static_assert(sizeof(BBHandle) == 8, "token size");

static _Atomic(const BBApi *) api;
static BBPersistent saved;
static BBHandle stale;
int cleanups, shutdowns;
static void shutdown_provider(void *p) { free(p); shutdowns++; }

#define TRY(expr) do { BBStatus status = (expr); if (status != BB_OK) return status; } while (0)

static int worker(void *opaque) {
    BBHandle value;
    return api->arg(opaque, 0, &value) == BB_PANIC ? 0 : 1;
}

static BBStatus exercise(BBContext *c) {
    BBHandle arg, temp, other;
    int64_t mode;
    TRY(api->arg(c, 0, &arg));
    TRY(api->as_i64(c, arg, &mode));
    switch (mode) {
    case 0: {
        char bytes[] = "a\0b";
        const char *view;
        size_t size;
        TRY(api->string(c, bytes, 3, &temp));
        bytes[0] = 'x';
        TRY(api->view(c, temp, &view, &size));
        TRY(api->collect(c));
        assert(size == 3 && !memcmp(view, "a\0b", 3));
        TRY(api->retain(c, temp, &saved));
        stale = temp;
        break;
    }
    case 1: {
        const char *view;
        size_t size;
        TRY(api->borrow(c, saved, &temp));
        TRY(api->release(c, saved));
        TRY(api->collect(c));
        TRY(api->view(c, temp, &view, &size));
        assert(size == 3 && !memcmp(view, "a\0b", 3));
        break;
    }
    case 2: return api->borrow(c, saved, &other);
    case 3: return api->result(c, stale);
    case 4: return api->raise(c, "Error", "bad\0input", 9);
    case 5: return api->panic(c, "fatal", 5);
    case 6: return BB_OK;
    case 7: TRY(api->finish(c)); return api->finish(c);
    case 8: return 99;
    case 9: return api->finish(c);
    case 10: {
        thrd_t thread;
        int status;
        assert(thrd_create(&thread, worker, c) == thrd_success);
        assert(thrd_join(thread, &status) == thrd_success && status == 0);
        break;
    }
    case 11: {
        TRY(api->string(c, "x", 1, &temp));
        int64_t n;
        assert(api->as_i64(c, temp, &n) == BB_PANIC);
        cleanups++;
        return api->result(c, arg); // Must not clear panic.
    }
    case 12: return api->floating(c, INFINITY, &temp);
    case 13: return api->release(c, saved);
    case 14: {
        uint64_t u;
        double d;
        uint32_t b;
        TRY(api->unsigned_integer(c, UINT64_MAX, &temp));
        TRY(api->as_u64(c, temp, &u));
        TRY(api->floating(c, 1.25, &temp));
        TRY(api->as_f64(c, temp, &d));
        TRY(api->boolean(c, 1, &temp));
        TRY(api->as_bool(c, temp, &b));
        assert(u == UINT64_MAX && d == 1.25 && b == 1);
        break;
    }
    case 15: return api->raise(c, "UnknownError", "x", 1);
    case 16: {
        void *state;
        TRY(api->state(c, &state));
        TRY(api->integer(c, ++*(int *)state, &temp));
        return api->result(c, temp);
    }
    case 17: TRY(api->integer(c, 128, &temp)); return api->result(c, temp);
    case 18: return BB_THROW;
    case 19: return api->arg(c, 1, &temp);
    case 21: {
        size_t length;
        TRY(api->list(c, &temp));
        TRY(api->append(c, temp, arg, &other));
        TRY(api->length(c, other, &length));
        assert(length == 1);
        TRY(api->length(c, temp, &length));
        assert(length == 0);
        BBHandle key, one, two;
        int64_t result;
        TRY(api->dictionary(c, &temp));
        TRY(api->string(c, "key", 3, &key));
        TRY(api->integer(c, 1, &one));
        TRY(api->integer(c, 2, &two));
        TRY(api->put(c, temp, key, one, &other));
        TRY(api->collect(c));
        TRY(api->put(c, other, key, two, &temp));
        TRY(api->get(c, other, key, &one));
        TRY(api->as_i64(c, one, &result));
        assert(result == 1);
        TRY(api->get(c, temp, key, &two));
        TRY(api->as_i64(c, two, &result));
        assert(result == 2);
        break;
    }
    case 22:
        TRY(api->retain(c, arg, &saved));
        assert(api->panic(c, "stop", 4) == BB_PANIC);
        TRY(api->release(c, saved));
        return BB_PANIC;
    case 23: return api->string(c, "x", SIZE_MAX, &temp);
    case 24: return api->boolean(c, 2, &temp);
    case 25: return api->as_i64(c, arg, NULL);
    case 26: return api->raise(c, "Invalid", "bad", 3);
    case 27: return api->raise(c, "badError", "bad", 3);
    case 20: return api->raise(c, "DemoError", "typed", 5);
    }
    return api->result(c, arg);
}

static BBStatus increment(BBContext *c) {
    BBHandle ref, value;
    int64_t n;
    TRY(api->arg(c, 0, &ref));
    TRY(api->read_ref(c, ref, &value));
    TRY(api->as_i64(c, value, &n));
    TRY(api->integer(c, n + 1, &value));
    BBStatus written = api->write_ref(c, ref, value);
    cleanups++;
    TRY(written);
    return api->finish(c);
}

static BBStatus update(BBContext *c) {
    BBHandle list, key, value, copy, dict;
    TRY(api->arg(c, 0, &list));
    TRY(api->integer(c, 42, &value));
    TRY(api->append(c, list, value, &copy));
    TRY(api->integer(c, 0, &key));
    TRY(api->get(c, copy, key, &value));
    TRY(api->dictionary(c, &dict));
    TRY(api->string(c, "answer", 6, &key));
    TRY(api->put(c, dict, key, value, &copy));
    TRY(api->collect(c));
    TRY(api->get(c, copy, key, &value));
    return api->result(c, value);
}

BBStatus bb_module_init_v1(const BBApi *host, BBModule *module) {
    if (!bb_compatible(host)) return BB_PANIC;
    api = host;
    BBParam mode = {"mode", BB_INT8, BB_VALUE};
    BBParam ref = {"cell", BB_INT8, BB_REF};
    BBParam list = {"items", BB_LIST, BB_VALUE};
    BBExport exports[] = {
        {{"exercise", &mode, 1, BB_INT8, "Error"}, exercise},
        {{"increment", &ref, 1, BB_NONE, "Error"}, increment},
        {{"update", &list, 1, BB_INT64, "Error"}, update}
    };
    int *state = calloc(1, sizeof *state);
    if (!state) return BB_PANIC;
    return api->define(module, "sample", "1.0.0", exports, 3, state, shutdown_provider);
}

static BBStatus typed(BBContext *c) {
    BBHandle h;
    int64_t n;
    TRY(api->arg(c, 0, &h));
    TRY(api->as_i64(c, h, &n));
    return api->raise(c, n ? "DemoError" : "Error", "failure", 7);
}

BBStatus typed_init(const BBApi *host, BBModule *module) {
    api = host;
    BBParam p = {"mode", BB_INT8, BB_VALUE};
    BBExport e = {{"checked", &p, 1, BB_NONE, "DemoError"}, typed};
    return host->define(module,"typed","1.0.0",&e,1,NULL,NULL);
}

BBStatus duplicate_init(const BBApi *host, BBModule *module) {
    BBStatus first = bb_module_init_v1(host, module);
    assert(first == BB_OK);
    host->define(module, "sample", "1.0.0", NULL, 0, NULL, NULL);
    return BB_OK;
}
