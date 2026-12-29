#pragma once
#include "vm/slots.h"

#if defined(__x86_64__) && defined(__linux__) && !defined(BB_NO_JIT)
#define BB_HAS_JIT 1
#else
#define BB_HAS_JIT 0
#endif

enum {
    JIT_DEOPT = 0,
    JIT_RETURNED = 1
};

typedef struct JitCtx {
    BBImage *b;
    Frame *frame;
    Frame *stop;
    const FastIns *resume_pc;
    void *saved_rsp;
    uint8_t status;
} JitCtx;

typedef struct JitBlock {
    struct JitBlock *next;
    void *code;
    size_t size;
} JitBlock;

struct JitArena {
    JitBlock *blocks;
    void *trampoline;
    void *epilogue;
    size_t trampoline_size;
};

void bb_jit_free(BBImage *b);
bool bb_jit_compile(BBImage *b, Function *f);
void bb_jit_run(JitCtx *ctx, void *entry_addr);
