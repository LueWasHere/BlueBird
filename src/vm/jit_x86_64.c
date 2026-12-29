#define _POSIX_C_SOURCE 200809L
#include "vm/jit.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#if BB_HAS_JIT
#include <sys/mman.h>
#include <unistd.h>

/* x86-64 register encodings */
enum {
    RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7,
    R8 = 8, R9 = 9, R10 = 10, R11 = 11, R12 = 12, R13 = 13, R14 = 14, R15 = 15
};
enum { XMM0 = 0, XMM1 = 1, XMM2 = 2 };

/* x86-64 condition codes */
enum {
    CC_O = 0x0, CC_NO = 0x1, CC_B = 0x2, CC_AE = 0x3,
    CC_E = 0x4, CC_NE = 0x5, CC_BE = 0x6, CC_A = 0x7,
    CC_S = 0x8, CC_NS = 0x9, CC_P = 0xA, CC_NP = 0xB,
    CC_L = 0xC, CC_GE = 0xD, CC_LE = 0xE, CC_G = 0xF
};

/* Pinned System V callee-saved VM state registers */
#define REG_SLOTS RBX
#define REG_IMG   R12
#define REG_FRAME R13
#define REG_CTX   R14

typedef struct {
    uint32_t patch_pos;
    Id target;
} JitFixup;

typedef struct {
    unsigned char *code;
    size_t len, cap;
    JitFixup *jumps;
    size_t njumps, cap_jumps;
    JitFixup *deopts;
    size_t ndeopts, cap_deopts;
    bool oom;
} JitBuf;

static void jb_init(JitBuf *j) { memset(j, 0, sizeof *j); }
static void jb_free(JitBuf *j) { free(j->code); free(j->jumps); free(j->deopts); }

static bool jb_reserve(JitBuf *j, size_t extra) {
    if (j->oom) return false;
    if (j->len + extra <= j->cap) return true;
    size_t ncap = j->cap ? j->cap * 2 : 1024;
    while (ncap < j->len + extra) ncap *= 2;
    unsigned char *p = realloc(j->code, ncap);
    if (!p) { j->oom = true; return false; }
    j->code = p;
    j->cap = ncap;
    return true;
}

static inline void emit8(JitBuf *j, uint8_t b) {
    if (jb_reserve(j, 1)) j->code[j->len++] = b;
}

static inline void emit16(JitBuf *j, uint16_t v) {
    if (jb_reserve(j, 2)) { memcpy(j->code + j->len, &v, 2); j->len += 2; }
}

static inline void emit32(JitBuf *j, uint32_t v) {
    if (jb_reserve(j, 4)) { memcpy(j->code + j->len, &v, 4); j->len += 4; }
}

static inline void emit64(JitBuf *j, uint64_t v) {
    if (jb_reserve(j, 8)) { memcpy(j->code + j->len, &v, 8); j->len += 8; }
}

static inline void emit_rex(JitBuf *j, int w, int r, int x, int b) {
    uint8_t rex = (uint8_t)(0x40 | (w ? 8 : 0) | ((r & 8) ? 4 : 0) |
                            ((x & 8) ? 2 : 0) | ((b & 8) ? 1 : 0));
    if (rex != 0x40) emit8(j, rex);
}

static inline void emit_modrm_reg(JitBuf *j, int reg, int rm) {
    emit8(j, (uint8_t)(0xC0 | ((reg & 7) << 3) | (rm & 7)));
}

static void emit_modrm_disp(JitBuf *j, int reg, int base, int32_t disp) {
    int r = reg & 7, b = base & 7;
    if (disp == 0 && b != 5) {
        emit8(j, (uint8_t)((r << 3) | b));
        if (b == 4) emit8(j, 0x24);
    } else if (disp >= -128 && disp <= 127) {
        emit8(j, (uint8_t)(0x40 | (r << 3) | b));
        if (b == 4) emit8(j, 0x24);
        emit8(j, (uint8_t)(int8_t)disp);
    } else {
        emit8(j, (uint8_t)(0x80 | (r << 3) | b));
        if (b == 4) emit8(j, 0x24);
        emit32(j, (uint32_t)disp);
    }
}

static void emit_modrm_sib(JitBuf *j, int reg, int base, int idx, int scale_pow, int32_t disp) {
    int r = reg & 7, b = base & 7, x = idx & 7;
    uint8_t mod;
    if (disp == 0 && b != 5) mod = 0x00;
    else if (disp >= -128 && disp <= 127) mod = 0x40;
    else mod = 0x80;
    emit8(j, (uint8_t)(mod | (r << 3) | 4));
    emit8(j, (uint8_t)((scale_pow << 6) | (x << 3) | b));
    if (mod == 0x40) emit8(j, (uint8_t)(int8_t)disp);
    else if (mod == 0x80) emit32(j, (uint32_t)disp);
}

/* Core x86-64 encoders */
static void push_r(JitBuf *j, int r) { if (r >= 8) emit8(j, 0x41); emit8(j, (uint8_t)(0x50 + (r & 7))); }
static void pop_r(JitBuf *j, int r)  { if (r >= 8) emit8(j, 0x41); emit8(j, (uint8_t)(0x58 + (r & 7))); }
static void emit_ret(JitBuf *j)      { emit8(j, 0xC3); }
static void call_r(JitBuf *j, int r) { if (r >= 8) emit8(j, 0x41); emit8(j, 0xFF); emit8(j, (uint8_t)(0xD0 | (r & 7))); }
static void jmp_r(JitBuf *j, int r)  { if (r >= 8) emit8(j, 0x41); emit8(j, 0xFF); emit8(j, (uint8_t)(0xE0 | (r & 7))); }

static void mov_rr(JitBuf *j, int dst, int src) {
    emit_rex(j, 1, src, 0, dst);
    emit8(j, 0x89);
    emit_modrm_reg(j, src, dst);
}

static void mov_r64_imm64(JitBuf *j, int dst, uint64_t imm) {
    if (imm <= UINT32_MAX) {
        if (dst >= 8) emit8(j, 0x41);
        emit8(j, (uint8_t)(0xB8 + (dst & 7)));
        emit32(j, (uint32_t)imm);
    } else {
        emit_rex(j, 1, 0, 0, dst);
        emit8(j, (uint8_t)(0xB8 + (dst & 7)));
        emit64(j, imm);
    }
}

static void mov_r64_i64(JitBuf *j, int dst, int64_t imm) {
    if (imm >= 0 && imm <= INT32_MAX) {
        mov_r64_imm64(j, dst, (uint64_t)imm);
    } else if (imm >= INT32_MIN && imm <= INT32_MAX) {
        emit_rex(j, 1, 0, 0, dst);
        emit8(j, 0xC7);
        emit_modrm_reg(j, 0, dst);
        emit32(j, (uint32_t)(int32_t)imm);
    } else {
        emit_rex(j, 1, 0, 0, dst);
        emit8(j, (uint8_t)(0xB8 + (dst & 7)));
        emit64(j, (uint64_t)imm);
    }
}

static void mov_r32_imm32(JitBuf *j, int dst, uint32_t imm) {
    if (dst >= 8) emit8(j, 0x41);
    emit8(j, (uint8_t)(0xB8 + (dst & 7)));
    emit32(j, imm);
}

static void mov_r64_m(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 1, dst, 0, base);
    emit8(j, 0x8B);
    emit_modrm_disp(j, dst, base, disp);
}

static void mov_m_r64(JitBuf *j, int base, int32_t disp, int src) {
    emit_rex(j, 1, src, 0, base);
    emit8(j, 0x89);
    emit_modrm_disp(j, src, base, disp);
}

static void mov_r32_m(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 0, dst, 0, base);
    emit8(j, 0x8B);
    emit_modrm_disp(j, dst, base, disp);
}

static void mov_m_r32(JitBuf *j, int base, int32_t disp, int src) {
    emit_rex(j, 0, src, 0, base);
    emit8(j, 0x89);
    emit_modrm_disp(j, src, base, disp);
}

static void movzx_r32_m8(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 0, dst, 0, base);
    emit8(j, 0x0F); emit8(j, 0xB6);
    emit_modrm_disp(j, dst, base, disp);
}

static void movzx_r32_sib8(JitBuf *j, int dst, int base, int idx, int32_t disp) {
    emit_rex(j, 0, dst, idx, base);
    emit8(j, 0x0F); emit8(j, 0xB6);
    emit_modrm_sib(j, dst, base, idx, 0, disp);
}

static void mov_r64_sib(JitBuf *j, int dst, int base, int idx, int scale_pow, int32_t disp) {
    emit_rex(j, 1, dst, idx, base);
    emit8(j, 0x8B);
    emit_modrm_sib(j, dst, base, idx, scale_pow, disp);
}

static void mov_sib_r64(JitBuf *j, int base, int idx, int scale_pow, int32_t disp, int src) {
    emit_rex(j, 1, src, idx, base);
    emit8(j, 0x89);
    emit_modrm_sib(j, src, base, idx, scale_pow, disp);
}

static void mov_m64_imm32(JitBuf *j, int base, int32_t disp, int32_t imm) {
    emit_rex(j, 1, 0, 0, base);
    emit8(j, 0xC7);
    emit_modrm_disp(j, 0, base, disp);
    emit32(j, (uint32_t)imm);
}

static void mov_m32_imm32(JitBuf *j, int base, int32_t disp, uint32_t imm) {
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0xC7);
    emit_modrm_disp(j, 0, base, disp);
    emit32(j, imm);
}

static void mov_m16_imm16(JitBuf *j, int base, int32_t disp, uint16_t imm) {
    emit8(j, 0x66);
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0xC7);
    emit_modrm_disp(j, 0, base, disp);
    emit16(j, imm);
}

static void mov_m8_imm8(JitBuf *j, int base, int32_t disp, uint8_t imm) {
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0xC6);
    emit_modrm_disp(j, 0, base, disp);
    emit8(j, imm);
}

static void lea_r_m(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 1, dst, 0, base);
    emit8(j, 0x8D);
    emit_modrm_disp(j, dst, base, disp);
}

static void lea_r_sib(JitBuf *j, int dst, int base, int idx, int scale_pow, int32_t disp) {
    emit_rex(j, 1, dst, idx, base);
    emit8(j, 0x8D);
    emit_modrm_sib(j, dst, base, idx, scale_pow, disp);
}

/* ALU ops */
static void alu_rr(JitBuf *j, uint8_t op, int dst, int src) {
    emit_rex(j, 1, src, 0, dst);
    emit8(j, op);
    emit_modrm_reg(j, src, dst);
}
static void add_rr(JitBuf *j, int d, int s)  { alu_rr(j, 0x01, d, s); }
static void and_rr(JitBuf *j, int d, int s)  { alu_rr(j, 0x21, d, s); }
static void sub_rr(JitBuf *j, int d, int s)  { alu_rr(j, 0x29, d, s); }
static void cmp_rr(JitBuf *j, int d, int s)  { alu_rr(j, 0x39, d, s); }
static void test_rr(JitBuf *j, int d, int s) { alu_rr(j, 0x85, d, s); }

static void test_r32_r32(JitBuf *j, int d, int s) {
    emit_rex(j, 0, s, 0, d);
    emit8(j, 0x85);
    emit_modrm_reg(j, s, d);
}

static void alu_r_imm(JitBuf *j, int subop, int r, int32_t imm) {
    emit_rex(j, 1, 0, 0, r);
    if (imm >= -128 && imm <= 127) {
        emit8(j, 0x83);
        emit_modrm_reg(j, subop, r);
        emit8(j, (uint8_t)(int8_t)imm);
    } else {
        emit8(j, 0x81);
        emit_modrm_reg(j, subop, r);
        emit32(j, (uint32_t)imm);
    }
}
static void add_r_imm(JitBuf *j, int r, int32_t v) { alu_r_imm(j, 0, r, v); }
static void and_r_imm(JitBuf *j, int r, int32_t v) { alu_r_imm(j, 4, r, v); }
static void sub_r_imm(JitBuf *j, int r, int32_t v) { alu_r_imm(j, 5, r, v); }
static void cmp_r_imm(JitBuf *j, int r, int32_t v) { alu_r_imm(j, 7, r, v); }

static void cmp_r32_imm(JitBuf *j, int r, int32_t imm) {
    emit_rex(j, 0, 0, 0, r);
    if (imm >= -128 && imm <= 127) {
        emit8(j, 0x83);
        emit_modrm_reg(j, 7, r);
        emit8(j, (uint8_t)(int8_t)imm);
    } else {
        emit8(j, 0x81);
        emit_modrm_reg(j, 7, r);
        emit32(j, (uint32_t)imm);
    }
}

static void cmp_r32_m32(JitBuf *j, int r, int base, int32_t disp) {
    emit_rex(j, 0, r, 0, base);
    emit8(j, 0x3B);
    emit_modrm_disp(j, r, base, disp);
}

static void and_r32_imm32(JitBuf *j, int r, uint32_t imm) {
    emit_rex(j, 0, 0, 0, r);
    emit8(j, 0x81);
    emit_modrm_reg(j, 4, r);
    emit32(j, imm);
}

static void add_m32_imm(JitBuf *j, int base, int32_t disp, int32_t imm) {
    emit_rex(j, 0, 0, 0, base);
    if (imm >= -128 && imm <= 127) {
        emit8(j, 0x83);
        emit_modrm_disp(j, 0, base, disp);
        emit8(j, (uint8_t)(int8_t)imm);
    } else {
        emit8(j, 0x81);
        emit_modrm_disp(j, 0, base, disp);
        emit32(j, (uint32_t)imm);
    }
}

static void add_r_m64(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 1, dst, 0, base);
    emit8(j, 0x03);
    emit_modrm_disp(j, dst, base, disp);
}

static void sub_r_m64(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 1, dst, 0, base);
    emit8(j, 0x2B);
    emit_modrm_disp(j, dst, base, disp);
}

static void cmp_r_m64(JitBuf *j, int dst, int base, int32_t disp) {
    emit_rex(j, 1, dst, 0, base);
    emit8(j, 0x3B);
    emit_modrm_disp(j, dst, base, disp);
}

static void cmp_m32_imm(JitBuf *j, int base, int32_t disp, int32_t imm) {
    emit_rex(j, 0, 0, 0, base);
    if (imm >= -128 && imm <= 127) {
        emit8(j, 0x83);
        emit_modrm_disp(j, 7, base, disp);
        emit8(j, (uint8_t)(int8_t)imm);
    } else {
        emit8(j, 0x81);
        emit_modrm_disp(j, 7, base, disp);
        emit32(j, (uint32_t)imm);
    }
}

static void cmp_m8_imm8(JitBuf *j, int base, int32_t disp, uint8_t imm) {
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0x80);
    emit_modrm_disp(j, 7, base, disp);
    emit8(j, imm);
}

static void test_m32_imm32(JitBuf *j, int base, int32_t disp, uint32_t imm) {
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0xF7);
    emit_modrm_disp(j, 0, base, disp);
    emit32(j, imm);
}

static void inc_m32(JitBuf *j, int base, int32_t disp) {
    emit_rex(j, 0, 0, 0, base);
    emit8(j, 0xFF);
    emit_modrm_disp(j, 0, base, disp);
}

static void imul_rr(JitBuf *j, int dst, int src) {
    emit_rex(j, 1, dst, 0, src);
    emit8(j, 0x0F); emit8(j, 0xAF);
    emit_modrm_reg(j, dst, src);
}

static void imul_r_r_imm(JitBuf *j, int dst, int src, int32_t imm) {
    emit_rex(j, 1, dst, 0, src);
    if (imm >= -128 && imm <= 127) {
        emit8(j, 0x6B);
        emit_modrm_reg(j, dst, src);
        emit8(j, (uint8_t)(int8_t)imm);
    } else {
        emit8(j, 0x69);
        emit_modrm_reg(j, dst, src);
        emit32(j, (uint32_t)imm);
    }
}

static void mul_r64(JitBuf *j, int r) {
    emit_rex(j, 1, 0, 0, r);
    emit8(j, 0xF7);
    emit_modrm_reg(j, 4, r);
}

static void cqo_ins(JitBuf *j) { emit8(j, 0x48); emit8(j, 0x99); }

static void idiv_r64(JitBuf *j, int r) {
    emit_rex(j, 1, 0, 0, r);
    emit8(j, 0xF7);
    emit_modrm_reg(j, 7, r);
}

static void shift_r_imm8(JitBuf *j, int subop, int r, uint8_t sh) {
    if (!sh) return;
    emit_rex(j, 1, 0, 0, r);
    emit8(j, 0xC1);
    emit_modrm_reg(j, subop, r);
    emit8(j, sh);
}
static void shl_r(JitBuf *j, int r, uint8_t sh) { shift_r_imm8(j, 4, r, sh); }
static void shr_r(JitBuf *j, int r, uint8_t sh) { shift_r_imm8(j, 5, r, sh); }

static void setcc_al_zext(JitBuf *j, uint8_t cc) {
    emit8(j, 0x0F); emit8(j, (uint8_t)(0x90 | cc)); emit8(j, 0xC0);
    emit8(j, 0x0F); emit8(j, 0xB6); emit8(j, 0xC0);
}

/* SSE2 double & 128-bit move encoders */
static void movsd_x_m(JitBuf *j, int xmm, int base, int32_t disp) {
    emit8(j, 0xF2); emit_rex(j, 0, 0, 0, base);
    emit8(j, 0x0F); emit8(j, 0x10);
    emit_modrm_disp(j, xmm, base, disp);
}

static void movsd_m_x(JitBuf *j, int base, int32_t disp, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 0, 0, 0, base);
    emit8(j, 0x0F); emit8(j, 0x11);
    emit_modrm_disp(j, xmm, base, disp);
}

static void movsd_x_sib(JitBuf *j, int xmm, int base, int idx, int scale_pow, int32_t disp) {
    emit8(j, 0xF2); emit_rex(j, 0, 0, idx, base);
    emit8(j, 0x0F); emit8(j, 0x10);
    emit_modrm_sib(j, xmm, base, idx, scale_pow, disp);
}

static void movsd_sib_x(JitBuf *j, int base, int idx, int scale_pow, int32_t disp, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 0, 0, idx, base);
    emit8(j, 0x0F); emit8(j, 0x11);
    emit_modrm_sib(j, xmm, base, idx, scale_pow, disp);
}

static void sse_sd_op(JitBuf *j, uint8_t op, int dst, int src) {
    emit8(j, 0xF2); emit8(j, 0x0F); emit8(j, op);
    emit_modrm_reg(j, dst, src);
}

static void ucomisd_xx(JitBuf *j, int a, int b) {
    emit8(j, 0x66); emit8(j, 0x0F); emit8(j, 0x2E);
    emit_modrm_reg(j, a, b);
}

static void movq_r_x(JitBuf *j, int r, int xmm) {
    emit8(j, 0x66); emit_rex(j, 1, 0, 0, r);
    emit8(j, 0x0F); emit8(j, 0x7E);
    emit_modrm_reg(j, xmm, r);
}

static void movq_x_r(JitBuf *j, int xmm, int r) {
    emit8(j, 0x66); emit_rex(j, 1, 0, 0, r);
    emit8(j, 0x0F); emit8(j, 0x6E);
    emit_modrm_reg(j, xmm, r);
}

static void cvtsi2sd_xr(JitBuf *j, int xmm, int r) {
    emit8(j, 0xF2); emit_rex(j, 1, 0, 0, r);
    emit8(j, 0x0F); emit8(j, 0x2A);
    emit_modrm_reg(j, xmm, r);
}

static void cvttsd2si_rx(JitBuf *j, int r, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 1, r, 0, 0);
    emit8(j, 0x0F); emit8(j, 0x2C);
    emit_modrm_reg(j, r, xmm);
}

/* Local relative jumps */
static uint32_t emit_jmp_local(JitBuf *j) {
    emit8(j, 0xE9);
    uint32_t pos = (uint32_t)j->len;
    emit32(j, 0);
    return pos;
}

static uint32_t emit_jcc_local(JitBuf *j, uint8_t cc) {
    emit8(j, 0x0F); emit8(j, (uint8_t)(0x80 | cc));
    uint32_t pos = (uint32_t)j->len;
    emit32(j, 0);
    return pos;
}

static void patch_local(JitBuf *j, uint32_t patch_pos) {
    if (j->oom) return;
    int32_t rel = (int32_t)(j->len - (patch_pos + 4));
    memcpy(j->code + patch_pos, &rel, 4);
}

static void add_fixup(JitBuf *j, JitFixup **arr, size_t *n, size_t *cap, uint32_t pos, Id target) {
    if (j->oom) return;
    if (*n == *cap) {
        size_t nc = *cap ? *cap * 2 : 64;
        JitFixup *p = realloc(*arr, nc * sizeof *p);
        if (!p) { j->oom = true; return; }
        *arr = p;
        *cap = nc;
    }
    (*arr)[(*n)++] = (JitFixup){pos, target};
}

static void jmp_to_ins(JitBuf *j, Id target) {
    uint32_t pos = emit_jmp_local(j);
    add_fixup(j, &j->jumps, &j->njumps, &j->cap_jumps, pos, target);
}

static void jcc_to_ins(JitBuf *j, uint8_t cc, Id target) {
    uint32_t pos = emit_jcc_local(j, cc);
    add_fixup(j, &j->jumps, &j->njumps, &j->cap_jumps, pos, target);
}

static void jmp_deopt(JitBuf *j, Id ins_idx) {
    uint32_t pos = emit_jmp_local(j);
    add_fixup(j, &j->deopts, &j->ndeopts, &j->cap_deopts, pos, ins_idx);
}

static void jcc_deopt(JitBuf *j, uint8_t cc, Id ins_idx) {
    uint32_t pos = emit_jcc_local(j, cc);
    add_fixup(j, &j->deopts, &j->ndeopts, &j->cap_deopts, pos, ins_idx);
}

/* Copy 16-byte Scalar via two 8-byte GPR moves to match 8B store granularity
   and avoid 16B->8B store-forwarding stalls on x86-64. Clobbers tmp1, tmp2. */
static void copy_scalar_16(JitBuf *j, int dst_base, int32_t dst_off,
                           int src_base, int32_t src_off, int tmp1, int tmp2) {
    mov_r64_m(j, tmp1, src_base, src_off);
    mov_r64_m(j, tmp2, src_base, src_off + 8);
    mov_m_r64(j, dst_base, dst_off, tmp1);
    mov_m_r64(j, dst_base, dst_off + 8, tmp2);
}

/* Helpers for Scalar slots and common idioms */
static inline int32_t slot_off(uint16_t idx) { return (int32_t)idx * (int32_t)sizeof(Scalar); }
static inline int32_t val_off(uint16_t idx)  { return slot_off(idx) + (int32_t)offsetof(Scalar, i); }

static void emit_store_i64_opt(JitBuf *j, uint16_t dst, uint8_t dk, int val_reg, Id cur, bool already_i64) {
    if (dk > DEST_I64) { jmp_deopt(j, cur); return; }
    int32_t off = slot_off(dst);
    if (!already_i64) {
        cmp_m32_imm(j, REG_SLOTS, off, BOX);
        jcc_deopt(j, CC_E, cur);
        mov_m64_imm32(j, REG_SLOTS, off, SIGNED);
    }
    mov_m_r64(j, REG_SLOTS, off + (int32_t)offsetof(Scalar, i), val_reg);
}

static void emit_store_i64(JitBuf *j, uint16_t dst, uint8_t dk, int val_reg, Id cur) {
    emit_store_i64_opt(j, dst, dk, val_reg, cur, false);
}

static void emit_store_f64_opt(JitBuf *j, uint16_t dst, uint8_t dk, int xmm, Id cur, bool already_f64) {
    if (dk != DEST_PLAIN && dk != DEST_F64) { jmp_deopt(j, cur); return; }
    int32_t off = slot_off(dst);
    if (!already_f64) {
        cmp_m32_imm(j, REG_SLOTS, off, BOX);
        jcc_deopt(j, CC_E, cur);
        mov_m64_imm32(j, REG_SLOTS, off, FLOATING);
    }
    movsd_m_x(j, REG_SLOTS, off + (int32_t)offsetof(Scalar, real), xmm);
}

static void emit_store_f64(JitBuf *j, uint16_t dst, uint8_t dk, int xmm, Id cur) {
    emit_store_f64_opt(j, dst, dk, xmm, cur, false);
}

static void emit_store_bool(JitBuf *j, uint16_t dst, int val_reg, Id cur) {
    int32_t off = slot_off(dst);
    cmp_m32_imm(j, REG_SLOTS, off, BOX);
    jcc_deopt(j, CC_E, cur);
    mov_m64_imm32(j, REG_SLOTS, off, BOOLEAN);
    mov_m_r64(j, REG_SLOTS, off + (int32_t)offsetof(Scalar, i), val_reg);
}

static void emit_check_finite(JitBuf *j, int xmm, Id cur) {
    movq_r_x(j, RAX, xmm);
    shr_r(j, RAX, 52);
    and_r32_imm32(j, RAX, 0x7FF);
    cmp_r32_imm(j, RAX, 0x7FF);
    jcc_deopt(j, CC_E, cur);
}

static void emit_mod_pos_const(JitBuf *j, const ModMagic *mm, Id cur) {
    test_rr(j, RAX, RAX);
    jcc_deopt(j, CC_S, cur);
    if (mm->pow2) {
        int64_t mask = mm->d - 1;
        if (mask >= 0 && mask <= INT32_MAX) {
            and_r_imm(j, RAX, (int32_t)mask);
        } else {
            mov_r64_i64(j, RCX, mask);
            and_rr(j, RAX, RCX);
        }
        return;
    }
    mov_rr(j, R8, RAX);
    mov_r64_imm64(j, RCX, mm->magic);
    mul_r64(j, RCX);
    shr_r(j, RDX, mm->shift);
    if (mm->d >= INT32_MIN && mm->d <= INT32_MAX) {
        imul_r_r_imm(j, RDX, RDX, (int32_t)mm->d);
    } else {
        mov_r64_i64(j, RCX, mm->d);
        imul_rr(j, RDX, RCX);
    }
    sub_rr(j, R8, RDX);
    mov_rr(j, RAX, R8);
}

static void emit_add_r_i64(JitBuf *j, int dst, int64_t imm, int scratch) {
    if (imm >= INT32_MIN && imm <= INT32_MAX) add_r_imm(j, dst, (int32_t)imm);
    else { mov_r64_i64(j, scratch, imm); add_rr(j, dst, scratch); }
}

static void emit_sub_r_i64(JitBuf *j, int dst, int64_t imm, int scratch) {
    if (imm >= INT32_MIN && imm <= INT32_MAX) sub_r_imm(j, dst, (int32_t)imm);
    else { mov_r64_i64(j, scratch, imm); sub_rr(j, dst, scratch); }
}

static void emit_cmp_r_i64(JitBuf *j, int dst, int64_t imm, int scratch) {
    if (imm >= INT32_MIN && imm <= INT32_MAX) cmp_r_imm(j, dst, (int32_t)imm);
    else { mov_r64_i64(j, scratch, imm); cmp_rr(j, dst, scratch); }
}

static void emit_imul_r_i64(JitBuf *j, int dst, int64_t imm, int scratch) {
    if (imm >= INT32_MIN && imm <= INT32_MAX) imul_r_r_imm(j, dst, dst, (int32_t)imm);
    else { mov_r64_i64(j, scratch, imm); imul_rr(j, dst, scratch); }
}

static size_t page_align(size_t n) {
    long ps = sysconf(_SC_PAGESIZE);
    size_t page = ps > 0 ? (size_t)ps : 4096;
    return (n + page - 1) & ~(page - 1);
}

static bool ensure_arena(BBImage *b) {
    if (b->jit_arena) return b->jit_arena->trampoline != NULL;
    Scalar probe = {.type = SIGNED, .length = 123, .readonly = 1, .owned = 1};
    uint32_t w1 = 0;
    memcpy(&w1, (const unsigned char *)&probe + 4, 4);
    if (w1 != (123u | (1u << 30) | (1u << 31))) return false;

    JitArena *arena = calloc(1, sizeof *arena);
    if (!arena) return false;

    JitBuf tb;
    jb_init(&tb);
    push_r(&tb, RBX);
    push_r(&tb, RBP);
    push_r(&tb, R12);
    push_r(&tb, R13);
    push_r(&tb, R14);
    push_r(&tb, R15);
    sub_r_imm(&tb, RSP, 8);
    mov_rr(&tb, REG_CTX, RDI);
    mov_m_r64(&tb, REG_CTX, (int32_t)offsetof(JitCtx, saved_rsp), RSP);
    mov_r64_m(&tb, REG_IMG, REG_CTX, (int32_t)offsetof(JitCtx, b));
    mov_r64_m(&tb, REG_FRAME, REG_CTX, (int32_t)offsetof(JitCtx, frame));
    lea_r_m(&tb, REG_SLOTS, REG_FRAME, (int32_t)offsetof(Frame, slots));
    call_r(&tb, RSI);
    mov_m_r64(&tb, REG_CTX, (int32_t)offsetof(JitCtx, frame), REG_FRAME);
    mov_m8_imm8(&tb, REG_CTX, (int32_t)offsetof(JitCtx, status), JIT_RETURNED);
    size_t epi_off = tb.len;
    add_r_imm(&tb, RSP, 8);
    pop_r(&tb, R15);
    pop_r(&tb, R14);
    pop_r(&tb, R13);
    pop_r(&tb, R12);
    pop_r(&tb, RBP);
    pop_r(&tb, RBX);
    emit_ret(&tb);

    if (tb.oom) { jb_free(&tb); free(arena); return false; }
    size_t tsz = page_align(tb.len);
    void *mem = mmap(NULL, tsz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { jb_free(&tb); free(arena); return false; }
    memcpy(mem, tb.code, tb.len);
    jb_free(&tb);
    if (mprotect(mem, tsz, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, tsz);
        free(arena);
        return false;
    }
    arena->trampoline = mem;
    arena->epilogue = (unsigned char *)mem + epi_off;
    arena->trampoline_size = tsz;
    b->jit_arena = arena;
    return true;
}

void bb_jit_free(BBImage *b) {
    if (!b) return;
    if (b->fn) {
        for (Id i = 0; i < b->functions; i++) {
            free(b->fn[i].jit_pc_map);
            b->fn[i].jit_pc_map = NULL;
            b->fn[i].jit_entry = NULL;
        }
    }
    JitArena *arena = b->jit_arena;
    if (!arena) return;
    JitBlock *blk = arena->blocks;
    while (blk) {
        JitBlock *next = blk->next;
        munmap(blk->code, blk->size);
        free(blk);
        blk = next;
    }
    if (arena->trampoline) munmap(arena->trampoline, arena->trampoline_size);
    free(arena);
    b->jit_arena = NULL;
}

typedef void (*JitTrampolineFn)(JitCtx *ctx, void *entry_addr);

void bb_jit_run(JitCtx *ctx, void *entry_addr) {
    JitTrampolineFn fn = NULL;
    memcpy(&fn, &ctx->b->jit_arena->trampoline, sizeof fn);
    fn(ctx, entry_addr);
}

/* Return numeric (RAX for i64, XMM0 for f64) to caller frame; deopts BEFORE popping if slow. */
static void emit_ret_numeric(JitBuf *j, bool is_float, Id cur) {
    mov_r64_m(j, RSI, REG_FRAME, (int32_t)offsetof(Frame, caller));
    cmp_r_m64(j, RSI, REG_CTX, (int32_t)offsetof(JitCtx, stop));
    jcc_deopt(j, CC_E, cur);

    mov_r32_m(j, RCX, REG_FRAME, (int32_t)offsetof(Frame, dest));
    cmp_r32_imm(j, RCX, -1);
    uint32_t skip_store = emit_jcc_local(j, CC_E);

    movzx_r32_m8(j, RDX, REG_FRAME, (int32_t)offsetof(Frame, dest_kind));
    if (!is_float) {
        cmp_r32_imm(j, RDX, DEST_I64);
        jcc_deopt(j, CC_A, cur);
    } else {
        and_r32_imm32(j, RDX, ~2u);
        cmp_r32_imm(j, RDX, 0);
        jcc_deopt(j, CC_NE, cur);
    }
    shl_r(j, RCX, 4);
    lea_r_sib(j, RDI, RSI, RCX, 0, (int32_t)offsetof(Frame, slots));
    cmp_m32_imm(j, RDI, 0, BOX);
    jcc_deopt(j, CC_E, cur);
    if (!is_float) {
        mov_m64_imm32(j, RDI, 0, SIGNED);
        mov_m_r64(j, RDI, (int32_t)offsetof(Scalar, i), RAX);
    } else {
        mov_m64_imm32(j, RDI, 0, FLOATING);
        movsd_m_x(j, RDI, (int32_t)offsetof(Scalar, real), XMM0);
    }

    patch_local(j, skip_store);
    mov_r64_m(j, RDX, REG_FRAME, (int32_t)offsetof(Frame, slab));
    mov_m_r64(j, REG_IMG, (int32_t)offsetof(BBImage, frame_slab), RDX);
    mov_r64_m(j, RDX, REG_FRAME, (int32_t)offsetof(Frame, saved_pos));
    mov_m_r64(j, REG_IMG, (int32_t)offsetof(BBImage, frame_pos), RDX);
    mov_rr(j, REG_FRAME, RSI);
    lea_r_m(j, REG_SLOTS, REG_FRAME, (int32_t)offsetof(Frame, slots));
    emit_ret(j);
}

/* Inline FrameSlab push + direct JIT-to-JIT call.
   kind: 0 = CALL_FAST_1, 1 = SUB_CALL_1, 2 = CALL_FAST_2 */
static void emit_call_fast(JitBuf *j, BBImage *b, const Function *caller_fn,
                           const FastIns *pc, Id cur, int kind) {
    Id callee_id = pc->aux.u.u0;
    if (callee_id >= b->functions) { jmp_deopt(j, cur); return; }
    Function *callee = b->fn + callee_id;
    if (!callee->fast || !callee->frame_bytes) { jmp_deopt(j, cur); return; }

    /* Check depth < MAX_DEPTH */
    mov_r32_m(j, R11, REG_FRAME, (int32_t)offsetof(Frame, depth));
    cmp_r32_imm(j, R11, MAX_DEPTH);
    jcc_deopt(j, CC_AE, cur);

    /* Load callee->jit_entry dynamically; deopt if callee not yet compiled */
    mov_r64_imm64(j, R9, (uint64_t)(uintptr_t)callee);
    mov_r64_m(j, R8, R9, (int32_t)offsetof(Function, jit_entry));
    test_rr(j, R8, R8);
    jcc_deopt(j, CC_E, cur);

    /* Validate arguments BEFORE mutating frame_slab */
    if (kind == 1) { /* SUB_CALL_1 */
        int32_t off_b = slot_off(pc->b);
        cmp_m32_imm(j, REG_SLOTS, off_b, SIGNED);
        jcc_deopt(j, CC_NE, cur);
        mov_r64_m(j, RAX, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, i));
        sub_r_imm(j, RAX, (int16_t)pc->c);
        jcc_deopt(j, CC_O, cur);
    } else if (kind == 0) { /* CALL_FAST_1: primitive non-owned (< STRING) */
        int32_t off_b = slot_off(pc->b);
        mov_r32_m(j, RCX, REG_SLOTS, off_b);
        cmp_r32_imm(j, RCX, 0);
        jcc_deopt(j, CC_E, cur);
        cmp_r32_imm(j, RCX, STRING);
        jcc_deopt(j, CC_AE, cur);
    } else { /* CALL_FAST_2: 2 primitive non-owned args (< STRING) */
        int32_t off_0 = slot_off(pc->b);
        int32_t off_1 = slot_off((uint16_t)(pc->b + 1));
        mov_r32_m(j, RCX, REG_SLOTS, off_0);
        cmp_r32_imm(j, RCX, 0);
        jcc_deopt(j, CC_E, cur);
        cmp_r32_imm(j, RCX, STRING);
        jcc_deopt(j, CC_AE, cur);
        mov_r32_m(j, RCX, REG_SLOTS, off_1);
        cmp_r32_imm(j, RCX, 0);
        jcc_deopt(j, CC_E, cur);
        cmp_r32_imm(j, RCX, STRING);
        jcc_deopt(j, CC_AE, cur);
    }

    /* Bump-allocate child Frame on b->frame_slab */
    mov_r64_m(j, RSI, REG_IMG, (int32_t)offsetof(BBImage, frame_slab));
    test_rr(j, RSI, RSI);
    jcc_deopt(j, CC_E, cur);
    mov_r64_m(j, RDI, REG_IMG, (int32_t)offsetof(BBImage, frame_pos));
    lea_r_m(j, RDX, RDI, (int32_t)callee->frame_bytes);
    cmp_r_m64(j, RDX, RSI, (int32_t)offsetof(FrameSlab, cap));
    jcc_deopt(j, CC_A, cur);
    mov_m_r64(j, REG_IMG, (int32_t)offsetof(BBImage, frame_pos), RDX);

    /* R10 = child = (Frame *)((unsigned char *)slab->data + saved_pos) */
    lea_r_sib(j, R10, RSI, RDI, 0, (int32_t)offsetof(FrameSlab, data));

    /* Save caller's FastIns * so deopt/exceptions in callee have exact call-site PC */
    mov_r64_imm64(j, RCX, (uint64_t)(uintptr_t)(caller_fn->fast + cur));
    mov_m_r64(j, REG_FRAME, (int32_t)offsetof(Frame, saved_fast), RCX);

    /* Initialize child Frame header */
    mov_m_r64(j, R10, (int32_t)offsetof(Frame, caller), REG_FRAME);
    mov_m_r64(j, R10, (int32_t)offsetof(Frame, func), R9);
    mov_m_r64(j, R10, (int32_t)offsetof(Frame, slab), RSI);
    mov_m_r64(j, R10, (int32_t)offsetof(Frame, saved_pos), RDI);
    mov_m32_imm32(j, R10, (int32_t)offsetof(Frame, fn), callee_id);
    mov_m32_imm32(j, R10, (int32_t)offsetof(Frame, dest), pc->a == ABSENT16 ? ABSENT : (Id)pc->a);
    add_r_imm(j, R11, 1);
    mov_m_r32(j, R10, (int32_t)offsetof(Frame, depth), R11);
    mov_m8_imm8(j, R10, (int32_t)offsetof(Frame, dest_kind), pc->flags);
    mov_m16_imm16(j, R10, (int32_t)offsetof(Frame, stage), 0);
    mov_m64_imm32(j, R10, (int32_t)offsetof(Frame, saved_fast), 0);
    mov_m64_imm32(j, R10, (int32_t)offsetof(Frame, pending), 0);

    /* Write arguments */
    int32_t slots_base = (int32_t)offsetof(Frame, slots);
    if (kind == 1) {
        mov_m64_imm32(j, R10, slots_base, SIGNED);
        mov_m_r64(j, R10, slots_base + (int32_t)offsetof(Scalar, i), RAX);
    } else if (kind == 0) {
        copy_scalar_16(j, R10, slots_base, REG_SLOTS, slot_off(pc->b), RAX, RCX);
    } else {
        copy_scalar_16(j, R10, slots_base, REG_SLOTS, slot_off(pc->b), RAX, RCX);
        copy_scalar_16(j, R10, slots_base + (int32_t)sizeof(Scalar),
                       REG_SLOTS, slot_off((uint16_t)(pc->b + 1)), RAX, RCX);
    }

    /* Zero remaining slot headers if !(callee->fast_flags & FN_NO_ALLOC) */
    if (!(callee->fast_flags & FN_NO_ALLOC)) {
        Id arity = (kind == 2) ? 2 : 1;
        Id total = callee->fast_slots ? callee->fast_slots : callee->slots;
        if (total > arity) {
            Id rem = total - arity;
            if (rem <= 12) {
                for (Id s = arity; s < total; s++)
                    mov_m64_imm32(j, R10, slots_base + slot_off((uint16_t)s), 0);
            } else {
                lea_r_m(j, RDI, R10, slots_base + slot_off((uint16_t)arity));
                mov_r32_imm32(j, RCX, rem);
                size_t loop_top = j->len;
                mov_m64_imm32(j, RDI, 0, 0);
                add_r_imm(j, RDI, (int32_t)sizeof(Scalar));
                sub_r_imm(j, RCX, 1);
                uint32_t back = emit_jcc_local(j, CC_NE);
                int32_t rel = (int32_t)(loop_top - (back + 4));
                if (!j->oom) memcpy(j->code + back, &rel, 4);
            }
        }
    }

    /* Switch active frame and call callee->jit_entry natively */
    mov_rr(j, REG_FRAME, R10);
    lea_r_m(j, REG_SLOTS, R10, slots_base);
    call_r(j, R8);
}

/* Emit signed/float comparison into RAX (0 or 1) or direct Jcc on false.
   cmp_kind: 0=EQ, 1=NE, 2=LT, 3=LE, 4=GT, 5=GE */
static uint8_t int_cc(int k, bool invert) {
    static const uint8_t pos[6] = { CC_E, CC_NE, CC_L, CC_LE, CC_G, CC_GE };
    static const uint8_t neg[6] = { CC_NE, CC_E, CC_GE, CC_G, CC_LE, CC_L };
    return invert ? neg[k] : pos[k];
}

static void emit_cmp_ss(JitBuf *j, const FastIns *pc, Id cur, int k, bool is_jf) {
    uint16_t sa = is_jf ? pc->a : pc->b;
    uint16_t sb = is_jf ? pc->b : pc->c;
    int32_t off_a = slot_off(sa), off_b = slot_off(sb);

    mov_r32_m(j, RAX, REG_SLOTS, off_a);
    cmp_r32_imm(j, RAX, SIGNED);
    uint32_t not_i64 = emit_jcc_local(j, CC_NE);
    cmp_m32_imm(j, REG_SLOTS, off_b, SIGNED);
    jcc_deopt(j, CC_NE, cur);
    mov_r64_m(j, RAX, REG_SLOTS, off_a + (int32_t)offsetof(Scalar, i));
    cmp_r_m64(j, RAX, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, i));
    if (is_jf) {
        jcc_to_ins(j, int_cc(k, true), pc->aux.u.u0);
    } else {
        setcc_al_zext(j, int_cc(k, false));
        emit_store_bool(j, pc->a, RAX, cur);
    }
    uint32_t done_jmp = emit_jmp_local(j);

    patch_local(j, not_i64);
    cmp_r32_imm(j, RAX, FLOATING);
    jcc_deopt(j, CC_NE, cur);
    cmp_m32_imm(j, REG_SLOTS, off_b, FLOATING);
    jcc_deopt(j, CC_NE, cur);
    movsd_x_m(j, XMM0, REG_SLOTS, off_a + (int32_t)offsetof(Scalar, real));
    movsd_x_m(j, XMM1, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, real));

    /* NaN-safe float comparison (BlueBird floats are always finite, but guard PF anyway). */
    if (k == 2 || k == 3) ucomisd_xx(j, XMM1, XMM0); /* flipped: b > a or b >= a */
    else ucomisd_xx(j, XMM0, XMM1);

    if (is_jf) {
        if (k == 0) { /* EQ: jump if NE or P */
            jcc_to_ins(j, CC_NE, pc->aux.u.u0);
            jcc_to_ins(j, CC_P, pc->aux.u.u0);
        } else if (k == 1) { /* NE: jump if E and NP */
            uint32_t is_true = emit_jcc_local(j, CC_P);
            jcc_to_ins(j, CC_E, pc->aux.u.u0);
            patch_local(j, is_true);
        } else if (k == 2 || k == 4) { /* LT(b>a) / GT(a>b): true iff A; false iff BE */
            jcc_to_ins(j, CC_BE, pc->aux.u.u0);
        } else { /* LE(b>=a) / GE(a>=b): true iff AE; false iff B */
            jcc_to_ins(j, CC_B, pc->aux.u.u0);
        }
    } else {
        if (k == 0) { /* EQ */
            mov_r32_imm32(j, RAX, 0);
            uint32_t skip = emit_jcc_local(j, CC_P);
            setcc_al_zext(j, CC_E);
            patch_local(j, skip);
        } else if (k == 1) { /* NE */
            mov_r32_imm32(j, RAX, 1);
            uint32_t skip = emit_jcc_local(j, CC_P);
            setcc_al_zext(j, CC_NE);
            patch_local(j, skip);
        } else if (k == 2 || k == 4) {
            setcc_al_zext(j, CC_A);
        } else {
            setcc_al_zext(j, CC_AE);
        }
        emit_store_bool(j, pc->a, RAX, cur);
    }
    patch_local(j, done_jmp);
}

/* Emit signed/float binary op (ADD/SUB/MUL/DIV) */
static void emit_arith_ss(JitBuf *j, const FastIns *pc, Id cur, int op_kind) {
    /* op_kind: 0=ADD, 1=SUB, 2=MUL, 3=DIV */
    int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
    mov_r32_m(j, RAX, REG_SLOTS, off_b);
    cmp_r32_imm(j, RAX, SIGNED);
    uint32_t not_i64 = emit_jcc_local(j, CC_NE);
    cmp_m32_imm(j, REG_SLOTS, off_c, SIGNED);
    jcc_deopt(j, CC_NE, cur);
    mov_r64_m(j, RAX, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, i));
    if (op_kind == 0) {
        add_r_m64(j, RAX, REG_SLOTS, off_c + (int32_t)offsetof(Scalar, i));
        jcc_deopt(j, CC_O, cur);
    } else if (op_kind == 1) {
        sub_r_m64(j, RAX, REG_SLOTS, off_c + (int32_t)offsetof(Scalar, i));
        jcc_deopt(j, CC_O, cur);
    } else if (op_kind == 2) {
        mov_r64_m(j, RCX, REG_SLOTS, off_c + (int32_t)offsetof(Scalar, i));
        imul_rr(j, RAX, RCX);
        jcc_deopt(j, CC_O, cur);
    } else {
        mov_r64_m(j, RCX, REG_SLOTS, off_c + (int32_t)offsetof(Scalar, i));
        test_rr(j, RCX, RCX);
        jcc_deopt(j, CC_E, cur);
        cmp_r_imm(j, RCX, -1);
        uint32_t ok_div = emit_jcc_local(j, CC_NE);
        mov_r64_imm64(j, RDX, UINT64_C(0x8000000000000000));
        cmp_rr(j, RAX, RDX);
        jcc_deopt(j, CC_E, cur);
        patch_local(j, ok_div);
        cqo_ins(j);
        idiv_r64(j, RCX);
    }
    emit_store_i64_opt(j, pc->a, pc->flags, RAX, cur, pc->a == pc->b || pc->a == pc->c);
    uint32_t done = emit_jmp_local(j);

    patch_local(j, not_i64);
    cmp_r32_imm(j, RAX, FLOATING);
    jcc_deopt(j, CC_NE, cur);
    cmp_m32_imm(j, REG_SLOTS, off_c, FLOATING);
    jcc_deopt(j, CC_NE, cur);
    movsd_x_m(j, XMM0, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, real));
    movsd_x_m(j, XMM1, REG_SLOTS, off_c + (int32_t)offsetof(Scalar, real));
    if (op_kind == 3) {
        /* Guard division by 0.0 / -0.0: (bits & 0x7fffffffffffffff) == 0 */
        movq_r_x(j, RCX, XMM1);
        shl_r(j, RCX, 1);
        test_rr(j, RCX, RCX);
        jcc_deopt(j, CC_E, cur);
    }
    static const uint8_t sse_ops[4] = { 0x58, 0x5C, 0x59, 0x5E };
    sse_sd_op(j, sse_ops[op_kind], XMM0, XMM1);
    emit_check_finite(j, XMM0, cur);
    emit_store_f64_opt(j, pc->a, pc->flags, XMM0, cur, pc->a == pc->b || pc->a == pc->c);
    patch_local(j, done);
}

bool bb_jit_compile(BBImage *b, Function *f) {
    if (!b || !f || !f->fast || !f->nfast || b->no_jit || f->jit_failed) return false;
    if (f->jit_entry) return true;
    if (f->nfast > 8192) { f->jit_failed = 1; return false; }
    if (!ensure_arena(b)) { f->jit_failed = 1; return false; }

    JitBuf j;
    jb_init(&j);
    uint32_t *ins_off = calloc(f->nfast, sizeof *ins_off);
    if (!ins_off) { jb_free(&j); f->jit_failed = 1; return false; }

    const int32_t items_off = (int32_t)offsetof(HeapObject, items);
    const int32_t ek_off = (int32_t)offsetof(HeapObject, elem_kind);
    const int32_t refs_off = (int32_t)offsetof(HeapObject, refs);
    const int32_t cap_off = (int32_t)offsetof(HeapObject, cap);

    for (Id i = 0; i < f->nfast && !j.oom; i++) {
        ins_off[i] = (uint32_t)j.len;
        const FastIns *pc = f->fast + i;

        switch ((FastOp)pc->op) {
        case FOP_NOP:
            break;

        case FOP_RESET: {
            int32_t off = slot_off(pc->a);
            mov_m64_imm32(&j, REG_SLOTS, off, 0);
            mov_m64_imm32(&j, REG_SLOTS, off + 8, 0);
            break;
        }

        case FOP_MOV_SI:
            mov_r64_i64(&j, RAX, pc->aux.imm);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;

        case FOP_MOV_SF: {
            uint64_t bits = 0;
            memcpy(&bits, &pc->aux.fimm, 8);
            mov_r64_imm64(&j, RAX, bits);
            movq_x_r(&j, XMM0, RAX);
            emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            break;
        }

        case FOP_MOV_SC: {
            const Scalar *v = b->constant_values + pc->aux.u.u0;
            if (v->type == SIGNED && pc->flags <= DEST_I64) {
                mov_r64_i64(&j, RAX, v->i);
                emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            } else if (v->type == FLOATING && (pc->flags == DEST_PLAIN || pc->flags == DEST_F64)) {
                uint64_t bits = 0;
                memcpy(&bits, &v->real, 8);
                mov_r64_imm64(&j, RAX, bits);
                movq_x_r(&j, XMM0, RAX);
                emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            } else if (v->type == BOOLEAN && pc->flags == DEST_PLAIN) {
                mov_r64_i64(&j, RAX, v->i);
                emit_store_bool(&j, pc->a, RAX, i);
            } else if (v->type == STRING && !v->owned && pc->flags == DEST_PLAIN) {
                uint64_t w0 = 0, w1 = 0;
                memcpy(&w0, (const unsigned char *)v, 8);
                memcpy(&w1, (const unsigned char *)v + 8, 8);
                int32_t off = slot_off(pc->a);
                cmp_m32_imm(&j, REG_SLOTS, off, BOX);
                jcc_deopt(&j, CC_E, i);
                mov_r64_imm64(&j, RAX, w0);
                mov_m_r64(&j, REG_SLOTS, off, RAX);
                mov_r64_imm64(&j, RAX, w1);
                mov_m_r64(&j, REG_SLOTS, off + 8, RAX);
            } else {
                jmp_deopt(&j, i);
            }
            break;
        }

        case FOP_MOV_SS: {
            if (pc->flags == DEST_GENERIC) { jmp_deopt(&j, i); break; }
            int32_t off_b = slot_off(pc->b), off_a = slot_off(pc->a);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            if (pc->flags == DEST_I64) {
                cmp_r32_imm(&j, RAX, SIGNED);
                jcc_deopt(&j, CC_NE, i);
                mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
                emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            } else if (pc->flags == DEST_F64) {
                cmp_r32_imm(&j, RAX, FLOATING);
                jcc_deopt(&j, CC_NE, i);
                movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
                emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            } else {
                cmp_r32_imm(&j, RAX, 0);
                jcc_deopt(&j, CC_E, i);
                cmp_r32_imm(&j, RAX, STRING);
                jcc_deopt(&j, CC_AE, i);
                cmp_m32_imm(&j, REG_SLOTS, off_a, BOX);
                jcc_deopt(&j, CC_E, i);
                copy_scalar_16(&j, REG_SLOTS, off_a, REG_SLOTS, off_b, RAX, RCX);
            }
            break;
        }

        case FOP_ADD_SS:
        case FOP_ADD_DYN_SS:
            emit_arith_ss(&j, pc, i, 0);
            break;
        case FOP_SUB_SS:
            emit_arith_ss(&j, pc, i, 1);
            break;
        case FOP_MUL_SS:
            emit_arith_ss(&j, pc, i, 2);
            break;
        case FOP_DIV_SS:
            emit_arith_ss(&j, pc, i, 3);
            break;

        case FOP_MOD_SS: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            mov_r64_m(&j, RCX, REG_SLOTS, off_c + 8);
            test_rr(&j, RCX, RCX);
            jcc_deopt(&j, CC_E, i);
            cmp_r_imm(&j, RCX, -1);
            uint32_t ok_m = emit_jcc_local(&j, CC_NE);
            mov_r64_imm64(&j, RDX, UINT64_C(0x8000000000000000));
            cmp_rr(&j, RAX, RDX);
            jcc_deopt(&j, CC_E, i);
            patch_local(&j, ok_m);
            cqo_ins(&j);
            idiv_r64(&j, RCX);
            emit_store_i64(&j, pc->a, pc->flags, RDX, i);
            break;
        }

        case FOP_ADD_SI:
        case FOP_ADD_DYN_SI: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_add_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64_opt(&j, pc->a, pc->flags, RAX, i, pc->a == pc->b);
            break;
        }

        case FOP_SUB_SI: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_sub_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64_opt(&j, pc->a, pc->flags, RAX, i, pc->a == pc->b);
            break;
        }

        case FOP_MUL_SI: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_imul_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64_opt(&j, pc->a, pc->flags, RAX, i, pc->a == pc->b);
            break;
        }

        case FOP_DIV_SI:
        case FOP_MOD_SI: {
            int64_t d = pc->aux.imm;
            if (d == 0) { jmp_deopt(&j, i); break; }
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            if (d == -1) {
                mov_r64_imm64(&j, RDX, UINT64_C(0x8000000000000000));
                cmp_rr(&j, RAX, RDX);
                jcc_deopt(&j, CC_E, i);
            }
            mov_r64_i64(&j, RCX, d);
            cqo_ins(&j);
            idiv_r64(&j, RCX);
            emit_store_i64(&j, pc->a, pc->flags, pc->op == FOP_DIV_SI ? RAX : RDX, i);
            break;
        }

        case FOP_DIV2_S: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            test_rr(&j, RAX, RAX);
            jcc_deopt(&j, CC_S, i);
            shr_r(&j, RAX, 1);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MOD2_S: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            test_rr(&j, RAX, RAX);
            jcc_deopt(&j, CC_S, i);
            and_r_imm(&j, RAX, 1);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MOD2_EQ_JF: {
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            test_rr(&j, RAX, RAX);
            jcc_deopt(&j, CC_S, i);
            and_r_imm(&j, RAX, 1);
            cmp_r_imm(&j, RAX, (int32_t)pc->flags);
            jcc_to_ins(&j, CC_NE, pc->aux.u.u0);
            break;
        }

        case FOP_MOD_POS_CONST: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_mod_pos_const(&j, b->mod_consts + pc->c, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MUL_MOD_CONST: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_imul_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            emit_mod_pos_const(&j, b->mod_consts + pc->c, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_ADD_MOD_CONST: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            add_r_m64(&j, RAX, REG_SLOTS, off_c + 8);
            jcc_deopt(&j, CC_O, i);
            emit_mod_pos_const(&j, b->mod_consts + pc->aux.u.u0, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MADD_SSS: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            int32_t off_z = slot_off((uint16_t)pc->aux.u.u0);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_z, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            mov_r64_m(&j, RCX, REG_SLOTS, off_c + 8);
            imul_rr(&j, RAX, RCX);
            jcc_deopt(&j, CC_O, i);
            add_r_m64(&j, RAX, REG_SLOTS, off_z + 8);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MUL_SI_ADD_S: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_imul_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            add_r_m64(&j, RAX, REG_SLOTS, off_c + 8);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_MUL_SI_ADD_I: {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_imul_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_deopt(&j, CC_O, i);
            add_r_imm(&j, RAX, (int16_t)pc->c);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_ADD3_SSS: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            int32_t off_z = slot_off((uint16_t)pc->aux.u.u0);
            uint8_t dk = pc->flags & 3;
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, SIGNED);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_z, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            add_r_m64(&j, RAX, REG_SLOTS, off_c + 8);
            jcc_deopt(&j, CC_O, i);
            add_r_m64(&j, RAX, REG_SLOTS, off_z + 8);
            jcc_deopt(&j, CC_O, i);
            emit_store_i64_opt(&j, pc->a, dk, RAX, i,
                               pc->a == pc->b || pc->a == pc->c || pc->a == (uint16_t)pc->aux.u.u0);
            uint32_t done = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_z, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
            movsd_x_m(&j, XMM1, REG_SLOTS, off_c + 8);
            sse_sd_op(&j, 0x58, XMM0, XMM1);
            emit_check_finite(&j, XMM0, i);
            movsd_x_m(&j, XMM1, REG_SLOTS, off_z + 8);
            sse_sd_op(&j, 0x58, XMM0, XMM1);
            emit_check_finite(&j, XMM0, i);
            emit_store_f64_opt(&j, pc->a, dk, XMM0, i,
                               pc->a == pc->b || pc->a == pc->c || pc->a == (uint16_t)pc->aux.u.u0);
            patch_local(&j, done);
            break;
        }

        case FOP_ADD_DYN_STR_S: {
            const Scalar *rhs = b->constant_values + pc->aux.u.u0;
            if (pc->a == pc->b && pc->flags == DEST_PLAIN && rhs->length <= 8) {
                int32_t off = slot_off(pc->a);
                cmp_m8_imm8(&j, REG_IMG, (int32_t)offsetof(BBImage, stress), 0);
                jcc_deopt(&j, CC_NE, i);
                cmp_m32_imm(&j, REG_SLOTS, off, STRING);
                jcc_deopt(&j, CC_NE, i);
                mov_r32_m(&j, RCX, REG_SLOTS, off + 4);
                test_r32_r32(&j, RCX, RCX);
                jcc_deopt(&j, CC_NS, i); /* must have owned bit (bit 31) set */
                and_r32_imm32(&j, RCX, 0x3fffffffu);
                mov_r64_m(&j, RSI, REG_SLOTS, off + 8);
                cmp_m32_imm(&j, RSI, refs_off, 1);
                jcc_deopt(&j, CC_NE, i);
                cmp_m32_imm(&j, RSI, (int32_t)offsetof(HeapObject, count), 0);
                jcc_deopt(&j, CC_NE, i);
                mov_r32_m(&j, RDX, RSI, (int32_t)offsetof(HeapObject, bytes));
                lea_r_m(&j, RAX, RCX, (int32_t)(rhs->length + sizeof(HeapObject)));
                cmp_rr(&j, RAX, RDX);
                jcc_deopt(&j, CC_A, i);
                if (rhs->length) {
                    lea_r_sib(&j, RDI, RSI, RCX, 0, items_off);
                    const unsigned char *src = rhs->text;
                    Id rem = rhs->length, pos = 0;
                    if (rem >= 4) {
                        uint32_t v4 = 0; memcpy(&v4, src + pos, 4);
                        mov_m32_imm32(&j, RDI, (int32_t)pos, v4);
                        pos += 4; rem -= 4;
                    }
                    if (rem >= 4) {
                        uint32_t v4 = 0; memcpy(&v4, src + pos, 4);
                        mov_m32_imm32(&j, RDI, (int32_t)pos, v4);
                        pos += 4; rem -= 4;
                    }
                    if (rem >= 2) {
                        uint16_t v2 = 0; memcpy(&v2, src + pos, 2);
                        mov_m16_imm16(&j, RDI, (int32_t)pos, v2);
                        pos += 2; rem -= 2;
                    }
                    if (rem == 1) {
                        mov_m8_imm8(&j, RDI, (int32_t)pos, src[pos]);
                    }
                    add_m32_imm(&j, REG_SLOTS, off + 4, (int32_t)rhs->length);
                }
            } else {
                jmp_deopt(&j, i);
            }
            break;
        }

        case FOP_ADD_SF:
        case FOP_SUB_SF:
        case FOP_MUL_SF:
        case FOP_DIV_SF: {
            if (pc->op == FOP_DIV_SF && pc->aux.fimm == 0.0) { jmp_deopt(&j, i); break; }
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
            uint64_t bits = 0;
            memcpy(&bits, &pc->aux.fimm, 8);
            mov_r64_imm64(&j, RAX, bits);
            movq_x_r(&j, XMM1, RAX);
            uint8_t sop = pc->op == FOP_ADD_SF ? 0x58 :
                          pc->op == FOP_SUB_SF ? 0x5C :
                          pc->op == FOP_MUL_SF ? 0x59 : 0x5E;
            sse_sd_op(&j, sop, XMM0, XMM1);
            emit_check_finite(&j, XMM0, i);
            emit_store_f64_opt(&j, pc->a, pc->flags, XMM0, i, pc->a == pc->b);
            break;
        }

        case FOP_EQ_SS: emit_cmp_ss(&j, pc, i, 0, false); break;
        case FOP_NE_SS: emit_cmp_ss(&j, pc, i, 1, false); break;
        case FOP_LT_SS: emit_cmp_ss(&j, pc, i, 2, false); break;
        case FOP_LE_SS: emit_cmp_ss(&j, pc, i, 3, false); break;
        case FOP_GT_SS: emit_cmp_ss(&j, pc, i, 4, false); break;
        case FOP_GE_SS: emit_cmp_ss(&j, pc, i, 5, false); break;

        case FOP_EQ_SI: case FOP_NE_SI: case FOP_LT_SI:
        case FOP_LE_SI: case FOP_GT_SI: case FOP_GE_SI: {
            int k = pc->op == FOP_EQ_SI ? 0 : pc->op == FOP_NE_SI ? 1 :
                    pc->op == FOP_LT_SI ? 2 : pc->op == FOP_LE_SI ? 3 :
                    pc->op == FOP_GT_SI ? 4 : 5;
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_cmp_r_i64(&j, RAX, pc->aux.imm, RCX);
            setcc_al_zext(&j, int_cc(k, false));
            emit_store_bool(&j, pc->a, RAX, i);
            break;
        }

        case FOP_JMP:
            jmp_to_ins(&j, pc->aux.u.u0);
            break;

        case FOP_JF:
        case FOP_JT: {
            if (pc->flags != 0) { jmp_deopt(&j, i); break; }
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, BOOLEAN);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            test_rr(&j, RAX, RAX);
            jcc_to_ins(&j, pc->op == FOP_JF ? CC_E : CC_NE, pc->aux.u.u0);
            break;
        }

        case FOP_EQ_SS_JF: emit_cmp_ss(&j, pc, i, 0, true); break;
        case FOP_NE_SS_JF: emit_cmp_ss(&j, pc, i, 1, true); break;
        case FOP_LT_SS_JF: emit_cmp_ss(&j, pc, i, 2, true); break;
        case FOP_LE_SS_JF: emit_cmp_ss(&j, pc, i, 3, true); break;
        case FOP_GT_SS_JF: emit_cmp_ss(&j, pc, i, 4, true); break;
        case FOP_GE_SS_JF: emit_cmp_ss(&j, pc, i, 5, true); break;

        case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
        case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF: {
            int k = pc->op == FOP_EQ_SI_JF ? 0 : pc->op == FOP_NE_SI_JF ? 1 :
                    pc->op == FOP_LT_SI_JF ? 2 : pc->op == FOP_LE_SI_JF ? 3 :
                    pc->op == FOP_GT_SI_JF ? 4 : 5;
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            emit_cmp_r_i64(&j, RAX, pc->aux.imm, RCX);
            jcc_to_ins(&j, int_cc(k, true), pc->b);
            break;
        }

        case FOP_INC_LT_JMP:
        case FOP_INC_LE_JMP: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            add_r_imm(&j, RAX, 1);
            jcc_deopt(&j, CC_O, i);
            mov_m_r64(&j, REG_SLOTS, off_a + 8, RAX);
            cmp_r_m64(&j, RAX, REG_SLOTS, off_b + 8);
            jcc_to_ins(&j, pc->op == FOP_INC_LT_JMP ? CC_L : CC_LE, pc->aux.u.u0);
            if (pc->aux.u.u1 != i + 1) jmp_to_ins(&j, pc->aux.u.u1);
            break;
        }

        case FOP_ADD_LT_JMP:
        case FOP_ADD_LE_JMP: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            add_r_m64(&j, RAX, REG_SLOTS, off_b + 8);
            jcc_deopt(&j, CC_O, i);
            mov_m_r64(&j, REG_SLOTS, off_a + 8, RAX);
            cmp_r_m64(&j, RAX, REG_SLOTS, off_c + 8);
            jcc_to_ins(&j, pc->op == FOP_ADD_LT_JMP ? CC_L : CC_LE, pc->aux.u.u0);
            if (pc->aux.u.u1 != i + 1) jmp_to_ins(&j, pc->aux.u.u1);
            break;
        }

        case FOP_DEC_GT0_JMP: {
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            sub_r_imm(&j, RAX, 1);
            jcc_deopt(&j, CC_O, i);
            mov_m_r64(&j, REG_SLOTS, off_a + 8, RAX);
            test_rr(&j, RAX, RAX);
            jcc_to_ins(&j, CC_G, pc->aux.u.u0);
            if (pc->aux.u.u1 != i + 1) jmp_to_ins(&j, pc->aux.u.u1);
            break;
        }

        case FOP_INDEX_EQ_SI_JF: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_a, LIST);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RCX, REG_SLOTS, off_b + 8);
            mov_r32_m(&j, RDX, REG_SLOTS, off_a + 4);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_rr(&j, RCX, RDX);
            jcc_deopt(&j, CC_AE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            cmp_m8_imm8(&j, RSI, ek_off, ELEM_I64);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_sib(&j, RAX, RSI, RCX, 3, items_off);
            cmp_r_imm(&j, RAX, (int8_t)pc->flags);
            jcc_to_ins(&j, CC_NE, pc->aux.u.u0);
            break;
        }

        case FOP_INDEX_SS: {
            int32_t off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RCX, REG_SLOTS, off_c + 8);
            mov_r32_m(&j, RDX, REG_SLOTS, off_b + 4);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_rr(&j, RCX, RDX);
            jcc_deopt(&j, CC_AE, i);

            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, LIST);
            uint32_t not_list = emit_jcc_local(&j, CC_NE);

            mov_r64_m(&j, RSI, REG_SLOTS, off_b + 8);
            movzx_r32_m8(&j, RAX, RSI, ek_off);
            cmp_r32_imm(&j, RAX, ELEM_I64);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_sib(&j, RAX, RSI, RCX, 3, items_off);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            uint32_t done1 = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, ELEM_F64);
            uint32_t not_f64 = emit_jcc_local(&j, CC_NE);
            movsd_x_sib(&j, XMM0, RSI, RCX, 3, items_off);
            emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            uint32_t done2 = emit_jmp_local(&j);

            patch_local(&j, not_f64);
            if (pc->flags == DEST_PLAIN) {
                cmp_r32_imm(&j, RAX, ELEM_SCALAR);
                jcc_deopt(&j, CC_NE, i);
                shl_r(&j, RCX, 4);
                lea_r_sib(&j, RDI, RSI, RCX, 0, items_off);
                mov_r32_m(&j, RAX, RDI, 0);
                cmp_r32_imm(&j, RAX, 0);
                jcc_deopt(&j, CC_E, i);
                cmp_r32_imm(&j, RAX, STRING);
                jcc_deopt(&j, CC_AE, i);
                cmp_m32_imm(&j, REG_SLOTS, slot_off(pc->a), BOX);
                jcc_deopt(&j, CC_E, i);
                copy_scalar_16(&j, REG_SLOTS, slot_off(pc->a), RDI, 0, RAX, RCX);
            } else {
                jmp_deopt(&j, i);
            }
            uint32_t done3 = emit_jmp_local(&j);

            patch_local(&j, not_list);
            if (pc->flags == DEST_PLAIN) {
                cmp_r32_imm(&j, RAX, STRING);
                jcc_deopt(&j, CC_NE, i);
                int32_t off_a = slot_off(pc->a);
                cmp_m32_imm(&j, REG_SLOTS, off_a, BOX);
                jcc_deopt(&j, CC_E, i);
                mov_r64_m(&j, RSI, REG_SLOTS, off_b + 8);
                test_m32_imm32(&j, REG_SLOTS, off_b + 4, 0x80000000u);
                uint32_t borrowed = emit_jcc_local(&j, CC_E);
                add_r_imm(&j, RSI, items_off);
                patch_local(&j, borrowed);
                movzx_r32_sib8(&j, RAX, RSI, RCX, 0);
                mov_r64_imm64(&j, RDX, (uint64_t)(uintptr_t)bb_byte_table);
                add_rr(&j, RAX, RDX);
                mov_m32_imm32(&j, REG_SLOTS, off_a, STRING);
                mov_m32_imm32(&j, REG_SLOTS, off_a + 4, 1);
                mov_m_r64(&j, REG_SLOTS, off_a + 8, RAX);
            } else {
                jmp_deopt(&j, i);
            }
            patch_local(&j, done1);
            patch_local(&j, done2);
            patch_local(&j, done3);
            break;
        }

        case FOP_INDEX_SI: {
            int64_t idx = pc->aux.imm;
            if (idx < 0 || idx > INT32_MAX / 16) { jmp_deopt(&j, i); break; }
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_b, LIST);
            jcc_deopt(&j, CC_NE, i);
            mov_r32_m(&j, RDX, REG_SLOTS, off_b + 4);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_r32_imm(&j, RDX, (int32_t)idx);
            jcc_deopt(&j, CC_BE, i); /* len <= idx -> out of range */
            mov_r64_m(&j, RSI, REG_SLOTS, off_b + 8);
            movzx_r32_m8(&j, RAX, RSI, ek_off);
            cmp_r32_imm(&j, RAX, ELEM_I64);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_m(&j, RAX, RSI, items_off + (int32_t)(idx * 8));
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            uint32_t done1 = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, ELEM_F64);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, RSI, items_off + (int32_t)(idx * 8));
            emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            patch_local(&j, done1);
            break;
        }

        case FOP_PUT_SS: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b), off_c = slot_off(pc->c);
            cmp_m32_imm(&j, REG_SLOTS, off_a, LIST);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            cmp_m32_imm(&j, RSI, refs_off, 1);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RCX, REG_SLOTS, off_b + 8);
            mov_r32_m(&j, RDX, REG_SLOTS, off_a + 4);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_rr(&j, RCX, RDX);
            jcc_deopt(&j, CC_AE, i);

            movzx_r32_m8(&j, RAX, RSI, ek_off);
            cmp_r32_imm(&j, RAX, ELEM_I64);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            cmp_m32_imm(&j, REG_SLOTS, off_c, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_c + 8);
            mov_sib_r64(&j, RSI, RCX, 3, items_off, RAX);
            uint32_t done1 = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, ELEM_F64);
            uint32_t not_f64 = emit_jcc_local(&j, CC_NE);
            cmp_m32_imm(&j, REG_SLOTS, off_c, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_c + 8);
            movsd_sib_x(&j, RSI, RCX, 3, items_off, XMM0);
            uint32_t done2 = emit_jmp_local(&j);

            patch_local(&j, not_f64);
            cmp_r32_imm(&j, RAX, ELEM_SCALAR);
            jcc_deopt(&j, CC_NE, i);
            mov_r32_m(&j, RAX, REG_SLOTS, off_c);
            cmp_r32_imm(&j, RAX, 0);
            jcc_deopt(&j, CC_E, i);
            cmp_r32_imm(&j, RAX, STRING);
            jcc_deopt(&j, CC_AE, i);
            shl_r(&j, RCX, 4);
            lea_r_sib(&j, RDI, RSI, RCX, 0, items_off);
            copy_scalar_16(&j, RDI, 0, REG_SLOTS, off_c, RAX, RDX);

            patch_local(&j, done1);
            patch_local(&j, done2);
            break;
        }

        case FOP_PUT_SI: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_a, LIST);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            cmp_m32_imm(&j, RSI, refs_off, 1);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RCX, REG_SLOTS, off_b + 8);
            mov_r32_m(&j, RDX, REG_SLOTS, off_a + 4);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_rr(&j, RCX, RDX);
            jcc_deopt(&j, CC_AE, i);
            cmp_m8_imm8(&j, RSI, ek_off, ELEM_I64);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_i64(&j, RAX, pc->aux.imm);
            mov_sib_r64(&j, RSI, RCX, 3, items_off, RAX);
            break;
        }

        case FOP_APPEND_S: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_a, LIST);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            cmp_m32_imm(&j, RSI, refs_off, 1);
            jcc_deopt(&j, CC_NE, i);
            mov_r32_m(&j, RCX, REG_SLOTS, off_a + 4);
            and_r32_imm32(&j, RCX, 0x3fffffffu);
            cmp_r32_m32(&j, RCX, RSI, cap_off);
            jcc_deopt(&j, CC_AE, i);

            movzx_r32_m8(&j, RAX, RSI, ek_off);
            cmp_r32_imm(&j, RAX, ELEM_I64);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            mov_sib_r64(&j, RSI, RCX, 3, items_off, RAX);
            inc_m32(&j, REG_SLOTS, off_a + 4);
            uint32_t done = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, ELEM_F64);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
            movsd_sib_x(&j, RSI, RCX, 3, items_off, XMM0);
            inc_m32(&j, REG_SLOTS, off_a + 4);
            patch_local(&j, done);
            break;
        }

        case FOP_APPEND_I: {
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, LIST);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            cmp_m32_imm(&j, RSI, refs_off, 1);
            jcc_deopt(&j, CC_NE, i);
            cmp_m8_imm8(&j, RSI, ek_off, ELEM_I64);
            jcc_deopt(&j, CC_NE, i);
            mov_r32_m(&j, RCX, REG_SLOTS, off_a + 4);
            and_r32_imm32(&j, RCX, 0x3fffffffu);
            cmp_r32_m32(&j, RCX, RSI, cap_off);
            jcc_deopt(&j, CC_AE, i);
            mov_r64_i64(&j, RAX, pc->aux.imm);
            mov_sib_r64(&j, RSI, RCX, 3, items_off, RAX);
            inc_m32(&j, REG_SLOTS, off_a + 4);
            break;
        }

        case FOP_LEN_S: {
            int32_t off_b = slot_off(pc->b);
            mov_r32_m(&j, RDX, REG_SLOTS, off_b);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b + 4);
            and_r32_imm32(&j, RAX, 0x3fffffffu);
            cmp_r32_imm(&j, RDX, LIST);
            uint32_t ok1 = emit_jcc_local(&j, CC_E);
            cmp_r32_imm(&j, RDX, STRING);
            uint32_t ok2 = emit_jcc_local(&j, CC_E);
            cmp_r32_imm(&j, RDX, BYTES);
            uint32_t ok3 = emit_jcc_local(&j, CC_E);
            cmp_r32_imm(&j, RDX, DICT);
            jcc_deopt(&j, CC_NE, i);
            shr_r(&j, RAX, 1);
            patch_local(&j, ok1);
            patch_local(&j, ok2);
            patch_local(&j, ok3);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            break;
        }

        case FOP_CAST_F64: {
            int32_t off_b = slot_off(pc->b);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, SIGNED);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            cvtsi2sd_xr(&j, XMM0, RAX);
            emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            uint32_t done = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
            emit_store_f64(&j, pc->a, pc->flags, XMM0, i);
            patch_local(&j, done);
            break;
        }

        case FOP_CAST_I64: {
            int32_t off_b = slot_off(pc->b);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, STRING);
            uint32_t not_str = emit_jcc_local(&j, CC_NE);
            mov_r32_m(&j, RCX, REG_SLOTS, off_b + 4);
            mov_rr(&j, RDX, RCX);
            and_r32_imm32(&j, RDX, 0x3fffffffu);
            cmp_r32_imm(&j, RDX, 1);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_b + 8);
            test_r32_r32(&j, RCX, RCX);
            uint32_t borrowed = emit_jcc_local(&j, CC_NS);
            add_r_imm(&j, RSI, items_off);
            patch_local(&j, borrowed);
            movzx_r32_m8(&j, RAX, RSI, 0);
            sub_r_imm(&j, RAX, '0');
            cmp_r32_imm(&j, RAX, 9);
            jcc_deopt(&j, CC_A, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            uint32_t done1 = emit_jmp_local(&j);

            patch_local(&j, not_str);
            cmp_r32_imm(&j, RAX, SIGNED);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);
            uint32_t done2 = emit_jmp_local(&j);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RAX, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_b + 8);
            cvttsd2si_rx(&j, RAX, XMM0);
            mov_r64_imm64(&j, RCX, UINT64_C(0x8000000000000000));
            cmp_rr(&j, RAX, RCX);
            jcc_deopt(&j, CC_E, i);
            emit_store_i64(&j, pc->a, pc->flags, RAX, i);

            patch_local(&j, done1);
            patch_local(&j, done2);
            break;
        }

        case FOP_CLASS: {
            int32_t off_a = slot_off(pc->a);
            cmp_m32_imm(&j, REG_SLOTS, off_a, BOX);
            jcc_deopt(&j, CC_E, i);
            mov_m32_imm32(&j, REG_SLOTS, off_a, CLASS);
            mov_m32_imm32(&j, REG_SLOTS, off_a + 4, pc->aux.u.u0);
            mov_m64_imm32(&j, REG_SLOTS, off_a + 8, 0);
            break;
        }

        case FOP_SRA_NEW: {
            const Class *c = b->class + pc->c;
            Id nf = c->fields;
            for (Id fi = 0; fi < nf; fi++) {
                int32_t src_off = slot_off((uint16_t)(pc->b + c->init_map[fi]));
                mov_r32_m(&j, RAX, REG_SLOTS, src_off);
                cmp_r32_imm(&j, RAX, 0);
                jcc_deopt(&j, CC_E, i);
                cmp_r32_imm(&j, RAX, STRING);
                jcc_deopt(&j, CC_AE, i);
            }
            for (Id fi = 0; fi < nf; fi++) {
                int32_t src_off = slot_off((uint16_t)(pc->b + c->init_map[fi]));
                int32_t dst_off = slot_off((uint16_t)(pc->a + fi));
                copy_scalar_16(&j, REG_SLOTS, dst_off, REG_SLOTS, src_off, RAX, RCX);
            }
            break;
        }

        case FOP_SRA_LIST: {
            Id cnt = pc->c;
            for (Id k = 0; k < cnt; k++) {
                int32_t src_off = slot_off((uint16_t)(pc->b + k));
                mov_r32_m(&j, RAX, REG_SLOTS, src_off);
                cmp_r32_imm(&j, RAX, 0);
                jcc_deopt(&j, CC_E, i);
                cmp_r32_imm(&j, RAX, STRING);
                jcc_deopt(&j, CC_AE, i);
            }
            for (Id k = 0; k < cnt; k++) {
                int32_t src_off = slot_off((uint16_t)(pc->b + k));
                int32_t dst_off = slot_off((uint16_t)(pc->a + k));
                copy_scalar_16(&j, REG_SLOTS, dst_off, REG_SLOTS, src_off, RAX, RCX);
            }
            break;
        }

        case FOP_GET_IC: {
            const FieldIC *ic = f->ics + pc->c;
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            mov_r64_imm64(&j, RDI, (uint64_t)(uintptr_t)ic);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_m32(&j, RAX, RDI, (int32_t)offsetof(FieldIC, type));
            jcc_deopt(&j, CC_NE, i);
            cmp_r32_imm(&j, RAX, 256);
            jcc_deopt(&j, CC_B, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_b + 8);
            mov_r32_m(&j, RCX, RDI, (int32_t)offsetof(FieldIC, field_idx));
            shl_r(&j, RCX, 4);
            lea_r_sib(&j, RDX, RSI, RCX, 0, items_off);
            mov_r32_m(&j, RAX, RDX, 0);
            cmp_r32_imm(&j, RAX, 0);
            jcc_deopt(&j, CC_E, i);
            cmp_r32_imm(&j, RAX, STRING);
            jcc_deopt(&j, CC_AE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_a, BOX);
            jcc_deopt(&j, CC_E, i);
            copy_scalar_16(&j, REG_SLOTS, off_a, RDX, 0, RAX, RCX);
            break;
        }

        case FOP_SET_IC: {
            const FieldIC *ic = f->ics + pc->c;
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            mov_r64_imm64(&j, RDI, (uint64_t)(uintptr_t)ic);
            mov_r32_m(&j, RAX, REG_SLOTS, off_a);
            cmp_r32_m32(&j, RAX, RDI, (int32_t)offsetof(FieldIC, type));
            jcc_deopt(&j, CC_NE, i);
            cmp_r32_imm(&j, RAX, 256);
            jcc_deopt(&j, CC_B, i);
            test_m32_imm32(&j, REG_SLOTS, off_a + 4, 0x40000000u);
            jcc_deopt(&j, CC_NE, i);
            cmp_m8_imm8(&j, RDI, (int32_t)offsetof(FieldIC, allow_fast), 0);
            jcc_deopt(&j, CC_E, i);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, 0);
            jcc_deopt(&j, CC_E, i);
            cmp_r32_imm(&j, RAX, STRING);
            jcc_deopt(&j, CC_AE, i);
            mov_r64_m(&j, RSI, REG_SLOTS, off_a + 8);
            mov_r32_m(&j, RCX, RDI, (int32_t)offsetof(FieldIC, field_idx));
            shl_r(&j, RCX, 4);
            lea_r_sib(&j, RDX, RSI, RCX, 0, items_off);
            copy_scalar_16(&j, RDX, 0, REG_SLOTS, off_b, RAX, RCX);
            break;
        }

        case FOP_CALL_FAST_1:
            emit_call_fast(&j, b, f, pc, i, 0);
            break;
        case FOP_SUB_CALL_1:
            emit_call_fast(&j, b, f, pc, i, 1);
            break;
        case FOP_CALL_FAST_2:
            emit_call_fast(&j, b, f, pc, i, 2);
            break;

        case FOP_ADD_RET_FAST: {
            int32_t off_a = slot_off(pc->a), off_b = slot_off(pc->b);
            cmp_m32_imm(&j, REG_SLOTS, off_a, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            cmp_m32_imm(&j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            add_r_m64(&j, RAX, REG_SLOTS, off_b + 8);
            jcc_deopt(&j, CC_O, i);
            emit_ret_numeric(&j, false, i);
            break;
        }

        case FOP_RET_FAST: {
            int32_t off_a = slot_off(pc->a);
            mov_r32_m(&j, RDX, REG_SLOTS, off_a);
            cmp_r32_imm(&j, RDX, SIGNED);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_m(&j, RAX, REG_SLOTS, off_a + 8);
            emit_ret_numeric(&j, false, i);

            patch_local(&j, not_i64);
            cmp_r32_imm(&j, RDX, FLOATING);
            jcc_deopt(&j, CC_NE, i);
            movsd_x_m(&j, XMM0, REG_SLOTS, off_a + 8);
            emit_ret_numeric(&j, true, i);
            break;
        }

        case FOP_RET_NONE_FAST: {
            cmp_m32_imm(&j, REG_FRAME, (int32_t)offsetof(Frame, dest), -1);
            jcc_deopt(&j, CC_NE, i);
            mov_r64_m(&j, RSI, REG_FRAME, (int32_t)offsetof(Frame, caller));
            cmp_r_m64(&j, RSI, REG_CTX, (int32_t)offsetof(JitCtx, stop));
            jcc_deopt(&j, CC_E, i);
            mov_r64_m(&j, RDX, REG_FRAME, (int32_t)offsetof(Frame, slab));
            mov_m_r64(&j, REG_IMG, (int32_t)offsetof(BBImage, frame_slab), RDX);
            mov_r64_m(&j, RDX, REG_FRAME, (int32_t)offsetof(Frame, saved_pos));
            mov_m_r64(&j, REG_IMG, (int32_t)offsetof(BBImage, frame_pos), RDX);
            mov_rr(&j, REG_FRAME, RSI);
            lea_r_m(&j, REG_SLOTS, REG_FRAME, (int32_t)offsetof(Frame, slots));
            emit_ret(&j);
            break;
        }

        default:
            /* FOP_FALLBACK, FOP_CALL_FAST, FOP_LIST_FAST, FOP_NEW_FAST */
            jmp_deopt(&j, i);
            break;
        }
    }

    /* Emit cold shared deopt epilogue + deduplicated per-instruction deopt stubs. */
    size_t common_deopt_off = j.len;
    shl_r(&j, RAX, 4); /* sizeof(FastIns) == 16 */
    _Static_assert(sizeof(FastIns) == 16, "FastIns must be 16 bytes for JIT deopt");
    mov_r64_imm64(&j, RCX, (uint64_t)(uintptr_t)f->fast);
    add_rr(&j, RAX, RCX);
    mov_m_r64(&j, REG_CTX, (int32_t)offsetof(JitCtx, frame), REG_FRAME);
    mov_m_r64(&j, REG_CTX, (int32_t)offsetof(JitCtx, resume_pc), RAX);
    mov_m8_imm8(&j, REG_CTX, (int32_t)offsetof(JitCtx, status), JIT_DEOPT);
    mov_r64_m(&j, RSP, REG_CTX, (int32_t)offsetof(JitCtx, saved_rsp));
    mov_r64_imm64(&j, RAX, (uint64_t)(uintptr_t)b->jit_arena->epilogue);
    jmp_r(&j, RAX);

    uint32_t *deopt_stub = malloc(f->nfast * sizeof *deopt_stub);
    if (!deopt_stub) { free(ins_off); jb_free(&j); f->jit_failed = 1; return false; }
    for (Id i = 0; i < f->nfast; i++) deopt_stub[i] = UINT32_MAX;

    for (size_t k = 0; k < j.ndeopts && !j.oom; k++) {
        Id tidx = j.deopts[k].target;
        if (deopt_stub[tidx] == UINT32_MAX) {
            deopt_stub[tidx] = (uint32_t)j.len;
            mov_r32_imm32(&j, RAX, tidx);
            uint32_t p = emit_jmp_local(&j);
            int32_t rel = (int32_t)(common_deopt_off - (p + 4));
            if (!j.oom) memcpy(j.code + p, &rel, 4);
        }
        uint32_t pos = j.deopts[k].patch_pos;
        int32_t rel = (int32_t)(deopt_stub[tidx] - (pos + 4));
        if (!j.oom) memcpy(j.code + pos, &rel, 4);
    }

    for (size_t k = 0; k < j.njumps && !j.oom; k++) {
        Id tidx = j.jumps[k].target;
        uint32_t pos = j.jumps[k].patch_pos;
        int32_t rel = (int32_t)(ins_off[tidx] - (pos + 4));
        memcpy(j.code + pos, &rel, 4);
    }
    free(deopt_stub);

    if (j.oom) { free(ins_off); jb_free(&j); f->jit_failed = 1; return false; }

    /* Commit to strictly monotonic W^X executable page(s). */
    size_t msz = page_align(j.len);
    void *mem = mmap(NULL, msz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { free(ins_off); jb_free(&j); f->jit_failed = 1; return false; }
    memcpy(mem, j.code, j.len);
    jb_free(&j);
    if (mprotect(mem, msz, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, msz);
        free(ins_off);
        f->jit_failed = 1;
        return false;
    }

    JitBlock *blk = malloc(sizeof *blk);
    void **pc_map = malloc(f->nfast * sizeof *pc_map);
    if (!blk || !pc_map) {
        free(blk); free(pc_map); munmap(mem, msz); free(ins_off);
        f->jit_failed = 1;
        return false;
    }
    for (Id i = 0; i < f->nfast; i++) pc_map[i] = (unsigned char *)mem + ins_off[i];
    free(ins_off);

    blk->code = mem;
    blk->size = msz;
    blk->next = b->jit_arena->blocks;
    b->jit_arena->blocks = blk;

    f->jit_pc_map = pc_map;
    f->jit_entry = pc_map[0];
    return true;
}

#else

void bb_jit_free(BBImage *b) { (void)b; }
bool bb_jit_compile(BBImage *b, Function *f) { (void)b; (void)f; return false; }
void bb_jit_run(JitCtx *ctx, void *entry_addr) { (void)ctx; (void)entry_addr; }

#endif
