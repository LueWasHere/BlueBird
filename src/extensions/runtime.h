#pragma once
#include <bluebird.h>
#include "vm/slots.h"

const BBApi *bb_native_api(void);
const BBApiV2 *bb_native_api_v2(void);
const BBApiV3 *bb_native_api_v3(void);
BBStatus bb_native_register_v3(BBImage *, const char *name, const char *version,
                               const BBSignature *, size_t, BBInitV3);
BBStatus bb_native_register_v2(BBImage *, const char *name, const char *version,
                               const BBSignature *, size_t, BBInitV2);
BBStatus bb_native_register(BBImage *, const char *name, const char *version,
                            const BBSignature *, size_t, BBInit);
BBStatus bb_native_call(BBImage *, const char *module, const char *function,
                        const Scalar *, size_t, Scalar *, Frame *, Scalar *globals);
const char *bb_native_error(BBImage *);
size_t bb_native_retained(BBImage *);
void bb_native_finalize(HeapObject *);
void bb_native_shutdown(BBImage *);
void bb_native_mark(BBImage *, HeapObject **, void (*)(HeapObject **, Scalar));
void bb_link_native(BBImage *);
BBStatus bb_callback(BBImage *, Frame *, Scalar *globals, Id target,
                     const Scalar *, Id count, bool capture, Scalar *out);
