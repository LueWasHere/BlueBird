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
#define BB_RESOURCE 25u
#define BB_BYTES 26u
#define BB_ABI_V3_MINOR 3u
#define BB_ABI_V2_MINOR 2u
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

/* 0.1 providers keep their original initializer and exact table. For 0.2
   use the base fields directly after checking the outer table. */
typedef struct BBApiV2 {
    BBApi base;
    /* A nonzero kind belongs to this provider. Adopt transfers ownership
       only on success. destroy runs exactly once without API access. */
    BBStatus (*resource_adopt)(BBContext *, uint32_t kind, void *payload,
                               BBShutdown destroy, BBHandle *out);
    /* A successful borrow pins the payload through this call. NULL on
       success means closed. A wrong provider or kind is a contract error. */
    BBStatus (*resource_borrow)(BBContext *, BBHandle, uint32_t kind, void **out);
    /* Idempotent across copies. Outstanding borrows delay destruction. */
    BBStatus (*resource_close)(BBContext *, BBHandle, uint32_t kind);
} BBApiV2;

typedef BBStatus (*BBInitV2)(const BBApiV2 *, BBModule *);

static inline int bb_compatible_v2(const BBApiV2 *api) {
    return api && api->base.abi_major == BB_ABI_MAJOR &&
           api->base.abi_minor == BB_ABI_V2_MINOR &&
           api->base.struct_size >= sizeof *api && api->base.flags == 0;
}

typedef struct BBApiV3 {
    BBApiV2 base;
    /* Copy size octets. A null input is valid only when size is zero. */
    BBStatus (*bytes)(BBContext *, const uint8_t *, size_t, BBHandle *);
    /* Borrow immutable storage until this native invocation returns. */
    BBStatus (*bytes_view)(BBContext *, BBHandle, const uint8_t **, size_t *);
} BBApiV3;

typedef BBStatus (*BBInitV3)(const BBApiV3 *, BBModule *);

static inline int bb_compatible_v3(const BBApiV3 *api) {
    return api && api->base.base.abi_major == BB_ABI_MAJOR &&
           api->base.base.abi_minor == BB_ABI_V3_MINOR &&
           api->base.base.struct_size >= sizeof *api && api->base.base.flags == 0;
}

#if defined(__GNUC__) || defined(__clang__)
#define BB_EXPORT __attribute__((visibility("default")))
#else
#define BB_EXPORT
#endif

BB_EXPORT BBStatus bb_module_init_v3(const BBApiV3 *, BBModule *);
BB_EXPORT BBStatus bb_module_init_v2(const BBApiV2 *, BBModule *);
BB_EXPORT BBStatus bb_module_init_v1(const BBApi *, BBModule *);

#ifdef __cplusplus
}
#endif
#endif
