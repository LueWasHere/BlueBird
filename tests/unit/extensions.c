#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <pthread.h>


#include <string.h>
#include "extensions/runtime.h"

static void *foreign_shutdown(void *image) {
    bb_native_shutdown(image);
    bb_free(image);
    return NULL;
}

extern int cleanups, shutdowns;
static BBParam mode = {"mode", BB_INT8, BB_VALUE};
static BBParam ref = {"cell", BB_INT8, BB_REF};
static BBParam list = {"items", BB_LIST, BB_VALUE};
static BBSignature contract[] = {
    {"exercise", &mode, 1, BB_INT8, "Error"},
    {"increment", &ref, 1, BB_NONE, "Error"},
    {"update", &list, 1, BB_INT64, "Error"}
};

static BBStatus install(BBImage *b) {
    return bb_native_register(b, "sample", "1.0.0", contract, 3, bb_module_init_v1);
}

static Scalar integer(int n) { return (Scalar){.type=SIGNED, .i=n}; }

static Scalar invoke(BBImage *b, int n, BBStatus expected) {
    Scalar arg = integer(n), result = {0};
    BBStatus status = bb_native_call(b, "sample", "exercise", &arg, 1, &result, NULL, NULL);
    assert(status == expected);
    if (status == BB_PANIC) assert(*bb_native_error(b));
    if (status == BB_OK) assert(result.type == SIGNED);
    return result;
}

extern BBStatus typed_init(const BBApi *, BBModule *);
extern BBStatus duplicate_init(const BBApi *, BBModule *);

static void image_contract(void) {
    char error[256];
    BBImage *b = bb_load("build/extension-errors.bbc", error, sizeof error);
    assert(b);
    BBSignature sig = {"checked", &mode, 1, BB_NONE, "DemoError"};
    assert(bb_native_register(b,"typed","1.0.0",&sig,1,typed_init) == BB_OK);
    Scalar arg = integer(1), out;
    assert(bb_native_call(b,"typed","checked",&arg,1,&out,NULL,NULL) == BB_THROW);
    assert(out.type >= 256 && is_error(b, out.type) && out.length == 7);
    arg = integer(0);
    assert(bb_native_call(b,"typed","checked",&arg,1,&out,NULL,NULL) == BB_PANIC);
    assert(strstr(bb_native_error(b), "undeclared"));
    assert(install(b) == BB_OK);
    invoke(b, 0, BB_OK);
    assert(bb_execute(b, error, sizeof error));
    invoke(b, 1, BB_OK);
    bb_free(b);
}

int main(void) {
    BBImage *b = calloc(1, sizeof *b), *other = calloc(1, sizeof *other);
    assert(b && other);
    BBApi probe = {0};
    assert(!bb_compatible(&probe));
    probe = *bb_native_api();
    assert(bb_compatible(&probe));
    probe.struct_size--;
    assert(!bb_compatible(&probe));
    probe = *bb_native_api();
    probe.abi_minor++;
    assert(!bb_compatible(&probe));
    mode.type = BB_INT16;
    assert(install(b) == BB_PANIC && shutdowns == 1);
    mode.type = BB_INT8;
    assert(bb_native_register(b,"sample","1.0.0",contract,3,duplicate_init) == BB_PANIC);
    assert(shutdowns == 2);
    assert(install(b) == BB_OK && install(other) == BB_OK);
    assert(install(b) == BB_PANIC);
    assert(invoke(b, 16, BB_OK).i == 1 && invoke(b, 16, BB_OK).i == 2);
    assert(invoke(other, 16, BB_OK).i == 1);
    invoke(b, 0, BB_OK);
    bb_collect(b, NULL, NULL);
    assert(b->live && bb_native_retained(b) == 1);
    invoke(other, 2, BB_PANIC);
    invoke(b, 3, BB_PANIC);
    invoke(b, 1, BB_OK);
    bb_collect(b, NULL, NULL);
    assert(!b->live && !bb_native_retained(b));
    Scalar error = invoke(b, 4, BB_THROW);
    assert(error.type == 18 && error.length == 9 && !memcmp(bb_text(error), "bad\0input", 9));
    invoke(b, 10, BB_OK);
    invoke(b, 14, BB_OK);
    invoke(b, 21, BB_OK);
    invoke(b, 22, BB_PANIC);
    assert(bb_native_retained(b) == 0 && !strcmp(bb_native_error(b), "stop"));
    Id first = invoke(b, 15, BB_THROW).type;
    assert(is_error(b, first));
    assert(invoke(b, 20, BB_THROW).type != first);
    bb_collect(b, NULL, NULL);
    assert(invoke(b, 15, BB_THROW).type == first);
    int bad[] = {2,3,5,6,7,8,9,11,12,13,17,18,19,23,24,25,26,27,128};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) invoke(b, bad[i], BB_PANIC);
    assert(cleanups == 1);
    Scalar cell = integer(41), arg = bb_ref(b, &cell, (Binding){2,0}), out;
    assert(bb_native_call(b,"sample","increment",&arg,1,&out,NULL,NULL) == BB_OK);
    assert(!out.type && bb_read(cell).i == 42);
    cell.object->items[0] = integer(127);
    assert(bb_native_call(b,"sample","increment",&arg,1,&out,NULL,NULL) == BB_PANIC);
    assert(cleanups == 3 && bb_read(cell).i == 127);
    cell.object->binding.flags = 1;
    assert(bb_native_call(b,"sample","increment",&arg,1,&out,NULL,NULL) == BB_PANIC);
    cell.object->binding = (Binding){3,0};
    assert(bb_native_call(b,"sample","increment",&arg,1,&out,NULL,NULL) == BB_PANIC);
    assert(bb_native_call(b,"sample","increment",&cell,1,&out,NULL,NULL) == BB_PANIC);
    assert(bb_native_call(b,"sample","increment",NULL,0,&out,NULL,NULL) == BB_PANIC);
    assert(cleanups == 3);
    Scalar items = {.type=LIST, .owned=1, .object=bb_object(b,0,0)};
    assert(bb_native_call(b,"sample","update",&items,1,&out,NULL,NULL) == BB_OK);
    assert(out.i == 42 && items.length == 0);
    bb_collect(b,NULL,NULL);
    assert(!b->live);
    invoke(b,0,BB_OK);
    pthread_t worker;
    assert(pthread_create(&worker, NULL, foreign_shutdown, b) == 0);
    assert(pthread_join(worker, NULL) == 0);
    assert(b->native && shutdowns == 2);
    bb_free(b);
    bb_free(other);
    assert(shutdowns == 4);
    image_contract();
    assert(shutdowns == 5);
}
