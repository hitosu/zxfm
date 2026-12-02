/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* z80_core.h: the Z80, a whole instruction at a time, its T-states counted at every memory and port access so that a
 * machine can contend them. Included once, by the file that runs it (a machine, a test), after that file has said how
 * the Z80 meets its bus:
 *
 *   Z80_CONT_M1(a)      an opcode fetch at a: its contention, then its 4 T-states
 *   Z80_CONT_RD(a, n)   a memory read at a: its contention, then n T-states
 *   Z80_CONT_WR(a, n)   a memory write at a: the same
 *   Z80_CONT_NR(a, n)   n T-states with a on the address bus and no MREQ (read side), each contended by itself
 *   Z80_CONT_NW(a, n)   the same on the write side
 *   Z80_RD(a)           the byte at a, no time
 *   Z80_WR(a, v)        v into a, no time
 *   Z80_IN(p)           a port read, its 4 T-states and their contention included
 *   Z80_OUT(p, v)       a port write, the same
 *   Z80_HOOK_M1()       (optional) before each opcode fetch: traps; it may lower t_end to stop after this instruction
 *   Z80_HOOK_ED(e)      (optional) an undefined ED opcode e, after its 8 T-states: a system's own hand-over (pc past e)
 *   Z80_HOOK_IACK()     (optional) z->irq's interrupt acknowledged (its device: in service, INT let go)
 *   Z80_HOOK_RETI()     (optional) a RETI executed (the devices of a daisy chain: the one in service done)
 *
 * They see the core's locals: t (int32_t, T-states from the frame's start), pc (uint32_t, 0-0xFFFF), t_end, and z
 * (z80_t *). One that calls out of line stores t into z->t first and takes it back after. Addresses come as 16-bit
 * values in a uint32_t.
 *
 * What it follows: the Z80's documented behaviour and the NMOS Z80's undocumented one: the flags' bits 3 and 5,
 * MEMPTR, Q (what SCF and CCF see), the DDCB instructions' copies into a register, OUT (C),0, the P/V of LD A,I and
 * LD A,R when an interrupt follows; and, an instruction at a time, the pattern of addresses and T-states that the
 * Spectrum's contention needs.
 *
 *   z80_tables()            once, before anything runs
 *   z80_reset(z)            a reset (the registers as at power-on)
 *   z80_exec(z, t_end)      runs whole instructions while z->t < t_end (an interrupt is taken between two of them)
 *
 * Included again (the bus macros redefined first) it makes another instance: Z80_EXEC_NAME names it (z80_exec by
 * default) and Z80_EXEC_ATTR places it (a section, noinline); the tables and z80_reset come once.
 */
#include "z80.h"

#ifndef Z80_HOOK_M1
#define Z80_HOOK_M1() ((void)0)
#endif
#ifndef Z80_HOOK_ED
#define Z80_HOOK_ED(e) ((void)0)
#endif
#ifndef Z80_HOOK_IACK
#define Z80_HOOK_IACK() ((void)0)
#endif
#ifndef Z80_HOOK_RETI
#define Z80_HOOK_RETI() ((void)0)
#endif

#ifndef Z80_CORE_COMMON
#define Z80_CORE_COMMON
static uint8_t z80_sz53[256];           /* S, Z and the bits 3 and 5 of a value */
static uint8_t z80_sz53p[256];          /* the same with P/V as its parity (even: set) */

static void z80_tables(void)
{
    for (unsigned i = 0; i < 256; i++) {
        unsigned f = i & (Z80_FS | Z80_F5 | Z80_F3), p = i;
        if (!i) f |= Z80_FZ;
        p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
        z80_sz53[i] = (uint8_t)f;
        z80_sz53p[i] = (uint8_t)(f | ((p & 1) ? 0 : Z80_FP));
    }
}

static void z80_reset(z80_t *z)
{
    z->af.w = z->bc.w = z->de.w = z->hl.w = z->ix.w = z->iy.w = z->sp.w = 0xFFFF;
    z->af2.w = z->bc2.w = z->de2.w = z->hl2.w = 0xFFFF;
    z->wz.w = 0; z->pc = 0; z->i = 0; z->r = 0; z->r7 = 0;
    z->iff1 = z->iff2 = 0; z->im = 0; z->halted = 0;
    z->q = 0; z->ei = 0; z->ldair = 0; z->nmi = 0;
}
#endif

/* the registers */
#define ZA   (z->af.b.h)
#define ZF   (z->af.b.l)
#define ZB   (z->bc.b.h)
#define ZC   (z->bc.b.l)
#define ZD   (z->de.b.h)
#define ZE   (z->de.b.l)
#define ZH   (z->hl.b.h)
#define ZL   (z->hl.b.l)
#define ZBC  (z->bc.w)
#define ZDE  (z->de.w)
#define ZHL  (z->hl.w)
#define ZSP  (z->sp.w)
#define ZWZ  (z->wz.w)
#define ZIR  (((uint32_t)z->i << 8) | (uint32_t)((z->r & 0x7Fu) | z->r7))
#define XH   (xy->b.h)
#define XL   (xy->b.l)
#define XW   (xy->w)
#define PC1  (pc = (pc + 1) & 0xFFFFu)
#define SETF(x) (ZF = (uint8_t)(x), q = ZF)

/* the bus */
#define RD8(a, v)   do { uint32_t a_ = (a); Z80_CONT_RD(a_, 3); (v) = Z80_RD(a_); } while (0)
#define WR8(a, v)   do { uint32_t a_ = (a); Z80_CONT_WR(a_, 3); Z80_WR(a_, (v)); } while (0)
#define NR(a, n)    Z80_CONT_NR((a), (n))
#define NW(a, n)    Z80_CONT_NW((a), (n))
#define IMM8(v)     do { RD8(pc, v); PC1; } while (0)
#define IMM16(w)    do { uint8_t l_, h_; IMM8(l_); IMM8(h_); (w) = (uint16_t)(l_ | (h_ << 8)); } while (0)
#define PUSH16(w)   do { uint32_t w_ = (w); ZSP--; WR8(ZSP, (uint8_t)(w_ >> 8)); ZSP--; WR8(ZSP, (uint8_t)w_); } while (0)
#define POP16(w)    do { uint8_t l_, h_; RD8(ZSP, l_); ZSP++; RD8(ZSP, h_); ZSP++; (w) = (uint16_t)(l_ | (h_ << 8)); } while (0)
#define XADDR(a)    do { uint8_t d_; RD8(pc, d_); NR(pc, 5); PC1; (a) = (uint16_t)(XW + (int8_t)d_); ZWZ = (uint16_t)(a); } while (0)

/* jumps and calls */
#define JR_TAKEN()  do { uint8_t e_; RD8(pc, e_); NR(pc, 5); pc = (pc + 1 + (uint32_t)(int32_t)(int8_t)e_) & 0xFFFFu; ZWZ = (uint16_t)pc; } while (0)
#define JR_SKIP()   do { Z80_CONT_RD(pc, 3); PC1; } while (0)
#define CALL_TAKEN() do { uint8_t l_, h_; IMM8(l_); RD8(pc, h_); NR(pc, 1); PC1; PUSH16(pc); \
                         pc = (uint32_t)(l_ | (h_ << 8)); ZWZ = (uint16_t)pc; } while (0)

/* arithmetic: half carry from bit 3 to 4 is bit 4 of a ^ v ^ result; overflow is the sign going wrong */
#define ALU_ADD(v, cy) do { uint32_t a_ = ZA, v_ = (v), r_ = a_ + v_ + (uint32_t)(cy); \
    SETF(z80_sz53[r_ & 0xFF] | ((r_ >> 8) & Z80_FC) | ((a_ ^ v_ ^ r_) & Z80_FH) | (((a_ ^ r_) & (v_ ^ r_) & 0x80) >> 5)); \
    ZA = (uint8_t)r_; } while (0)
#define ALU_SUB(v, cy) do { uint32_t a_ = ZA, v_ = (v), r_ = a_ - v_ - (uint32_t)(cy); \
    SETF(z80_sz53[r_ & 0xFF] | ((r_ >> 8) & Z80_FC) | Z80_FN | ((a_ ^ v_ ^ r_) & Z80_FH) | (((a_ ^ v_) & (a_ ^ r_) & 0x80) >> 5)); \
    ZA = (uint8_t)r_; } while (0)
#define ALU_CP(v) do { uint32_t a_ = ZA, v_ = (v), r_ = a_ - v_; \
    SETF((z80_sz53[r_ & 0xFF] & (Z80_FS | Z80_FZ)) | (v_ & (Z80_F3 | Z80_F5)) | ((r_ >> 8) & Z80_FC) | Z80_FN | \
         ((a_ ^ v_ ^ r_) & Z80_FH) | (((a_ ^ v_) & (a_ ^ r_) & 0x80) >> 5)); } while (0)
#define ALU_AND(v) do { ZA &= (v); SETF(z80_sz53p[ZA] | Z80_FH); } while (0)
#define ALU_XOR(v) do { ZA ^= (v); SETF(z80_sz53p[ZA]); } while (0)
#define ALU_OR(v)  do { ZA |= (v); SETF(z80_sz53p[ZA]); } while (0)
#define INC8(x) do { uint8_t r_ = (uint8_t)((x) + 1); \
    SETF((ZF & Z80_FC) | z80_sz53[r_] | (((x) ^ r_) & Z80_FH) | (r_ == 0x80 ? Z80_FP : 0)); (x) = r_; } while (0)
#define DEC8(x) do { uint8_t r_ = (uint8_t)((x) - 1); \
    SETF((ZF & Z80_FC) | Z80_FN | z80_sz53[r_] | (((x) ^ r_) & Z80_FH) | (r_ == 0x7F ? Z80_FP : 0)); (x) = r_; } while (0)
#define ADD16(d, v) do { uint32_t a_ = (d), v_ = (v), r_ = a_ + v_; ZWZ = (uint16_t)(a_ + 1); \
    SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | ((r_ >> 16) & Z80_FC) | ((r_ >> 8) & (Z80_F3 | Z80_F5)) | \
         (((a_ ^ v_ ^ r_) >> 8) & Z80_FH)); (d) = (uint16_t)r_; } while (0)
#define ADC16(v) do { uint32_t a_ = ZHL, v_ = (v), r_ = a_ + v_ + (ZF & Z80_FC); ZWZ = (uint16_t)(a_ + 1); \
    SETF(((r_ >> 16) & Z80_FC) | ((r_ >> 8) & (Z80_FS | Z80_F3 | Z80_F5)) | ((r_ & 0xFFFF) ? 0 : Z80_FZ) | \
         (((a_ ^ v_ ^ r_) >> 8) & Z80_FH) | (((a_ ^ r_) & (v_ ^ r_) & 0x8000) >> 13)); ZHL = (uint16_t)r_; } while (0)
#define SBC16(v) do { uint32_t a_ = ZHL, v_ = (v), r_ = a_ - v_ - (ZF & Z80_FC); ZWZ = (uint16_t)(a_ + 1); \
    SETF(((r_ >> 16) & Z80_FC) | Z80_FN | ((r_ >> 8) & (Z80_FS | Z80_F3 | Z80_F5)) | ((r_ & 0xFFFF) ? 0 : Z80_FZ) | \
         (((a_ ^ v_ ^ r_) >> 8) & Z80_FH) | (((a_ ^ v_) & (a_ ^ r_) & 0x8000) >> 13)); ZHL = (uint16_t)r_; } while (0)
/* DAA: the correction 0x06 / 0x60 / 0x66 added or taken away; H is the carry or borrow it made at bit 4 */
#define DAA() do { uint32_t a_ = ZA, d_ = 0, c_ = ZF & Z80_FC, r_; \
    if ((ZF & Z80_FH) || (a_ & 0x0F) > 9) d_ = 0x06; \
    if (c_ || a_ > 0x99) { d_ |= 0x60; c_ = Z80_FC; } \
    r_ = (ZF & Z80_FN) ? a_ - d_ : a_ + d_; \
    SETF(z80_sz53p[r_ & 0xFF] | c_ | (ZF & Z80_FN) | ((a_ ^ r_) & Z80_FH)); ZA = (uint8_t)r_; } while (0)

/* the CB group's rotates and shifts by bits 3-5 of the opcode; the bit's number for BIT, RES, SET */
#define CB_ROT(k, v) do { uint8_t c_; switch (k) { \
    case 0: c_ = (uint8_t)((v) >> 7); (v) = (uint8_t)(((v) << 1) | c_); break;                   /* RLC */ \
    case 1: c_ = (uint8_t)((v) & 1); (v) = (uint8_t)(((v) >> 1) | (c_ << 7)); break;             /* RRC */ \
    case 2: c_ = (uint8_t)((v) >> 7); (v) = (uint8_t)(((v) << 1) | (ZF & Z80_FC)); break;        /* RL */ \
    case 3: c_ = (uint8_t)((v) & 1); (v) = (uint8_t)(((v) >> 1) | ((ZF & Z80_FC) << 7)); break;  /* RR */ \
    case 4: c_ = (uint8_t)((v) >> 7); (v) = (uint8_t)((v) << 1); break;                          /* SLA */ \
    case 5: c_ = (uint8_t)((v) & 1); (v) = (uint8_t)(((v) >> 1) | ((v) & 0x80)); break;          /* SRA */ \
    case 6: c_ = (uint8_t)((v) >> 7); (v) = (uint8_t)(((v) << 1) | 1); break;                    /* SLL */ \
    default: c_ = (uint8_t)((v) & 1); (v) = (uint8_t)((v) >> 1); break;                          /* SRL */ \
    } SETF(z80_sz53p[v] | c_); } while (0)
#define CB_BIT(b, v, x) do { uint32_t m_ = (uint32_t)(v) & (1u << (b)); \
    SETF((ZF & Z80_FC) | Z80_FH | ((x) & (Z80_F3 | Z80_F5)) | (m_ ? (m_ & Z80_FS) : (Z80_FZ | Z80_FP))); } while (0)

/* the registers by an opcode's 3-bit number: B C D E H L - A */
#define Z80_R8(k) ((uint8_t *)z + z80_r8off[k])
#ifndef Z80_CORE_R8
#define Z80_CORE_R8
static const uint8_t z80_r8off[8] = {
    (uint8_t)__builtin_offsetof(z80_t, bc.b.h), (uint8_t)__builtin_offsetof(z80_t, bc.b.l),
    (uint8_t)__builtin_offsetof(z80_t, de.b.h), (uint8_t)__builtin_offsetof(z80_t, de.b.l),
    (uint8_t)__builtin_offsetof(z80_t, hl.b.h), (uint8_t)__builtin_offsetof(z80_t, hl.b.l),
    0, (uint8_t)__builtin_offsetof(z80_t, af.b.h)
};
#endif

/* CB: the second fetch, then the operand (a register, or (HL) with its extra T-state) */
#define CB_OP() do { uint8_t o_, v_; uint32_t k_; \
    Z80_CONT_M1(pc); o_ = Z80_RD(pc); PC1; z->r++; k_ = o_ & 7u; \
    if (k_ == 6) { RD8(ZHL, v_); NR(ZHL, 1); } else v_ = *Z80_R8(k_); \
    switch (o_ >> 6) { \
    case 0: CB_ROT((o_ >> 3) & 7u, v_); break; \
    case 1: CB_BIT((o_ >> 3) & 7u, v_, k_ == 6 ? z->wz.b.h : v_); goto cb_end; \
    case 2: v_ = (uint8_t)(v_ & ~(1u << ((o_ >> 3) & 7u))); break; \
    default: v_ = (uint8_t)(v_ | (1u << ((o_ >> 3) & 7u))); break; \
    } \
    if (k_ == 6) WR8(ZHL, v_); else *Z80_R8(k_) = v_; \
    cb_end: ; } while (0)

/* DD CB d op / FD CB d op: d and op are plain reads; the result also goes into the register op names (not (HL)) */
#define XYCB_OP() do { uint8_t d_, o_, v_; uint32_t xa_, k_; \
    RD8(pc, d_); PC1; RD8(pc, o_); NR(pc, 2); PC1; \
    xa_ = (uint16_t)(XW + (int8_t)d_); ZWZ = (uint16_t)xa_; k_ = o_ & 7u; \
    RD8(xa_, v_); NR(xa_, 1); \
    switch (o_ >> 6) { \
    case 0: CB_ROT((o_ >> 3) & 7u, v_); break; \
    case 1: CB_BIT((o_ >> 3) & 7u, v_, xa_ >> 8); goto xycb_end; \
    case 2: v_ = (uint8_t)(v_ & ~(1u << ((o_ >> 3) & 7u))); break; \
    default: v_ = (uint8_t)(v_ | (1u << ((o_ >> 3) & 7u))); break; \
    } \
    WR8(xa_, v_); if (k_ != 6) *Z80_R8(k_) = v_; \
    xycb_end: ; } while (0)

/* the block instructions: d the step (+1, -1), rep the repeating form; flags as the NMOS Z80 leaves them */
#define BLK_LD(d, rep) do { uint8_t v_, n_; uint32_t de_; \
    RD8(ZHL, v_); ZBC--; de_ = ZDE; WR8(de_, v_); NW(de_, 2); \
    ZDE = (uint16_t)(ZDE + (d)); ZHL = (uint16_t)(ZHL + (d)); n_ = (uint8_t)(v_ + ZA); \
    SETF((ZF & (Z80_FS | Z80_FZ | Z80_FC)) | (ZBC ? Z80_FP : 0) | (n_ & Z80_F3) | ((n_ << 4) & Z80_F5)); \
    if ((rep) && ZBC) { NW(de_, 5); pc = (pc - 2) & 0xFFFFu; ZWZ = (uint16_t)(pc + 1); } } while (0)
#define BLK_CP(d, rep) do { uint8_t v_, h_, n_; uint32_t hl_, r_; \
    hl_ = ZHL; RD8(hl_, v_); NR(hl_, 5); r_ = (uint32_t)ZA - v_; h_ = (uint8_t)((ZA ^ v_ ^ r_) & Z80_FH); \
    n_ = (uint8_t)(r_ - (h_ >> 4)); ZHL = (uint16_t)(ZHL + (d)); ZBC--; ZWZ = (uint16_t)(ZWZ + (d)); \
    SETF((ZF & Z80_FC) | Z80_FN | h_ | (z80_sz53[r_ & 0xFF] & (Z80_FS | Z80_FZ)) | (ZBC ? Z80_FP : 0) | \
         (n_ & Z80_F3) | ((n_ << 4) & Z80_F5)); \
    if ((rep) && ZBC && !(ZF & Z80_FZ)) { NR(hl_, 5); pc = (pc - 2) & 0xFFFFu; ZWZ = (uint16_t)(pc + 1); } } while (0)
#define BLK_IO_FLAGS(v, k) SETF(z80_sz53[ZB] | (((v) & 0x80) >> 6) | ((k) > 0xFF ? (Z80_FH | Z80_FC) : 0) | \
    (z80_sz53p[((k) & 7) ^ ZB] & Z80_FP))
#define BLK_IN(d, rep) do { uint8_t v_; uint32_t hl_, k_; \
    NR(ZIR, 1); v_ = Z80_IN(ZBC); ZWZ = (uint16_t)(ZBC + (d)); ZB--; hl_ = ZHL; WR8(hl_, v_); ZHL = (uint16_t)(ZHL + (d)); \
    k_ = (uint32_t)v_ + (uint8_t)(ZC + (d)); BLK_IO_FLAGS(v_, k_); \
    if ((rep) && ZB) { NW(hl_, 5); pc = (pc - 2) & 0xFFFFu; } } while (0)
#define BLK_OUT(d, rep) do { uint8_t v_; uint32_t k_; \
    NR(ZIR, 1); RD8(ZHL, v_); ZB--; ZWZ = (uint16_t)(ZBC + (d)); Z80_OUT(ZBC, v_); ZHL = (uint16_t)(ZHL + (d)); \
    k_ = (uint32_t)v_ + ZL; BLK_IO_FLAGS(v_, k_); \
    if ((rep) && ZB) { NR(ZBC, 5); pc = (pc - 2) & 0xFFFFu; } } while (0)

#ifndef Z80_EXEC_NAME
#define Z80_EXEC_NAME z80_exec
#endif
#ifndef Z80_EXEC_ATTR
#define Z80_EXEC_ATTR
#endif
static Z80_EXEC_ATTR void Z80_EXEC_NAME(z80_t *z, int32_t t_end)
{
    int32_t t = z->t;
    uint32_t pc = z->pc;
    uint8_t q = z->q, qp, op;
    z80_pair_t *xy;

    while (t < t_end) {
        if (z->nmi) {                                   /* NMI: 11 T-states, to 0x0066 */
            z->nmi = 0;
            if (z->halted) { z->halted = 0; PC1; }
            z->iff1 = 0; z->r++; t += 5;
            PUSH16(pc); pc = 0x66; ZWZ = 0x66; q = 0; z->ldair = 0;
            continue;
        }
        if (z->iff1 && !z->ei && (z->irq || (uint32_t)(t - z->int_t) < (uint32_t)z->int_len)) {
            /* INT: an acknowledge of 7 T-states, the return address pushed, then 0x0038 (IM 0 with an RST on the
               bus, IM 1) or the address read at I * 256 + the bus (IM 2): 13 or 19 T-states; a device's INT (irq)
               puts its own byte on the bus */
            uint32_t bus = z->bus;
            if (z->halted) { z->halted = 0; PC1; }
            if (z->ldair && z->type == Z80_NMOS) ZF &= (uint8_t)~Z80_FP;
            if (z->irq) { bus = z->irq_bus; Z80_HOOK_IACK(); }
            z->iff1 = z->iff2 = 0; z->r++; t += 7;
            PUSH16(pc);
            if (z->im == 2) {
                uint32_t v = ((uint32_t)z->i << 8) | bus; uint8_t l, h;
                RD8(v, l); RD8((v + 1) & 0xFFFF, h); pc = (uint32_t)(l | (h << 8));
            } else
                pc = (z->im == 0 && (bus & 0xC7) == 0xC7) ? (uint32_t)(bus & 0x38) : 0x38;
            ZWZ = (uint16_t)pc; q = 0; z->ldair = 0;
            continue;
        }
        z->ei = 0; z->ldair = 0;
        qp = q; q = 0;
        Z80_HOOK_M1();
        Z80_CONT_M1(pc); op = Z80_RD(pc); PC1; z->r++;
    dispatch:
        switch (op) {
    case 0x00:  break;   /* NOP */
    case 0x01: IMM16(ZBC); break;   /* LD BC,nn */
    case 0x03: NR(ZIR, 2); ZBC++; break;   /* INC BC */
    case 0x09: NR(ZIR, 7); ADD16(ZHL, ZBC); break;   /* ADD HL,BC */
    case 0x0B: NR(ZIR, 2); ZBC--; break;   /* DEC BC */
    case 0x11: IMM16(ZDE); break;   /* LD DE,nn */
    case 0x13: NR(ZIR, 2); ZDE++; break;   /* INC DE */
    case 0x19: NR(ZIR, 7); ADD16(ZHL, ZDE); break;   /* ADD HL,DE */
    case 0x1B: NR(ZIR, 2); ZDE--; break;   /* DEC DE */
    case 0x21: IMM16(ZHL); break;   /* LD HL,nn */
    case 0x23: NR(ZIR, 2); ZHL++; break;   /* INC HL */
    case 0x29: NR(ZIR, 7); ADD16(ZHL, ZHL); break;   /* ADD HL,HL */
    case 0x2B: NR(ZIR, 2); ZHL--; break;   /* DEC HL */
    case 0x31: IMM16(ZSP); break;   /* LD SP,nn */
    case 0x33: NR(ZIR, 2); ZSP++; break;   /* INC SP */
    case 0x39: NR(ZIR, 7); ADD16(ZHL, ZSP); break;   /* ADD HL,SP */
    case 0x3B: NR(ZIR, 2); ZSP--; break;   /* DEC SP */
    case 0x02: WR8(ZBC, ZA); ZWZ = (uint16_t)((ZA << 8) | ((ZBC + 1) & 0xFF)); break;   /* LD (BC),A */
    case 0x12: WR8(ZDE, ZA); ZWZ = (uint16_t)((ZA << 8) | ((ZDE + 1) & 0xFF)); break;   /* LD (DE),A */
    case 0x0A: ZWZ = (uint16_t)(ZBC + 1); RD8(ZBC, ZA); break;   /* LD A,(BC) */
    case 0x1A: ZWZ = (uint16_t)(ZDE + 1); RD8(ZDE, ZA); break;   /* LD A,(DE) */
    case 0x04: INC8(ZB); break;   /* INC B */
    case 0x05: DEC8(ZB); break;   /* DEC B */
    case 0x06: IMM8(ZB); break;   /* LD B,n */
    case 0x0C: INC8(ZC); break;   /* INC C */
    case 0x0D: DEC8(ZC); break;   /* DEC C */
    case 0x0E: IMM8(ZC); break;   /* LD C,n */
    case 0x14: INC8(ZD); break;   /* INC D */
    case 0x15: DEC8(ZD); break;   /* DEC D */
    case 0x16: IMM8(ZD); break;   /* LD D,n */
    case 0x1C: INC8(ZE); break;   /* INC E */
    case 0x1D: DEC8(ZE); break;   /* DEC E */
    case 0x1E: IMM8(ZE); break;   /* LD E,n */
    case 0x24: INC8(ZH); break;   /* INC H */
    case 0x25: DEC8(ZH); break;   /* DEC H */
    case 0x26: IMM8(ZH); break;   /* LD H,n */
    case 0x2C: INC8(ZL); break;   /* INC L */
    case 0x2D: DEC8(ZL); break;   /* DEC L */
    case 0x2E: IMM8(ZL); break;   /* LD L,n */
    case 0x34: { uint8_t v; RD8(ZHL, v); NR(ZHL, 1); INC8(v); WR8(ZHL, v); } break;   /* INC (HL) */
    case 0x35: { uint8_t v; RD8(ZHL, v); NR(ZHL, 1); DEC8(v); WR8(ZHL, v); } break;   /* DEC (HL) */
    case 0x36: { uint8_t v; IMM8(v); WR8(ZHL, v); } break;   /* LD (HL),n */
    case 0x3C: INC8(ZA); break;   /* INC A */
    case 0x3D: DEC8(ZA); break;   /* DEC A */
    case 0x3E: IMM8(ZA); break;   /* LD A,n */
    case 0x07: ZA = (uint8_t)((ZA << 1) | (ZA >> 7)); SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | (ZA & (Z80_FC | Z80_F3 | Z80_F5))); break;   /* RLCA */
    case 0x0F: { uint8_t c = ZA & 1; ZA = (uint8_t)((ZA >> 1) | (c << 7)); SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | c | (ZA & (Z80_F3 | Z80_F5))); } break;   /* RRCA */
    case 0x17: { uint8_t c = ZA >> 7; ZA = (uint8_t)((ZA << 1) | (ZF & Z80_FC)); SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | c | (ZA & (Z80_F3 | Z80_F5))); } break;   /* RLA */
    case 0x1F: { uint8_t c = ZA & 1; ZA = (uint8_t)((ZA >> 1) | (ZF << 7)); SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | c | (ZA & (Z80_F3 | Z80_F5))); } break;   /* RRA */
    case 0x08: { uint16_t w = z->af.w; z->af.w = z->af2.w; z->af2.w = w; } break;   /* EX AF,AF' */
    case 0x10: NR(ZIR, 1); ZB--; if (ZB) JR_TAKEN(); else JR_SKIP(); break;   /* DJNZ e */
    case 0x18: JR_TAKEN(); break;   /* JR e */
    case 0x20: if (!(ZF & Z80_FZ)) JR_TAKEN(); else JR_SKIP(); break;   /* JR NZ,e */
    case 0x28: if ((ZF & Z80_FZ)) JR_TAKEN(); else JR_SKIP(); break;   /* JR Z,e */
    case 0x30: if (!(ZF & Z80_FC)) JR_TAKEN(); else JR_SKIP(); break;   /* JR NC,e */
    case 0x38: if ((ZF & Z80_FC)) JR_TAKEN(); else JR_SKIP(); break;   /* JR C,e */
    case 0x22: { uint32_t nn; IMM16(nn); WR8(nn, ZL); WR8((nn + 1) & 0xFFFF, ZH); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),HL */
    case 0x2A: { uint32_t nn; IMM16(nn); RD8(nn, ZL); RD8((nn + 1) & 0xFFFF, ZH); ZWZ = (uint16_t)(nn + 1); } break;   /* LD HL,(nn) */
    case 0x32: { uint32_t nn; IMM16(nn); WR8(nn, ZA); ZWZ = (uint16_t)((ZA << 8) | ((nn + 1) & 0xFF)); } break;   /* LD (nn),A */
    case 0x3A: { uint32_t nn; IMM16(nn); RD8(nn, ZA); ZWZ = (uint16_t)(nn + 1); } break;   /* LD A,(nn) */
    case 0x27: DAA(); break;   /* DAA */
    case 0x2F: ZA = (uint8_t)~ZA; SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP | Z80_FC)) | Z80_FH | Z80_FN | (ZA & (Z80_F3 | Z80_F5))); break;   /* CPL */
    case 0x37: SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | Z80_FC | (((qp ^ ZF) | ZA) & (Z80_F3 | Z80_F5))); break;   /* SCF */
    case 0x3F: SETF((ZF & (Z80_FS | Z80_FZ | Z80_FP)) | ((ZF & Z80_FC) ? Z80_FH : Z80_FC) | (((qp ^ ZF) | ZA) & (Z80_F3 | Z80_F5))); break;   /* CCF */
    case 0x40:  break;   /* LD B,B */
    case 0x41: ZB = ZC; break;   /* LD B,C */
    case 0x42: ZB = ZD; break;   /* LD B,D */
    case 0x43: ZB = ZE; break;   /* LD B,E */
    case 0x44: ZB = ZH; break;   /* LD B,H */
    case 0x45: ZB = ZL; break;   /* LD B,L */
    case 0x46: RD8(ZHL, ZB); break;   /* LD B,(HL) */
    case 0x47: ZB = ZA; break;   /* LD B,A */
    case 0x48: ZC = ZB; break;   /* LD C,B */
    case 0x49:  break;   /* LD C,C */
    case 0x4A: ZC = ZD; break;   /* LD C,D */
    case 0x4B: ZC = ZE; break;   /* LD C,E */
    case 0x4C: ZC = ZH; break;   /* LD C,H */
    case 0x4D: ZC = ZL; break;   /* LD C,L */
    case 0x4E: RD8(ZHL, ZC); break;   /* LD C,(HL) */
    case 0x4F: ZC = ZA; break;   /* LD C,A */
    case 0x50: ZD = ZB; break;   /* LD D,B */
    case 0x51: ZD = ZC; break;   /* LD D,C */
    case 0x52:  break;   /* LD D,D */
    case 0x53: ZD = ZE; break;   /* LD D,E */
    case 0x54: ZD = ZH; break;   /* LD D,H */
    case 0x55: ZD = ZL; break;   /* LD D,L */
    case 0x56: RD8(ZHL, ZD); break;   /* LD D,(HL) */
    case 0x57: ZD = ZA; break;   /* LD D,A */
    case 0x58: ZE = ZB; break;   /* LD E,B */
    case 0x59: ZE = ZC; break;   /* LD E,C */
    case 0x5A: ZE = ZD; break;   /* LD E,D */
    case 0x5B:  break;   /* LD E,E */
    case 0x5C: ZE = ZH; break;   /* LD E,H */
    case 0x5D: ZE = ZL; break;   /* LD E,L */
    case 0x5E: RD8(ZHL, ZE); break;   /* LD E,(HL) */
    case 0x5F: ZE = ZA; break;   /* LD E,A */
    case 0x60: ZH = ZB; break;   /* LD H,B */
    case 0x61: ZH = ZC; break;   /* LD H,C */
    case 0x62: ZH = ZD; break;   /* LD H,D */
    case 0x63: ZH = ZE; break;   /* LD H,E */
    case 0x64:  break;   /* LD H,H */
    case 0x65: ZH = ZL; break;   /* LD H,L */
    case 0x66: RD8(ZHL, ZH); break;   /* LD H,(HL) */
    case 0x67: ZH = ZA; break;   /* LD H,A */
    case 0x68: ZL = ZB; break;   /* LD L,B */
    case 0x69: ZL = ZC; break;   /* LD L,C */
    case 0x6A: ZL = ZD; break;   /* LD L,D */
    case 0x6B: ZL = ZE; break;   /* LD L,E */
    case 0x6C: ZL = ZH; break;   /* LD L,H */
    case 0x6D:  break;   /* LD L,L */
    case 0x6E: RD8(ZHL, ZL); break;   /* LD L,(HL) */
    case 0x6F: ZL = ZA; break;   /* LD L,A */
    case 0x70: WR8(ZHL, ZB); break;   /* LD (HL),B */
    case 0x71: WR8(ZHL, ZC); break;   /* LD (HL),C */
    case 0x72: WR8(ZHL, ZD); break;   /* LD (HL),D */
    case 0x73: WR8(ZHL, ZE); break;   /* LD (HL),E */
    case 0x74: WR8(ZHL, ZH); break;   /* LD (HL),H */
    case 0x75: WR8(ZHL, ZL); break;   /* LD (HL),L */
    case 0x76: z->halted = 1; pc = (pc - 1) & 0xFFFF; break;   /* HALT: its fetch again until an interrupt */
    case 0x77: WR8(ZHL, ZA); break;   /* LD (HL),A */
    case 0x78: ZA = ZB; break;   /* LD A,B */
    case 0x79: ZA = ZC; break;   /* LD A,C */
    case 0x7A: ZA = ZD; break;   /* LD A,D */
    case 0x7B: ZA = ZE; break;   /* LD A,E */
    case 0x7C: ZA = ZH; break;   /* LD A,H */
    case 0x7D: ZA = ZL; break;   /* LD A,L */
    case 0x7E: RD8(ZHL, ZA); break;   /* LD A,(HL) */
    case 0x7F:  break;   /* LD A,A */
    case 0x80: ALU_ADD(ZB, 0); break;   /* ADD A,B */
    case 0x81: ALU_ADD(ZC, 0); break;   /* ADD A,C */
    case 0x82: ALU_ADD(ZD, 0); break;   /* ADD A,D */
    case 0x83: ALU_ADD(ZE, 0); break;   /* ADD A,E */
    case 0x84: ALU_ADD(ZH, 0); break;   /* ADD A,H */
    case 0x85: ALU_ADD(ZL, 0); break;   /* ADD A,L */
    case 0x86: { uint8_t v; RD8(ZHL, v); ALU_ADD(v, 0); } break;   /* ADD A,(HL) */
    case 0x87: ALU_ADD(ZA, 0); break;   /* ADD A,A */
    case 0x88: ALU_ADD(ZB, ZF & Z80_FC); break;   /* ADC A,B */
    case 0x89: ALU_ADD(ZC, ZF & Z80_FC); break;   /* ADC A,C */
    case 0x8A: ALU_ADD(ZD, ZF & Z80_FC); break;   /* ADC A,D */
    case 0x8B: ALU_ADD(ZE, ZF & Z80_FC); break;   /* ADC A,E */
    case 0x8C: ALU_ADD(ZH, ZF & Z80_FC); break;   /* ADC A,H */
    case 0x8D: ALU_ADD(ZL, ZF & Z80_FC); break;   /* ADC A,L */
    case 0x8E: { uint8_t v; RD8(ZHL, v); ALU_ADD(v, ZF & Z80_FC); } break;   /* ADC A,(HL) */
    case 0x8F: ALU_ADD(ZA, ZF & Z80_FC); break;   /* ADC A,A */
    case 0x90: ALU_SUB(ZB, 0); break;   /* SUB B */
    case 0x91: ALU_SUB(ZC, 0); break;   /* SUB C */
    case 0x92: ALU_SUB(ZD, 0); break;   /* SUB D */
    case 0x93: ALU_SUB(ZE, 0); break;   /* SUB E */
    case 0x94: ALU_SUB(ZH, 0); break;   /* SUB H */
    case 0x95: ALU_SUB(ZL, 0); break;   /* SUB L */
    case 0x96: { uint8_t v; RD8(ZHL, v); ALU_SUB(v, 0); } break;   /* SUB (HL) */
    case 0x97: ALU_SUB(ZA, 0); break;   /* SUB A */
    case 0x98: ALU_SUB(ZB, ZF & Z80_FC); break;   /* SBC A,B */
    case 0x99: ALU_SUB(ZC, ZF & Z80_FC); break;   /* SBC A,C */
    case 0x9A: ALU_SUB(ZD, ZF & Z80_FC); break;   /* SBC A,D */
    case 0x9B: ALU_SUB(ZE, ZF & Z80_FC); break;   /* SBC A,E */
    case 0x9C: ALU_SUB(ZH, ZF & Z80_FC); break;   /* SBC A,H */
    case 0x9D: ALU_SUB(ZL, ZF & Z80_FC); break;   /* SBC A,L */
    case 0x9E: { uint8_t v; RD8(ZHL, v); ALU_SUB(v, ZF & Z80_FC); } break;   /* SBC A,(HL) */
    case 0x9F: ALU_SUB(ZA, ZF & Z80_FC); break;   /* SBC A,A */
    case 0xA0: ALU_AND(ZB); break;   /* AND B */
    case 0xA1: ALU_AND(ZC); break;   /* AND C */
    case 0xA2: ALU_AND(ZD); break;   /* AND D */
    case 0xA3: ALU_AND(ZE); break;   /* AND E */
    case 0xA4: ALU_AND(ZH); break;   /* AND H */
    case 0xA5: ALU_AND(ZL); break;   /* AND L */
    case 0xA6: { uint8_t v; RD8(ZHL, v); ALU_AND(v); } break;   /* AND (HL) */
    case 0xA7: ALU_AND(ZA); break;   /* AND A */
    case 0xA8: ALU_XOR(ZB); break;   /* XOR B */
    case 0xA9: ALU_XOR(ZC); break;   /* XOR C */
    case 0xAA: ALU_XOR(ZD); break;   /* XOR D */
    case 0xAB: ALU_XOR(ZE); break;   /* XOR E */
    case 0xAC: ALU_XOR(ZH); break;   /* XOR H */
    case 0xAD: ALU_XOR(ZL); break;   /* XOR L */
    case 0xAE: { uint8_t v; RD8(ZHL, v); ALU_XOR(v); } break;   /* XOR (HL) */
    case 0xAF: ALU_XOR(ZA); break;   /* XOR A */
    case 0xB0: ALU_OR(ZB); break;   /* OR B */
    case 0xB1: ALU_OR(ZC); break;   /* OR C */
    case 0xB2: ALU_OR(ZD); break;   /* OR D */
    case 0xB3: ALU_OR(ZE); break;   /* OR E */
    case 0xB4: ALU_OR(ZH); break;   /* OR H */
    case 0xB5: ALU_OR(ZL); break;   /* OR L */
    case 0xB6: { uint8_t v; RD8(ZHL, v); ALU_OR(v); } break;   /* OR (HL) */
    case 0xB7: ALU_OR(ZA); break;   /* OR A */
    case 0xB8: ALU_CP(ZB); break;   /* CP B */
    case 0xB9: ALU_CP(ZC); break;   /* CP C */
    case 0xBA: ALU_CP(ZD); break;   /* CP D */
    case 0xBB: ALU_CP(ZE); break;   /* CP E */
    case 0xBC: ALU_CP(ZH); break;   /* CP H */
    case 0xBD: ALU_CP(ZL); break;   /* CP L */
    case 0xBE: { uint8_t v; RD8(ZHL, v); ALU_CP(v); } break;   /* CP (HL) */
    case 0xBF: ALU_CP(ZA); break;   /* CP A */
    case 0xC0: NR(ZIR, 1); if (!(ZF & Z80_FZ)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET NZ */
    case 0xC2: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if (!(ZF & Z80_FZ)) pc = nn; } break;   /* JP NZ,nn */
    case 0xC4: if (!(ZF & Z80_FZ)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL NZ,nn */
    case 0xC6: { uint8_t v; IMM8(v); ALU_ADD(v, 0); } break;   /* ADD A,n */
    case 0xC7: NR(ZIR, 1); PUSH16(pc); pc = 0x00; ZWZ = (uint16_t)pc; break;   /* RST 0x00 */
    case 0xC8: NR(ZIR, 1); if ((ZF & Z80_FZ)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET Z */
    case 0xCA: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if ((ZF & Z80_FZ)) pc = nn; } break;   /* JP Z,nn */
    case 0xCC: if ((ZF & Z80_FZ)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL Z,nn */
    case 0xCE: { uint8_t v; IMM8(v); ALU_ADD(v, ZF & Z80_FC); } break;   /* ADC A,n */
    case 0xCF: NR(ZIR, 1); PUSH16(pc); pc = 0x08; ZWZ = (uint16_t)pc; break;   /* RST 0x08 */
    case 0xD0: NR(ZIR, 1); if (!(ZF & Z80_FC)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET NC */
    case 0xD2: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if (!(ZF & Z80_FC)) pc = nn; } break;   /* JP NC,nn */
    case 0xD4: if (!(ZF & Z80_FC)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL NC,nn */
    case 0xD6: { uint8_t v; IMM8(v); ALU_SUB(v, 0); } break;   /* SUB n */
    case 0xD7: NR(ZIR, 1); PUSH16(pc); pc = 0x10; ZWZ = (uint16_t)pc; break;   /* RST 0x10 */
    case 0xD8: NR(ZIR, 1); if ((ZF & Z80_FC)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET C */
    case 0xDA: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if ((ZF & Z80_FC)) pc = nn; } break;   /* JP C,nn */
    case 0xDC: if ((ZF & Z80_FC)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL C,nn */
    case 0xDE: { uint8_t v; IMM8(v); ALU_SUB(v, ZF & Z80_FC); } break;   /* SBC A,n */
    case 0xDF: NR(ZIR, 1); PUSH16(pc); pc = 0x18; ZWZ = (uint16_t)pc; break;   /* RST 0x18 */
    case 0xE0: NR(ZIR, 1); if (!(ZF & Z80_FP)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET PO */
    case 0xE2: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if (!(ZF & Z80_FP)) pc = nn; } break;   /* JP PO,nn */
    case 0xE4: if (!(ZF & Z80_FP)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL PO,nn */
    case 0xE6: { uint8_t v; IMM8(v); ALU_AND(v); } break;   /* AND n */
    case 0xE7: NR(ZIR, 1); PUSH16(pc); pc = 0x20; ZWZ = (uint16_t)pc; break;   /* RST 0x20 */
    case 0xE8: NR(ZIR, 1); if ((ZF & Z80_FP)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET PE */
    case 0xEA: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if ((ZF & Z80_FP)) pc = nn; } break;   /* JP PE,nn */
    case 0xEC: if ((ZF & Z80_FP)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL PE,nn */
    case 0xEE: { uint8_t v; IMM8(v); ALU_XOR(v); } break;   /* XOR n */
    case 0xEF: NR(ZIR, 1); PUSH16(pc); pc = 0x28; ZWZ = (uint16_t)pc; break;   /* RST 0x28 */
    case 0xF0: NR(ZIR, 1); if (!(ZF & Z80_FS)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET P */
    case 0xF2: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if (!(ZF & Z80_FS)) pc = nn; } break;   /* JP P,nn */
    case 0xF4: if (!(ZF & Z80_FS)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL P,nn */
    case 0xF6: { uint8_t v; IMM8(v); ALU_OR(v); } break;   /* OR n */
    case 0xF7: NR(ZIR, 1); PUSH16(pc); pc = 0x30; ZWZ = (uint16_t)pc; break;   /* RST 0x30 */
    case 0xF8: NR(ZIR, 1); if ((ZF & Z80_FS)) { POP16(pc); ZWZ = (uint16_t)pc; } break;   /* RET M */
    case 0xFA: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; if ((ZF & Z80_FS)) pc = nn; } break;   /* JP M,nn */
    case 0xFC: if ((ZF & Z80_FS)) CALL_TAKEN(); else { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; } break;   /* CALL M,nn */
    case 0xFE: { uint8_t v; IMM8(v); ALU_CP(v); } break;   /* CP n */
    case 0xFF: NR(ZIR, 1); PUSH16(pc); pc = 0x38; ZWZ = (uint16_t)pc; break;   /* RST 0x38 */
    case 0xC1: POP16(ZBC); break;   /* POP BC */
    case 0xC5: NR(ZIR, 1); PUSH16(ZBC); break;   /* PUSH BC */
    case 0xD1: POP16(ZDE); break;   /* POP DE */
    case 0xD5: NR(ZIR, 1); PUSH16(ZDE); break;   /* PUSH DE */
    case 0xE1: POP16(ZHL); break;   /* POP HL */
    case 0xE5: NR(ZIR, 1); PUSH16(ZHL); break;   /* PUSH HL */
    case 0xF1: POP16(z->af.w); break;   /* POP AF */
    case 0xF5: NR(ZIR, 1); PUSH16(z->af.w); break;   /* PUSH AF */
    case 0xC3: { uint32_t nn; IMM16(nn); ZWZ = (uint16_t)nn; pc = nn; } break;   /* JP nn */
    case 0xC9: POP16(pc); ZWZ = (uint16_t)pc; break;   /* RET */
    case 0xCD: CALL_TAKEN(); break;   /* CALL nn */
    case 0xD3: { uint8_t n; IMM8(n); Z80_OUT(((uint32_t)ZA << 8) | n, ZA); ZWZ = (uint16_t)((ZA << 8) | ((n + 1) & 0xFF)); } break;   /* OUT (n),A */
    case 0xDB: { uint8_t n; uint32_t p; IMM8(n); p = ((uint32_t)ZA << 8) | n; ZWZ = (uint16_t)(p + 1); ZA = Z80_IN(p); } break;   /* IN A,(n) */
    case 0xD9: { uint16_t w; w = ZBC; ZBC = z->bc2.w; z->bc2.w = w; w = ZDE; ZDE = z->de2.w; z->de2.w = w; w = ZHL; ZHL = z->hl2.w; z->hl2.w = w; } break;   /* EXX */
    case 0xE3: { uint8_t l, h; RD8(ZSP, l); RD8((ZSP + 1) & 0xFFFF, h); NR((ZSP + 1) & 0xFFFF, 1); WR8((ZSP + 1) & 0xFFFF, ZH); WR8(ZSP, ZL); NW(ZSP, 2); ZHL = (uint16_t)(l | (h << 8)); ZWZ = ZHL; } break;   /* EX (SP),HL */
    case 0xE9: pc = ZHL; break;   /* JP (HL) */
    case 0xEB: { uint16_t w = ZDE; ZDE = ZHL; ZHL = w; } break;   /* EX DE,HL */
    case 0xF3: z->iff1 = z->iff2 = 0; break;   /* DI */
    case 0xF9: NR(ZIR, 2); ZSP = ZHL; break;   /* LD SP,HL */
    case 0xFB: z->iff1 = z->iff2 = 1; z->ei = 1; break;   /* EI: no interrupt before the next instruction */
    case 0xCB: CB_OP(); break;
    case 0xED: {   /* ED: the second fetch, then the instruction; the opcodes not listed are 8 T-state NOPs */
        uint8_t e;
        Z80_CONT_M1(pc); e = Z80_RD(pc); PC1; z->r++;
        switch (e) {
        case 0x40: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZB = v; } break;   /* IN B,(C) */
        case 0x41: Z80_OUT(ZBC, ZB); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),B */
        case 0x44: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x45: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x46: z->im = 0; break;   /* IM 0 */
        case 0x48: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZC = v; } break;   /* IN C,(C) */
        case 0x49: Z80_OUT(ZBC, ZC); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),C */
        case 0x4C: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x4D: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; Z80_HOOK_RETI(); break;   /* RETI */
        case 0x4E: z->im = 0; break;   /* IM 0 */
        case 0x50: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZD = v; } break;   /* IN D,(C) */
        case 0x51: Z80_OUT(ZBC, ZD); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),D */
        case 0x54: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x55: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x56: z->im = 1; break;   /* IM 1 */
        case 0x58: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZE = v; } break;   /* IN E,(C) */
        case 0x59: Z80_OUT(ZBC, ZE); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),E */
        case 0x5C: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x5D: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x5E: z->im = 2; break;   /* IM 2 */
        case 0x60: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZH = v; } break;   /* IN H,(C) */
        case 0x61: Z80_OUT(ZBC, ZH); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),H */
        case 0x64: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x65: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x66: z->im = 0; break;   /* IM 0 */
        case 0x68: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZL = v; } break;   /* IN L,(C) */
        case 0x69: Z80_OUT(ZBC, ZL); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),L */
        case 0x6C: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x6D: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x6E: z->im = 0; break;   /* IM 0 */
        case 0x70: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); } break;   /* IN F,(C): the flags only */
        case 0x71: Z80_OUT(ZBC, z->type == Z80_CMOS ? 0xFF : 0x00); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),0: 0xFF on a CMOS Z80 */
        case 0x74: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x75: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x76: z->im = 1; break;   /* IM 1 */
        case 0x78: { uint8_t v; ZWZ = (uint16_t)(ZBC + 1); v = Z80_IN(ZBC); SETF((ZF & Z80_FC) | z80_sz53p[v]); ZA = v; } break;   /* IN A,(C) */
        case 0x79: Z80_OUT(ZBC, ZA); ZWZ = (uint16_t)(ZBC + 1); break;   /* OUT (C),A */
        case 0x7C: { uint8_t v = ZA; ZA = 0; ALU_SUB(v, 0); } break;   /* NEG */
        case 0x7D: z->iff1 = z->iff2; POP16(pc); ZWZ = (uint16_t)pc; break;   /* RETN */
        case 0x7E: z->im = 2; break;   /* IM 2 */
        case 0x42: NR(ZIR, 7); SBC16(ZBC); break;   /* SBC HL,BC */
        case 0x4A: NR(ZIR, 7); ADC16(ZBC); break;   /* ADC HL,BC */
        case 0x43: { uint32_t nn; IMM16(nn); WR8(nn, z->bc.b.l); WR8((nn + 1) & 0xFFFF, z->bc.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),BC */
        case 0x4B: { uint32_t nn; IMM16(nn); RD8(nn, z->bc.b.l); RD8((nn + 1) & 0xFFFF, z->bc.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD BC,(nn) */
        case 0x52: NR(ZIR, 7); SBC16(ZDE); break;   /* SBC HL,DE */
        case 0x5A: NR(ZIR, 7); ADC16(ZDE); break;   /* ADC HL,DE */
        case 0x53: { uint32_t nn; IMM16(nn); WR8(nn, z->de.b.l); WR8((nn + 1) & 0xFFFF, z->de.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),DE */
        case 0x5B: { uint32_t nn; IMM16(nn); RD8(nn, z->de.b.l); RD8((nn + 1) & 0xFFFF, z->de.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD DE,(nn) */
        case 0x62: NR(ZIR, 7); SBC16(ZHL); break;   /* SBC HL,HL */
        case 0x6A: NR(ZIR, 7); ADC16(ZHL); break;   /* ADC HL,HL */
        case 0x63: { uint32_t nn; IMM16(nn); WR8(nn, z->hl.b.l); WR8((nn + 1) & 0xFFFF, z->hl.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),HL */
        case 0x6B: { uint32_t nn; IMM16(nn); RD8(nn, z->hl.b.l); RD8((nn + 1) & 0xFFFF, z->hl.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD HL,(nn) */
        case 0x72: NR(ZIR, 7); SBC16(ZSP); break;   /* SBC HL,SP */
        case 0x7A: NR(ZIR, 7); ADC16(ZSP); break;   /* ADC HL,SP */
        case 0x73: { uint32_t nn; IMM16(nn); WR8(nn, z->sp.b.l); WR8((nn + 1) & 0xFFFF, z->sp.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),SP */
        case 0x7B: { uint32_t nn; IMM16(nn); RD8(nn, z->sp.b.l); RD8((nn + 1) & 0xFFFF, z->sp.b.h); ZWZ = (uint16_t)(nn + 1); } break;   /* LD SP,(nn) */
        case 0x47: NR(ZIR, 1); z->i = ZA; break;   /* LD I,A */
        case 0x4F: NR(ZIR, 1); z->r = ZA; z->r7 = ZA & 0x80; break;   /* LD R,A */
        case 0x57: NR(ZIR, 1); ZA = z->i; SETF((ZF & Z80_FC) | z80_sz53[ZA] | (z->iff2 ? Z80_FP : 0)); z->ldair = 1; break;   /* LD A,I */
        case 0x5F: NR(ZIR, 1); ZA = (uint8_t)((z->r & 0x7F) | z->r7); SETF((ZF & Z80_FC) | z80_sz53[ZA] | (z->iff2 ? Z80_FP : 0)); z->ldair = 1; break;   /* LD A,R */
        case 0x67: { uint8_t v; RD8(ZHL, v); NR(ZHL, 4); WR8(ZHL, (uint8_t)((ZA << 4) | (v >> 4))); ZA = (uint8_t)((ZA & 0xF0) | (v & 0x0F)); SETF((ZF & Z80_FC) | z80_sz53p[ZA]); ZWZ = (uint16_t)(ZHL + 1); } break;   /* RRD */
        case 0x6F: { uint8_t v; RD8(ZHL, v); NR(ZHL, 4); WR8(ZHL, (uint8_t)((v << 4) | (ZA & 0x0F))); ZA = (uint8_t)((ZA & 0xF0) | (v >> 4)); SETF((ZF & Z80_FC) | z80_sz53p[ZA]); ZWZ = (uint16_t)(ZHL + 1); } break;   /* RLD */
        case 0xA0: BLK_LD(1, 0); break;   /* LDI */
        case 0xA8: BLK_LD(-1, 0); break;   /* LDD */
        case 0xB0: BLK_LD(1, 1); break;   /* LDIR */
        case 0xB8: BLK_LD(-1, 1); break;   /* LDDR */
        case 0xA1: BLK_CP(1, 0); break;   /* CPI */
        case 0xA9: BLK_CP(-1, 0); break;   /* CPD */
        case 0xB1: BLK_CP(1, 1); break;   /* CPIR */
        case 0xB9: BLK_CP(-1, 1); break;   /* CPDR */
        case 0xA2: BLK_IN(1, 0); break;   /* INI */
        case 0xAA: BLK_IN(-1, 0); break;   /* IND */
        case 0xB2: BLK_IN(1, 1); break;   /* INIR */
        case 0xBA: BLK_IN(-1, 1); break;   /* INDR */
        case 0xA3: BLK_OUT(1, 0); break;   /* OUTI */
        case 0xAB: BLK_OUT(-1, 0); break;   /* OUTD */
        case 0xB3: BLK_OUT(1, 1); break;   /* OTIR */
        case 0xBB: BLK_OUT(-1, 1); break;   /* OTDR */
        default: Z80_HOOK_ED(e); break;   /* the rest: two fetches and nothing else (8 T-states) */
        }
        } break;
    case 0xDD: xy = &z->ix; goto xy_op;
    case 0xFD: xy = &z->iy; goto xy_op;
        }
        continue;

    xy_op: {                                            /* DD / FD: XY is IX or IY in place of HL, H and L */
        uint8_t o2;
        Z80_CONT_M1(pc); o2 = Z80_RD(pc); PC1; z->r++;
        switch (o2) {
    case 0x09: NR(ZIR, 7); ADD16(XW, ZBC); break;   /* ADD XY,BC */
    case 0x19: NR(ZIR, 7); ADD16(XW, ZDE); break;   /* ADD XY,DE */
    case 0x29: NR(ZIR, 7); ADD16(XW, XW); break;   /* ADD XY,XY */
    case 0x39: NR(ZIR, 7); ADD16(XW, ZSP); break;   /* ADD XY,SP */
    case 0x21: IMM16(XW); break;   /* LD XY,nn */
    case 0x22: { uint32_t nn; IMM16(nn); WR8(nn, XL); WR8((nn + 1) & 0xFFFF, XH); ZWZ = (uint16_t)(nn + 1); } break;   /* LD (nn),XY */
    case 0x2A: { uint32_t nn; IMM16(nn); RD8(nn, XL); RD8((nn + 1) & 0xFFFF, XH); ZWZ = (uint16_t)(nn + 1); } break;   /* LD XY,(nn) */
    case 0x23: NR(ZIR, 2); XW++; break;   /* INC XY */
    case 0x2B: NR(ZIR, 2); XW--; break;   /* DEC XY */
    case 0x24: INC8(XH); break;   /* INC XH */
    case 0x25: DEC8(XH); break;   /* DEC XH */
    case 0x26: IMM8(XH); break;   /* LD XH,n */
    case 0x2C: INC8(XL); break;   /* INC XL */
    case 0x2D: DEC8(XL); break;   /* DEC XL */
    case 0x2E: IMM8(XL); break;   /* LD XL,n */
    case 0x34: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); NR(a, 1); INC8(v); WR8(a, v); } break;   /* INC (XY+d) */
    case 0x35: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); NR(a, 1); DEC8(v); WR8(a, v); } break;   /* DEC (XY+d) */
    case 0x36: { uint8_t d, n; uint32_t a; RD8(pc, d); PC1; RD8(pc, n); NR(pc, 2); PC1; a = (uint16_t)(XW + (int8_t)d); ZWZ = (uint16_t)a; WR8(a, n); } break;   /* LD (XY+d),n */
    case 0x44: ZB = XH; break;   /* LD B,XH */
    case 0x45: ZB = XL; break;   /* LD B,XL */
    case 0x46: { uint32_t a; XADDR(a); RD8(a, ZB); } break;   /* LD B,(XY+d) */
    case 0x4C: ZC = XH; break;   /* LD C,XH */
    case 0x4D: ZC = XL; break;   /* LD C,XL */
    case 0x4E: { uint32_t a; XADDR(a); RD8(a, ZC); } break;   /* LD C,(XY+d) */
    case 0x54: ZD = XH; break;   /* LD D,XH */
    case 0x55: ZD = XL; break;   /* LD D,XL */
    case 0x56: { uint32_t a; XADDR(a); RD8(a, ZD); } break;   /* LD D,(XY+d) */
    case 0x5C: ZE = XH; break;   /* LD E,XH */
    case 0x5D: ZE = XL; break;   /* LD E,XL */
    case 0x5E: { uint32_t a; XADDR(a); RD8(a, ZE); } break;   /* LD E,(XY+d) */
    case 0x60: XH = ZB; break;   /* LD XH,B */
    case 0x61: XH = ZC; break;   /* LD XH,C */
    case 0x62: XH = ZD; break;   /* LD XH,D */
    case 0x63: XH = ZE; break;   /* LD XH,E */
    case 0x64:  break;   /* LD XH,XH */
    case 0x65: XH = XL; break;   /* LD XH,XL */
    case 0x66: { uint32_t a; XADDR(a); RD8(a, ZH); } break;   /* LD H,(XY+d) */
    case 0x67: XH = ZA; break;   /* LD XH,A */
    case 0x68: XL = ZB; break;   /* LD XL,B */
    case 0x69: XL = ZC; break;   /* LD XL,C */
    case 0x6A: XL = ZD; break;   /* LD XL,D */
    case 0x6B: XL = ZE; break;   /* LD XL,E */
    case 0x6C: XL = XH; break;   /* LD XL,XH */
    case 0x6D:  break;   /* LD XL,XL */
    case 0x6E: { uint32_t a; XADDR(a); RD8(a, ZL); } break;   /* LD L,(XY+d) */
    case 0x6F: XL = ZA; break;   /* LD XL,A */
    case 0x70: { uint32_t a; XADDR(a); WR8(a, ZB); } break;   /* LD (XY+d),B */
    case 0x71: { uint32_t a; XADDR(a); WR8(a, ZC); } break;   /* LD (XY+d),C */
    case 0x72: { uint32_t a; XADDR(a); WR8(a, ZD); } break;   /* LD (XY+d),D */
    case 0x73: { uint32_t a; XADDR(a); WR8(a, ZE); } break;   /* LD (XY+d),E */
    case 0x74: { uint32_t a; XADDR(a); WR8(a, ZH); } break;   /* LD (XY+d),H */
    case 0x75: { uint32_t a; XADDR(a); WR8(a, ZL); } break;   /* LD (XY+d),L */
    case 0x77: { uint32_t a; XADDR(a); WR8(a, ZA); } break;   /* LD (XY+d),A */
    case 0x7C: ZA = XH; break;   /* LD A,XH */
    case 0x7D: ZA = XL; break;   /* LD A,XL */
    case 0x7E: { uint32_t a; XADDR(a); RD8(a, ZA); } break;   /* LD A,(XY+d) */
    case 0x84: ALU_ADD(XH, 0); break;   /* ADD A,XH */
    case 0x85: ALU_ADD(XL, 0); break;   /* ADD A,XL */
    case 0x86: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_ADD(v, 0); } break;   /* ADD A,(XY+d) */
    case 0x8C: ALU_ADD(XH, ZF & Z80_FC); break;   /* ADC A,XH */
    case 0x8D: ALU_ADD(XL, ZF & Z80_FC); break;   /* ADC A,XL */
    case 0x8E: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_ADD(v, ZF & Z80_FC); } break;   /* ADC A,(XY+d) */
    case 0x94: ALU_SUB(XH, 0); break;   /* SUB XH */
    case 0x95: ALU_SUB(XL, 0); break;   /* SUB XL */
    case 0x96: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_SUB(v, 0); } break;   /* SUB (XY+d) */
    case 0x9C: ALU_SUB(XH, ZF & Z80_FC); break;   /* SBC A,XH */
    case 0x9D: ALU_SUB(XL, ZF & Z80_FC); break;   /* SBC A,XL */
    case 0x9E: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_SUB(v, ZF & Z80_FC); } break;   /* SBC A,(XY+d) */
    case 0xA4: ALU_AND(XH); break;   /* AND XH */
    case 0xA5: ALU_AND(XL); break;   /* AND XL */
    case 0xA6: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_AND(v); } break;   /* AND (XY+d) */
    case 0xAC: ALU_XOR(XH); break;   /* XOR XH */
    case 0xAD: ALU_XOR(XL); break;   /* XOR XL */
    case 0xAE: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_XOR(v); } break;   /* XOR (XY+d) */
    case 0xB4: ALU_OR(XH); break;   /* OR XH */
    case 0xB5: ALU_OR(XL); break;   /* OR XL */
    case 0xB6: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_OR(v); } break;   /* OR (XY+d) */
    case 0xBC: ALU_CP(XH); break;   /* CP XH */
    case 0xBD: ALU_CP(XL); break;   /* CP XL */
    case 0xBE: { uint32_t a; uint8_t v; XADDR(a); RD8(a, v); ALU_CP(v); } break;   /* CP (XY+d) */
    case 0xCB: XYCB_OP(); break;
    case 0xE1: POP16(XW); break;   /* POP XY */
    case 0xE3: { uint8_t l, h; RD8(ZSP, l); RD8((ZSP + 1) & 0xFFFF, h); NR((ZSP + 1) & 0xFFFF, 1); WR8((ZSP + 1) & 0xFFFF, XH); WR8(ZSP, XL); NW(ZSP, 2); XW = (uint16_t)(l | (h << 8)); ZWZ = XW; } break;   /* EX (SP),XY */
    case 0xE5: NR(ZIR, 1); PUSH16(XW); break;   /* PUSH XY */
    case 0xE9: pc = XW; break;   /* JP (XY) */
    case 0xF9: NR(ZIR, 2); ZSP = XW; break;   /* LD SP,XY */
    default: op = o2; goto dispatch;   /* not an XY instruction: the prefix was a 4 T-state NOP, and the opcode runs as itself */
        }
        }
    }
    z->t = t; z->pc = (uint16_t)pc; z->q = q;
}

#undef ZA
#undef ZF
#undef ZB
#undef ZC
#undef ZD
#undef ZE
#undef ZH
#undef ZL
#undef ZBC
#undef ZDE
#undef ZHL
#undef ZSP
#undef ZWZ
#undef ZIR
#undef XH
#undef XL
#undef XW
#undef PC1
#undef SETF
#undef Z80_EXEC_NAME
#undef Z80_EXEC_ATTR
