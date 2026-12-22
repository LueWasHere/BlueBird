#ifndef BLUEBIRD_H
#define BLUEBIRD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BB_ABI_MAJOR 0u
#define BB_ABI_MINOR 1u
typedef uint32_t BBStatus;
enum { BB_OK, BB_THROW, BB_PANIC };
enum {
    BB_BOOL = 1, BB_INT8, BB_INT16, BB_INT32, BB_INT64,
    BB_UINT8, BB_UINT16, BB_UINT32, BB_UINT64, BB_FLOAT32, BB_FLOAT64,
    BB_UFLOAT32, BB_UFLOAT64, BB_CHAR, BB_STRING, BB_LIST, BB_DICT
};
#define BB_CALLABLE 20u
#define BB_NONE (UINT32_MAX - 1u)
enum { BB_VALUE, BB_REF };

typedef struct BBApi BBApi;
typedef struct BBContext BBContext;
typedef struct BBModule BBModule;
typedef struct { uint64_t token; } BBHandle;
typedef struct { uint64_t token; } BBPersistent;
typedef BBStatus (*BBFunction)(BBContext *);
typedef BBStatus (*BBInit)(const BBApi *, BBModule *);
typedef void (*BBShutdown)(void *);

typedef struct {
    const char *name;
    uint32_t type, mode;
} BBParam;

typedef struct {
    const char *name;
    const BBParam *params;
    size_t count;
    uint32_t result;
    const char *effect;
} BBSignature;

typedef struct { BBSignature signature; BBFunction function; } BBExport;

/* All entries are owner-thread only. A call context and its local tokens
   expire on return. Persistent tokens belong to one runtime. */
struct BBApi {
    uint32_t abi_major, abi_minor, struct_size, flags;
    BBStatus (*define)(BBModule *, const char *, const char *, const BBExport *,
                       size_t, void *, BBShutdown);
    BBStatus (*state)(BBContext *, void **);
    BBStatus (*arg)(BBContext *, size_t, BBHandle *);
    BBStatus (*integer)(BBContext *, int64_t, BBHandle *);
    BBStatus (*unsigned_integer)(BBContext *, uint64_t, BBHandle *);
    BBStatus (*floating)(BBContext *, double, BBHandle *);
    BBStatus (*boolean)(BBContext *, uint32_t, BBHandle *);
    BBStatus (*string)(BBContext *, const char *, size_t, BBHandle *);
    BBStatus (*as_i64)(BBContext *, BBHandle, int64_t *);
    BBStatus (*as_u64)(BBContext *, BBHandle, uint64_t *);
    BBStatus (*as_f64)(BBContext *, BBHandle, double *);
    BBStatus (*as_bool)(BBContext *, BBHandle, uint32_t *);
    BBStatus (*view)(BBContext *, BBHandle, const char **, size_t *);
    BBStatus (*list)(BBContext *, BBHandle *);
    BBStatus (*dictionary)(BBContext *, BBHandle *);
    BBStatus (*length)(BBContext *, BBHandle, size_t *);
    BBStatus (*get)(BBContext *, BBHandle, BBHandle, BBHandle *);
    BBStatus (*put)(BBContext *, BBHandle, BBHandle, BBHandle, BBHandle *);
    BBStatus (*append)(BBContext *, BBHandle, BBHandle, BBHandle *);
    BBStatus (*read_ref)(BBContext *, BBHandle, BBHandle *);
    BBStatus (*write_ref)(BBContext *, BBHandle, BBHandle);
    BBStatus (*retain)(BBContext *, BBHandle, BBPersistent *);
    BBStatus (*borrow)(BBContext *, BBPersistent, BBHandle *);
    BBStatus (*release)(BBContext *, BBPersistent);
    BBStatus (*collect)(BBContext *);
    BBStatus (*result)(BBContext *, BBHandle);
    BBStatus (*finish)(BBContext *);
    BBStatus (*raise)(BBContext *, const char *, const char *, size_t);
    BBStatus (*panic)(BBContext *, const char *, size_t);
    /* NULL result discards a value or accepts a procedure. Return a non-OK
       status after cleanup. A thrown error stays rooted in this context. */
    BBStatus (*call)(BBContext *, BBHandle, const BBHandle *, size_t, BBHandle *);
};

static inline int bb_compatible(const BBApi *api) {
    return api && api->abi_major == BB_ABI_MAJOR && api->abi_minor == BB_ABI_MINOR &&
           api->struct_size >= sizeof(BBApi) && api->flags == 0;
}

BBStatus bb_module_init_v1(const BBApi *, BBModule *);

#ifdef __cplusplus
}
#endif
#endif
