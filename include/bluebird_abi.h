#ifndef BLUEBIRD_ABI_H
#define BLUEBIRD_ABI_H
#include "bluebird.h"

/* ABIs 0.1 through 0.3 on Linux x86-64 and AArch64 (LP64). Offsets are bytes. */
#ifdef __cplusplus
#define BB_ASSERT static_assert
#else
#define BB_ASSERT _Static_assert
#endif
#define BB_SIZE(t,n) BB_ASSERT(sizeof(t) == (n), #t " size mismatch")
#define BB_OFFSET(t,f,n) BB_ASSERT(offsetof(t, f) == (n), #t "." #f " offset mismatch")

BB_SIZE(void *, 8);
BB_SIZE(size_t, 8);
BB_SIZE(BBStatus, 4);
BB_SIZE(BBHandle, 8);
BB_SIZE(BBPersistent, 8);
BB_SIZE(BBParam, 16);
BB_OFFSET(BBParam, name, 0);
BB_OFFSET(BBParam, type, 8);
BB_OFFSET(BBParam, mode, 12);
BB_SIZE(BBSignature, 40);
BB_OFFSET(BBSignature, name, 0);
BB_OFFSET(BBSignature, params, 8);
BB_OFFSET(BBSignature, count, 16);
BB_OFFSET(BBSignature, result, 24);
BB_OFFSET(BBSignature, effect, 32);
BB_SIZE(BBExport, 48);
BB_OFFSET(BBExport, signature, 0);
BB_OFFSET(BBExport, function, 40);
BB_SIZE(BBApi, 256);
BB_OFFSET(BBApi, abi_major, 0);
BB_OFFSET(BBApi, abi_minor, 4);
BB_OFFSET(BBApi, struct_size, 8);
BB_OFFSET(BBApi, flags, 12);
BB_OFFSET(BBApi, define, 16);
BB_OFFSET(BBApi, state, 24);
BB_OFFSET(BBApi, arg, 32);
BB_OFFSET(BBApi, integer, 40);
BB_OFFSET(BBApi, unsigned_integer, 48);
BB_OFFSET(BBApi, floating, 56);
BB_OFFSET(BBApi, boolean, 64);
BB_OFFSET(BBApi, string, 72);
BB_OFFSET(BBApi, as_i64, 80);
BB_OFFSET(BBApi, as_u64, 88);
BB_OFFSET(BBApi, as_f64, 96);
BB_OFFSET(BBApi, as_bool, 104);
BB_OFFSET(BBApi, view, 112);
BB_OFFSET(BBApi, list, 120);
BB_OFFSET(BBApi, dictionary, 128);
BB_OFFSET(BBApi, length, 136);
BB_OFFSET(BBApi, get, 144);
BB_OFFSET(BBApi, put, 152);
BB_OFFSET(BBApi, append, 160);
BB_OFFSET(BBApi, read_ref, 168);
BB_OFFSET(BBApi, write_ref, 176);
BB_OFFSET(BBApi, retain, 184);
BB_OFFSET(BBApi, borrow, 192);
BB_OFFSET(BBApi, release, 200);
BB_OFFSET(BBApi, collect, 208);
BB_OFFSET(BBApi, result, 216);
BB_OFFSET(BBApi, finish, 224);
BB_OFFSET(BBApi, raise, 232);
BB_OFFSET(BBApi, panic, 240);
BB_OFFSET(BBApi, call, 248);

BB_SIZE(BBApiV2, 280);
BB_OFFSET(BBApiV2, base, 0);
BB_OFFSET(BBApiV2, resource_adopt, 256);
BB_OFFSET(BBApiV2, resource_borrow, 264);
BB_OFFSET(BBApiV2, resource_close, 272);
BB_SIZE(BBApiV3, 296);
BB_OFFSET(BBApiV3, base, 0);
BB_OFFSET(BBApiV3, bytes, 280);
BB_OFFSET(BBApiV3, bytes_view, 288);

#undef BB_OFFSET
#undef BB_SIZE
#undef BB_ASSERT
#endif
