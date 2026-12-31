#define _POSIX_C_SOURCE 200809L
#include "vm/jit.h"
#include "bytecode/opcodes.h"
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
static void emit_clc(JitBuf *j)      { emit8(j, 0xF8); }
static void emit_stc(JitBuf *j)      { emit8(j, 0xF9); }
static void call_r(JitBuf *j, int r) { if (r >= 8) emit8(j, 0x41); emit8(j, 0xFF); emit8(j, (uint8_t)(0xD0 | (r & 7))); }
static void call_rel32(JitBuf *j, int32_t rel) { emit8(j, 0xE8); emit32(j, (uint32_t)rel); }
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

/* SSE2 double & 128-bit move encoders (full XMM0..XMM15 REX support) */
static void movsd_x_m(JitBuf *j, int xmm, int base, int32_t disp) {
    emit8(j, 0xF2); emit_rex(j, 0, xmm, 0, base);
    emit8(j, 0x0F); emit8(j, 0x10);
    emit_modrm_disp(j, xmm, base, disp);
}

static void movsd_m_x(JitBuf *j, int base, int32_t disp, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 0, xmm, 0, base);
    emit8(j, 0x0F); emit8(j, 0x11);
    emit_modrm_disp(j, xmm, base, disp);
}

static void movsd_x_sib(JitBuf *j, int xmm, int base, int idx, int scale_pow, int32_t disp) {
    emit8(j, 0xF2); emit_rex(j, 0, xmm, idx, base);
    emit8(j, 0x0F); emit8(j, 0x10);
    emit_modrm_sib(j, xmm, base, idx, scale_pow, disp);
}

static void movsd_sib_x(JitBuf *j, int base, int idx, int scale_pow, int32_t disp, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 0, xmm, idx, base);
    emit8(j, 0x0F); emit8(j, 0x11);
    emit_modrm_sib(j, xmm, base, idx, scale_pow, disp);
}

static void sse_sd_op(JitBuf *j, uint8_t op, int dst, int src) {
    emit8(j, 0xF2); emit_rex(j, 0, dst, 0, src);
    emit8(j, 0x0F); emit8(j, op);
    emit_modrm_reg(j, dst, src);
}

/* Full 128-bit register-to-register move: zero-cycle rename with no partial-register
   false dependency (unlike movsd xmm, xmm which merges the upper 64 bits). */
static void movapd_xx(JitBuf *j, int dst, int src) {
    if (dst == src) return;
    emit8(j, 0x66); emit_rex(j, 0, dst, 0, src);
    emit8(j, 0x0F); emit8(j, 0x28);
    emit_modrm_reg(j, dst, src);
}

static void xorpd_xx(JitBuf *j, int dst, int src) {
    emit8(j, 0x66); emit_rex(j, 0, dst, 0, src);
    emit8(j, 0x0F); emit8(j, 0x57);
    emit_modrm_reg(j, dst, src);
}

static void ucomisd_xx(JitBuf *j, int a, int b) {
    emit8(j, 0x66); emit_rex(j, 0, a, 0, b);
    emit8(j, 0x0F); emit8(j, 0x2E);
    emit_modrm_reg(j, a, b);
}

static void movq_r_x(JitBuf *j, int r, int xmm) {
    emit8(j, 0x66); emit_rex(j, 1, xmm, 0, r);
    emit8(j, 0x0F); emit8(j, 0x7E);
    emit_modrm_reg(j, xmm, r);
}

static void movq_x_r(JitBuf *j, int xmm, int r) {
    emit8(j, 0x66); emit_rex(j, 1, xmm, 0, r);
    emit8(j, 0x0F); emit8(j, 0x6E);
    emit_modrm_reg(j, xmm, r);
}

static void cvtsi2sd_xr(JitBuf *j, int xmm, int r) {
    emit8(j, 0xF2); emit_rex(j, 1, xmm, 0, r);
    emit8(j, 0x0F); emit8(j, 0x2A);
    emit_modrm_reg(j, xmm, r);
}

static void cvttsd2si_rx(JitBuf *j, int r, int xmm) {
    emit8(j, 0xF2); emit_rex(j, 1, r, 0, xmm);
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
    mov_rr(j, RSI, RAX);
    mov_r64_imm64(j, RCX, mm->magic);
    mul_r64(j, RCX);
    shr_r(j, RDX, mm->shift);
    if (mm->d >= INT32_MIN && mm->d <= INT32_MAX) {
        imul_r_r_imm(j, RDX, RDX, (int32_t)mm->d);
    } else {
        mov_r64_i64(j, RCX, mm->d);
        imul_rr(j, RDX, RCX);
    }
    sub_rr(j, RSI, RDX);
    mov_rr(j, RAX, RSI);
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
            b->fn[i].jit_i64_entry = NULL;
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

/* Inline FrameSlab push + direct JIT-to-JIT call, with fast register-passed
   shortcut when callee exposes jit_i64_entry (zero FrameSlab traffic).
   kind: 0 = CALL_FAST_1, 1 = SUB_CALL_1, 2 = CALL_FAST_2 */
static void emit_call_fast(JitBuf *j, BBImage *b, const Function *caller_fn,
                           const FastIns *pc, Id cur, int kind) {
    Id callee_id = pc->aux.u.u0;
    if (callee_id >= b->functions) { jmp_deopt(j, cur); return; }
    Function *callee = b->fn + callee_id;
    if (!callee->fast || !callee->frame_bytes) { jmp_deopt(j, cur); return; }

    /* Fast path: if callee has jit_i64_entry, args are SIGNED, and dest accepts i64,
       invoke callee->jit_i64_entry directly in registers (RDI/RSI -> RAX, CF=abort). */
    if (pc->a != ABSENT16 && pc->flags <= DEST_I64) {
        mov_r64_imm64(j, R9, (uint64_t)(uintptr_t)callee);
        mov_r64_m(j, R8, R9, (int32_t)offsetof(Function, jit_i64_entry));
        test_rr(j, R8, R8);
        uint32_t no_i64_entry = emit_jcc_local(j, CC_E);

        int32_t off_a = slot_off(pc->a);
        cmp_m32_imm(j, REG_SLOTS, off_a, BOX);
        uint32_t box_dst = emit_jcc_local(j, CC_E);

        uint32_t not_sig0 = 0, not_sig1 = 0;
        if (kind == 1) { /* SUB_CALL_1 */
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(j, REG_SLOTS, off_b, SIGNED);
            not_sig0 = emit_jcc_local(j, CC_NE);
            mov_r64_m(j, RDI, REG_SLOTS, off_b + 8);
            sub_r_imm(j, RDI, (int16_t)pc->c);
            jcc_deopt(j, CC_O, cur);
        } else if (kind == 0) {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(j, REG_SLOTS, off_b, SIGNED);
            not_sig0 = emit_jcc_local(j, CC_NE);
            mov_r64_m(j, RDI, REG_SLOTS, off_b + 8);
        } else {
            int32_t off_0 = slot_off(pc->b);
            int32_t off_1 = slot_off((uint16_t)(pc->b + 1));
            cmp_m32_imm(j, REG_SLOTS, off_0, SIGNED);
            not_sig0 = emit_jcc_local(j, CC_NE);
            cmp_m32_imm(j, REG_SLOTS, off_1, SIGNED);
            not_sig1 = emit_jcc_local(j, CC_NE);
            mov_r64_m(j, RDI, REG_SLOTS, off_0 + 8);
            mov_r64_m(j, RSI, REG_SLOTS, off_1 + 8);
        }

        /* R15D = remaining call depth budget = MAX_DEPTH - frame->depth */
        mov_r32_imm32(j, R15, MAX_DEPTH);
        mov_r32_m(j, RCX, REG_FRAME, (int32_t)offsetof(Frame, depth));
        sub_rr(j, R15, RCX);
        jcc_deopt(j, CC_LE, cur);

        call_r(j, R8);
        jcc_deopt(j, CC_B, cur); /* CF=1 -> overflow or depth abort -> exact interpreter replay */
        mov_m64_imm32(j, REG_SLOTS, off_a, SIGNED);
        mov_m_r64(j, REG_SLOTS, off_a + 8, RAX);
        uint32_t i64_done = emit_jmp_local(j);

        patch_local(j, no_i64_entry);
        patch_local(j, box_dst);
        patch_local(j, not_sig0);
        if (kind == 2) patch_local(j, not_sig1);

        /* Fall through to normal FrameSlab JIT-to-JIT call path */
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
        if (kind == 1) {
            int32_t off_b = slot_off(pc->b);
            cmp_m32_imm(j, REG_SLOTS, off_b, SIGNED);
            jcc_deopt(j, CC_NE, cur);
            mov_r64_m(j, RAX, REG_SLOTS, off_b + (int32_t)offsetof(Scalar, i));
            sub_r_imm(j, RAX, (int16_t)pc->c);
            jcc_deopt(j, CC_O, cur);
        } else if (kind == 0) {
            int32_t off_b = slot_off(pc->b);
            mov_r32_m(j, RCX, REG_SLOTS, off_b);
            cmp_r32_imm(j, RCX, 0);
            jcc_deopt(j, CC_E, cur);
            cmp_r32_imm(j, RCX, STRING);
            jcc_deopt(j, CC_AE, cur);
        } else {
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

        mov_r64_m(j, RSI, REG_IMG, (int32_t)offsetof(BBImage, frame_slab));
        test_rr(j, RSI, RSI);
        jcc_deopt(j, CC_E, cur);
        mov_r64_m(j, RDI, REG_IMG, (int32_t)offsetof(BBImage, frame_pos));
        lea_r_m(j, RDX, RDI, (int32_t)callee->frame_bytes);
        cmp_r_m64(j, RDX, RSI, (int32_t)offsetof(FrameSlab, cap));
        jcc_deopt(j, CC_A, cur);
        mov_m_r64(j, REG_IMG, (int32_t)offsetof(BBImage, frame_pos), RDX);

        lea_r_sib(j, R10, RSI, RDI, 0, (int32_t)offsetof(FrameSlab, data));
        mov_r64_imm64(j, RCX, (uint64_t)(uintptr_t)(caller_fn->fast + cur));
        mov_m_r64(j, REG_FRAME, (int32_t)offsetof(Frame, saved_fast), RCX);

        mov_m_r64(j, R10, (int32_t)offsetof(Frame, caller), REG_FRAME);
        mov_m_r64(j, R10, (int32_t)offsetof(Frame, func), R9);
        mov_m_r64(j, R10, (int32_t)offsetof(Frame, slab), RSI);
        mov_m_r64(j, R10, (int32_t)offsetof(Frame, saved_pos), RDI);
        mov_m32_imm32(j, R10, (int32_t)offsetof(Frame, fn), callee_id);
        mov_m32_imm32(j, R10, (int32_t)offsetof(Frame, dest), (Id)pc->a);
        add_r_imm(j, R11, 1);
        mov_m_r32(j, R10, (int32_t)offsetof(Frame, depth), R11);
        mov_m8_imm8(j, R10, (int32_t)offsetof(Frame, dest_kind), pc->flags);
        mov_m16_imm16(j, R10, (int32_t)offsetof(Frame, stage), 0);
        mov_m64_imm32(j, R10, (int32_t)offsetof(Frame, saved_fast), 0);
        mov_m64_imm32(j, R10, (int32_t)offsetof(Frame, pending), 0);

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

        mov_rr(j, REG_FRAME, R10);
        lea_r_m(j, REG_SLOTS, R10, slots_base);
        call_r(j, R8);
        patch_local(j, i64_done);
        return;
    }

    /* Fallback when dest is ABSENT or DEST_F64/DEST_GENERIC: standard FrameSlab call */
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

/* Pure int64 -> int64 register-passed fast entry (zero FrameSlab allocation).
   ABI: RDI = arg0, RSI = arg1 (if arity==2), R15D = MAX_DEPTH - caller_depth.
   Preserves RBX, RBP, R12, R13, R14, R8, R9, R10, R11.
   Returns RAX = result with CF=0, or CF=1 on overflow/depth/slow abort. */
static bool can_compile_i64(BBImage *b, const Function *f, bool *out_has_calls) {
    if (f->arity != 1 && f->arity != 2) return false;
    if (!f->fast || !f->nfast || f->nfast > 64) return false;
    Id nslots = f->fast_slots ? f->fast_slots : f->slots;
    if (nslots > 16) return false;
    Id fid = (Id)(f - b->fn);
    for (Id h = 0; h < b->handlers; h++)
        if (b->handler[h].fn == fid) return false;
    for (Id a = 0; a < f->arity; a++)
        if ((f->slot[a].flags & 3) || (f->slot[a].type && f->slot[a].type != SIGNED))
            return false;
    if (f->result && f->result != SIGNED) return false;

    uint32_t def_mask = (f->arity == 1) ? 1u : 3u;
    bool has_calls = false;
    for (Id i = 0; i < f->nfast; i++) {
        const FastIns *pc = f->fast + i;
        /* Only track definite defs before any backward jump to guarantee no undef reads. */
        switch ((FastOp)pc->op) {
        case FOP_NOP: break;
        case FOP_MOV_SI:
            if (pc->flags > DEST_I64 || pc->a >= 16) return false;
            def_mask |= 1u << pc->a;
            break;
        case FOP_MOV_SS:
            if (pc->flags > DEST_I64 || pc->a >= 16 || pc->b >= 16) return false;
            if (!(def_mask & (1u << pc->b))) return false;
            def_mask |= 1u << pc->a;
            break;
        case FOP_ADD_SS: case FOP_ADD_DYN_SS: case FOP_SUB_SS: case FOP_MUL_SS:
            if (pc->flags > DEST_I64 || pc->a >= 16 || pc->b >= 16 || pc->c >= 16) return false;
            if (!(def_mask & (1u << pc->b)) || !(def_mask & (1u << pc->c))) return false;
            def_mask |= 1u << pc->a;
            break;
        case FOP_ADD_SI: case FOP_ADD_DYN_SI: case FOP_SUB_SI: case FOP_MUL_SI:
        case FOP_DIV2_S: case FOP_MOD2_S: case FOP_MOD_POS_CONST: case FOP_MUL_MOD_CONST:
            if (pc->flags > DEST_I64 || pc->a >= 16 || pc->b >= 16) return false;
            if (!(def_mask & (1u << pc->b))) return false;
            def_mask |= 1u << pc->a;
            break;
        case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
        case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF:
            if (pc->a >= 16 || !(def_mask & (1u << pc->a))) return false;
            if (pc->b <= i) return false; /* keep simple acyclic or pre-def loops */
            break;
        case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
        case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF:
            if (pc->a >= 16 || pc->b >= 16) return false;
            if (!(def_mask & (1u << pc->a)) || !(def_mask & (1u << pc->b))) return false;
            if (pc->aux.u.u0 <= i) return false;
            break;
        case FOP_JMP:
            if (pc->aux.u.u0 <= i) return false;
            break;
        case FOP_SUB_CALL_1:
        case FOP_CALL_FAST_1:
        case FOP_CALL_FAST_2: {
            if (pc->a == ABSENT16 || pc->a >= 16 || pc->flags > DEST_I64) return false;
            Id cid = pc->aux.u.u0;
            if (cid >= b->functions) return false;
            Function *callee = b->fn + cid;
            if (callee != f && !callee->jit_i64_entry) return false;
            if (pc->b >= 16 || !(def_mask & (1u << pc->b))) return false;
            if (pc->op == FOP_CALL_FAST_2 && (pc->b + 1 >= 16 || !(def_mask & (1u << (pc->b + 1)))))
                return false;
            def_mask |= 1u << pc->a;
            has_calls = true;
            break;
        }
        case FOP_ADD_RET_FAST:
            if (pc->a >= 16 || pc->b >= 16) return false;
            if (!(def_mask & (1u << pc->a)) || !(def_mask & (1u << pc->b))) return false;
            break;
        case FOP_RET_FAST:
            if (pc->a >= 16 || !(def_mask & (1u << pc->a))) return false;
            break;
        case FOP_RET_NONE_FAST:
            break;
        default:
            return false;
        }
    }
    *out_has_calls = has_calls;
    return true;
}

static bool emit_i64_fast(BBImage *b, const Function *f, JitBuf *j, size_t *out_off) {
    bool has_calls = false;
    if (!can_compile_i64(b, f, &has_calls)) return false;

    *out_off = j->len;
    const FastIns *f0 = f->fast;
    /* Ultra-lean leaf 1-op fast path (e.g. fn add(a, b) { return a + b }): zero stack frame */
    if (!has_calls && f->nfast >= 1 && f0->op == FOP_ADD_RET_FAST &&
        f0->a < f->arity && f0->b < f->arity) {
        int ra = f0->a == 0 ? RDI : RSI;
        int rb = f0->b == 0 ? RDI : RSI;
        mov_rr(j, RAX, ra);
        add_rr(j, RAX, rb);
        uint32_t ov = emit_jcc_local(j, CC_O);
        emit_clc(j);
        emit_ret(j);
        patch_local(j, ov);
        emit_stc(j);
        emit_ret(j);
        return true;
    }

    Id nslots = f->fast_slots ? f->fast_slots : f->slots;
    int32_t frame_sz = (int32_t)(nslots * 8);
    uint32_t ins_off[64];
    JitFixup jumps[128];
    size_t njumps = 0;
    uint32_t aborts[128];
    size_t naborts = 0;

    /* Depth check BEFORE allocating stack frame */
    test_r32_r32(j, R15, R15);
    uint32_t abort_no_frame = emit_jcc_local(j, CC_LE);

    /* Fast base-case shortcut (e.g. if n <= 1 { return n }) before allocating stack frame */
    Id start_ins = 0;
    if (f->nfast >= 2 && f0->op >= FOP_LT_SI_JF && f0->op <= FOP_NE_SI_JF &&
        f0->a == 0 && f0->b >= 2 && f->fast[1].op == FOP_RET_FAST && f->fast[1].a == 0) {
        int k = f0->op == FOP_EQ_SI_JF ? 0 : f0->op == FOP_NE_SI_JF ? 1 :
                f0->op == FOP_LT_SI_JF ? 2 : f0->op == FOP_LE_SI_JF ? 3 :
                f0->op == FOP_GT_SI_JF ? 4 : 5;
        emit_cmp_r_i64(j, RDI, f0->aux.imm, RCX);
        uint32_t go_body = emit_jcc_local(j, int_cc(k, true));
        mov_rr(j, RAX, RDI);
        emit_clc(j);
        emit_ret(j);
        patch_local(j, go_body);
        start_ins = f0->b;
    }

    if (has_calls) sub_r_imm(j, R15, 1);
    if (frame_sz) sub_r_imm(j, RSP, frame_sz);

    mov_m_r64(j, RSP, 0, RDI);
    if (f->arity == 2) mov_m_r64(j, RSP, 8, RSI);

    // Both six-opcode comparison groups run from LT through NE.
    // Drop fallthrough register assumptions at each possible branch target.
    bool is_lbl[64];
    memset(is_lbl, 0, sizeof is_lbl);
    for (Id i = start_ins; i < f->nfast; i++) {
        const FastIns *pc = f->fast + i;
        if (pc->op >= FOP_LT_SI_JF && pc->op <= FOP_NE_SI_JF && pc->b < 64) is_lbl[pc->b] = true;
        else if (pc->op >= FOP_LT_SS_JF && pc->op <= FOP_NE_SS_JF && pc->aux.u.u0 < 64) is_lbl[pc->aux.u.u0] = true;
        else if (pc->op == FOP_JMP && pc->aux.u.u0 < 64) is_lbl[pc->aux.u.u0] = true;
    }

    int rdi_slot = 0;
    int rax_slot = -1;

    for (Id i = start_ins; i < f->nfast && !j->oom; i++) {
        ins_off[i] = (uint32_t)j->len;
        if (is_lbl[i]) { rdi_slot = -1; rax_slot = -1; }
        const FastIns *pc = f->fast + i;
        switch ((FastOp)pc->op) {
        case FOP_NOP: break;
        case FOP_MOV_SI:
            mov_r64_i64(j, RAX, pc->aux.imm);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_MOV_SS:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_ADD_SS: case FOP_ADD_DYN_SS:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            add_r_m64(j, RAX, RSP, (int32_t)pc->c * 8);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_SUB_SS:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            sub_r_m64(j, RAX, RSP, (int32_t)pc->c * 8);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_MUL_SS:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            mov_r64_m(j, RCX, RSP, (int32_t)pc->c * 8);
            imul_rr(j, RAX, RCX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_ADD_SI: case FOP_ADD_DYN_SI:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            emit_add_r_i64(j, RAX, pc->aux.imm, RCX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_SUB_SI:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            emit_sub_r_i64(j, RAX, pc->aux.imm, RCX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_MUL_SI:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_DIV2_S:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            test_rr(j, RAX, RAX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_S);
            shr_r(j, RAX, 1);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_MOD2_S:
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            test_rr(j, RAX, RAX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_S);
            and_r_imm(j, RAX, 1);
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        case FOP_MOD_POS_CONST:
        case FOP_MUL_MOD_CONST: {
            if (rax_slot != pc->b) mov_r64_m(j, RAX, RSP, (int32_t)pc->b * 8);
            if (pc->op == FOP_MUL_MOD_CONST) {
                emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
                if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            }
            test_rr(j, RAX, RAX);
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_S);
            const ModMagic *mm = b->mod_consts + pc->c;
            if (mm->pow2) {
                if (mm->d - 1 <= INT32_MAX) and_r_imm(j, RAX, (int32_t)(mm->d - 1));
                else { mov_r64_i64(j, RCX, mm->d - 1); and_rr(j, RAX, RCX); }
            } else {
                mov_rr(j, RSI, RAX);
                mov_r64_imm64(j, RCX, mm->magic);
                mul_r64(j, RCX);
                shr_r(j, RDX, mm->shift);
                if (mm->d >= INT32_MIN && mm->d <= INT32_MAX) imul_r_r_imm(j, RDX, RDX, (int32_t)mm->d);
                else { mov_r64_i64(j, RCX, mm->d); imul_rr(j, RDX, RCX); }
                sub_rr(j, RSI, RDX);
                mov_rr(j, RAX, RSI);
            }
            mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            rax_slot = pc->a;
            if (rdi_slot == pc->a) rdi_slot = -1;
            break;
        }
        case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
        case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF: {
            int k = pc->op == FOP_EQ_SI_JF ? 0 : pc->op == FOP_NE_SI_JF ? 1 :
                    pc->op == FOP_LT_SI_JF ? 2 : pc->op == FOP_LE_SI_JF ? 3 :
                    pc->op == FOP_GT_SI_JF ? 4 : 5;
            if (rax_slot != pc->a) { mov_r64_m(j, RAX, RSP, (int32_t)pc->a * 8); rax_slot = pc->a; }
            emit_cmp_r_i64(j, RAX, pc->aux.imm, RCX);
            if (njumps < 128) jumps[njumps++] = (JitFixup){emit_jcc_local(j, int_cc(k, true)), pc->b};
            break;
        }
        case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
        case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF: {
            int k = pc->op == FOP_EQ_SS_JF ? 0 : pc->op == FOP_NE_SS_JF ? 1 :
                    pc->op == FOP_LT_SS_JF ? 2 : pc->op == FOP_LE_SS_JF ? 3 :
                    pc->op == FOP_GT_SS_JF ? 4 : 5;
            if (rax_slot != pc->a) { mov_r64_m(j, RAX, RSP, (int32_t)pc->a * 8); rax_slot = pc->a; }
            cmp_r_m64(j, RAX, RSP, (int32_t)pc->b * 8);
            if (njumps < 128) jumps[njumps++] = (JitFixup){emit_jcc_local(j, int_cc(k, true)), pc->aux.u.u0};
            break;
        }
        case FOP_JMP:
            if (njumps < 128) jumps[njumps++] = (JitFixup){emit_jmp_local(j), pc->aux.u.u0};
            rdi_slot = -1; rax_slot = -1;
            break;
        case FOP_SUB_CALL_1:
        case FOP_CALL_FAST_1:
        case FOP_CALL_FAST_2: {
            if (rdi_slot != pc->b) mov_r64_m(j, RDI, RSP, (int32_t)pc->b * 8);
            if (pc->op == FOP_SUB_CALL_1) {
                sub_r_imm(j, RDI, (int16_t)pc->c);
                if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            } else if (pc->op == FOP_CALL_FAST_2) {
                mov_r64_m(j, RSI, RSP, (int32_t)(pc->b + 1) * 8);
            }
            Function *callee = b->fn + pc->aux.u.u0;
            if (callee == f) {
                int32_t rel = (int32_t)(*out_off - (j->len + 5));
                call_rel32(j, rel);
            } else {
                mov_r64_imm64(j, RAX, (uint64_t)(uintptr_t)callee->jit_i64_entry);
                call_r(j, RAX);
            }
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_B); /* CF=1 */
            rdi_slot = -1;
            rax_slot = pc->a;
            /* Skip dead stack spill when the very next op immediately consumes RAX and returns */
            bool dead_spill = false;
            if (i + 1 < f->nfast && !is_lbl[i + 1]) {
                const FastIns *nx = f->fast + i + 1;
                if (nx->op == FOP_RET_FAST && nx->a == pc->a) dead_spill = true;
                else if (nx->op == FOP_ADD_RET_FAST && (nx->a == pc->a || nx->b == pc->a)) dead_spill = true;
            }
            if (!dead_spill) mov_m_r64(j, RSP, (int32_t)pc->a * 8, RAX);
            break;
        }
        case FOP_ADD_RET_FAST:
            if (rax_slot == pc->a && pc->a == pc->b) {
                add_rr(j, RAX, RAX);
            } else if (rax_slot == pc->a) {
                add_r_m64(j, RAX, RSP, (int32_t)pc->b * 8);
            } else if (rax_slot == pc->b) {
                add_r_m64(j, RAX, RSP, (int32_t)pc->a * 8);
            } else {
                mov_r64_m(j, RAX, RSP, (int32_t)pc->a * 8);
                add_r_m64(j, RAX, RSP, (int32_t)pc->b * 8);
            }
            if (naborts < 128) aborts[naborts++] = emit_jcc_local(j, CC_O);
            if (frame_sz) add_r_imm(j, RSP, frame_sz);
            if (has_calls) add_r_imm(j, R15, 1);
            emit_clc(j);
            emit_ret(j);
            rdi_slot = -1; rax_slot = -1;
            break;
        case FOP_RET_FAST:
            if (rax_slot != pc->a) mov_r64_m(j, RAX, RSP, (int32_t)pc->a * 8);
            if (frame_sz) add_r_imm(j, RSP, frame_sz);
            if (has_calls) add_r_imm(j, R15, 1);
            emit_clc(j);
            emit_ret(j);
            rdi_slot = -1; rax_slot = -1;
            break;
        default:
            if (naborts < 128) aborts[naborts++] = emit_jmp_local(j);
            rdi_slot = -1; rax_slot = -1;
            break;
        }
    }

    for (size_t k = 0; k < njumps && !j->oom; k++) {
        int32_t rel = (int32_t)(ins_off[jumps[k].target] - (jumps[k].patch_pos + 4));
        memcpy(j->code + jumps[k].patch_pos, &rel, 4);
    }

    size_t abort_lbl = j->len;
    for (size_t k = 0; k < naborts && !j->oom; k++) {
        int32_t rel = (int32_t)(abort_lbl - (aborts[k] + 4));
        memcpy(j->code + aborts[k], &rel, 4);
    }
    if (frame_sz) add_r_imm(j, RSP, frame_sz);
    if (has_calls) add_r_imm(j, R15, 1);
    patch_local(j, abort_no_frame);
    emit_stc(j);
    emit_ret(j);
    return !j->oom;
}

/* =========================================================================
   Phase 2 Pillar A: Loop Preheader Type Specialization & Register Cache
   (supports innermost & nested loops up to 64 insns, up to 12 GPRs + 14 XMMs)
   ========================================================================= */
enum { FL_MAX_SLOTS = 32, FL_MAX_INS = 64, FL_MAX_EXITS = 256, FL_MAX_FCONST = 8 };
enum { SK_NONE = 0, SK_I64 = 1, SK_F64 = 2, SK_LIST_I64 = 3, SK_LIST_F64 = 4, SK_CONFLICT = 5 };

typedef struct {
    uint32_t patch_pos;
    Id target;
    uint32_t mask;
    bool is_deopt;
} FlExit;

typedef struct {
    Id start, end;
    bool has_i64_call;
    bool uses_rdx;
    bool uses_rsi;
    bool uses_saved_regs;
    bool is_nested;
    void *call_target;
    bool multi_call_target;
    int8_t call_reg;
    uint64_t fconst_bits[FL_MAX_FCONST];
    int nfconst;
    uint16_t slot_id[FL_MAX_SLOTS];
    uint8_t slot_kind[FL_MAX_SLOTS];
    uint8_t slot_live_in[FL_MAX_SLOTS];
    uint8_t slot_dirty[FL_MAX_SLOTS];
    uint8_t slot_mut_list[FL_MAX_SLOTS];
    uint16_t slot_uses[FL_MAX_SLOTS];
    int8_t reg[FL_MAX_SLOTS];
    int8_t len_reg[FL_MAX_SLOTS];
    int nslots;
    uint32_t must_def[FL_MAX_INS];
    FlExit exits[FL_MAX_EXITS];
    size_t nexits;
    JitFixup int_jumps[FL_MAX_EXITS];
    size_t nint_jumps;
    bool overflowed;
} FastLoop;

static int fl_find_or_add(FastLoop *lp, uint16_t sid) {
    for (int i = 0; i < lp->nslots; i++)
        if (lp->slot_id[i] == sid) return i;
    if (lp->nslots >= FL_MAX_SLOTS) return -1;
    int idx = lp->nslots++;
    lp->slot_id[idx] = sid;
    lp->slot_kind[idx] = SK_NONE;
    lp->slot_live_in[idx] = 0;
    lp->slot_dirty[idx] = 0;
    lp->slot_mut_list[idx] = 0;
    lp->slot_uses[idx] = 0;
    lp->reg[idx] = -1;
    lp->len_reg[idx] = -1;
    return idx;
}

static int fl_find(const FastLoop *lp, uint16_t sid) {
    for (int i = 0; i < lp->nslots; i++)
        if (lp->slot_id[i] == sid) return i;
    return -1;
}

static int fl_find_or_add_fconst(FastLoop *lp, double val) {
    uint64_t bits = 0;
    memcpy(&bits, &val, 8);
    for (int i = 0; i < lp->nfconst; i++)
        if (lp->fconst_bits[i] == bits) return i;
    if (lp->nfconst >= FL_MAX_FCONST) return -1;
    lp->fconst_bits[lp->nfconst] = bits;
    return lp->nfconst++;
}

static int fl_find_fconst(const FastLoop *lp, double val) {
    uint64_t bits = 0;
    memcpy(&bits, &val, 8);
    for (int i = 0; i < lp->nfconst; i++)
        if (lp->fconst_bits[i] == bits) return i;
    return -1;
}

static void fl_constrain(FastLoop *lp, int idx, uint8_t kind) {
    if (idx < 0 || kind == SK_NONE) return;
    if (lp->slot_kind[idx] == SK_NONE) lp->slot_kind[idx] = kind;
    else if (lp->slot_kind[idx] != kind) lp->slot_kind[idx] = SK_CONFLICT;
}

static bool fl_target_of(const FastIns *pc, Id *t0, Id *t1) {
    *t0 = ABSENT; *t1 = ABSENT;
    switch ((FastOp)pc->op) {
    case FOP_JMP:
    case FOP_JF: case FOP_JT:
    case FOP_MOD2_EQ_JF: case FOP_INDEX_EQ_SI_JF:
    case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
    case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF:
        *t0 = pc->aux.u.u0; return true;
    case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
    case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF:
        *t0 = pc->b; return true;
    case FOP_INC_LT_JMP: case FOP_INC_LE_JMP:
    case FOP_ADD_LT_JMP: case FOP_ADD_LE_JMP:
    case FOP_DEC_GT0_JMP:
        *t0 = pc->aux.u.u0; *t1 = pc->aux.u.u1; return true;
    default: return false;
    }
}

static bool analyze_fast_loop(BBImage *b, Function *f, Id L, Id B, FastLoop *lp);

typedef struct { Id L, B; } FlCand;

static void find_fast_loops(BBImage *b, Function *f, Id *loop_end) {
    for (Id i = 0; i < f->nfast; i++) loop_end[i] = ABSENT;
    Id fid = (Id)(f - b->fn);
    FlCand cands[128];
    size_t ncands = 0;

    for (Id bi = 0; bi < f->nfast; bi++) {
        const FastIns *pc = f->fast + bi;
        Id L = ABSENT;
        switch ((FastOp)pc->op) {
        case FOP_INC_LT_JMP: case FOP_INC_LE_JMP:
        case FOP_ADD_LT_JMP: case FOP_ADD_LE_JMP:
        case FOP_DEC_GT0_JMP:
        case FOP_JMP:
            if (pc->aux.u.u0 <= bi) L = pc->aux.u.u0;
            break;
        default: break;
        }
        if (L == ABSENT || bi - L + 1 > FL_MAX_INS) continue;
        /* No external jump into middle (L..bi] */
        bool ok = true;
        for (Id k = 0; k < f->nfast && ok; k++) {
            if (k >= L && k <= bi) continue;
            Id t0, t1;
            if (fl_target_of(f->fast + k, &t0, &t1)) {
                if ((t0 > L && t0 <= bi) || (t1 != ABSENT && t1 > L && t1 <= bi)) ok = false;
            }
        }
        /* No exception handler landing inside [L..bi] */
        for (Id h = 0; h < b->handlers && ok; h++) {
            if (b->handler[h].fn == fid && b->handler[h].target_fast >= L && b->handler[h].target_fast <= bi)
                ok = false;
        }
        if (ok && ncands < 128) cands[ncands++] = (FlCand){L, bi};
    }

    /* Sort widest (outermost) first so outer loops win when they specialize cleanly,
       falling back to inner loops when an outer loop contains unsupported ops. */
    for (size_t i = 0; i < ncands; i++) {
        for (size_t k = i + 1; k < ncands; k++) {
            if (cands[k].B - cands[k].L > cands[i].B - cands[i].L) {
                FlCand tmp = cands[i]; cands[i] = cands[k]; cands[k] = tmp;
            }
        }
    }

    FastLoop probe;
    for (size_t i = 0; i < ncands; i++) {
        Id L = cands[i].L, bi = cands[i].B;
        bool overlap = false;
        for (Id k = 0; k < f->nfast; k++) {
            if (loop_end[k] != ABSENT && !(bi < k || L > loop_end[k])) { overlap = true; break; }
        }
        if (overlap) continue;
        if (analyze_fast_loop(b, f, L, bi, &probe)) loop_end[L] = bi;
    }
}

static bool analyze_fast_loop(BBImage *b, Function *f, Id L, Id B, FastLoop *lp) {
    memset(lp, 0, sizeof *lp);
    lp->start = L;
    lp->end = B;
    lp->call_reg = -1;

    /* Compute per-instruction execution weight: instructions inside an inner backedge
       get 16x priority so inner-loop slots always win registers in nested loops. */
    Id nins = B - L + 1;
    uint16_t ins_w[FL_MAX_INS];
    for (Id off = 0; off < nins; off++) ins_w[off] = 1;
    for (Id k = L; k < B; k++) {
        Id t0, t1;
        if (fl_target_of(f->fast + k, &t0, &t1)) {
            if (t0 >= L && t0 <= k) {
                lp->is_nested = true;
                for (Id j2 = t0; j2 <= k; j2++) ins_w[j2 - L] = 16;
            }
            if (t1 != ABSENT && t1 >= L && t1 <= k) {
                lp->is_nested = true;
                for (Id j2 = t1; j2 <= k; j2++) ins_w[j2 - L] = 16;
            }
        }
    }

    /* Pass 1: validate ops, collect slots, track per-instruction use/def bitmasks & scratch needs */
    uint32_t use_m[FL_MAX_INS];
    uint32_t def_m[FL_MAX_INS];
    memset(use_m, 0, sizeof use_m);
    memset(def_m, 0, sizeof def_m);

    for (Id k = L; k <= B; k++) {
        Id off = k - L;
        uint16_t w = ins_w[off];
        const FastIns *pc = f->fast + k;
        #define FL_READ(s, kind) do { \
            int i_ = fl_find_or_add(lp, (s)); if (i_ < 0) return false; \
            lp->slot_uses[i_] = (uint16_t)(lp->slot_uses[i_] + w); \
            use_m[off] |= (1u << i_); \
            fl_constrain(lp, i_, (kind)); \
        } while (0)
        #define FL_WRITE(s, kind) do { \
            int i_ = fl_find_or_add(lp, (s)); if (i_ < 0) return false; \
            lp->slot_uses[i_] = (uint16_t)(lp->slot_uses[i_] + w); \
            lp->slot_dirty[i_] = 1; \
            def_m[off] |= (1u << i_); \
            fl_constrain(lp, i_, (kind)); \
        } while (0)

        switch ((FastOp)pc->op) {
        case FOP_NOP: break;
        case FOP_MOV_SI:
            if (pc->flags > DEST_I64) return false;
            FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_MOV_SF:
            if (pc->flags != DEST_PLAIN && pc->flags != DEST_F64) return false;
            FL_WRITE(pc->a, SK_F64);
            fl_find_or_add_fconst(lp, pc->aux.fimm);
            break;
        case FOP_MOV_SC: {
            const Scalar *v = b->constant_values + pc->aux.u.u0;
            if (v->type == SIGNED && pc->flags <= DEST_I64) { FL_WRITE(pc->a, SK_I64); }
            else if (v->type == FLOATING && (pc->flags == DEST_PLAIN || pc->flags == DEST_F64)) {
                FL_WRITE(pc->a, SK_F64);
                fl_find_or_add_fconst(lp, v->real);
            } else return false;
            break;
        }
        case FOP_MOV_SS:
            if (pc->flags > DEST_F64) return false;
            FL_READ(pc->b, pc->flags == DEST_I64 ? SK_I64 : pc->flags == DEST_F64 ? SK_F64 : SK_NONE);
            FL_WRITE(pc->a, pc->flags == DEST_I64 ? SK_I64 : pc->flags == DEST_F64 ? SK_F64 : SK_NONE);
            break;
        case FOP_ADD_SS: case FOP_ADD_DYN_SS: case FOP_SUB_SS: case FOP_MUL_SS: case FOP_DIV_SS:
            if (pc->flags > DEST_F64) return false;
            if (pc->op == FOP_DIV_SS) lp->uses_rdx = true;
            FL_READ(pc->b, pc->flags == DEST_I64 ? SK_I64 : pc->flags == DEST_F64 ? SK_F64 : SK_NONE);
            FL_READ(pc->c, pc->flags == DEST_I64 ? SK_I64 : pc->flags == DEST_F64 ? SK_F64 : SK_NONE);
            FL_WRITE(pc->a, pc->flags == DEST_I64 ? SK_I64 : pc->flags == DEST_F64 ? SK_F64 : SK_NONE);
            break;
        case FOP_MOD_SS:
            if (pc->flags > DEST_I64) return false;
            lp->uses_rdx = true;
            FL_READ(pc->b, SK_I64); FL_READ(pc->c, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_ADD_SI: case FOP_ADD_DYN_SI: case FOP_SUB_SI: case FOP_MUL_SI:
        case FOP_DIV_SI: case FOP_MOD_SI: case FOP_DIV2_S: case FOP_MOD2_S:
        case FOP_MOD_POS_CONST: case FOP_MUL_MOD_CONST: case FOP_MUL_SI_ADD_I:
            if (pc->flags > DEST_I64) return false;
            if ((pc->op == FOP_DIV_SI || pc->op == FOP_MOD_SI) && pc->aux.imm == 0) return false;
            if (pc->op == FOP_DIV_SI || pc->op == FOP_MOD_SI) lp->uses_rdx = true;
            if (pc->op == FOP_MOD_POS_CONST || pc->op == FOP_MUL_MOD_CONST) {
                lp->uses_rdx = true; lp->uses_rsi = true;
            }
            FL_READ(pc->b, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_ADD_MOD_CONST: case FOP_MUL_SI_ADD_S:
            if (pc->flags > DEST_I64) return false;
            if (pc->op == FOP_ADD_MOD_CONST) { lp->uses_rdx = true; lp->uses_rsi = true; }
            FL_READ(pc->b, SK_I64); FL_READ(pc->c, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_MADD_SSS:
            if (pc->flags > DEST_I64) return false;
            FL_READ(pc->b, SK_I64); FL_READ(pc->c, SK_I64); FL_READ((uint16_t)pc->aux.u.u0, SK_I64);
            FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_ADD3_SSS: {
            uint8_t dk = pc->flags & 3;
            if (dk > DEST_F64) return false;
            uint8_t sk = dk == DEST_I64 ? SK_I64 : dk == DEST_F64 ? SK_F64 : SK_NONE;
            FL_READ(pc->b, sk); FL_READ(pc->c, sk); FL_READ((uint16_t)pc->aux.u.u0, sk);
            FL_WRITE(pc->a, sk);
            break;
        }
        case FOP_ADD_SF: case FOP_SUB_SF: case FOP_MUL_SF: case FOP_DIV_SF:
            if (pc->flags != DEST_PLAIN && pc->flags != DEST_F64) return false;
            if (pc->op == FOP_DIV_SF && pc->aux.fimm == 0.0) return false;
            FL_READ(pc->b, SK_F64); FL_WRITE(pc->a, SK_F64);
            fl_find_or_add_fconst(lp, pc->aux.fimm);
            break;
        case FOP_MOD2_EQ_JF:
            FL_READ(pc->a, SK_I64);
            break;
        case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
        case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF:
            FL_READ(pc->a, SK_I64);
            break;
        case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
        case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF:
            FL_READ(pc->a, SK_NONE); FL_READ(pc->b, SK_NONE);
            break;
        case FOP_JMP:
            break;
        case FOP_INC_LT_JMP: case FOP_INC_LE_JMP:
            FL_READ(pc->a, SK_I64); FL_READ(pc->b, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_ADD_LT_JMP: case FOP_ADD_LE_JMP:
            FL_READ(pc->a, SK_I64); FL_READ(pc->b, SK_I64); FL_READ(pc->c, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_DEC_GT0_JMP:
            FL_READ(pc->a, SK_I64); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_INDEX_SS:
            if (pc->flags > DEST_F64) return false;
            FL_READ(pc->b, pc->flags == DEST_F64 ? SK_LIST_F64 : pc->flags == DEST_I64 ? SK_LIST_I64 : SK_NONE);
            FL_READ(pc->c, SK_I64);
            FL_WRITE(pc->a, pc->flags == DEST_F64 ? SK_F64 : pc->flags == DEST_I64 ? SK_I64 : SK_NONE);
            break;
        case FOP_INDEX_SI:
            if (pc->flags > DEST_F64 || pc->aux.imm < 0 || pc->aux.imm > INT32_MAX / 16) return false;
            FL_READ(pc->b, pc->flags == DEST_F64 ? SK_LIST_F64 : pc->flags == DEST_I64 ? SK_LIST_I64 : SK_NONE);
            FL_WRITE(pc->a, pc->flags == DEST_F64 ? SK_F64 : pc->flags == DEST_I64 ? SK_I64 : SK_NONE);
            break;
        case FOP_INDEX_EQ_SI_JF:
            FL_READ(pc->a, SK_LIST_I64);
            FL_READ(pc->b, SK_I64);
            break;
        case FOP_PUT_SS: {
            int li = fl_find_or_add(lp, pc->a); if (li < 0) return false;
            lp->slot_uses[li]++; use_m[off] |= (1u << li); lp->slot_mut_list[li] = 1;
            FL_READ(pc->b, SK_I64); FL_READ(pc->c, SK_NONE);
            break;
        }
        case FOP_PUT_SI: {
            int li = fl_find_or_add(lp, pc->a); if (li < 0) return false;
            lp->slot_uses[li]++; use_m[off] |= (1u << li); lp->slot_mut_list[li] = 1;
            fl_constrain(lp, li, SK_LIST_I64);
            FL_READ(pc->b, SK_I64);
            break;
        }
        case FOP_CAST_F64:
            if (pc->flags != DEST_PLAIN && pc->flags != DEST_F64) return false;
            FL_READ(pc->b, SK_NONE); FL_WRITE(pc->a, SK_F64);
            break;
        case FOP_CAST_I64:
            if (pc->flags > DEST_I64) return false;
            FL_READ(pc->b, SK_NONE); FL_WRITE(pc->a, SK_I64);
            break;
        case FOP_CALL_FAST_1:
        case FOP_SUB_CALL_1:
        case FOP_CALL_FAST_2: {
            if (pc->a == ABSENT16 || pc->flags > DEST_I64) return false;
            Id cid = pc->aux.u.u0;
            if (cid >= b->functions) return false;
            Function *callee = b->fn + cid;
            if (callee == f) return false;
            if (!callee->jit_i64_entry && !callee->jit_entry && !callee->jit_failed)
                bb_jit_compile(b, callee);
            if (!callee->jit_i64_entry) return false;
            lp->has_i64_call = true;
            lp->uses_rdx = true;
            lp->uses_rsi = true;
            if (!lp->call_target) lp->call_target = callee->jit_i64_entry;
            else if (lp->call_target != callee->jit_i64_entry) lp->multi_call_target = true;
            FL_READ(pc->b, SK_I64);
            if (pc->op == FOP_CALL_FAST_2) FL_READ((uint16_t)(pc->b + 1), SK_I64);
            FL_WRITE(pc->a, SK_I64);
            break;
        }
        default:
            return false;
        }
        #undef FL_READ
        #undef FL_WRITE
    }

    /* Exact backward liveness for [L..B] -> exact slot_live_in at loop header L */
    uint32_t live[FL_MAX_INS];
    memset(live, 0, sizeof live);
    for (int it = 0; it < 20; it++) {
        bool chg = false;
        for (int off = (int)nins - 1; off >= 0; off--) {
            Id k = L + (Id)off;
            const FastIns *pc = f->fast + k;
            Id t0, t1;
            bool has_t = fl_target_of(pc, &t0, &t1);
            bool falls = (pc->op != FOP_JMP && pc->op != FOP_INC_LT_JMP &&
                          pc->op != FOP_INC_LE_JMP && pc->op != FOP_ADD_LT_JMP &&
                          pc->op != FOP_ADD_LE_JMP && pc->op != FOP_DEC_GT0_JMP);
            uint32_t out = 0;
            if (falls && k + 1 <= B) out |= live[off + 1];
            if (has_t) {
                if (t0 >= L && t0 <= B) out |= live[t0 - L];
                if (t1 != ABSENT && t1 >= L && t1 <= B) out |= live[t1 - L];
            }
            uint32_t nl = use_m[off] | (out & ~def_m[off]);
            if (nl != live[off]) { live[off] = nl; chg = true; }
        }
        if (!chg) break;
    }

    uint32_t live_in_mask = live[0];
    for (int i = 0; i < lp->nslots; i++) {
        if (lp->slot_mut_list[i]) live_in_mask |= (1u << i);
        lp->slot_live_in[i] = (uint8_t)((live_in_mask >> i) & 1u);
    }

    /* Exact live-out analysis: compute which of lp's slots are live at any exit target
       outside [L..B] across the full function CFG (eliminates false positives from reused
       compiler temporaries that are overwritten before being read after the loop). */
    uint32_t used_outside = 0;
    {
        uint32_t fn_live_stk[256];
        uint32_t *fn_live = f->nfast <= 256 ? fn_live_stk : calloc(f->nfast, sizeof *fn_live);
        if (!fn_live) return false;
        if (f->nfast <= 256) memset(fn_live, 0, f->nfast * sizeof *fn_live);
        uint32_t all_user = 0;
        for (int i = 0; i < lp->nslots; i++)
            if (lp->slot_id[i] < f->slots) all_user |= (1u << i);
        for (int it = 0; it < 16; it++) {
            bool chg = false;
            for (int ki = (int)f->nfast - 1; ki >= 0; ki--) {
                Id k = (Id)ki;
                const FastIns *pc = f->fast + k;
                uint32_t u = 0, d = 0;
                switch ((FastOp)pc->op) {
                case FOP_NOP: case FOP_JMP: case FOP_RET_NONE_FAST: break;
                case FOP_RESET: { int ia = fl_find(lp, pc->a); if (ia >= 0) d |= 1u << ia; break; }
                case FOP_MOV_SI: case FOP_MOV_SF: case FOP_MOV_SC: {
                    int ia = fl_find(lp, pc->a); if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_FALLBACK: {
                    const DecodedIns *in = f->ins + pc->aux.u.u0;
                    if (in->op == BB_OP_RET_NONE || in->op == BB_OP_NOP) break;
                    if (in->op == BB_OP_SERVICE) {
                        for (Id s = 0; s < in->count; s++) {
                            int idx = fl_find(lp, (uint16_t)(in->fields[1] + s));
                            if (idx >= 0) u |= 1u << idx;
                        }
                        break;
                    }
                    u = all_user;
                    break;
                }
                case FOP_MOV_SS: case FOP_ADD_SI: case FOP_ADD_DYN_SI: case FOP_SUB_SI:
                case FOP_MUL_SI: case FOP_DIV_SI: case FOP_MOD_SI: case FOP_DIV2_S:
                case FOP_MOD2_S: case FOP_MOD_POS_CONST: case FOP_MUL_MOD_CONST:
                case FOP_MUL_SI_ADD_I: case FOP_ADD_SF: case FOP_SUB_SF: case FOP_MUL_SF:
                case FOP_DIV_SF: case FOP_INDEX_SI: case FOP_LEN_S: case FOP_CAST_F64:
                case FOP_CAST_I64: {
                    int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b);
                    if (ib >= 0) u |= 1u << ib;
                    if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_CALL_FAST_1: case FOP_SUB_CALL_1: {
                    int ia = pc->a != ABSENT16 ? fl_find(lp, pc->a) : -1;
                    int ib = fl_find(lp, pc->b);
                    if (ib >= 0) u |= 1u << ib;
                    if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_CALL_FAST_2: {
                    int ia = pc->a != ABSENT16 ? fl_find(lp, pc->a) : -1;
                    int ib = fl_find(lp, pc->b), ib1 = fl_find(lp, (uint16_t)(pc->b + 1));
                    if (ib >= 0) u |= 1u << ib;
                    if (ib1 >= 0) u |= 1u << ib1;
                    if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_ADD_SS: case FOP_ADD_DYN_SS: case FOP_SUB_SS: case FOP_MUL_SS:
                case FOP_DIV_SS: case FOP_MOD_SS: case FOP_ADD_MOD_CONST:
                case FOP_MUL_SI_ADD_S: case FOP_INDEX_SS: {
                    int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b), ic = fl_find(lp, pc->c);
                    if (ib >= 0) u |= 1u << ib;
                    if (ic >= 0) u |= 1u << ic;
                    if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_MADD_SSS: case FOP_ADD3_SSS: {
                    int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b), ic = fl_find(lp, pc->c);
                    int iz = fl_find(lp, (uint16_t)pc->aux.u.u0);
                    if (ib >= 0) u |= 1u << ib;
                    if (ic >= 0) u |= 1u << ic;
                    if (iz >= 0) u |= 1u << iz;
                    if (ia >= 0) d |= 1u << ia;
                    break;
                }
                case FOP_RET_FAST: {
                    int ia = fl_find(lp, pc->a); if (ia >= 0) u |= 1u << ia;
                    break;
                }
                case FOP_ADD_RET_FAST: {
                    int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b);
                    if (ia >= 0) u |= 1u << ia;
                    if (ib >= 0) u |= 1u << ib;
                    break;
                }
                case FOP_CALL_FAST: case FOP_LIST_FAST:
                case FOP_NEW_FAST: case FOP_SRA_NEW: case FOP_SRA_LIST:
                    u = all_user;
                    break;
                default: {
                    int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b), ic = fl_find(lp, pc->c);
                    if (ia >= 0) u |= 1u << ia;
                    if (ib >= 0) u |= 1u << ib;
                    if (ic >= 0) u |= 1u << ic;
                    break;
                }
                }
                uint32_t out = 0;
                Id t0, t1;
                bool has_t = fl_target_of(pc, &t0, &t1);
                bool falls = (pc->op != FOP_JMP && pc->op != FOP_INC_LT_JMP &&
                              pc->op != FOP_INC_LE_JMP && pc->op != FOP_ADD_LT_JMP &&
                              pc->op != FOP_ADD_LE_JMP && pc->op != FOP_DEC_GT0_JMP &&
                              pc->op != FOP_RET_FAST && pc->op != FOP_RET_NONE_FAST &&
                              pc->op != FOP_ADD_RET_FAST);
                if (falls && k + 1 < f->nfast) out |= fn_live[k + 1];
                if (has_t) {
                    if (t0 < f->nfast) out |= fn_live[t0];
                    if (t1 != ABSENT && t1 < f->nfast) out |= fn_live[t1];
                }
                uint32_t nl = u | (out & ~d);
                if (nl != fn_live[k]) { fn_live[k] = nl; chg = true; }
            }
            if (!chg) break;
        }
        /* Union fn_live at every exit target outside [L..B] */
        for (Id k = L; k <= B; k++) {
            const FastIns *pc = f->fast + k;
            Id t0, t1;
            if (fl_target_of(pc, &t0, &t1)) {
                if (t0 < f->nfast && (t0 < L || t0 > B)) used_outside |= fn_live[t0];
                if (t1 != ABSENT && t1 < f->nfast && (t1 < L || t1 > B)) used_outside |= fn_live[t1];
            }
        }
        if (B + 1 < f->nfast) used_outside |= fn_live[B + 1];
        if (fn_live != fn_live_stk) free(fn_live);
    }

    /* Exact forward must_def & may_def for [L..B]:
       - Acyclic (ignoring backedges): exact intra-iteration def status for loop-local slots
       - Full (with backedges): exact cross-iteration def status for slots read outside [L..B] */
    uint32_t may_acyc[FL_MAX_INS], must_full[FL_MAX_INS], may_full[FL_MAX_INS];
    for (Id off = 0; off < nins; off++) {
        lp->must_def[off] = ~0u; may_acyc[off] = 0;
        must_full[off] = ~0u; may_full[off] = 0;
    }
    lp->must_def[0] = live_in_mask; may_acyc[0] = live_in_mask;
    must_full[0] = live_in_mask;    may_full[0] = live_in_mask;
    for (int it = 0; it < 20; it++) {
        bool chg = false;
        for (Id off = 0; off < nins; off++) {
            if (lp->must_def[off] == ~0u && off > 0) continue;
            Id k = L + off;
            uint32_t amust = lp->must_def[off] | def_m[off];
            uint32_t amay  = may_acyc[off]     | def_m[off];
            uint32_t fmust = must_full[off]    | def_m[off];
            uint32_t fmay  = may_full[off]     | def_m[off];
            const FastIns *pc = f->fast + k;
            Id t0, t1;
            bool has_t = fl_target_of(pc, &t0, &t1);
            bool falls = (pc->op != FOP_JMP && pc->op != FOP_INC_LT_JMP &&
                          pc->op != FOP_INC_LE_JMP && pc->op != FOP_ADD_LT_JMP &&
                          pc->op != FOP_ADD_LE_JMP && pc->op != FOP_DEC_GT0_JMP);
            Id succs[3]; int ns = 0;
            if (falls && k + 1 <= B) succs[ns++] = k + 1;
            if (has_t) {
                if (t0 >= L && t0 <= B) succs[ns++] = t0;
                if (t1 != ABSENT && t1 >= L && t1 <= B) succs[ns++] = t1;
            }
            for (int s = 0; s < ns; s++) {
                Id so = succs[s] - L;
                uint32_t nfmust = must_full[so] & fmust;
                uint32_t nfmay  = may_full[so]  | fmay;
                if (nfmust != must_full[so] || nfmay != may_full[so]) {
                    must_full[so] = nfmust; may_full[so] = nfmay; chg = true;
                }
                if (succs[s] > k) { /* forward edge only for intra-iteration analysis */
                    uint32_t nmust = lp->must_def[so] & amust;
                    uint32_t nmay  = may_acyc[so]     | amay;
                    if (nmust != lp->must_def[so] || nmay != may_acyc[so]) {
                        lp->must_def[so] = nmust; may_acyc[so] = nmay; chg = true;
                    }
                }
            }
        }
        if (!chg) break;
    }

    /* Only slots that are BOTH ambiguously initialized AND actually live (either read later
       in [L..B] or read outside [L..B]) need to stay in frame->slots. Dead temporaries after
       an inner loop join never affect observable state on exit or deopt. */
    uint32_t unsafe_cache = 0;
    for (Id off = 0; off < nins; off++) {
        if (lp->must_def[off] == ~0u) { lp->must_def[off] = live_in_mask; continue; }
        unsafe_cache |= (may_acyc[off] & ~lp->must_def[off]) & (live[off] | used_outside);
        unsafe_cache |= (may_full[off] & ~must_full[off]) & used_outside;
    }
    unsafe_cache &= ~live_in_mask;

    /* Pass 2: fixed-point type propagation across polymorphic ops */
    for (int iter = 0; iter < 4; iter++) {
        for (Id k = L; k <= B; k++) {
            const FastIns *pc = f->fast + k;
            switch ((FastOp)pc->op) {
            case FOP_MOV_SS: {
                int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b);
                uint8_t ka = lp->slot_kind[ia], kb = lp->slot_kind[ib];
                if (ka == SK_I64 || kb == SK_I64) { fl_constrain(lp, ia, SK_I64); fl_constrain(lp, ib, SK_I64); }
                else if (ka == SK_F64 || kb == SK_F64) { fl_constrain(lp, ia, SK_F64); fl_constrain(lp, ib, SK_F64); }
                break;
            }
            case FOP_ADD_SS: case FOP_ADD_DYN_SS: case FOP_SUB_SS: case FOP_MUL_SS: case FOP_DIV_SS: {
                int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b), ic = fl_find(lp, pc->c);
                uint8_t k0 = lp->slot_kind[ia] | lp->slot_kind[ib] | lp->slot_kind[ic];
                uint8_t t = (lp->slot_kind[ia] == SK_F64 || lp->slot_kind[ib] == SK_F64 || lp->slot_kind[ic] == SK_F64) ? SK_F64 :
                            (k0 & SK_I64) ? SK_I64 : SK_NONE;
                if (t) { fl_constrain(lp, ia, t); fl_constrain(lp, ib, t); fl_constrain(lp, ic, t); }
                break;
            }
            case FOP_ADD3_SSS: {
                int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b), ic = fl_find(lp, pc->c), iz = fl_find(lp, (uint16_t)pc->aux.u.u0);
                uint8_t t = (lp->slot_kind[ia] == SK_F64 || lp->slot_kind[ib] == SK_F64 ||
                             lp->slot_kind[ic] == SK_F64 || lp->slot_kind[iz] == SK_F64) ? SK_F64 :
                            (lp->slot_kind[ia] == SK_I64 || lp->slot_kind[ib] == SK_I64 ||
                             lp->slot_kind[ic] == SK_I64 || lp->slot_kind[iz] == SK_I64) ? SK_I64 : SK_NONE;
                if (t) { fl_constrain(lp, ia, t); fl_constrain(lp, ib, t); fl_constrain(lp, ic, t); fl_constrain(lp, iz, t); }
                break;
            }
            case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
            case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF: {
                int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b);
                uint8_t t = (lp->slot_kind[ia] == SK_F64 || lp->slot_kind[ib] == SK_F64) ? SK_F64 :
                            (lp->slot_kind[ia] == SK_I64 || lp->slot_kind[ib] == SK_I64) ? SK_I64 : SK_NONE;
                if (t) { fl_constrain(lp, ia, t); fl_constrain(lp, ib, t); }
                break;
            }
            case FOP_INDEX_SS: case FOP_INDEX_SI: {
                int ia = fl_find(lp, pc->a), ib = fl_find(lp, pc->b);
                if (lp->slot_kind[ia] == SK_F64) fl_constrain(lp, ib, SK_LIST_F64);
                else if (lp->slot_kind[ia] == SK_I64) fl_constrain(lp, ib, SK_LIST_I64);
                else if (lp->slot_kind[ib] == SK_LIST_F64) fl_constrain(lp, ia, SK_F64);
                else if (lp->slot_kind[ib] == SK_LIST_I64) fl_constrain(lp, ia, SK_I64);
                break;
            }
            case FOP_PUT_SS: {
                int ia = fl_find(lp, pc->a), ic = fl_find(lp, pc->c);
                if (lp->slot_kind[ic] == SK_F64) fl_constrain(lp, ia, SK_LIST_F64);
                else if (lp->slot_kind[ic] == SK_I64) fl_constrain(lp, ia, SK_LIST_I64);
                else if (lp->slot_kind[ia] == SK_LIST_F64) fl_constrain(lp, ic, SK_F64);
                else if (lp->slot_kind[ia] == SK_LIST_I64) fl_constrain(lp, ic, SK_I64);
                break;
            }
            default: break;
            }
        }
    }

    /* Default unresolved list/scalar kinds: list -> SK_LIST_I64, scalar -> SK_I64 */
    for (Id k = L; k <= B; k++) {
        const FastIns *pc = f->fast + k;
        if (pc->op == FOP_INDEX_SS || pc->op == FOP_INDEX_SI) {
            int ib = fl_find(lp, pc->b);
            if (lp->slot_kind[ib] == SK_NONE) lp->slot_kind[ib] = SK_LIST_I64;
        } else if (pc->op == FOP_PUT_SS) {
            int ia = fl_find(lp, pc->a);
            if (lp->slot_kind[ia] == SK_NONE) lp->slot_kind[ia] = SK_LIST_I64;
        }
    }
    for (int i = 0; i < lp->nslots; i++) {
        if (lp->slot_kind[i] == SK_CONFLICT) return false;
        if (lp->slot_kind[i] == SK_NONE) lp->slot_kind[i] = SK_I64;
        if ((lp->slot_kind[i] == SK_LIST_I64 || lp->slot_kind[i] == SK_LIST_F64) && lp->slot_dirty[i])
            return false;
    }

    /* Greedy register allocation (up to 12 GPRs, cheapest first so small loops skip saves):
       1. R8, R9, R10, R11, RBP (always free)
       2. RDI, R15 (free when !has_i64_call)
       3. RSI (free when !uses_rsi)
       4. RDX (free when !uses_rdx)
       5. R12, R13, R14 (spilled to stack once in preheader, restored in exit/deopt stubs) */
    int gpr_pool[12];
    int ngpr = 0;
    gpr_pool[ngpr++] = R8;
    gpr_pool[ngpr++] = R9;
    gpr_pool[ngpr++] = R10;
    gpr_pool[ngpr++] = R11;
    gpr_pool[ngpr++] = RBP;
    if (!lp->has_i64_call) {
        gpr_pool[ngpr++] = RDI;
        gpr_pool[ngpr++] = R15;
    }
    if (!lp->uses_rsi) gpr_pool[ngpr++] = RSI;
    if (!lp->uses_rdx) gpr_pool[ngpr++] = RDX;
    int saved_start = ngpr;
    gpr_pool[ngpr++] = R12;
    gpr_pool[ngpr++] = R13;
    gpr_pool[ngpr++] = R14;
    int gpr_used = 0;

    /* Allocate ALL lists first (each needs 2 GPRs: ptr + len) */
    for (int i = 0; i < lp->nslots; i++) {
        if (lp->slot_kind[i] == SK_LIST_I64 || lp->slot_kind[i] == SK_LIST_F64) {
            if (gpr_used + 2 > ngpr) return false;
            lp->reg[i] = (int8_t)gpr_pool[gpr_used++];
            lp->len_reg[i] = (int8_t)gpr_pool[gpr_used++];
        }
    }
    /* Allocate hottest SK_I64 slots into remaining GPRs */
    while (gpr_used < ngpr) {
        int best = -1;
        for (int i = 0; i < lp->nslots; i++) {
            if (lp->slot_kind[i] == SK_I64 && lp->reg[i] < 0 && !(unsafe_cache & (1u << i))) {
                if (best < 0 || lp->slot_uses[i] > lp->slot_uses[best]) best = i;
            }
        }
        if (best < 0) break;
        lp->reg[best] = (int8_t)gpr_pool[gpr_used++];
    }
    /* If a single jit_i64_entry target is called and a GPR remains, hoist its address */
    if (lp->has_i64_call && lp->call_target && !lp->multi_call_target && gpr_used < ngpr) {
        lp->call_reg = (int8_t)gpr_pool[gpr_used++];
    }
    if (gpr_used > saved_start) lp->uses_saved_regs = true;

    /* Allocate hottest SK_F64 slots into XMM2..XMM7 (XMM8..XMM15 hold hoisted float consts) */
    int xmm_used = 0;
    while (xmm_used < 6) {
        int best = -1;
        for (int i = 0; i < lp->nslots; i++) {
            if (lp->slot_kind[i] == SK_F64 && lp->reg[i] < 0 && !(unsafe_cache & (1u << i))) {
                if (best < 0 || lp->slot_uses[i] > lp->slot_uses[best]) best = i;
            }
        }
        if (best < 0) break;
        lp->reg[best] = (int8_t)(2 + xmm_used++);
    }

    int cached = 0;
    for (int i = 0; i < lp->nslots; i++) if (lp->reg[i] >= 0) cached++;
    return cached >= 2;
}

static void fl_add_exit(FastLoop *lp, uint32_t pos, Id target, uint32_t mask, bool is_deopt) {
    if (lp->nexits >= FL_MAX_EXITS) { lp->overflowed = true; return; }
    lp->exits[lp->nexits++] = (FlExit){pos, target, mask, is_deopt};
}

static void fl_jmp_deopt(JitBuf *j, FastLoop *lp, Id cur, uint32_t mask) {
    fl_add_exit(lp, emit_jmp_local(j), cur, mask, true);
}

static void fl_jcc_deopt(JitBuf *j, FastLoop *lp, uint8_t cc, Id cur, uint32_t mask) {
    fl_add_exit(lp, emit_jcc_local(j, cc), cur, mask, true);
}

static void fl_jmp_target(JitBuf *j, FastLoop *lp, Id target, uint32_t mask) {
    if (target >= lp->start && target <= lp->end) {
        if (lp->nint_jumps >= FL_MAX_EXITS) { lp->overflowed = true; return; }
        lp->int_jumps[lp->nint_jumps++] = (JitFixup){emit_jmp_local(j), target};
    } else {
        fl_add_exit(lp, emit_jmp_local(j), target, mask, false);
    }
}

static void fl_jcc_target(JitBuf *j, FastLoop *lp, uint8_t cc, Id target, uint32_t mask) {
    if (target >= lp->start && target <= lp->end) {
        if (lp->nint_jumps >= FL_MAX_EXITS) { lp->overflowed = true; return; }
        lp->int_jumps[lp->nint_jumps++] = (JitFixup){emit_jcc_local(j, cc), target};
    } else {
        fl_add_exit(lp, emit_jcc_local(j, cc), target, mask, false);
    }
}

static void fl_load_i64(JitBuf *j, FastLoop *lp, uint16_t sid, int dst_reg, Id cur, uint32_t mask) {
    int idx = fl_find(lp, sid);
    if (idx >= 0 && lp->slot_kind[idx] == SK_I64 && lp->reg[idx] >= 0) {
        if (dst_reg != lp->reg[idx]) mov_rr(j, dst_reg, lp->reg[idx]);
        return;
    }
    int32_t off = slot_off(sid);
    cmp_m32_imm(j, REG_SLOTS, off, SIGNED);
    fl_jcc_deopt(j, lp, CC_NE, cur, mask);
    mov_r64_m(j, dst_reg, REG_SLOTS, off + 8);
}

static void fl_store_i64(JitBuf *j, FastLoop *lp, uint16_t sid, uint8_t dk, int src_reg, Id cur, uint32_t *mask) {
    if (dk > DEST_I64) { fl_jmp_deopt(j, lp, cur, *mask); return; }
    int idx = fl_find(lp, sid);
    if (idx >= 0 && lp->slot_kind[idx] == SK_I64 && lp->reg[idx] >= 0) {
        if (lp->reg[idx] != src_reg) mov_rr(j, lp->reg[idx], src_reg);
        *mask |= (1u << idx);
        return;
    }
    int32_t off = slot_off(sid);
    cmp_m32_imm(j, REG_SLOTS, off, BOX);
    fl_jcc_deopt(j, lp, CC_E, cur, *mask);
    mov_m64_imm32(j, REG_SLOTS, off, SIGNED);
    mov_m_r64(j, REG_SLOTS, off + 8, src_reg);
}

static void fl_load_f64(JitBuf *j, FastLoop *lp, uint16_t sid, int dst_xmm, Id cur, uint32_t mask) {
    int idx = fl_find(lp, sid);
    if (idx >= 0 && lp->slot_kind[idx] == SK_F64 && lp->reg[idx] >= 0) {
        movapd_xx(j, dst_xmm, lp->reg[idx]);
        return;
    }
    int32_t off = slot_off(sid);
    cmp_m32_imm(j, REG_SLOTS, off, FLOATING);
    fl_jcc_deopt(j, lp, CC_NE, cur, mask);
    movsd_x_m(j, dst_xmm, REG_SLOTS, off + 8);
}

static void fl_store_f64(JitBuf *j, FastLoop *lp, uint16_t sid, uint8_t dk, int src_xmm, Id cur, uint32_t *mask) {
    if (dk != DEST_PLAIN && dk != DEST_F64) { fl_jmp_deopt(j, lp, cur, *mask); return; }
    int idx = fl_find(lp, sid);
    if (idx >= 0 && lp->slot_kind[idx] == SK_F64 && lp->reg[idx] >= 0) {
        movapd_xx(j, lp->reg[idx], src_xmm);
        *mask |= (1u << idx);
        return;
    }
    int32_t off = slot_off(sid);
    cmp_m32_imm(j, REG_SLOTS, off, BOX);
    fl_jcc_deopt(j, lp, CC_E, cur, *mask);
    mov_m64_imm32(j, REG_SLOTS, off, FLOATING);
    movsd_m_x(j, REG_SLOTS, off + 8, src_xmm);
}

static void fl_check_finite(JitBuf *j, FastLoop *lp, int xmm, Id cur, uint32_t mask) {
    movq_r_x(j, RAX, xmm);
    shr_r(j, RAX, 52);
    and_r32_imm32(j, RAX, 0x7FF);
    cmp_r32_imm(j, RAX, 0x7FF);
    fl_jcc_deopt(j, lp, CC_E, cur, mask);
}

static void fl_mod_pos_const(JitBuf *j, FastLoop *lp, const ModMagic *mm, Id cur, uint32_t mask) {
    test_rr(j, RAX, RAX);
    fl_jcc_deopt(j, lp, CC_S, cur, mask);
    if (mm->pow2) {
        int64_t m = mm->d - 1;
        if (m >= 0 && m <= INT32_MAX) and_r_imm(j, RAX, (int32_t)m);
        else { mov_r64_i64(j, RCX, m); and_rr(j, RAX, RCX); }
        return;
    }
    mov_rr(j, RSI, RAX);
    mov_r64_imm64(j, RCX, mm->magic);
    mul_r64(j, RCX);
    shr_r(j, RDX, mm->shift);
    if (mm->d >= INT32_MIN && mm->d <= INT32_MAX) imul_r_r_imm(j, RDX, RDX, (int32_t)mm->d);
    else { mov_r64_i64(j, RCX, mm->d); imul_rr(j, RDX, RCX); }
    sub_rr(j, RSI, RDX);
    mov_rr(j, RAX, RSI);
}

static void fl_emit_spills(JitBuf *j, const FastLoop *lp, uint32_t mask) {
    for (int i = 0; i < lp->nslots; i++) {
        if (!(mask & (1u << i)) || !lp->slot_dirty[i] || lp->reg[i] < 0) continue;
        int32_t off = slot_off(lp->slot_id[i]);
        if (lp->slot_kind[i] == SK_I64) {
            if (!lp->slot_live_in[i]) mov_m64_imm32(j, REG_SLOTS, off, SIGNED);
            mov_m_r64(j, REG_SLOTS, off + 8, lp->reg[i]);
        } else if (lp->slot_kind[i] == SK_F64) {
            if (!lp->slot_live_in[i]) mov_m64_imm32(j, REG_SLOTS, off, FLOATING);
            movsd_m_x(j, REG_SLOTS, off + 8, lp->reg[i]);
        }
    }
}

static bool emit_fast_loop(JitBuf *j, BBImage *b, Function *f, Id L, Id B, uint32_t *ins_off, bool *out_nested) {
    FastLoop lp;
    if (!analyze_fast_loop(b, f, L, B, &lp)) return false;
    if (out_nested) *out_nested = lp.is_nested;

    size_t saved_len = j->len, saved_jumps = j->njumps, saved_deopts = j->ndeopts;
    ins_off[L] = (uint32_t)j->len;

    const int32_t items_off = (int32_t)offsetof(HeapObject, items);
    const int32_t ek_off = (int32_t)offsetof(HeapObject, elem_kind);
    const int32_t refs_off = (int32_t)offsetof(HeapObject, refs);

    /* --- Preheader guards & loads (on failure, jump to .generic_L) --- */
    uint32_t pre_fails[128];
    size_t npre = 0;
    #define PRE_FAIL(cc) do { if (npre < 128) pre_fails[npre++] = emit_jcc_local(j, (cc)); else lp.overflowed = true; } while (0)

    if (lp.has_i64_call) {
        mov_r32_imm32(j, R15, MAX_DEPTH);
        mov_r32_m(j, RCX, REG_FRAME, (int32_t)offsetof(Frame, depth));
        sub_rr(j, R15, RCX);
        PRE_FAIL(CC_LE);
    }

    uint32_t live_in_mask = 0;
    for (int i = 0; i < lp.nslots; i++) {
        if (lp.reg[i] < 0) continue;
        int32_t off = slot_off(lp.slot_id[i]);
        uint8_t sk = lp.slot_kind[i];
        if (sk == SK_I64) {
            if (lp.slot_live_in[i]) {
                cmp_m32_imm(j, REG_SLOTS, off, SIGNED);
                PRE_FAIL(CC_NE);
                live_in_mask |= (1u << i);
            } else {
                cmp_m32_imm(j, REG_SLOTS, off, BOX);
                PRE_FAIL(CC_E);
            }
        } else if (sk == SK_F64) {
            if (lp.slot_live_in[i]) {
                cmp_m32_imm(j, REG_SLOTS, off, FLOATING);
                PRE_FAIL(CC_NE);
                live_in_mask |= (1u << i);
            } else {
                cmp_m32_imm(j, REG_SLOTS, off, BOX);
                PRE_FAIL(CC_E);
            }
        } else if (sk == SK_LIST_I64 || sk == SK_LIST_F64) {
            cmp_m32_imm(j, REG_SLOTS, off, LIST);
            PRE_FAIL(CC_NE);
            mov_r64_m(j, RAX, REG_SLOTS, off + 8);
            cmp_m8_imm8(j, RAX, ek_off, sk == SK_LIST_I64 ? ELEM_I64 : ELEM_F64);
            PRE_FAIL(CC_NE);
            if (lp.slot_mut_list[i]) {
                cmp_m32_imm(j, RAX, refs_off, 1);
                PRE_FAIL(CC_NE);
            }
        }
    }
    #undef PRE_FAIL

    /* All guards passed! Save R12..R14 if the allocator uses them (keep 16B alignment). */
    if (lp.uses_saved_regs) {
        push_r(j, R12);
        push_r(j, R13);
        push_r(j, R14);
        sub_r_imm(j, RSP, 8);
    }

    /* Hoist float64 immediate constants into XMM8..XMM15 once per loop entry */
    for (int fi = 0; fi < lp.nfconst; fi++) {
        mov_r64_imm64(j, RAX, lp.fconst_bits[fi]);
        movq_x_r(j, 8 + fi, RAX);
    }
    if (lp.call_reg >= 0) {
        mov_r64_imm64(j, lp.call_reg, (uint64_t)(uintptr_t)lp.call_target);
    }

    /* Load live-in values & hoisted list ptr/len into pinned regs. */
    for (int i = 0; i < lp.nslots; i++) {
        if (lp.reg[i] < 0) continue;
        int32_t off = slot_off(lp.slot_id[i]);
        uint8_t sk = lp.slot_kind[i];
        if (sk == SK_I64 && lp.slot_live_in[i]) {
            mov_r64_m(j, lp.reg[i], REG_SLOTS, off + 8);
        } else if (sk == SK_F64 && lp.slot_live_in[i]) {
            movsd_x_m(j, lp.reg[i], REG_SLOTS, off + 8);
        } else if (sk == SK_LIST_I64 || sk == SK_LIST_F64) {
            mov_r64_m(j, RAX, REG_SLOTS, off + 8);
            lea_r_m(j, lp.reg[i], RAX, items_off);
            mov_r32_m(j, lp.len_reg[i], REG_SLOTS, off + 4);
            and_r32_imm32(j, lp.len_reg[i], 0x3fffffffu);
        }
    }
    (void)live_in_mask;

    /* --- Specialized register-cached loop body [L .. B] --- */
    uint32_t fast_off[FL_MAX_INS];
    uint32_t valid_mask = lp.must_def[0];

    for (Id k = L; k <= B && !j->oom && !lp.overflowed; k++) {
        valid_mask = lp.must_def[k - L];
        fast_off[k - L] = (uint32_t)j->len;
        const FastIns *pc = f->fast + k;

        switch ((FastOp)pc->op) {
        case FOP_NOP: break;
        case FOP_MOV_SI:
            mov_r64_i64(j, RAX, pc->aux.imm);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_MOV_SF: {
            int fi = fl_find_fconst(&lp, pc->aux.fimm);
            if (fi >= 0) {
                fl_store_f64(j, &lp, pc->a, pc->flags, 8 + fi, k, &valid_mask);
            } else {
                uint64_t bits = 0; memcpy(&bits, &pc->aux.fimm, 8);
                mov_r64_imm64(j, RAX, bits);
                movq_x_r(j, XMM0, RAX);
                fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            }
            break;
        }
        case FOP_MOV_SC: {
            const Scalar *v = b->constant_values + pc->aux.u.u0;
            if (v->type == SIGNED) {
                mov_r64_i64(j, RAX, v->i);
                fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            } else {
                int fi = fl_find_fconst(&lp, v->real);
                if (fi >= 0) {
                    fl_store_f64(j, &lp, pc->a, pc->flags, 8 + fi, k, &valid_mask);
                } else {
                    uint64_t bits = 0; memcpy(&bits, &v->real, 8);
                    mov_r64_imm64(j, RAX, bits);
                    movq_x_r(j, XMM0, RAX);
                    fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
                }
            }
            break;
        }
        case FOP_MOV_SS: {
            int ib = fl_find(&lp, pc->b);
            if (lp.slot_kind[ib] == SK_F64) {
                int ia = fl_find(&lp, pc->a);
                if (ia >= 0 && lp.reg[ia] >= 0 && lp.reg[ib] >= 0) {
                    movapd_xx(j, lp.reg[ia], lp.reg[ib]);
                    valid_mask |= (1u << ia);
                } else {
                    fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
                    fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
                }
            } else {
                int ia = fl_find(&lp, pc->a);
                if (ia >= 0 && lp.reg[ia] >= 0 && lp.reg[ib] >= 0) {
                    if (lp.reg[ia] != lp.reg[ib]) mov_rr(j, lp.reg[ia], lp.reg[ib]);
                    valid_mask |= (1u << ia);
                } else {
                    fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
                    fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
                }
            }
            break;
        }
        case FOP_ADD_SS: case FOP_ADD_DYN_SS: case FOP_SUB_SS: case FOP_MUL_SS: case FOP_DIV_SS: {
            int ib = fl_find(&lp, pc->b), ic = fl_find(&lp, pc->c);
            if (lp.slot_kind[ib] == SK_F64) {
                fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
                int rhs_x = (ic >= 0 && lp.reg[ic] >= 0) ? lp.reg[ic] : XMM1;
                if (rhs_x == XMM1) fl_load_f64(j, &lp, pc->c, XMM1, k, valid_mask);
                if (pc->op == FOP_DIV_SS) {
                    movq_r_x(j, RCX, rhs_x);
                    shl_r(j, RCX, 1);
                    test_rr(j, RCX, RCX);
                    fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
                }
                uint8_t sop = (pc->op == FOP_SUB_SS) ? 0x5C : (pc->op == FOP_MUL_SS) ? 0x59 :
                              (pc->op == FOP_DIV_SS) ? 0x5E : 0x58;
                sse_sd_op(j, sop, XMM0, rhs_x);
                fl_check_finite(j, &lp, XMM0, k, valid_mask);
                fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            } else {
                fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
                if (pc->op == FOP_ADD_SS || pc->op == FOP_ADD_DYN_SS) {
                    if (ic >= 0 && lp.reg[ic] >= 0) add_rr(j, RAX, lp.reg[ic]);
                    else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
                    fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
                } else if (pc->op == FOP_SUB_SS) {
                    if (ic >= 0 && lp.reg[ic] >= 0) sub_rr(j, RAX, lp.reg[ic]);
                    else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); sub_rr(j, RAX, RCX); }
                    fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
                } else if (pc->op == FOP_MUL_SS) {
                    if (ic >= 0 && lp.reg[ic] >= 0) imul_rr(j, RAX, lp.reg[ic]);
                    else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); imul_rr(j, RAX, RCX); }
                    fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
                } else {
                    fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask);
                    test_rr(j, RCX, RCX);
                    fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
                    cmp_r_imm(j, RCX, -1);
                    uint32_t ok_d = emit_jcc_local(j, CC_NE);
                    mov_r64_imm64(j, RDX, UINT64_C(0x8000000000000000));
                    cmp_rr(j, RAX, RDX);
                    fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
                    patch_local(j, ok_d);
                    cqo_ins(j);
                    idiv_r64(j, RCX);
                }
                fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            }
            break;
        }
        case FOP_MOD_SS:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask);
            test_rr(j, RCX, RCX);
            fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
            cmp_r_imm(j, RCX, -1);
            {
                uint32_t ok_m = emit_jcc_local(j, CC_NE);
                mov_r64_imm64(j, RDX, UINT64_C(0x8000000000000000));
                cmp_rr(j, RAX, RDX);
                fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
                patch_local(j, ok_m);
            }
            cqo_ins(j);
            idiv_r64(j, RCX);
            fl_store_i64(j, &lp, pc->a, pc->flags, RDX, k, &valid_mask);
            break;
        case FOP_ADD_SI: case FOP_ADD_DYN_SI:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_add_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_SUB_SI:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_sub_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_MUL_SI:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_DIV_SI: case FOP_MOD_SI:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            if (pc->aux.imm == -1) {
                mov_r64_imm64(j, RDX, UINT64_C(0x8000000000000000));
                cmp_rr(j, RAX, RDX);
                fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
            }
            mov_r64_i64(j, RCX, pc->aux.imm);
            cqo_ins(j);
            idiv_r64(j, RCX);
            fl_store_i64(j, &lp, pc->a, pc->flags, pc->op == FOP_DIV_SI ? RAX : RDX, k, &valid_mask);
            break;
        case FOP_DIV2_S:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            test_rr(j, RAX, RAX);
            fl_jcc_deopt(j, &lp, CC_S, k, valid_mask);
            shr_r(j, RAX, 1);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_MOD2_S:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            test_rr(j, RAX, RAX);
            fl_jcc_deopt(j, &lp, CC_S, k, valid_mask);
            and_r_imm(j, RAX, 1);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_MOD2_EQ_JF:
            fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask);
            test_rr(j, RAX, RAX);
            fl_jcc_deopt(j, &lp, CC_S, k, valid_mask);
            and_r_imm(j, RAX, 1);
            cmp_r_imm(j, RAX, (int32_t)pc->flags);
            fl_jcc_target(j, &lp, CC_NE, pc->aux.u.u0, valid_mask);
            break;
        case FOP_MOD_POS_CONST:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            fl_mod_pos_const(j, &lp, b->mod_consts + pc->c, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_MUL_MOD_CONST:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_mod_pos_const(j, &lp, b->mod_consts + pc->c, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_ADD_MOD_CONST: {
            int ic = fl_find(&lp, pc->c);
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            if (ic >= 0 && lp.reg[ic] >= 0) add_rr(j, RAX, lp.reg[ic]);
            else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_mod_pos_const(j, &lp, b->mod_consts + pc->aux.u.u0, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        }
        case FOP_MADD_SSS: {
            int ic = fl_find(&lp, pc->c), iz = fl_find(&lp, (uint16_t)pc->aux.u.u0);
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            if (ic >= 0 && lp.reg[ic] >= 0) imul_rr(j, RAX, lp.reg[ic]);
            else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); imul_rr(j, RAX, RCX); }
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            if (iz >= 0 && lp.reg[iz] >= 0) add_rr(j, RAX, lp.reg[iz]);
            else { fl_load_i64(j, &lp, (uint16_t)pc->aux.u.u0, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        }
        case FOP_MUL_SI_ADD_S: {
            int ic = fl_find(&lp, pc->c);
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            if (ic >= 0 && lp.reg[ic] >= 0) add_rr(j, RAX, lp.reg[ic]);
            else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        }
        case FOP_MUL_SI_ADD_I:
            fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            emit_imul_r_i64(j, RAX, pc->aux.imm, RCX);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            add_r_imm(j, RAX, (int16_t)pc->c);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        case FOP_ADD3_SSS: {
            int ib = fl_find(&lp, pc->b), ic = fl_find(&lp, pc->c), iz = fl_find(&lp, (uint16_t)pc->aux.u.u0);
            uint8_t dk = pc->flags & 3;
            if (lp.slot_kind[ib] == SK_F64) {
                fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
                fl_load_f64(j, &lp, pc->c, XMM1, k, valid_mask);
                sse_sd_op(j, 0x58, XMM0, XMM1);
                fl_check_finite(j, &lp, XMM0, k, valid_mask);
                fl_load_f64(j, &lp, (uint16_t)pc->aux.u.u0, XMM1, k, valid_mask);
                sse_sd_op(j, 0x58, XMM0, XMM1);
                fl_check_finite(j, &lp, XMM0, k, valid_mask);
                fl_store_f64(j, &lp, pc->a, dk, XMM0, k, &valid_mask);
            } else {
                fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
                if (ic >= 0 && lp.reg[ic] >= 0) add_rr(j, RAX, lp.reg[ic]);
                else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
                fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
                if (iz >= 0 && lp.reg[iz] >= 0) add_rr(j, RAX, lp.reg[iz]);
                else { fl_load_i64(j, &lp, (uint16_t)pc->aux.u.u0, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
                fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
                fl_store_i64(j, &lp, pc->a, dk, RAX, k, &valid_mask);
            }
            break;
        }
        case FOP_ADD_SF: case FOP_SUB_SF: case FOP_MUL_SF: case FOP_DIV_SF: {
            fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
            int fi = fl_find_fconst(&lp, pc->aux.fimm);
            int rhs_x = (fi >= 0) ? (8 + fi) : XMM1;
            if (rhs_x == XMM1) {
                uint64_t bits = 0; memcpy(&bits, &pc->aux.fimm, 8);
                mov_r64_imm64(j, RAX, bits);
                movq_x_r(j, XMM1, RAX);
            }
            uint8_t sop = pc->op == FOP_ADD_SF ? 0x58 : pc->op == FOP_SUB_SF ? 0x5C :
                          pc->op == FOP_MUL_SF ? 0x59 : 0x5E;
            sse_sd_op(j, sop, XMM0, rhs_x);
            fl_check_finite(j, &lp, XMM0, k, valid_mask);
            fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            break;
        }
        case FOP_JMP:
            fl_jmp_target(j, &lp, pc->aux.u.u0, valid_mask);
            break;
        case FOP_EQ_SI_JF: case FOP_NE_SI_JF: case FOP_LT_SI_JF:
        case FOP_LE_SI_JF: case FOP_GT_SI_JF: case FOP_GE_SI_JF: {
            int ck = pc->op == FOP_EQ_SI_JF ? 0 : pc->op == FOP_NE_SI_JF ? 1 :
                     pc->op == FOP_LT_SI_JF ? 2 : pc->op == FOP_LE_SI_JF ? 3 :
                     pc->op == FOP_GT_SI_JF ? 4 : 5;
            int ia = fl_find(&lp, pc->a);
            if (ia >= 0 && lp.reg[ia] >= 0) emit_cmp_r_i64(j, lp.reg[ia], pc->aux.imm, RCX);
            else { fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask); emit_cmp_r_i64(j, RAX, pc->aux.imm, RCX); }
            fl_jcc_target(j, &lp, int_cc(ck, true), pc->b, valid_mask);
            break;
        }
        case FOP_EQ_SS_JF: case FOP_NE_SS_JF: case FOP_LT_SS_JF:
        case FOP_LE_SS_JF: case FOP_GT_SS_JF: case FOP_GE_SS_JF: {
            int ck = pc->op == FOP_EQ_SS_JF ? 0 : pc->op == FOP_NE_SS_JF ? 1 :
                     pc->op == FOP_LT_SS_JF ? 2 : pc->op == FOP_LE_SS_JF ? 3 :
                     pc->op == FOP_GT_SS_JF ? 4 : 5;
            int ia = fl_find(&lp, pc->a), ib = fl_find(&lp, pc->b);
            if (lp.slot_kind[ia] == SK_F64) {
                fl_load_f64(j, &lp, pc->a, XMM0, k, valid_mask);
                fl_load_f64(j, &lp, pc->b, XMM1, k, valid_mask);
                if (ck == 2 || ck == 3) ucomisd_xx(j, XMM1, XMM0);
                else ucomisd_xx(j, XMM0, XMM1);
                if (ck == 0) {
                    fl_jcc_target(j, &lp, CC_NE, pc->aux.u.u0, valid_mask);
                    fl_jcc_target(j, &lp, CC_P, pc->aux.u.u0, valid_mask);
                } else if (ck == 1) {
                    uint32_t ok_t = emit_jcc_local(j, CC_P);
                    fl_jcc_target(j, &lp, CC_E, pc->aux.u.u0, valid_mask);
                    patch_local(j, ok_t);
                } else if (ck == 2 || ck == 4) {
                    fl_jcc_target(j, &lp, CC_BE, pc->aux.u.u0, valid_mask);
                } else {
                    fl_jcc_target(j, &lp, CC_B, pc->aux.u.u0, valid_mask);
                }
            } else {
                int ra = (ia >= 0 && lp.reg[ia] >= 0) ? lp.reg[ia] : RAX;
                if (ra == RAX) fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask);
                if (ib >= 0 && lp.reg[ib] >= 0) cmp_rr(j, ra, lp.reg[ib]);
                else { fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask); cmp_rr(j, ra, RCX); }
                fl_jcc_target(j, &lp, int_cc(ck, true), pc->aux.u.u0, valid_mask);
            }
            break;
        }
        case FOP_INC_LT_JMP: case FOP_INC_LE_JMP: {
            int ia = fl_find(&lp, pc->a), ib = fl_find(&lp, pc->b);
            fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask);
            add_r_imm(j, RAX, 1);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, DEST_I64, RAX, k, &valid_mask);
            if (ib >= 0 && lp.reg[ib] >= 0) cmp_rr(j, RAX, lp.reg[ib]);
            else { fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask); cmp_rr(j, RAX, RCX); }
            fl_jcc_target(j, &lp, pc->op == FOP_INC_LT_JMP ? CC_L : CC_LE, pc->aux.u.u0, valid_mask);
            fl_jmp_target(j, &lp, pc->aux.u.u1, valid_mask);
            (void)ia;
            break;
        }
        case FOP_ADD_LT_JMP: case FOP_ADD_LE_JMP: {
            int ib = fl_find(&lp, pc->b), ic = fl_find(&lp, pc->c);
            fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask);
            if (ib >= 0 && lp.reg[ib] >= 0) add_rr(j, RAX, lp.reg[ib]);
            else { fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask); add_rr(j, RAX, RCX); }
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, DEST_I64, RAX, k, &valid_mask);
            if (ic >= 0 && lp.reg[ic] >= 0) cmp_rr(j, RAX, lp.reg[ic]);
            else { fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask); cmp_rr(j, RAX, RCX); }
            fl_jcc_target(j, &lp, pc->op == FOP_ADD_LT_JMP ? CC_L : CC_LE, pc->aux.u.u0, valid_mask);
            fl_jmp_target(j, &lp, pc->aux.u.u1, valid_mask);
            break;
        }
        case FOP_DEC_GT0_JMP:
            fl_load_i64(j, &lp, pc->a, RAX, k, valid_mask);
            sub_r_imm(j, RAX, 1);
            fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, DEST_I64, RAX, k, &valid_mask);
            test_rr(j, RAX, RAX);
            fl_jcc_target(j, &lp, CC_G, pc->aux.u.u0, valid_mask);
            fl_jmp_target(j, &lp, pc->aux.u.u1, valid_mask);
            break;
        case FOP_INDEX_SS: {
            int il = fl_find(&lp, pc->b), ic = fl_find(&lp, pc->c);
            int idx_r = (ic >= 0 && lp.reg[ic] >= 0) ? lp.reg[ic] : RCX;
            if (idx_r == RCX) fl_load_i64(j, &lp, pc->c, RCX, k, valid_mask);
            cmp_rr(j, idx_r, lp.len_reg[il]);
            fl_jcc_deopt(j, &lp, CC_AE, k, valid_mask);
            if (lp.slot_kind[il] == SK_LIST_F64) {
                movsd_x_sib(j, XMM0, lp.reg[il], idx_r, 3, 0);
                fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            } else {
                mov_r64_sib(j, RAX, lp.reg[il], idx_r, 3, 0);
                fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            }
            break;
        }
        case FOP_INDEX_SI: {
            int il = fl_find(&lp, pc->b);
            cmp_r32_imm(j, lp.len_reg[il], (int32_t)pc->aux.imm);
            fl_jcc_deopt(j, &lp, CC_BE, k, valid_mask);
            if (lp.slot_kind[il] == SK_LIST_F64) {
                movsd_x_m(j, XMM0, lp.reg[il], (int32_t)(pc->aux.imm * 8));
                fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            } else {
                mov_r64_m(j, RAX, lp.reg[il], (int32_t)(pc->aux.imm * 8));
                fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            }
            break;
        }
        case FOP_INDEX_EQ_SI_JF: {
            int il = fl_find(&lp, pc->a), ib = fl_find(&lp, pc->b);
            int idx_r = (ib >= 0 && lp.reg[ib] >= 0) ? lp.reg[ib] : RCX;
            if (idx_r == RCX) fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask);
            cmp_rr(j, idx_r, lp.len_reg[il]);
            fl_jcc_deopt(j, &lp, CC_AE, k, valid_mask);
            mov_r64_sib(j, RAX, lp.reg[il], idx_r, 3, 0);
            cmp_r_imm(j, RAX, (int8_t)pc->flags);
            fl_jcc_target(j, &lp, CC_NE, pc->aux.u.u0, valid_mask);
            break;
        }
        case FOP_PUT_SS: {
            int il = fl_find(&lp, pc->a), ib = fl_find(&lp, pc->b);
            int idx_r = (ib >= 0 && lp.reg[ib] >= 0) ? lp.reg[ib] : RCX;
            if (idx_r == RCX) fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask);
            cmp_rr(j, idx_r, lp.len_reg[il]);
            fl_jcc_deopt(j, &lp, CC_AE, k, valid_mask);
            if (lp.slot_kind[il] == SK_LIST_F64) {
                fl_load_f64(j, &lp, pc->c, XMM0, k, valid_mask);
                movsd_sib_x(j, lp.reg[il], idx_r, 3, 0, XMM0);
            } else {
                fl_load_i64(j, &lp, pc->c, RAX, k, valid_mask);
                mov_sib_r64(j, lp.reg[il], idx_r, 3, 0, RAX);
            }
            break;
        }
        case FOP_PUT_SI: {
            int il = fl_find(&lp, pc->a), ib = fl_find(&lp, pc->b);
            int idx_r = (ib >= 0 && lp.reg[ib] >= 0) ? lp.reg[ib] : RCX;
            if (idx_r == RCX) fl_load_i64(j, &lp, pc->b, RCX, k, valid_mask);
            cmp_rr(j, idx_r, lp.len_reg[il]);
            fl_jcc_deopt(j, &lp, CC_AE, k, valid_mask);
            mov_r64_i64(j, RAX, pc->aux.imm);
            mov_sib_r64(j, lp.reg[il], idx_r, 3, 0, RAX);
            break;
        }
        case FOP_CAST_F64: {
            int ib = fl_find(&lp, pc->b);
            if (lp.slot_kind[ib] == SK_F64) {
                fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
            } else {
                fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
                xorpd_xx(j, XMM0, XMM0);
                cvtsi2sd_xr(j, XMM0, RAX);
            }
            fl_store_f64(j, &lp, pc->a, pc->flags, XMM0, k, &valid_mask);
            break;
        }
        case FOP_CAST_I64: {
            int ib = fl_find(&lp, pc->b);
            if (lp.slot_kind[ib] == SK_F64) {
                fl_load_f64(j, &lp, pc->b, XMM0, k, valid_mask);
                cvttsd2si_rx(j, RAX, XMM0);
                mov_r64_imm64(j, RCX, UINT64_C(0x8000000000000000));
                cmp_rr(j, RAX, RCX);
                fl_jcc_deopt(j, &lp, CC_E, k, valid_mask);
            } else {
                fl_load_i64(j, &lp, pc->b, RAX, k, valid_mask);
            }
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        }
        case FOP_CALL_FAST_1:
        case FOP_SUB_CALL_1:
        case FOP_CALL_FAST_2: {
            Function *callee = b->fn + pc->aux.u.u0;
            fl_load_i64(j, &lp, pc->b, RDI, k, valid_mask);
            if (pc->op == FOP_SUB_CALL_1) {
                sub_r_imm(j, RDI, (int16_t)pc->c);
                fl_jcc_deopt(j, &lp, CC_O, k, valid_mask);
            } else if (pc->op == FOP_CALL_FAST_2) {
                fl_load_i64(j, &lp, (uint16_t)(pc->b + 1), RSI, k, valid_mask);
            }
            if (lp.call_reg >= 0 && callee->jit_i64_entry == lp.call_target) {
                call_r(j, lp.call_reg);
            } else {
                mov_r64_imm64(j, RAX, (uint64_t)(uintptr_t)callee->jit_i64_entry);
                call_r(j, RAX);
            }
            fl_jcc_deopt(j, &lp, CC_B, k, valid_mask);
            fl_store_i64(j, &lp, pc->a, pc->flags, RAX, k, &valid_mask);
            break;
        }
        default:
            lp.overflowed = true;
            break;
        }
    }

    /* Fallthrough past B (if reachable) must spill and continue at B + 1 */
    if (B + 1 < f->nfast) fl_jmp_target(j, &lp, B + 1, valid_mask);

    if (j->oom || lp.overflowed) {
        j->len = saved_len;
        j->njumps = saved_jumps;
        j->ndeopts = saved_deopts;
        return false;
    }

    /* Patch internal jumps inside .fast_body_L */
    for (size_t k = 0; k < lp.nint_jumps; k++) {
        int32_t rel = (int32_t)(fast_off[lp.int_jumps[k].target - L] - (lp.int_jumps[k].patch_pos + 4));
        memcpy(j->code + lp.int_jumps[k].patch_pos, &rel, 4);
    }

    /* Emit deduplicated exit & deopt spill stubs */
    uint32_t stub_off[FL_MAX_EXITS];
    for (size_t k = 0; k < lp.nexits && !j->oom; k++) {
        stub_off[k] = UINT32_MAX;
        for (size_t prev = 0; prev < k; prev++) {
            if (lp.exits[prev].is_deopt == lp.exits[k].is_deopt &&
                lp.exits[prev].target == lp.exits[k].target &&
                lp.exits[prev].mask == lp.exits[k].mask) {
                stub_off[k] = stub_off[prev];
                break;
            }
        }
        if (stub_off[k] == UINT32_MAX) {
            stub_off[k] = (uint32_t)j->len;
            fl_emit_spills(j, &lp, lp.exits[k].mask);
            if (lp.uses_saved_regs) {
                add_r_imm(j, RSP, 8);
                pop_r(j, R14);
                pop_r(j, R13);
                pop_r(j, R12);
            }
            if (lp.exits[k].is_deopt) jmp_deopt(j, lp.exits[k].target);
            else jmp_to_ins(j, lp.exits[k].target);
        }
        int32_t rel = (int32_t)(stub_off[k] - (lp.exits[k].patch_pos + 4));
        if (!j->oom) memcpy(j->code + lp.exits[k].patch_pos, &rel, 4);
    }

    /* Patch preheader guard failures to land right here at .generic_L */
    for (size_t k = 0; k < npre && !j->oom; k++) patch_local(j, pre_fails[k]);

    if (j->oom) {
        j->len = saved_len;
        j->njumps = saved_jumps;
        j->ndeopts = saved_deopts;
        return false;
    }
    return true;
}

bool bb_jit_compile(BBImage *b, Function *f) {
    if (!b || !f || !f->fast || !f->nfast || b->no_jit || f->jit_failed) return false;
    if (f->jit_entry) return true;
    if (f->nfast > 8192) { f->jit_failed = 1; return false; }
    if (!ensure_arena(b)) { f->jit_failed = 1; return false; }

    JitBuf j;
    jb_init(&j);
    uint32_t *ins_off = calloc(f->nfast, sizeof *ins_off);
    Id *loop_end = malloc(f->nfast * sizeof *loop_end);
    if (!ins_off || !loop_end) { free(ins_off); free(loop_end); jb_free(&j); f->jit_failed = 1; return false; }
    find_fast_loops(b, f, loop_end);

    const int32_t items_off = (int32_t)offsetof(HeapObject, items);
    const int32_t ek_off = (int32_t)offsetof(HeapObject, elem_kind);
    const int32_t refs_off = (int32_t)offsetof(HeapObject, refs);
    const int32_t cap_off = (int32_t)offsetof(HeapObject, cap);

    Id gen_L = ABSENT, gen_B = ABSENT;
    uint32_t gen_L_off = 0;
    size_t gen_jump_start = 0;
    bool gen_nested = false;

    for (Id i = 0; i < f->nfast && !j.oom; i++) {
        bool nested = false;
        if (loop_end[i] != ABSENT && emit_fast_loop(&j, b, f, i, loop_end[i], ins_off, &nested)) {
            gen_L = i;
            gen_B = loop_end[i];
            gen_L_off = (uint32_t)j.len;
            gen_jump_start = j.njumps;
            gen_nested = nested;
        } else {
            ins_off[i] = (uint32_t)j.len;
        }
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
                uint32_t not_prim = emit_jcc_local(&j, CC_AE);
                cmp_m32_imm(&j, REG_SLOTS, off_a, BOX);
                jcc_deopt(&j, CC_E, i);
                copy_scalar_16(&j, REG_SLOTS, off_a, REG_SLOTS, off_b, RAX, RCX);
                uint32_t mov_done = emit_jmp_local(&j);

                /* Fast path for LIST copy (e.g. for-in snapshot setup) */
                patch_local(&j, not_prim);
                cmp_r32_imm(&j, RAX, LIST);
                jcc_deopt(&j, CC_NE, i);
                mov_r32_m(&j, RDX, REG_SLOTS, off_a);
                cmp_r32_imm(&j, RDX, STRING);
                uint32_t dst_not_prim = emit_jcc_local(&j, CC_AE);
                /* dst holds primitive/undef: copy 16B and retain src if owned */
                copy_scalar_16(&j, REG_SLOTS, off_a, REG_SLOTS, off_b, RAX, RCX);
                test_m32_imm32(&j, REG_SLOTS, off_b + 4, 0x80000000u);
                uint32_t src_unowned = emit_jcc_local(&j, CC_E);
                test_rr(&j, RCX, RCX);
                uint32_t src_null = emit_jcc_local(&j, CC_E);
                add_m32_imm(&j, RCX, refs_off, 1);
                patch_local(&j, src_unowned);
                patch_local(&j, src_null);
                uint32_t list_done = emit_jmp_local(&j);

                /* dst already holds the exact same LIST object + owned bit: 0 refcount delta */
                patch_local(&j, dst_not_prim);
                cmp_r32_imm(&j, RDX, LIST);
                jcc_deopt(&j, CC_NE, i);
                mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
                cmp_r_m64(&j, RAX, REG_SLOTS, off_a + 8);
                jcc_deopt(&j, CC_NE, i);
                mov_r32_m(&j, RCX, REG_SLOTS, off_b + 4);
                mov_r32_m(&j, RDX, REG_SLOTS, off_a + 4);
                and_r32_imm32(&j, RCX, 0x80000000u);
                and_r32_imm32(&j, RDX, 0x80000000u);
                cmp_rr(&j, RCX, RDX);
                jcc_deopt(&j, CC_NE, i);
                copy_scalar_16(&j, REG_SLOTS, off_a, REG_SLOTS, off_b, RAX, RCX);

                patch_local(&j, list_done);
                patch_local(&j, mov_done);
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

        case FOP_SNAPSHOT_SELF: {
            int32_t off_a = slot_off(pc->a);
            mov_r32_m(&j, RAX, REG_SLOTS, off_a);
            cmp_r32_imm(&j, RAX, LIST);
            uint32_t snap_ok = emit_jcc_local(&j, CC_E);
            cmp_r32_imm(&j, RAX, BYTES);
            jcc_deopt(&j, CC_NE, i);
            patch_local(&j, snap_ok);
            break;
        }

        case FOP_CAST_F64: {
            int32_t off_b = slot_off(pc->b);
            mov_r32_m(&j, RAX, REG_SLOTS, off_b);
            cmp_r32_imm(&j, RAX, SIGNED);
            uint32_t not_i64 = emit_jcc_local(&j, CC_NE);
            mov_r64_m(&j, RAX, REG_SLOTS, off_b + 8);
            xorpd_xx(&j, XMM0, XMM0);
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

        if (i == gen_B) {
            if (!gen_nested) {
                for (size_t k = gen_jump_start; k < j.njumps; k++) {
                    if (j.jumps[k].target == gen_L) {
                        int32_t rel = (int32_t)(gen_L_off - (j.jumps[k].patch_pos + 4));
                        if (!j.oom) memcpy(j.code + j.jumps[k].patch_pos, &rel, 4);
                        j.jumps[k].target = ABSENT;
                    }
                }
            }
            gen_L = ABSENT;
            gen_B = ABSENT;
            gen_nested = false;
        }
    }
    free(loop_end);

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
        if (tidx == ABSENT) continue;
        uint32_t pos = j.jumps[k].patch_pos;
        int32_t rel = (int32_t)(ins_off[tidx] - (pos + 4));
        memcpy(j.code + pos, &rel, 4);
    }
    free(deopt_stub);

    size_t i64_off = 0;
    bool has_i64 = !j.oom && emit_i64_fast(b, f, &j, &i64_off);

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
    if (has_i64) f->jit_i64_entry = (unsigned char *)mem + i64_off;
    return true;
}

#else

void bb_jit_free(BBImage *b) { (void)b; }
bool bb_jit_compile(BBImage *b, Function *f) { (void)b; (void)f; return false; }
void bb_jit_run(JitCtx *ctx, void *entry_addr) { (void)ctx; (void)entry_addr; }

#endif
