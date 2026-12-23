#pragma once
#include "extensions/runtime.h"

typedef struct {
    char *name;
    BBFunction function;
    BBParam *params;
    size_t count;
    Id result, effect;
} NativeFunction;

struct BBModule {
    BBModule *next;
    char *name;
    NativeFunction *functions;
    size_t count;
    void *state, *library;
    BBShutdown shutdown;
    const char *version;
    const BBSignature *expected;
    BBImage *image;
    bool defined, failed;
};

typedef struct Root {
    struct Root *next;
    uint64_t token;
    Scalar value;
    bool pinned;
} Root;

typedef struct NativeRuntime {
    BBModule *modules;
    uint64_t owner;
    Root *retained;
    size_t count;
    BBContext *active;
    char error[256];
    bool initializing;
} NativeRuntime;

uint64_t native_id(void);
uint64_t native_thread(void);
Id native_error_type(BBImage *, const char *, bool);
BBStatus native_fail(NativeRuntime *, const char *);
BBStatus native_define(BBModule *, const char *, const char *, const BBExport *,
                       size_t, void *, BBShutdown);

// Internal lifetime API. No public SDK layout or wire changes yet.
BBStatus native_resource_adopt(BBContext *, Id, void *, BBShutdown, BBHandle *);
BBStatus native_resource_borrow(BBContext *, BBHandle, Id, void **);
BBStatus native_resource_close(BBContext *, BBHandle, Id);
