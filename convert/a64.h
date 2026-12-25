/* The AArch64 instructions the patch island is made of. Register 31 is sp or xzr, as in the ISA. */
#ifndef HENGE_CONVERT_A64_H
#define HENGE_CONVERT_A64_H

#include <stdint.h>

#define A64_RET 0xd65f03c0u
#define A64_NOP 0xd503201fu
#define A64_STR_LR_PRE 0xf81f0ffeu  /* str x30, [sp, #-16]! */
#define A64_LDR_LR_POST 0xf84107feu /* ldr x30, [sp], #16 */
#define A64_B 0x14000000u
#define A64_BL 0x94000000u
#define A64_SP 31

/* b / bl from one address to another; returns -1 if it is out of range. */
static inline int a64_branch(uint32_t op, uint64_t from, uint64_t to, uint32_t *w) {
    int64_t d = (int64_t)(to - from);
    if (d < -(1ll << 27) || d >= (1ll << 27)) return -1;
    *w = op | (uint32_t)((d >> 2) & 0x3ffffff);
    return 0;
}

/* stp xT, xT2, [sp, #-16]!  and  ldp xT, xT2, [sp], #16 */
static inline uint32_t a64_stp_pre16(unsigned t, unsigned t2) { return 0xa9bf0000u | t2 << 10 | A64_SP << 5 | t; }
static inline uint32_t a64_ldp_post16(unsigned t, unsigned t2) { return 0xa8c10000u | t2 << 10 | A64_SP << 5 | t; }

/* adrp xD, target; then the low 12 bits with add (lo12) or ldr (8-byte aligned addresses) */
static inline uint32_t a64_adrp(unsigned d, uint64_t pc, uint64_t target) {
    int64_t pages = (int64_t)(target >> 12) - (int64_t)(pc >> 12);
    uint32_t imm = (uint32_t)pages & 0x1fffff;
    return 0x90000000u | (imm & 3) << 29 | (imm >> 2) << 5 | d;
}
static inline uint32_t a64_add_lo12(unsigned d, unsigned n, uint64_t addr) {
    return 0x91000000u | (uint32_t)(addr & 0xfff) << 10 | n << 5 | d;
}
static inline uint32_t a64_ldr_lo12(unsigned t, unsigned n, uint64_t addr) {
    return 0xf9400000u | (uint32_t)((addr & 0xfff) >> 3) << 10 | n << 5 | t;
}

static inline uint32_t a64_ldr_reg(unsigned t, unsigned n, unsigned m) { return 0xf8606800u | m << 16 | n << 5 | t; }
static inline uint32_t a64_mrs_tpidrro(unsigned t) { return 0xd53bd060u | t; }
static inline uint32_t a64_and_not7(unsigned d, unsigned n) { return 0x927df000u | n << 5 | d; }
static inline uint32_t a64_cbnz(unsigned t, int insns) { return 0xb5000000u | ((uint32_t)insns & 0x7ffff) << 5 | t; }
static inline uint32_t a64_br(unsigned n) { return 0xd61f0000u | n << 5; }
static inline uint32_t a64_blr(unsigned n) { return 0xd63f0000u | n << 5; }
static inline uint32_t a64_mov(unsigned d, unsigned m) { return 0xaa0003e0u | m << 16 | d; }

#endif
