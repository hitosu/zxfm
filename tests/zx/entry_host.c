/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* entry_host.c: ZX/FM's own 48K ROM's entry points measured against the original 48K ROM's (ZXFM_REFS: a test reference,
 * run, never read): each case's registers, memory and keys given to both machines, the entry CALLed from RAM, and
 * after it: the registers and flags, the memory it changed, and, with interrupts off, the T-states and the fetches (R)
 * from the entry to the return. A table: each entry's cases the same, and the first ones that are not.
 *   entry_host ROMDIR [--dump] [NAME ...]   (ROMDIR: 48.rom; NAME: only those entries; --dump: every case's results on
 *   the original, with what it was given) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static void eh_m1(void *z, uint32_t pc, int32_t t);
#define ZX_TRACE_M1(z, pc_, t_) eh_m1((void *)(z), (uint32_t)(pc_), (int32_t)(t_))
#define ZX_OUT_TRACE(t_, p_, v_) eh_out((int32_t)(t_), (uint32_t)(p_), (uint8_t)(v_))
#define ZX_IO_TRACE(p_, v_) eh_in((int32_t)t, (uint32_t)(p_), (uint8_t)(v_))   /* (t: the read's T-state, zx_in_body's) */
#define ZX_TRACE_WR(a_, t_) eh_wr((int32_t)(t_), (uint32_t)(a_))
static void eh_wr(int32_t t, uint32_t a);
static void eh_in(int32_t t, uint32_t p, uint8_t v);
static void trc_add(uint32_t t, uint8_t k, uint32_t a, uint8_t v);
static void trc_fill(void);
static FILE *eh_in_f;                     /* (EH_IN=FILE: the reads, writes and port FE writes of one case, by T from the
                                         * entry: "T PORT VALUE", "T W ADDR", "T O VALUE") */
static unsigned eh_kb_path;
#define ZO_KB_TRACE(p) (eh_kb_path = (p))
static void eh_out(int32_t t, uint32_t p, uint8_t v);
#define ZX_NO_BENCH
#define ZX_LIVE
#define ZX_PAGES 12
#include "zx/zx48.h"
#include "zx/zxscreen.h"
#include "zx/zxbeep.h"
#include "zx/zxay.h"
#include "zx/zxkeys.h"
#include "zx/zxtape.h"
#include "zx/zxos.h"
#include "zx/zxsnap.h"
#define ZXL_FAST(k) 0
#define ZXL_AY_RENDER(i) ((void)0)
#include "zx/zxlive.h"
#include "zxfm_font.h"

#define RET_AT 0xF000u                    /* (the caller's return: JR $ there) */
#define STACK 0xF800u                     /* (the stack the call starts with; below it, the routine's own scratch) */
static uint8_t r48[16384], own[16384];
static int fails;
static uint32_t watch = 0x10000u, arm, entered, back, t_in, r_in, t_out, r_out, err_first;
static z80_t at_back;                     /* (the registers and memory at the return, before anything after it runs) */
static uint8_t ram_back[49152];
static void eh_m1(void *zp, uint32_t pc, int32_t t)
{
    z80_t *z = (z80_t *)zp;
    trc_fill();
    if (!arm) return;
    if (err_first == 0xFFu && zx.rd[1][0x1C3Au] != 0xFFu) err_first = zx.rd[1][0x1C3Au];   /* (ERR_NR: the first report) */
    if (!entered && pc == watch) { entered = 1; t_in = zx.frames * (uint32_t)zx.frame_t + (uint32_t)t; r_in = z->r; }
    else if (entered && !back && pc == RET_AT) {
        uint32_t a;
        back = 1; t_out = zx.frames * (uint32_t)zx.frame_t + (uint32_t)t; r_out = z->r;
        at_back = *z;
        at_back.pc = (uint16_t)pc;
        for (a = 0; a < 49152u; a++) ram_back[a] = zx.rd[(0x4000u + a) >> 14][(0x4000u + a) & 0x3FFFu];
    }
}
#define NE 256                            /* (the port FE writes kept: each one's time from the entry and its value) */
static uint32_t ne, et[NE];
static int eh_stack;
static void eh_out(int32_t t, uint32_t p, uint8_t v)
{
    if (!arm || !entered || back || (p & 1u)) return;
    trc_add(zx.frames * (uint32_t)zx.frame_t + (uint32_t)t, 'O', p, v);
    if (eh_in_f) fprintf(eh_in_f, "%u O %02X\n", zx.frames * (uint32_t)zx.frame_t + (uint32_t)t - t_in, v);
    if (ne < NE) et[ne] = ((zx.frames * (uint32_t)zx.frame_t + (uint32_t)t - t_in) << 5) | (v & 0x1Fu);
    ne++;
}
typedef struct { uint32_t t; uint8_t k; uint16_t a; uint8_t v; } trc_t;   /* (EH_TRC: the bus events of both sides kept,
                                         * compared: k 'R' a port read, 'W' a write, 'O' port FE written) */
#define NTRC 400000u
static trc_t *trc[2];
static uint32_t trc_n[2], trc_side;
static int32_t trc_wpend = -1;            /* (a write's event whose value is not in memory yet: filled at the next event) */
static void trc_fill(void)
{
    if (trc_wpend >= 0 && trc[0]) {
        trc_t *e = &trc[trc_side][trc_wpend];
        e->v = zx.rd[e->a >> 14][e->a & 0x3FFFu];
        trc_wpend = -1;
    }
}
static void trc_add(uint32_t t, uint8_t k, uint32_t a, uint8_t v)
{
    trc_fill();
    if (trc[0] && arm && entered && !back && trc_n[trc_side] < NTRC) {
        if (k == 'W') trc_wpend = (int32_t)trc_n[trc_side];
        trc_t *e = &trc[trc_side][trc_n[trc_side]++];
        e->t = t - t_in; e->k = k; e->a = (uint16_t)a; e->v = v;
    }
}
static void eh_in(int32_t t, uint32_t p, uint8_t v)
{
    trc_add(zx.frames * (uint32_t)zx.frame_t + (uint32_t)t, 'R', p, v);
    if (eh_in_f && arm && entered && !back)
        fprintf(eh_in_f, "%u %04X %02X\n", zx.frames * (uint32_t)zx.frame_t + (uint32_t)t - t_in, p & 0xFFFFu, v);
}
static void eh_wr(int32_t t, uint32_t a)
{
    trc_add(zx.frames * (uint32_t)zx.frame_t + (uint32_t)t, 'W', a, 0);
    if (eh_in_f && arm && entered && !back)
        fprintf(eh_in_f, "%u W %04X\n", zx.frames * (uint32_t)zx.frame_t + (uint32_t)t - t_in, a & 0xFFFFu);
}
static void halves(uint32_t n) { int16_t b[ZXB_N]; while (n--) zxl_half(b); }
static void frames(uint32_t f) { halves((uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u); }
static uint8_t pk(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void po(uint32_t a, uint8_t v) { a &= 0xFFFFu; zx.wr[a >> 14][a & 0x3FFFu] = v; }

/* a case: the registers, pokes, keys, interrupts */
typedef struct {
    uint16_t af, bc, de, hl, ix, iy;
    uint8_t di;                           /* (1: interrupts off for the call: T-states and R compared) */
    uint32_t at;                          /* (the T-state of the frame the call starts at; 0: the start's own) */
    const uint8_t *tape;                  /* (a .tap played from the call on, its signal at the tape's own speed; 0: none) */
    uint16_t sp;                          /* (the call's stack: 0 the usual, STACK) */
    uint16_t af2;                         /* (AF' at the call; BC' DE' HL' 0: the same on both sides) */
    uint8_t pattern;                      /* (the screen filled first: each byte its address's own value) */
    uint8_t stk;                          /* (the calculator stack given 17, 2.5 and a string's parameters (A 1, DE 5D00, BC 3)) */
    uint8_t nstk, stkv[40];               /* (then these numbers on it, 5 bytes each) */
    uint8_t tcmp;                         /* (T-states and R compared with interrupts on too) */
    uint8_t real;                         /* (TAPE LOADS REAL with no tape in: a SAVE at the tape's own speed, its signal
                                         * compared) */
    uint8_t fill;                         /* (RAM 5CCB-6400 filled first: each byte from its address) */
    uint8_t nolp;                         /* (no ZX Printer attached, on both sides) */
    uint32_t tape_n;
    uint8_t npoke;
    struct { uint16_t a; uint8_t n; uint8_t v[48]; } poke[24];
    zx_keys_t keys;
    char label[64];
} case_t;
#define EH_NCH 16384u                     /* (the memory changes kept a case: the whole screen and more) */
typedef struct { uint16_t af, bc, de, hl, ix, iy, sp; uint32_t pc, t, r, back, iff, err, ne, et[NE]; uint32_t nch; uint16_t ch_a[EH_NCH]; uint8_t ch_v[EH_NCH]; } res_t;

/* the two machines after their start, kept */
static uint8_t boot_ram[2][49152];
static z80_t boot_cpu[2];
static void start(int side)
{
    if (side == 0) zxl_reset(r48); else zxl_reset(own);
    frames(150);
    for (uint32_t a = 0; a < 49152u; a++) boot_ram[side][a] = pk(0x4000u + a);
    boot_cpu[side] = zx.cpu;
}
static void run_case(int side, uint32_t entry, const case_t *c, res_t *r)
{
    static uint8_t before[49152];
    uint32_t a, f, stk = c->sp ? c->sp : STACK;
    if (side == 0) zxl_reset(r48); else zxl_reset(own);   /* (the machine as it started: its ROM, then the RAM kept) */
    if (c->nolp) zxp.on = 0;
    for (a = 0; a < 49152u; a++) po(0x4000u + a, boot_ram[0][a]);   /* (both from the original's RAM after its start:
                                         * the routines measured, not the starts' own differences, listed above) */
    zx.cpu = boot_cpu[side];
    zx.cpu.t = c->at ? (int32_t)c->at : boot_cpu[0].t;   /* (both at the same T-state of the frame: the contention the
                                         * same) */
    if (getenv("EH_NOCONT")) {             /* (development: no contention, the routines' own times seen) */
        zx.cont[0] = zx.cont[1] = zx.cont[2] = zx.cont[3] = 0; zx.io_cont = 0;
    }
    if (c->tape) {                         /* (the tape's signal from the call on: TAPE LOADS REAL, the same on both) */
        zx.tape_real = 1;
        zx_tape_insert(c->tape, c->tape_n);
        zx_tape_play(1);
    } else {
        zx_tape_stop();
        zx_tape.len = 0; zx_tape.blocks = 0; zx.tape_on = 0; zx.tape_real = c->real;
    }
    if (c->pattern)
        for (a = 0x4000u; a < 0x5B00u; a++) po(a, (uint8_t)(a * 7u + (a >> 8)));
    if (c->fill)
        for (a = 0x5CCBu; a < 0x6400u; a++) po(a, (uint8_t)(a * 13u + 7u + (a >> 9)));
    if (c->stk) {                          /* (on top of STKEND: 17 (small integer), 2.5, a string 3 long at 5D00) */
        static const uint8_t N[15] = {0x00, 0x00, 0x11, 0x00, 0x00, 0x82, 0x20, 0x00, 0x00, 0x00, 0x01, 0x00, 0x5D, 0x03, 0x00};
        uint32_t se = pk(0x5C65) | (uint32_t)pk(0x5C66) << 8;
        for (a = 0; a < 15u; a++) po(se + a, N[a]);
        se += 15u;
        po(0x5C65, (uint8_t)se); po(0x5C66, (uint8_t)(se >> 8));
    }
    if (c->nstk) {
        uint32_t se = pk(0x5C65) | (uint32_t)pk(0x5C66) << 8;
        for (a = 0; a < c->nstk * 5u; a++) po(se + a, c->stkv[a]);
        se += c->nstk * 5u;
        po(0x5C65, (uint8_t)se); po(0x5C66, (uint8_t)(se >> 8));
    }
    for (a = 0; a < c->npoke; a++)
        for (f = 0; f < c->poke[a].n; f++) po(c->poke[a].a + f, c->poke[a].v[f]);
    po(RET_AT, 0x18); po(RET_AT + 1u, 0xFE);
    zxk_clear(&zxl.keys_in);
    zxl.keys_in = c->keys;
    zxk_rows(&c->keys, zx.keys);           /* (at once: zxlive takes keys_in only at a frame's start) */
    po(0x5C3Au, 0xFF);                     /* (ERR_NR: no report yet) */
    if (eh_stack)                          /* (the stack's room below the call filled: what the routine leaves there seen,
                                         * zeros too) */
        for (a = stk - 256u; a < stk - 2u; a++) po(a, (uint8_t)(0xA5u ^ a));
    for (a = 0; a < 49152u; a++) before[a] = pk(0x4000u + a);
    zx.cpu.sp.w = (uint16_t)(stk - 2u);
    po(stk - 2u, (uint8_t)RET_AT); po(stk - 1u, (uint8_t)(RET_AT >> 8));
    zx.cpu.af.w = c->af; zx.cpu.bc.w = c->bc; zx.cpu.de.w = c->de; zx.cpu.hl.w = c->hl; zx.cpu.ix.w = c->ix;
    zx.cpu.af2.w = c->af2; zx.cpu.bc2.w = zx.cpu.de2.w = zx.cpu.hl2.w = 0;
    zx.cpu.iy.w = c->iy ? c->iy : 0x5C3Au;
    zx.cpu.iff1 = zx.cpu.iff2 = (uint8_t)!c->di;
    zx.cpu.im = 1;
    zx.cpu.halted = 0;                     /* (the start's state may be in a HALT (ZX/FM's editor waits in one): left set,
                                         * the first interrupt would step the PC past the entry's next byte) */
    zx.cpu.pc = (uint16_t)entry;
    watch = entry; arm = 1; entered = back = 0; err_first = 0xFFu; ne = 0;
    entered = 1;                          /* (the first fetch is the entry's own: taken as the start) */
    t_in = zx.frames * (uint32_t)zx.frame_t + (uint32_t)zx.cpu.t; r_in = zx.cpu.r;
    for (f = 0; f < 400u && !back; f++) frames(1);
    arm = 0;
    {
        const z80_t *q = back ? &at_back : &zx.cpu;
        r->af = q->af.w; r->bc = q->bc.w; r->de = q->de.w; r->hl = q->hl.w; r->ix = q->ix.w; r->iy = q->iy.w;
        r->sp = q->sp.w; r->pc = q->pc; r->iff = q->iff1;
    }
    r->back = back; r->err = err_first;
    r->ne = ne; memcpy(r->et, et, sizeof et);
    r->t = back ? t_out - t_in : 0; r->r = back ? (r_out - r_in) & 0x7Fu : 0;
    r->nch = 0;
    for (a = 0; a < 49152u; a++) {
        uint32_t ad = 0x4000u + a;
        if (ad >= 0x5C78u && ad <= 0x5C7Au) continue;              /* (FRAMES) */
        if (ad >= stk - 256u && ad < stk && !eh_stack) continue;   /* (the routine's stack, below the caller's: compared for
                                         * the entries that leave it as the original's, need 8) */
        if (ad == RET_AT || ad == RET_AT + 1u) continue;
        {
            uint8_t v = back ? ram_back[a] : pk(ad);
            if (v != before[a] && r->nch < EH_NCH) { r->ch_a[r->nch] = (uint16_t)ad; r->ch_v[r->nch] = v; r->nch++; }
        }
    }
    zxk_clear(&zxl.keys_in);
}

/* the cases */
#define NC 4096
static case_t cs[NC];
static uint32_t ncs;
static case_t *add(const char *label)
{
    case_t *c = &cs[ncs < NC - 1u ? ncs++ : ncs];
    memset(c, 0, sizeof *c);
    snprintf(c->label, sizeof c->label, "%s", label);
    c->di = 1;
    return c;
}
static void sv_poke(case_t *c, uint16_t a, const uint8_t *v, uint8_t n);
static uint32_t rnd = 12345u;
static uint8_t zx_mem_rom_key(uint32_t e)   /* (the original's main key for K-TEST's code e: read from the reference's run,
                                         * filled by main from K-TEST's results) */
{
    static const uint8_t K[39] = {0x42,0x48,0x59,0x36,0x35,0x54,0x47,0x56,0x4E,0x4A,0x55,0x37,0x34,0x52,0x46,0x43,0x4D,0x4B,0x49,
                                  0x38,0x33,0x45,0x44,0x58,0x0E,0x4C,0x4F,0x39,0x32,0x57,0x53,0x5A,0x20,0x0D,0x50,0x30,0x31,0x51,0x41};
    return K[e];
}
static uint32_t rn(void) { rnd = rnd * 1103515245u + 12345u; return rnd >> 8; }
static void k_scan(void)                  /* KEY-SCAN: no key, each key, CAPS / SYMBOL with each, two keys, three */
{
    uint32_t k, j;
    case_t *c = add("no key");
    c->af = 0x1234; c->bc = 0x5678; c->de = 0x9ABC; c->hl = 0xDEF0;
    for (k = 0; k < ZK_COUNT; k++) {
        char l[64]; snprintf(l, sizeof l, "%s", ZK_NAME[k]);
        c = add(l); c->af = 0x00FF; c->hl = 0x1111; zxk_set(&c->keys, k, 1);
    }
    for (k = 0; k < ZK_COUNT; k += 3) {
        char l[64]; snprintf(l, sizeof l, "CAPS+%s", ZK_NAME[k]);
        c = add(l); zxk_set(&c->keys, ZK_CAPS, 1); zxk_set(&c->keys, k, 1);
        snprintf(l, sizeof l, "SYM+%s", ZK_NAME[k]);
        c = add(l); zxk_set(&c->keys, ZK_SYM, 1); zxk_set(&c->keys, k, 1);
    }
    for (j = 0; j < 24u; j++) {
        uint32_t a = rn() % ZK_COUNT, b = rn() % ZK_COUNT, d = rn() % ZK_COUNT;
        char l[64]; snprintf(l, sizeof l, "%s+%s", ZK_NAME[a], ZK_NAME[b]);
        c = add(l); zxk_set(&c->keys, a, 1); zxk_set(&c->keys, b, 1);
        if (j & 1u) { zxk_set(&c->keys, d, 1); snprintf(c->label, sizeof c->label, "%s+%s+%s", ZK_NAME[a], ZK_NAME[b], ZK_NAME[d]); }
    }
}
static void k_scan_all(void)              /* KEY-SCAN, every key alone and every pair, and 400 triples */
{
    uint32_t a, b;
    for (a = 0; a < ZK_COUNT; a++)
        for (b = a; b < ZK_COUNT; b++) {
            case_t *c = add("");
            zxk_set(&c->keys, a, 1); zxk_set(&c->keys, b, 1);
            c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
            snprintf(c->label, sizeof c->label, "%u %u", a, b);
        }
    for (a = 0; a < 400u; a++) {
        uint32_t x = rn() % ZK_COUNT, y = rn() % ZK_COUNT, z = rn() % ZK_COUNT;
        case_t *c = add("");
        zxk_set(&c->keys, x, 1); zxk_set(&c->keys, y, 1); zxk_set(&c->keys, z, 1);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "%u %u %u", x, y, z);
    }
}
static void k_break(void)                 /* BREAK-KEY: none, SPACE, CAPS, both, others */
{
    static const uint32_t K[][2] = {{99, 99}, {ZK_SPACE, 99}, {ZK_CAPS, 99}, {ZK_SPACE, ZK_CAPS}, {ZK_A, 99}, {ZK_B, ZK_CAPS}, {ZK_SPACE, ZK_SYM}};
    for (uint32_t i = 0; i < 7u; i++) {
        case_t *c = add(i ? "keys" : "none");
        c->af = (uint16_t)(0x9C8C + i * 0x1111u);
        if (K[i][0] < 99) zxk_set(&c->keys, K[i][0], 1);
        if (K[i][1] < 99) zxk_set(&c->keys, K[i][1], 1);
        snprintf(c->label, sizeof c->label, "%s%s%s", K[i][0] < 99 ? ZK_NAME[K[i][0]] : "none", K[i][1] < 99 ? "+" : "", K[i][1] < 99 ? ZK_NAME[K[i][1]] : "");
    }
}
static void k_pixel(void)                 /* PIXEL-ADD (22AA, and 22B0 / 22B1 entered by programs): B, C */
{
    for (uint32_t i = 0; i < 96u; i++) {
        case_t *c = add("");
        uint32_t y = i < 8u ? i * 25u : rn() % 192u, x = rn() & 0xFFu;
        c->bc = (uint16_t)(y << 8 | x); c->af = (uint16_t)(rn() & 0xFFFFu); c->hl = (uint16_t)rn(); c->de = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "B %u C %u", y, x);
    }
}
static void k_border_at(void)             /* BORDER's end: A 0 and 0x20 (paper bit 5), the start's T-state 14,300 to 14,427 */
{
    for (uint32_t i = 0; i < 256u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)((i & 1u ? 0x04u : 0x00u) << 8); c->at = 14300u + (i >> 1);
        snprintf(c->label, sizeof c->label, "A %02X at %u", c->af >> 8, c->at);
    }
}
static void k_border(void)                /* BORDER's end, 229B (A the colour) */
{
    for (uint32_t i = 0; i < 256u; i++) {
        case_t *c = add("");
        uint32_t a = i;
        c->af = (uint16_t)(a << 8 | (rn() & 0xFFu)); c->bc = (uint16_t)rn(); c->hl = (uint16_t)rn();
        c->at = 14300u + i * 5u;          /* (the OUT in the picture's lines' contention, some) */
        snprintf(c->label, sizeof c->label, "A %02X at %u", a, c->at);
    }
}
static void k_prstr(void)                 /* PR-STRING: DE the text, BC its length */
{
    static const char *T[] = {"HELLO", "ZX/FM", "", "A", "SCORE 000000", "\x10\x02" "INK", "LINE\rTWO", "\x11\x06\x13\x01" "BRIGHT"};
    /* (not here: AT in the lower screen past its lines, which the original grows the lower screen for; ZX/FM's
     * ignores it: specs/rom.md "Entry points") */
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        uint32_t n = (uint32_t)strlen(T[i]);
        c->de = 0xE000; c->bc = (uint16_t)n; c->af = 0x0044;
        c->npoke = 1; c->poke[0].a = 0xE000; c->poke[0].n = (uint8_t)n; memcpy(c->poke[0].v, T[i], n);
        c->di = 0;
        snprintf(c->label, sizeof c->label, "text %u (%u)", i, n);
    }
}
static void k_prctl(void)                 /* control codes and their operands, byte by byte (PR-STRING's), the upper screen */
{
    static const char *T[] = {"\x16", "\x16\x05", "\x16\x05\x07", "\x10", "\x10\x02", "\x17", "\x17\x05", "\x17\x05\x00",
                               "\x13\x01", "\x14\x01", "\x15\x01", "\x11\x09", "\x12\x08", "\x16\x05\x07X"};
    for (uint32_t i = 0; i < 14u; i++) {
        case_t *c = add("");
        uint32_t n = (uint32_t)strlen(T[i]) + (i == 0u ? 0u : 0u);
        uint8_t cur[2] = {0xBB, 0x5C}, tv = 0;
        if (i == 2u || i == 7u) n = 3;    /* (a 0 operand: strlen stops at it) */
        c->de = 0xE000; c->bc = (uint16_t)n; c->af = 0x0044;
        c->npoke = 1; c->poke[0].a = 0xE000; c->poke[0].n = (uint8_t)n; memcpy(c->poke[0].v, T[i], n);
        sv_poke(c, 0x5C51, cur, 2); sv_poke(c, 0x5C3C, &tv, 1);
        c->di = 0;
        snprintf(c->label, sizeof c->label, "ctl %u (%u)", i, n);
    }
}
static void k_cl_addr(void)               /* CL-ADDR: B the line (24 the top, 1 the bottom) */
{
    for (uint32_t b = 1; b <= 24u; b++) { case_t *c = add(""); c->bc = (uint16_t)(b << 8 | (rn() & 0xFFu)); c->af = (uint16_t)rn(); snprintf(c->label, sizeof c->label, "B %u", b); }
}
static uint32_t rn_own = 12345u;         /* (a generator of the newer cases' own: the older cases' numbers stay as they were) */
static uint32_t rn2(void) { rn_own = rn_own * 1103515245u + 12345u; return rn_own >> 8; }
static void k_cl_line(void)               /* CL-LINE: B lines from the bottom cleared */
{
    for (uint32_t b = 1; b <= 24u; b += 3) { case_t *c = add(""); c->bc = (uint16_t)(b << 8); snprintf(c->label, sizeof c->label, "B %u", b); }
}
static void k_cl_scroll(void)             /* CL-SCROLL: B lines from the bottom scrolled up a line, over a patterned screen */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint8_t b = (uint8_t)(i < 24u ? i + 1u : 1u + rn2() % 24u), ap = (uint8_t)(i < 24u ? 0x17 : rn2()), bd = (uint8_t)(i < 24u ? 0x29 : rn2()), tv = (uint8_t)(i & 1u);
        c->bc = (uint16_t)(b << 8 | (rn2() & 0xFFu)); c->af = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        c->pattern = 1;
        sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C48, &bd, 1); sv_poke(c, 0x5C3C, &tv, 1);
        snprintf(c->label, sizeof c->label, "B %u AP %02X BD %02X TV %u", b, ap, bd, tv);
    }
}
static void k_plot_sub(void)              /* PLOT-SUB: B y (0-175), C x, P_FLAG (OVER, INVERSE, INK 9, PAPER 9), ATTR_T / MASK_T */
{
    for (uint32_t i = 0; i < 64u; i++) {
        case_t *c = add("");
        uint8_t pf = (uint8_t)(i < 8u ? 0 : rn2()), at = (uint8_t)rn2(), mt = (uint8_t)(i < 16u ? 0 : rn2());
        c->bc = (uint16_t)((rn2() % 176u) << 8 | (rn2() & 0xFFu)); c->af = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        c->pattern = (uint8_t)(i & 1u);
        sv_poke(c, 0x5C91, &pf, 1); sv_poke(c, 0x5C8F, &at, 1); sv_poke(c, 0x5C90, &mt, 1);
        snprintf(c->label, sizeof c->label, "y %u x %u PF %02X AT %02X MT %02X", c->bc >> 8, c->bc & 0xFFu, pf, at, mt);
    }
}
static void k_pomsg_c(void)               /* PO-MSG: message 1 of a table in RAM (its leader, then "Q", then the message: one
                                           * character c, or K and c), FLAGS bit 0 */
{
    for (uint32_t i = 0; i < 192u; i++) {
        case_t *c = add("");
        uint8_t ch = (uint8_t)(0x20u + (i % 96u)), fl = (uint8_t)(rn2() & 1u ? 0x01 : 0x00);
        uint8_t m[5] = {0x80, 'Q' | 0x80, (uint8_t)(i < 96u ? ch | 0x80u : 'K'), (uint8_t)(i < 96u ? 0 : ch | 0x80u), 0};
        uint8_t fv;
        sv_poke(c, 0xE000, m, 5);
        fv = (uint8_t)(0x0C | fl); sv_poke(c, 0x5C3B, &fv, 1);
        c->af = (uint16_t)(1u << 8 | 0x44u); c->de = 0xE000; c->bc = 0x1234; c->hl = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "%s%02X fl %u", i < 96u ? "" : "K+", ch, fl);
    }
}
static void k_beep(void)                  /* BEEP: d (0.01-0.2 s) and p (-24 to 36 semitones) on the calculator stack */
{
    static const int16_t P[] = {0, 1, 12, -12, 24, -24, 36, 7, -5, 19, 66, 68, 69, 70, 71, 72, 75, 80, 100, 127, -60, -61, -70, -100,
                                -128};
    for (uint32_t i = 0; i < sizeof P / sizeof P[0]; i++) {
        case_t *c = add("");
        uint8_t d = (uint8_t)(1u + i % 5u), p = (uint8_t)(P[i] & 0xFF);
        uint8_t v[10] = {0, 0, 0, 0, 0, 0, (uint8_t)(P[i] < 0 ? 0xFF : 0), p, (uint8_t)(P[i] < 0 ? 0xFF : 0), 0};
        (void)d;
        c->nstk = 2; memcpy(c->stkv, v, 10);
        /* (d as a small integer 0 is no sound: use 1 / 25 s from a five-byte 0.04: 7B 23 D7 0A 3D) */
        c->stkv[0] = 0x7B; c->stkv[1] = 0x23; c->stkv[2] = 0xD7; c->stkv[3] = 0x0A; c->stkv[4] = 0x3D;
        c->af = (uint16_t)rn2(); c->bc = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "0.04, %d", P[i]);
    }
}
static void k_outnum(void)                /* OUT-NUM-1 / OUT-NUM-2: BC (0-9999 and more), E the padding */
{
    static const uint16_t V[] = {0, 1, 9, 10, 99, 100, 999, 1000, 9999, 10000, 12345, 65535, 32767, 32768, 65279, 65280};
    for (uint32_t i = 0; i < 96u; i++) {
        case_t *c = add("");
        c->bc = i < 32u ? V[i % 16u] : (uint16_t)(rn2() % (i < 64u ? 10000u : 32768u)); c->de = (uint16_t)(i < 16u ? 0x0020u : rn2()); c->af = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "BC %u E %02X", c->bc, c->de & 0xFFu);
    }
}
static void k_two(void)                   /* two numbers at HL (E000) and DE (E005): small integers and floats */
{
    static const uint8_t N[][5] = {{0, 0, 5, 0, 0}, {0, 0, 7, 0, 0}, {0, 0xFF, 0xFB, 0xFF, 0}, {0x81, 0x40, 0, 0, 0}, {0x82, 0x20, 0, 0, 0},
                                   {0x80, 0x4C, 0xCC, 0xCC, 0xCD}, {0x91, 0, 0, 0, 0}, {0, 0, 0xFF, 0x7F, 0}, {0x7E, 0x4C, 0xCC, 0xCC, 0xCD}, {0, 0, 0, 0, 0}};
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint8_t v[10];
        memcpy(v, N[i % 10u], 5); memcpy(v + 5, N[(i * 7u + 3u) % 10u], 5);
        sv_poke(c, 0xE000, v, 10);
        c->hl = 0xE000; c->de = 0xE005; c->af = (uint16_t)rn2(); c->bc = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "%02X%02X%02X%02X%02X %02X%02X%02X%02X%02X", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9]);
    }
}
static void k_lineaddr(void)              /* LINE-ADDR: HL a line number, a program of lines 10 20 30 100 9999 at PROG */
{
    static const uint8_t P[] = {0, 10, 2, 0, 0xEA, 0x0D, 0, 20, 2, 0, 0xEA, 0x0D, 0, 30, 2, 0, 0xEA, 0x0D, 0, 100, 2, 0, 0xEA, 0x0D,
                                0x27, 0x0F, 2, 0, 0xEA, 0x0D, 0x80};
    static const uint16_t H[] = {0, 5, 10, 11, 20, 25, 30, 99, 100, 101, 9999, 10000, 16383, 16384, 32767, 8191};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t v[2] = {(uint8_t)((0x5CCBu + sizeof P - 1u) & 0xFFu), (uint8_t)((0x5CCBu + sizeof P - 1u) >> 8)};
        sv_poke(c, 0x5CCB, P, sizeof P);
        sv_poke(c, 0x5C4B, v, 2);           /* (VARS: the 0x80 after the program) */
        c->hl = H[i]; c->af = (uint16_t)rn2(); c->bc = (uint16_t)rn2(); c->de = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "HL %u", H[i]);
    }
}
static void k_039a(void)                  /* 0x039A (programs' JP (IX) there): any registers */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn(); c->ix = 0x039A;
        if (i < 2u) c->af = (uint16_t)(i ? 0x0F00u : 0x5005u);
        snprintf(c->label, sizeof c->label, "AF %04X", c->af);
    }
}
static void k_24ba(void)                  /* DRAW-LINE 0x24BA from 128,88: |dx| and |dy| 0-20 each way, some long lines */
{
    static const uint8_t BIG[][2] = {{100, 30}, {30, 87}, {127, 1}, {1, 87}, {77, 55}, {64, 64}, {127, 87}, {99, 3}, {45, 44}, {44, 45}};
    for (uint32_t i = 0; i < 21u * 21u * 4u + 40u; i++) {
        case_t *c = add("");
        uint8_t co[2] = {128, 88};
        uint32_t dx, dy, s = i & 3u;
        if (i < 21u * 21u * 4u) { dx = (i >> 2) % 21u; dy = (i >> 2) / 21u; }
        else { dx = BIG[(i - 1764u) >> 2][0]; dy = BIG[(i - 1764u) >> 2][1]; }
        sv_poke(c, 0x5C7D, co, 2);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)(dy << 8 | dx); c->de = (uint16_t)((s & 2u ? 0xFF00u : 0x0100u) | (s & 1u ? 0xFFu : 0x01u)); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "dx %c%u dy %c%u", s & 1u ? '-' : '+', dx, s & 2u ? '-' : '+', dy);
    }
}
static void k_24ba_edge(void)             /* DRAW-LINE past the screen's edges (report B, the points before it drawn): from
                                         * 250,170, 255,10 and 3,3 */
{
    static const uint8_t K[][4] = {{10, 0, 1, 1}, {0, 10, 1, 1}, {10, 10, 1, 1}, {10, 3, 1, 1}, {3, 10, 1, 1}, {10, 0, 0, 0},
                                   {0, 10, 0, 0}, {6, 6, 1, 1}, {5, 5, 1, 1}, {255, 0, 0, 1}, {200, 1, 0, 1}};
    for (uint32_t i = 0; i < 2u * sizeof K / sizeof K[0]; i++) {
        case_t *c = add("");
        uint32_t k = i % (uint32_t)(sizeof K / sizeof K[0]);
        uint8_t co[2] = {250, 170};
        if (k >= 9u) { co[0] = 255; co[1] = 10; }
        if (i >= sizeof K / sizeof K[0]) { co[0] = 3; co[1] = 3; }
        sv_poke(c, 0x5C7D, co, 2);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)(K[k][1] << 8 | K[k][0]); c->hl = (uint16_t)rn();
        c->de = (uint16_t)((K[k][3] ? 0x0100u : 0xFF00u) | (K[k][2] ? 0x01u : 0xFFu));
        snprintf(c->label, sizeof c->label, "from %u,%u dx %c%u dy %c%u", co[0], co[1], K[k][2] ? '+' : '-', K[k][0], K[k][3] ? '+' : '-', K[k][1]);
    }
}
static void k_2477(void)                  /* 0x2477 (DRAW x,y): x and y on the calculator stack, from 100,80; the last one
                                         * runs off the screen (B) */
{
    static const int16_t XY[][2] = {{10, 5}, {-10, 5}, {10, -5}, {-10, -5}, {0, 0}, {50, 20}, {3, 40}, {-60, 2}, {1, 1}, {0, 7},
                                    {7, 0}, {100, 100}, {300, 1}, {1, -300}};
    for (uint32_t i = 0; i < sizeof XY / sizeof XY[0]; i++) {
        case_t *c = add("");
        uint8_t co[2] = {100, 80};
        int32_t x = XY[i][0], y = XY[i][1];
        uint8_t a[5] = {0, (uint8_t)(x < 0 ? 0xFF : 0), (uint8_t)(x & 0xFF), (uint8_t)((x >> 8) & 0xFF), 0};
        uint8_t b[5] = {0, (uint8_t)(y < 0 ? 0xFF : 0), (uint8_t)(y & 0xFF), (uint8_t)((y >> 8) & 0xFF), 0};
        sv_poke(c, 0x5C7D, co, 2);
        c->nstk = 2; memcpy(c->stkv, a, 5); memcpy(c->stkv + 5, b, 5);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "x %d y %d", x, y);
    }
}
static void k_162c(void)                  /* 0x162C: HL a RET, or an INC A then a RET, in RAM */
{
    static const uint8_t RET[1] = {0xC9}, INCA[2] = {0x3C, 0xC9};
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)(i < 6u ? 0xE100u : 0xE200u);
        sv_poke(c, 0xE100, RET, 1); sv_poke(c, 0xE200, INCA, 2);
        snprintf(c->label, sizeof c->label, "HL %04X", c->hl);
    }
}
static void k_3008(void)                  /* 0x3008: any registers, AF' too, RAM filled (nothing of it read) */
{
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn(); c->fill = 1;
        if (i >= 10u && i < 20u) c->af2 = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "AF %04X", c->af);
    }
}
static void k_22df(void)                  /* 0x22DF (PLOT with BC its point): x and y at the edges and past them (report B),
                                         * P_FLAG plain, OVER, INVERSE, on the patterned screen */
{
    static const uint16_t BC[] = {0x0000, 0x0001, 0x0100, 0xA72C, 0xAF00, 0xAFFF, 0xB000, 0x00FF, 0x5A78, 0x177F, 0xFFFF, 0x2C2C};
    for (uint32_t i = 0; i < 36u; i++) {
        case_t *c = add("");
        uint8_t pf = (uint8_t)((i / 12u) == 0 ? 0x00 : (i / 12u) == 1 ? 0x03 : 0x0C);
        c->af = (uint16_t)rn(); c->bc = BC[i % 12u]; c->de = (uint16_t)rn(); c->hl = (uint16_t)rn(); c->pattern = 1;
        sv_poke(c, 0x5C91, &pf, 1);
        snprintf(c->label, sizeof c->label, "BC %04X P_FLAG %02X", c->bc, pf);
    }
}
static void k_1eb7(void)                  /* CLEAR's work: BC in range, the screen patterned or not (memory the same but the
                                         * return address BURN_RET's time leaves under the new stack) */
{
    static const uint16_t B[12] = {0x6000, 0x7FFF, 0x8000, 0x9001, 0xA5A5, 0xC000, 0xD3F0, 0xF000, 0xFF57, 0xFF58, 0xE533,
                                   0xAD62};
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        c->bc = B[i]; c->af = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        c->pattern = (uint8_t)(i & 1u); c->stk = 1;
        snprintf(c->label, sizeof c->label, "BC %04X pat %u", B[i], i & 1u);
    }
}
static void k_2211(void)                  /* the colour items: A the item (10-15, others), D its value; ATTR_T, MASK_T and
                                         * P_FLAG random (no value that ends in report K) */
{
    static const uint8_t V[6][5] = {{0, 3, 7, 8, 9}, {0, 5, 7, 8, 9}, {0, 1, 8, 1, 0}, {0, 1, 8, 1, 0}, {0, 1, 0, 1, 1}, {0, 1, 0, 1, 0}};
    static const uint8_t AX[6] = {0x00, 0x05, 0x16, 0x41, 0x90, 0xFF};
    for (uint32_t i = 0; i < 12u; i++)
        for (uint32_t j = 0; j < 5u; j++) {
            case_t *c = add("");
            uint8_t sv[3], a = (uint8_t)(i < 6u ? 0x10u + i : AX[i - 6u]), d = V[i < 6u ? i : 5u][j];
            sv[0] = (uint8_t)rn2(); sv[1] = (uint8_t)rn2(); sv[2] = (uint8_t)rn2();
            if (j == 4u && i < 2u) sv[0] = (uint8_t)(i ? (sv[0] & ~7u) | 5u : (sv[0] & ~0x38u) | 0x28u);   /* (9 over a
                                         * bright other colour too) */
            sv_poke(c, 0x5C8F, sv, 3);
            c->af = (uint16_t)(a << 8 | (rn2() & 0xFFu)); c->de = (uint16_t)(d << 8 | (rn2() & 0xFFu));
            c->bc = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
            snprintf(c->label, sizeof c->label, "A %02X D %02X sv %02X %02X %02X", a, d, sv[0], sv[1], sv[2]);
        }
}
static void k_calc_b(void)                /* RST 28 from machine code at E100: 5 and 7 stacked, B the count; dec-jr-nz once
                                         * (BREG down by one), then a comparison: does it follow B as it came or BREG?
                                         * (measured: BREG's, and B leaves RST 28 as the count left it; registers and
                                         * BREG the same; the comparison's leftovers above STKEND, 5CD4-5CD6, not yet) */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t m[] = {0x3E, 5, 0xCD, 0x28, 0x2D, 0x3E, 7, 0xCD, 0x28, 0x2D, 0x06, 0, 0xEF, 0x35, 0x02, 0x38, 0x0D, 0x38,
                       0xCD, 0xA2, 0x2D, 0xC9};   /* (LD A,5: CALL 2D28: LD A,7: CALL 2D28: LD B,n: RST 28: dec-jr-nz +2:
                                                   * (end-calc skipped) a comparison: end-calc: CALL 2DA2: RET) */
        m[11] = (uint8_t)(i < 8u ? 0x0Au + i : 0x02u + (i - 8u));
        sv_poke(c, 0xE100, m, sizeof m);
        snprintf(c->label, sizeof c->label, "B %02X", m[11]);
    }
}
static void k_19b8(void)                  /* NEXT-ONE 0x19B8: HL at E000 a line or a variable of each kind, then generated
                                         * first bytes and lengths, long names of 1-6 bytes */
{
    static const uint8_t V[][12] = {
        {0x00, 0x0A, 0x02, 0x00, 0xEA, 0x0D}, {0x27, 0x0F, 0x05, 0x01, 0xEA, 0x0D}, {0x61, 0, 0, 5, 0, 0},
        {0xA1, 0x62, 0xE3, 0, 0, 5, 0, 0}, {0x81, 0x08, 0x00, 1, 3, 0}, {0xC1, 0x05, 0x01, 1, 3, 0},
        {0xE1, 0, 0, 1, 0, 0}, {0x41, 0x03, 0x00, 'a', 'b', 'c'}, {0x41, 0x00, 0x01}, {0x80}, {0x3F, 0xFF, 0x10, 0x00}, {0x5F, 0x00, 0x00}};
    for (uint32_t i = 0; i < 256u; i++) {
        case_t *c = add("");
        uint8_t r2[24];
        c->bc = (uint16_t)(i * 0x2F1Du); c->de = (uint16_t)(i * 0x5A3Bu + 7u); c->hl = 0xE000; c->af = (uint16_t)(i * 0x1357u);   /* (no rn():
                                         * the cases after keep their sequence) */
        if (i < 12u) { sv_poke(c, 0xE000, V[i], 12); snprintf(c->label, sizeof c->label, "first %02X", V[i][0]); continue; }
        for (uint32_t k = 0; k < 24u; k++) r2[k] = (uint8_t)(i * 37u + k * 11u + 5u + k * k * i);
        r2[0] = (uint8_t)((i * 53u) % 256u);
        if ((r2[0] & 0xE0u) == 0xA0u) { r2[1] = 0x41; r2[2] = 0xC2; }
        if (i >= 250u) { memset(r2, 0x41, 8); r2[0] = 0xA1; r2[1u + (i - 250u)] = 0xC1; }
        sv_poke(c, 0xE000, r2, 24);
        snprintf(c->label, sizeof c->label, "b %02X %02X %02X %02X", r2[0], r2[1], r2[2], r2[3]);
    }
}
static void k_1634(void)                  /* 0x1634: TV_FLAG, FLAGS, FLAGS2 and P_FLAG varied */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u ? 0x01 : 0x00), fl = (uint8_t)(i & 2u ? 0x2C : 0x0C), f2 = (uint8_t)(i & 4u ? 0x10 : 0x00), pf = (uint8_t)(i & 8u ? 0x0F : 0xA0);
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C6A, &f2, 1); sv_poke(c, 0x5C91, &pf, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "tv %u fl %02X f2 %02X pf %02X", tv, fl, f2, pf);
    }
}
static void k_0d34(void)                  /* 0x0D34 (jumped to): the census's registers (AF 0042 BC 0121 DE 5B00 HL 5AFF),
                                         * then A, F, B and C varied, DF_SZ 2 / 3, TV_FLAG 0 / 1 */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t dfsz = (uint8_t)(i & 4u ? 3 : 2), tv = (uint8_t)(i & 8u ? 1 : 0);
        c->af = i == 0 ? 0x0042 : (uint16_t)(((i * 0x35u) & 0xFFu) << 8 | (i & 1u ? 0x42u : 0x81u));
        c->bc = i == 0 ? 0x0121 : (uint16_t)((i & 2u ? 0x0121u : 0x1803u) + i);
        c->de = i < 12u ? 0x5B00 : (uint16_t)(0x4000u + i * 0x0B37u); c->hl = i < 12u ? 0x5AFF : (uint16_t)(0x8000u + i * 0x1C05u);
        c->ix = (uint16_t)(i * 0x2F11u);
        sv_poke(c, 0x5C6B, &dfsz, 1); sv_poke(c, 0x5C3C, &tv, 1);
        snprintf(c->label, sizeof c->label, "af %04X bc %04X df %u tv %u", c->af, c->bc, dfsz, tv);
    }
}
static void k_0edf(void)                  /* 0x0EDF: the printer's buffer 5B00-5BFF filled, TV_FLAG bit 0 and FLAGS bit 1 (the
                                         * channel) varied, PR_CC and P_POSN too */
{
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        uint8_t b[48], tv, fl, pc[2], pp;
        for (uint32_t k = 0; k < 6u; k++) {
            for (uint32_t j = 0; j < 48u; j++) b[j] = (uint8_t)((k * 48u + j) * 29u + i * 7u + 1u);
            sv_poke(c, (uint16_t)(0x5B00u + k * 48u), b, k < 5u ? 48u : 16u);
        }
        tv = (uint8_t)(i & 1u ? 0x01 : 0x00); fl = (uint8_t)(i & 2u ? 0x0E : 0x0C);
        pc[0] = (uint8_t)(i * 19u); pc[1] = (uint8_t)(i & 4u ? 0x7A : 0x5B); pp = (uint8_t)(0x21u - i);
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C80, pc, 2); sv_poke(c, 0x5C7F, &pp, 1);
        c->af = (uint16_t)(i * 0x3B17u); c->bc = (uint16_t)(i * 0x1F03u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "tv %u fl %02X prcc %02X posn %02X", tv, fl, pc[0], pp);
    }
}
static void k_2530(void)                  /* 0x2530: FLAGS bit 7 set or not, any F */
{
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)(i & 1u ? 0x8C : 0x0C);
        sv_poke(c, 0x5C3B, &fl, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "FLAGS %02X F %02X", fl, c->af & 0xFFu);
    }
}
static void k_2297_k(void)                /* 0x2297 with A 8-15 (report K), from the start's state: ERR_SP at the original
                                         * editor's 107F, its rasp then editing again (a snapshot taken while editing) */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t v[5] = {0, 0, (uint8_t)(i < 8u ? 3u : 40u), 0, 0};
        c->nstk = 1; memcpy(c->stkv, v, 5);
        c->af = (uint16_t)((8u + (i & 7u)) << 8 | 0x44u); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC; c->at = 1000u;
        snprintf(c->label, sizeof c->label, "A %u n %u", 8u + (i & 7u), v[2]);
    }
}
static void k_192a(void)                  /* 0x192A: one digit of HL by -BC (1000 100 10 1), E a space, '0' or FF */
{
    static const uint16_t BC[] = {0xFC18, 0xFF9C, 0xFFF6, 0xFFFF};
    static const uint16_t HL[] = {0, 5, 9, 10, 99, 100, 999, 1000, 9999, 12345};
    static const uint8_t E[] = {0x20, 0x30, 0xFF};
    for (uint32_t i = 0; i < 120u; i++) {
        case_t *c = add("");
        c->bc = BC[i % 4u]; c->hl = HL[(i / 4u) % 10u]; c->de = (uint16_t)(0x1200u | E[i / 40u]); c->af = (uint16_t)(0x4400u | i);
        snprintf(c->label, sizeof c->label, "BC %04X HL %u E %02X", c->bc, c->hl, c->de & 0xFFu);
    }
}
static void k_36af(void)                  /* 0x36AF (INT): negative and positive fractions, integers, big numbers */
{
    static const uint8_t N[][5] = {{0x81, 0xC0, 0, 0, 0}, {0x82, 0xA0, 0, 0, 0}, {0x80, 0x80, 0, 0, 0}, {0x7F, 0x80, 0, 0, 0},
                                   {0x81, 0x40, 0, 0, 0}, {0x90, 0x7F, 0xFF, 0, 0}, {0xA0, 0x40, 0, 0, 1}, {0, 0xFF, 0xFB, 0xFF, 0},
                                   {0x82, 0x20, 0, 0, 0}, {0, 0, 5, 0, 0}, {0, 0, 0, 0, 0}, {0x87, 0xC8, 0x80, 0, 0}};
    for (uint32_t i = 0; i < sizeof N / sizeof N[0]; i++) {
        case_t *c = add("");
        c->nstk = 1; memcpy(c->stkv, N[i], 5);
        c->af = 0x1234; c->bc = (uint16_t)(0x0700u + i); c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "n %02X %02X %02X %02X %02X", N[i][0], N[i][1], N[i][2], N[i][3], N[i][4]);
    }
}
static void k_03d4(void)                  /* 0x03D4 (BEEPER's loop entered directly): B C (the first half), DE, then A's bit
                                         * 4 and border, HL (the half-cycle), IX (the NOPs before 03D4) */
{
    static const uint16_t BC[] = {0x0101, 0x0102, 0x0201, 0x0301, 0x0110, 0x1001, 0x0505};
    static const uint16_t AF[] = {0x0000, 0x0700, 0x0F00, 0x1F00, 0xFF00, 0x1800, 0x0844};
    static const uint16_t HL[] = {0x0001, 0x0002, 0x0100, 0x0003};
    static const uint16_t IX[] = {0x03D4, 0x03D3, 0x03D2, 0x03D1};
    for (uint32_t i = 0; i < 56u; i++) {
        case_t *c = add("");
        c->at = 14000u;
        if (i < 28u) { c->bc = BC[i % 7u]; c->de = (uint16_t)(i / 7u); c->hl = 0; c->af = 0x0064; c->ix = 0x03D4; }
        else { uint32_t k = i - 28u; c->bc = 0x0101; c->de = 1; c->af = AF[k % 7u]; c->hl = HL[k / 7u]; c->ix = IX[(k / 7u + k) % 4u]; }
        snprintf(c->label, sizeof c->label, "A %02X BC %04X DE %04X HL %04X IX %04X", c->af >> 8, c->bc, c->de, c->hl, c->ix);
    }
    {                                   /* (B or C 0, and FF: their first half) */
        static const uint16_t Z[] = {0x0001, 0x0100, 0x0000, 0x003F, 0xFF01, 0x01FF};
        for (uint32_t k = 0; k < 6u; k++) {
            case_t *c = add("");
            c->at = 14000u; c->bc = Z[k]; c->de = 1; c->hl = 0x0001; c->af = 0x0064; c->ix = 0x03D4;
            snprintf(c->label, sizeof c->label, "BC %04X", c->bc);
        }
    }
}
static void k_03d1(void)                  /* 0x03D1 (programs' JP (HL) into BEEPER's loop 3 NOPs early): B and C 0 or not, DE,
                                         * HL short, IX 03D1 */
{
    static const uint16_t BC[] = {0x0000, 0x003F, 0x0101, 0x0300, 0x0005, 0x0201};
    for (uint32_t k = 0; k < 6u; k++) {
        case_t *c = add("");
        c->at = 14000u; c->bc = BC[k]; c->de = (uint16_t)(k & 3u); c->hl = (uint16_t)(0x0001u + k * 0x0102u); c->af = (uint16_t)(k & 1u ? 0x0A44u : 0x0900u); c->ix = 0x03D1;
        snprintf(c->label, sizeof c->label, "BC %04X DE %04X HL %04X", c->bc, c->de, c->hl);
    }
}
static void k_2b7f(void)                  /* 0x2B7F: HL a source at E000 (patterned), BC 0-40, DE and A varied */
{
    static const uint16_t BC[] = {0, 1, 2, 5, 10, 17, 32, 40};
    for (uint32_t k = 0; k < 16u; k++) {
        case_t *c = add("");
        uint8_t src[48];
        for (uint32_t j = 0; j < 48u; j++) src[j] = (uint8_t)(j * 7u + 0x30u + k);
        sv_poke(c, 0xE000, src, 48);
        c->bc = BC[k & 7u]; c->hl = 0xE000; c->de = (uint16_t)(k * 0x0F3Bu); c->af = (uint16_t)(k * 0x2B3Fu);
        snprintf(c->label, sizeof c->label, "BC %u", c->bc);
    }
}
static void k_19fb(void)                  /* 0x19FB: E_LINE's text (at the start's E_LINE): a line number or not; FLAGS run or
                                         * syntax */
{
    static const uint8_t T[][7] = {{'5', 0x0D, 0x80}, {'1', '2', '3', ' ', 0x0D, 0x80}, {0x0D, 0x80}, {'a', 0x0D, 0x80}, {'9', '9', '9', '9', 0x0D, 0x80}, {'0', 0x0D, 0x80},
                                   {'3', '0', '0', 0x0D, 0x80}, {'2', '1', '0', '0', 0x0D, 0x80}, {'8', '4', '4', '8', 0x0D, 0x80}, {'6', '5', '5', '3', '5', 0x0D, 0x80},
                                   {'6', '5', '5', '3', '6', 0x0D, 0x80}, {'1', '2', 'a', 0x0D, 0x80}, {'1', '0', '0', '0', '0', 0x0D, 0x80},
                                   {'3', '2', '7', '6', '7', 0x0D, 0x80}, {'6', '1', '4', '3', '9', 0x0D, 0x80}, {'6', '1', '4', '4', '0', 0x0D, 0x80}};
    for (uint32_t k = 0; k < 32u; k++) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)(k & 1u ? 0x8C : 0x0C), el[2];
        el[0] = (uint8_t)(boot_ram[0][0x5C59u - 0x4000u]); el[1] = (uint8_t)(boot_ram[0][0x5C5Au - 0x4000u]);
        sv_poke(c, (uint16_t)(el[0] | el[1] << 8), T[k % 16u], 7); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = (uint16_t)(k * 0x2B3Fu); c->bc = (uint16_t)(0x1234u + k); c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "%.5s fl %02X", T[k % 16u][0] == 0x0D ? "~" : (const char *)T[k % 16u], fl);
    }
}
static void k_2207(void)                  /* 0x2207: A a colour control (10-15), its value n on the calculator stack (0-9, 255)
                                         * */
{
    static const uint8_t V[] = {0, 1, 2, 7, 8, 9, 3, 255};
    for (uint32_t k = 0; k < 24u; k++) {
        case_t *c = add("");
        uint8_t v = V[k & 7u];
        c->nstk = 1; c->stkv[0] = 0; c->stkv[1] = 0; c->stkv[2] = v; c->stkv[3] = 0; c->stkv[4] = 0;
        c->af = (uint16_t)((0x10u + k % 6u) << 8 | 0x81u); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "A %02X n %u", c->af >> 8, v);
    }
}
static void k_0a9b(void)                  /* 0x0A9B: D and E small (a line and a column?), A and HL varied, upper or lower */
{
    for (uint32_t k = 0; k < 16u; k++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(k & 1u);
        sv_poke(c, 0x5C3C, &tv, 1);
        c->bc = (uint16_t)((k >> 1) << 8 | (k * 3u & 0x1Fu)); c->af = (uint16_t)((k * 0x23u & 0xFFu) << 8 | 0x22u);
        c->hl = (uint16_t)(0x0010u + k); c->de = (uint16_t)(k * 0x0101u);
        snprintf(c->label, sizeof c->label, "tv %u BC %04X", tv, c->bc);
    }
}
static void k_1ef9(void)                  /* 0x1EF9: a line number on the calculator stack, DE the harness's return (TEST-ROOM's
                                         * RET goes there), HL varied */
{
    static const uint16_t V[] = {0, 10, 9999, 61439, 5, 100};   /* (no report case: its ERR_SP is the pushed HL) */
    for (uint32_t k = 0; k < 6u; k++) {
        case_t *c = add("");
        uint16_t v = V[k];
        c->nstk = 1; c->stkv[0] = 0; c->stkv[1] = 0; c->stkv[2] = (uint8_t)v; c->stkv[3] = (uint8_t)(v >> 8); c->stkv[4] = 0;
        c->de = 0xF000; c->hl = (uint16_t)(0x1234u + k * 0x1111u); c->af = (uint16_t)(k * 0x2B3Fu); c->bc = (uint16_t)(k * 0x1D07u);
        snprintf(c->label, sizeof c->label, "n %u", v);
    }
}
static void k_2538(void)                  /* 0x2538 (SCREEN$ of line B column C): CHARS in RAM (DF00: ' ' at E000 blank, '!'
                                         * and 'A' patterned), the cells: blank, '!' drawn, 'A' inverse, an unknown pattern;
                                         * B and C in range or past it */
{
    static const uint8_t BC[][2] = {{0, 0}, {2, 3}, {5, 10}, {12, 12}, {7, 31}, {23, 0}, {24, 0}, {0, 32}};
    static const uint8_t CELL[3][3] = {{2, 3, 0}, {5, 10, 1}, {12, 12, 2}};   /* (line, column, what: '!' / '"' inverse /
                                         * junk) */
    uint8_t font[24] = {0};
    for (uint32_t r = 0; r < 8u; r++) { font[8 + r] = (uint8_t)(0x18u << (r & 3u)); font[16 + r] = (uint8_t)(0x81u >> (r & 1u)); }
    for (uint32_t k = 0; k < 8u; k++) {
        case_t *c = add("");
        uint8_t chars[2] = {0x00, 0xDF};
        sv_poke(c, 0xE000, font, 24);   /* (' ' blank, '!', '"': CHARS + 32 * 8 = E000) */
        sv_poke(c, 0x5C36, chars, 2);
        for (uint32_t q = 0; q < 3u; q++) {
            uint32_t y = CELL[q][0], x = CELL[q][1], w = CELL[q][2];
            uint8_t v[8];
            for (uint32_t r = 0; r < 8u; r++)
                v[r] = w == 0u ? font[8 + r] : w == 1u ? (uint8_t)~font[16 + r] : (uint8_t)(0x5Au + r * 3u);
            if (q == 0u || (q == 1u && k == 2u) || (q == 2u && k == 3u))   /* (18 pokes at most) */
                for (uint32_t r = 0; r < 8u; r++)
                    sv_poke(c, (uint16_t)(0x4000u | ((y & 0x18u) << 8) | (r << 8) | ((y & 7u) << 5) | x), &v[r], 1);
        }
        c->bc = (uint16_t)(BC[k][1] << 8 | BC[k][0]);   /* (B the column, C the line: measured) */
        c->af = (uint16_t)(k * 0x2B3Fu); c->de = (uint16_t)(k * 0x0F3Bu); c->hl = (uint16_t)(k * 0x3C21u);
        snprintf(c->label, sizeof c->label, "line %u col %u", BC[k][0], BC[k][1]);
    }
    for (uint32_t k = 0; k < 3u; k++) {   /* (a cell matching '!' for 4 rows, 1 row, and '"' inverse for 3, then not) */
        case_t *c = add("");
        uint8_t chars[2] = {0x00, 0xDF};
        uint32_t good = k == 0u ? 4u : k == 1u ? 1u : 3u;
        sv_poke(c, 0xE000, font, 24); sv_poke(c, 0x5C36, chars, 2);
        for (uint32_t r = 0; r < 8u; r++) {
            uint8_t v = r < good ? (k == 2u ? (uint8_t)~font[16 + r] : font[8 + r]) : (uint8_t)(0x33u + r);
            sv_poke(c, (uint16_t)(0x4000u | (r << 8) | (4u << 5) | 6u), &v, 1);   /* (line 4, column 6) */
        }
        c->bc = (uint16_t)(6u << 8 | 4u); c->af = (uint16_t)(k * 0x2B3Fu); c->de = 0x1111; c->hl = 0x2222;
        snprintf(c->label, sizeof c->label, "%u rows of %s", good, k == 2u ? "\"inv" : "!");
    }
}
static void k_1ff8(void);
static void k_0a07(void)                  /* 0x0A07: 0x1FF8's states, A 0D, BC the current channel's position */
{
    uint32_t i, n = ncs;
    k_1ff8();
    for (i = n; i < ncs; i++) {
        uint32_t lo = 0;
        for (uint32_t p = 0; p < cs[i].npoke; p++) if (cs[i].poke[p].a == 0x5C3Cu) lo = cs[i].poke[p].v[0] & 1u;
        for (uint32_t p = 0; p < cs[i].npoke; p++)
            if (cs[i].poke[p].a == (lo ? 0x5C8Au : 0x5C88u)) cs[i].bc = (uint16_t)(cs[i].poke[p].v[1] << 8 | cs[i].poke[p].v[0]);
        cs[i].af = (uint16_t)(0x0D00u | (cs[i].af & 0xFFu));
    }
}
static void k_0a5f(void)                  /* 0x0A5F (PRINT's comma): BC and S_POSN varied (neither used), the census's A DE HL */
{
    static const uint16_t BC[] = {0x1821, 0x1820, 0x1812, 0x1811, 0x1810, 0x1802, 0x1801, 0x1721};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t sp[2] = {(uint8_t)(i < 8u ? 0x21 : 0x05), 0x18};
        sv_poke(c, 0x5C88, sp, 2);
        c->af = 0x0618; c->bc = BC[i % 8u]; c->de = 0x5CB7; c->hl = 0x50C0;
        snprintf(c->label, sizeof c->label, "BC %04X S_POSN %02X%02X", c->bc, sp[1], sp[0]);
    }
}
static void k_0a8a_n(uint32_t from, uint32_t to)   /* 0x0A8A: TVDATA a colour control (10-15) and A its value (0-9)
                                         * (cases 0-59), then AT and TAB (60-71); DE the channel's output address (0x09F4,
                                         * PRINT-OUT's) */
{
    for (uint32_t i = from; i < to; i++) {
        case_t *c = add("");
        uint8_t tv[2];
        if (i < 60u) { tv[0] = (uint8_t)(0x10u + i / 10u); tv[1] = 0; c->af = (uint16_t)((i % 10u) << 8 | 0x5Cu); }
        else { tv[0] = (uint8_t)(i < 66u ? 0x16u : 0x17u); tv[1] = (uint8_t)(i % 3u); c->af = (uint16_t)((i % 6u) * 5u << 8 | 0x5Cu); }
        sv_poke(c, 0x5C0E, tv, 2);
        c->bc = 0x1821; c->de = 0x09F4; c->hl = 0xFEE4;
        snprintf(c->label, sizeof c->label, "TVDATA %02X %02X A %u", tv[0], tv[1], c->af >> 8);
    }
}
static void k_0a8a(void) { k_0a8a_n(0, 60); }
static void k_0a8a_at(void) { k_0a8a_n(60, 72); }   /* (AT, TAB: measured only; AT on the lower screen's line 2 makes the
                                         * original's lower screen bigger, ZX/FM's not) */
static void k_1c82(void)                  /* 0x1C82 (EXPT-1NUM) in run mode: an expression at CH_ADD (E000), numbers with their
                                         * hidden forms: 2+3, 7 then ':', 10*4 then ',', (5); a string (report C) measured by
                                         * 1C82-S */
{
    static const uint8_t E0[] = {'2', 0x0E, 0, 0, 2, 0, 0, '+', '3', 0x0E, 0, 0, 3, 0, 0, 0x0D};
    static const uint8_t E1[] = {'7', 0x0E, 0, 0, 7, 0, 0, ':', 0xF5, 0x0D};
    static const uint8_t E2[] = {'1', '0', 0x0E, 0, 0, 10, 0, 0, '*', '4', 0x0E, 0, 0, 4, 0, 0, ',', '1', 0x0E, 0, 0, 1, 0, 0, 0x0D};
    static const uint8_t E3[] = {'(', '5', 0x0E, 0, 0, 5, 0, 0, ')', 0x0D};
    static const uint8_t E4[] = {'9', 0x0E, 0, 0, 9, 0, 0, '/', '2', 0x0E, 0, 0, 2, 0, 0, '-', '1', 0x0E, 0, 0, 1, 0, 0, ')', 0x0D};
    static const uint8_t *const E[] = {E0, E1, E2, E3, E4};
    static const uint8_t N[] = {sizeof E0, sizeof E1, sizeof E2, sizeof E3, sizeof E4};
    for (uint32_t i = 0; i < 5u; i++) {
        case_t *c = add("");
        uint8_t ch[2] = {0x00, 0xE0}, fl = 0x8C;
        sv_poke(c, 0xE000, E[i], N[i]); sv_poke(c, 0x5C5D, ch, 2); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = 0x1234; c->bc = 0x5678; c->de = 0x9ABC; c->hl = 0xDEF0;
        snprintf(c->label, sizeof c->label, "expression %u", i);
    }
}
static void k_1c7a(void)                  /* 0x1C7A in run mode: two expressions at CH_ADD (E000) with a comma between, then
                                         * ENTER, ':' or ')'; one without the comma (report C) */
{
    static const uint8_t E0[] = {'2', 0x0E, 0, 0, 2, 0, 0, ',', '3', 0x0E, 0, 0, 3, 0, 0, 0x0D};
    static const uint8_t E1[] = {'1', '0', 0x0E, 0, 0, 10, 0, 0, '*', '4', 0x0E, 0, 0, 4, 0, 0, ',', '1', 0x0E, 0, 0, 1, 0, 0, ':', 0xF5, 0x0D};
    static const uint8_t E2[] = {'(', '5', 0x0E, 0, 0, 5, 0, 0, ')', ',', '9', 0x0E, 0, 0, 9, 0, 0, '/', '2', 0x0E, 0, 0, 2, 0, 0, ')', 0x0D};
    static const uint8_t E3[] = {'7', 0x0E, 0, 0, 7, 0, 0, 0x0D};
    static const uint8_t E4[] = {'7', 0x0E, 0, 0, 7, 0, 0, ';', '1', 0x0E, 0, 0, 1, 0, 0, 0x0D};
    static const uint8_t *const E[] = {E0, E1, E2, E3, E4};
    static const uint8_t N[] = {sizeof E0, sizeof E1, sizeof E2, sizeof E3, sizeof E4};
    for (uint32_t i = 0; i < 5u; i++) {
        case_t *c = add("");
        uint8_t ch[2] = {0x00, 0xE0}, fl = 0x8C;
        sv_poke(c, 0xE000, E[i], N[i]); sv_poke(c, 0x5C5D, ch, 2); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = 0x1234; c->bc = 0x5678; c->de = 0x9ABC; c->hl = 0xDEF0;
        snprintf(c->label, sizeof c->label, "expressions %u", i);
    }
}
static void k_2070h(void)                 /* 0x2070 with A '#' at CH_ADD (E000): #0 to #3, #2+1, #16 (report O), then ENTER /
                                         * ';'; run mode and syntax */
{
    static const uint8_t N[] = {0, 1, 2, 3, 16, 2};
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        uint8_t t[9] = {'#', (uint8_t)('0' + (N[i % 6u] % 10u)), 0x0E, 0, 0, N[i % 6u], 0, 0, (uint8_t)(i & 1u ? ';' : 0x0D)};
        uint8_t ch[2] = {0x00, 0xE0}, fl = (uint8_t)(i < 6u ? 0x8C : 0xCC);
        sv_poke(c, 0xE000, t, 9); sv_poke(c, 0x5C5D, ch, 2); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = 0x2300u | (i * 0x11u & 0xFFu); c->bc = 0x5678; c->de = 0x9ABC; c->hl = 0xDEF0;
        snprintf(c->label, sizeof c->label, "#%u fl %02X", N[i % 6u], fl);
    }
}
static void k_24fb(void)                  /* 0x24FB (SCANNING) in run mode: 2+3, "ab", "xyz"(2) then ',', 7 and "q" before
                                         * each kind of ending (the harness's state has no work space for a string made:
                                         * "a"+"b" and STR$ not measured) */
{
    static const uint8_t E0[] = {'2', 0x0E, 0, 0, 2, 0, 0, '+', '3', 0x0E, 0, 0, 3, 0, 0, 0x0D};
    static const uint8_t E1[] = {'"', 'a', 'b', '"', 0x0D};
    static const uint8_t E2[] = {'"', 'x', 'y', 'z', '"', '(', '2', 0x0E, 0, 0, 2, 0, 0, ')', ',', 0x0D};
    static const uint8_t *const E[] = {E0, E1, E2};
    static const uint8_t N[] = {sizeof E0, sizeof E1, sizeof E2};
    static const uint8_t T[] = {0x0D, ':', ',', ';', ')', 0xCB, 0xCC, 0xCD};
    for (uint32_t i = 0; i < 3u + 16u; i++) {
        case_t *c = add("");
        uint8_t ch[2] = {0x00, 0xE0}, fl = 0x8C, e[12];
        if (i < 3u) { sv_poke(c, 0xE000, E[i], N[i]); snprintf(c->label, sizeof c->label, "expression %u", i); }
        else {
            uint32_t k = i - 3u, n;
            if (k < 8u) { e[0] = '7'; e[1] = 0x0E; e[2] = 0; e[3] = 0; e[4] = 7; e[5] = 0; e[6] = 0; n = 7; }
            else { e[0] = '"'; e[1] = 'q'; e[2] = '"'; n = 3; }
            e[n] = T[k % 8u]; e[n + 1u] = 0x0D;
            sv_poke(c, 0xE000, e, (uint8_t)(n + 2u));
            snprintf(c->label, sizeof c->label, "%s then %02X", k < 8u ? "7" : "\"q\"", T[k % 8u]);
        }
        sv_poke(c, 0x5C5D, ch, 2); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = 0x1234; c->bc = 0x5678; c->de = 0x9ABC; c->hl = 0xDEF0;
    }
}
static void k_ld(void);
static void k_335b(void)                  /* 0x335B from machine code at E100: 5 and 7 stacked, then CALL 335B (or a RET to
                                         * it) with literals after: an operation, end-calc; the result to BC */
{
    static const uint8_t OP[] = {0x0F, 0x03, 0x04, 0x05, 0x01, 0x31, 0x2A, 0xA1};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t m[] = {0x3E, 5, 0xCD, 0x28, 0x2D, 0x3E, 7, 0xCD, 0x28, 0x2D, 0xCD, 0x5B, 0x33, 0x0F, 0x38, 0xCD, 0xA2, 0x2D, 0xC9};
        m[13] = OP[i % 8u];
        if (i >= 8u) {
            uint8_t s[] = {0x3E, 5, 0xCD, 0x28, 0x2D, 0x3E, 7, 0xCD, 0x28, 0x2D, 0x21, 0x13, 0xE1, 0xE5, 0x21, 0x5B, 0x33, 0xE5,
                           0xC9, 0x00, 0x38, 0xCD, 0xA2, 0x2D, 0xC9};   /* (the RET to 335B: its literals at E113) */
            s[19] = OP[i % 8u];
            sv_poke(c, 0xE100, s, sizeof s);
        } else sv_poke(c, 0xE100, m, sizeof m);
        c->bc = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "%s op %02X", i < 8u ? "CALL" : "RET", OP[i % 8u]);
    }
}
static void k_22f0(void)                  /* 0x22F0: HL on the screen, A random, B 1-8 and any, P_FLAG's paths */
{
    static const uint8_t PF[] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x40, 0x50, 0x03};
    for (uint32_t i = 0; i < 96u; i++) {
        case_t *c = add("");
        uint8_t pf = PF[i % 8u];
        uint32_t b = i < 64u ? 1u + (i / 8u) : (uint32_t)(rn() & 0xFFu);
        sv_poke(c, 0x5C91, &pf, 1);
        c->pattern = 1;
        c->af = (uint16_t)rn(); c->bc = (uint16_t)(b << 8 | (rn() & 0xFFu)); c->de = (uint16_t)rn(); c->hl = (uint16_t)(0x4000u + rn() % 0x1800u);
        snprintf(c->label, sizeof c->label, "B %u P_FLAG %02X", b, pf);
    }
}
static void k_0708(void)                  /* 0708 as adventure systems call it: IX a header (CODE "TEST", 16 bytes from 9000),
                                         * their registers */
{
    static const uint8_t HDR[17] = {3, 'T', 'E', 'S', 'T', ' ', ' ', ' ', ' ', ' ', ' ', 16, 0, 0, 0x90, 0, 0x80};
    static const uint16_t R[6][4] = {{0x5008, 0x0000, 0x0012, 0x0000}, {0xFF01, 0x0000, 0x0000, 0x0000},
                                     {0x005C, 0x0000, 0x800B, 0x0000}, {0x005C, 0x0000, 0x0000, 0x0000},
                                     {0x0001, 0x0000, 0x0005, 0x0000}, {0xFF01, 0x0000, 0x0005, 0x0000}};
    for (uint32_t i = 0; i < 6u; i++) {
        case_t *c = add("");
        uint8_t d[16];
        for (uint32_t k = 0; k < 16u; k++) d[k] = (uint8_t)(k * 17u + 1u);
        sv_poke(c, 0x8000, HDR, 17); sv_poke(c, 0x9000, d, 16);
        c->af = R[i][0]; c->bc = R[i][1]; c->de = R[i][2]; c->hl = R[i][3]; c->ix = (uint16_t)(i < 4u ? 0x8000u : 0x9000u);
        c->di = 0; c->real = 1; zxk_set(&c->keys, ZK_ENTER, 1);   /* (a key held: "press any key"; the save at the
                                         * tape's own speed) */
        snprintf(c->label, sizeof c->label, "AF %04X DE %04X IX 8000", R[i][0], R[i][2]);
    }
}
static void k_cl_line_t(void)             /* CL-LINE's time: B 1-24, TV_FLAG bit 0 off / on */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint8_t b = (uint8_t)(i / 2u + 1u), tv = (uint8_t)(i & 1u), ap = 0x17, bd = 0x29;
        c->bc = (uint16_t)(b << 8); c->pattern = 1;
        sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C48, &bd, 1); sv_poke(c, 0x5C3C, &tv, 1);
        snprintf(c->label, sizeof c->label, "B %u TV %u", b, tv);
    }
}
static void k_cl_line2(void)              /* CL-LINE: B 1-24 over a patterned screen, ATTR_P / BORDCR / DF_SZ / TV_FLAG varied */
{
    for (uint32_t i = 0; i < 96u; i++) {
        case_t *c = add("");
        uint8_t b = (uint8_t)(i < 24u ? i + 1u : 1u + rn2() % 24u), ap = (uint8_t)(i < 24u ? 0x17 : rn2()), bd = (uint8_t)(i < 24u ? 0x29 : rn2()),
                df = (uint8_t)(i < 48u ? 2 : 1 + rn2() % 23u), tv = (uint8_t)(i & 1u ? rn2() : 0);
        c->bc = (uint16_t)(b << 8 | (rn2() & 0xFFu)); c->af = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        c->pattern = 1;
        sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C48, &bd, 1); sv_poke(c, 0x5C6B, &df, 1); sv_poke(c, 0x5C3C, &tv, 1);
        snprintf(c->label, sizeof c->label, "B %u AP %02X BD %02X DF %u TV %02X", b, ap, bd, df, tv);
    }
}
static void sv_poke(case_t *c, uint16_t a, const uint8_t *v, uint8_t n)
{
    if (c->npoke >= sizeof c->poke / sizeof c->poke[0] || n > sizeof c->poke[0].v) { fprintf(stderr, "entry_host: too many pokes\n"); exit(3); }
    c->poke[c->npoke].a = a; c->poke[c->npoke].n = n; memcpy(c->poke[c->npoke].v, v, n); c->npoke++; }
static void k_temps(void)                 /* TEMPS: TV_FLAG's lower bit, ATTR_P / MASK_P / P_FLAG, BORDCR varied */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u ? 0x01 : 0x00), ap = (uint8_t)rn(), mp = (uint8_t)rn(), pf = (uint8_t)rn(), bd = (uint8_t)rn();
        if (i < 8u) { ap = 0x38; mp = 0; pf = (uint8_t)(i * 0x11u); bd = 0x38; }
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C8E, &mp, 1); sv_poke(c, 0x5C91, &pf, 1); sv_poke(c, 0x5C48, &bd, 1);
        { uint8_t mt = (uint8_t)rn(); sv_poke(c, 0x5C90, &mt, 1); }   /* (MASK_T before: the lower screen's left or not) */
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "tv %u ap %02X mp %02X pf %02X bd %02X", tv, ap, mp, pf, bd);
    }
}
static void k_cl_set(void)                /* CL-SET: B the line (24 the top), TV_FLAG / DF_SZ */
{
    for (uint32_t b = 1; b <= 24u; b++) for (uint32_t lo = 0; lo < 2u; lo++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)lo, dsz = (uint8_t)(1u + (b % 7u));
        sv_poke(c, 0x5C3C, &tv, 1);
        sv_poke(c, 0x5C6B, &dsz, 1);
        c->bc = (uint16_t)(b << 8 | (rn() & 0xFFu)); c->af = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "B %u lower %u", b, lo);
    }
}
static void k_cl_set_p(void)              /* CL-SET with the printer in use (FLAGS bit 1): B, C, PR_CC, P_POSN, TV_FLAG varied */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t fl = 0x0E, tv = (uint8_t)(i & 1u), pc[2], pp = (uint8_t)(i * 5u);
        pc[0] = (uint8_t)(i * 37u + 3u); pc[1] = (uint8_t)(i & 2u ? 0x5B : 0x7Au);
        sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C80, pc, 2); sv_poke(c, 0x5C7F, &pp, 1);
        c->bc = (uint16_t)((i % 25u) << 8 | (1u + (i * 7u) % 33u));
        c->af = (uint16_t)(i * 0x3B17u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "BC %04X prcc %02X%02X tv %u", c->bc, pc[1], pc[0], tv);
    }
}
static void k_0e9b(void)                  /* 0x0E9B (CL-ADDR from B): B every value, the others varied */
{
    for (uint32_t i = 0; i < 256u; i++) {
        case_t *c = add("");
        c->bc = (uint16_t)(i << 8 | ((i * 37u) & 0xFFu)); c->af = (uint16_t)(i * 0x3B17u); c->de = (uint16_t)(i * 0x0B71u + 0x1234u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "B %02X", i);
    }
}
static void k_22ce(void)                  /* 0x22CE: the screen patterned, B (y) and C (x) varied, some past 175 */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint32_t y = i < 44u ? (i * 41u) % 176u : 170u + i, x = (i * 97u + 3u) & 0xFFu;
        c->pattern = (uint8_t)(i & 1u ? 1 : 0);
        c->bc = (uint16_t)(y << 8 | x); c->af = (uint16_t)(i * 0x3B17u); c->de = (uint16_t)(i * 0x0B71u + 0x1234u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "x %u y %u pat %u", x, y, c->pattern);
    }
}
static void k_1f05(void)                  /* 0x1F05: BC from small to past the room below SP and past 64K */
{
    static const uint16_t B[] = {0x0000, 0x0005, 0x0014, 0x0100, 0x1000, 0x8000, 0x9A00, 0x9AD0, 0x9AE0, 0x9B00, 0xA000, 0xA331, 0xA332, 0xC000, 0xFFFF, 0x9ADF};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        c->bc = B[i]; c->af = (uint16_t)(i * 0x2B3Fu); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "BC %04X", c->bc);
    }
}
static void k_0adc(void)                  /* 0x0ADC: BC a position, HL a cell, TV_FLAG bit 0, FLAGS bit 1 and the carry varied */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u), fl = (uint8_t)(i & 2u ? 0x0E : 0x0C);
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1);
        c->bc = (uint16_t)((0x02u + i) << 8 | (0x21u - i)); c->hl = (uint16_t)(0x4800u + i * 0x23u);
        c->af = (uint16_t)(i * 0x2B3Fu ^ (i & 4u ? 1u : 0u)); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "tv %u fl %02X F %02X", tv, fl, c->af & 0xFFu);
    }
}
static void k_a_ram(void)                 /* A every value, F every 4th, HL in RAM (the RAM patterned from 5CCB) */
{
    for (uint32_t i = 0; i < 1024u; i++) {
        case_t *c = add("");
        c->fill = 1;
        c->af = (uint16_t)((i >> 2) << 8 | ((i & 3u) * 0x55u)); c->bc = (uint16_t)(i * 0x1F03u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(0x5CD0u + i);
        snprintf(c->label, sizeof c->label, "A %02X F %02X", i >> 2, c->af & 0xFFu);
    }
}
static void k_2d7f(void)                  /* 0x2D7F: HL at a small integer's 5 bytes (E000): its sign byte 00 / FF / other,
                                         * its two bytes varied; A and F too */
{
    static const uint8_t SG[] = {0x00, 0xFF, 0x01, 0x80};
    for (uint32_t i = 0; i < 64u; i++) {
        case_t *c = add("");
        uint8_t n[5] = {0, SG[i & 3u], (uint8_t)(i * 37u + 1u), (uint8_t)(i & 8u ? i * 11u : 0u), 0};
        sv_poke(c, 0xE000, n, 5);
        c->hl = 0xE000; c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "%02X %02X%02X", n[1], n[3], n[2]);
    }
}
static void k_a_ram_nh(void)              /* k_a_ram with A '#' (23) made 24: 0x2070's '#' measured by its own entry */
{
    uint32_t i, n = ncs;
    k_a_ram();
    for (i = n; i < ncs; i++) if ((cs[i].af >> 8) == 0x23u) cs[i].af = (uint16_t)(0x2400u | (cs[i].af & 0xFFu));
}
static void k_0b38(void)                  /* 0x0B38: B 80-8F (and others), A, C, HL varied */
{
    for (uint32_t i = 0; i < 32u; i++) {
        case_t *c = add("");
        c->bc = (uint16_t)((i < 16u ? 0x80u + i : (i * 37u) & 0xFFu) << 8 | (i * 13u & 0xFFu));
        c->af = (uint16_t)(i * 0x2B3Fu); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(0x4800u + i * 0x21u);
        snprintf(c->label, sizeof c->label, "B %02X", c->bc >> 8);
    }
}
static void k_0be4(void)                  /* 0x0BE4: HL across the display file, ATTR_T / MASK_T / P_FLAG varied, the screen
                                         * patterned */
{
    for (uint32_t i = 0; i < 32u; i++) {
        case_t *c = add("");
        uint8_t at = (uint8_t)(i * 29u + 7u), mk = (uint8_t)(i & 4u ? 0xF8u : i & 8u ? 0x07u : 0u), pf = (uint8_t)(i & 16u ? (i & 1u ? 0x10u : 0x40u) | (i & 2u ? 0x50u : 0u) : i & 2u ? 0x0Au : 0u);
        sv_poke(c, 0x5C8F, &at, 1); sv_poke(c, 0x5C90, &mk, 1); sv_poke(c, 0x5C91, &pf, 1);
        c->pattern = 1;
        c->hl = (uint16_t)(0x4000u + (i * 0x2B7u) % 0x1800u);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "HL %04X at %02X mk %02X pf %02X", c->hl, at, mk, pf);
    }
}
static void k_11a7(void)                  /* 0x11A7: the census's states (HL at an ENTER, and HL 5D8A: a long scan through the
                                         * start's RAM, reclaiming the 0E it meets) */
{
    static const uint16_t R[][4] = {{0x3119, 0x0035, 0x5C92, 0x5CCC}, {0x3518, 0x0035, 0x5D8D, 0x5D8A}, {0x0044, 0x1234, 0x5678, 0x5CCB}};
    for (uint32_t i = 0; i < 3u; i++) {
        case_t *c = add("");
        c->af = R[i][0]; c->bc = R[i][1]; c->de = R[i][2]; c->hl = R[i][3];
        snprintf(c->label, sizeof c->label, "HL %04X", c->hl);
    }
}
static void k_1ff2(void)                  /* 0x1FF2: A ')' or a letter, carry in or not, run mode or syntax */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)(i & 1u ? 0x8C : 0x0C);
        sv_poke(c, 0x5C3B, &fl, 1);
        c->af = (uint16_t)((i & 2u ? 0x29u : 0x41u + i) << 8 | (i & 4u ? 1u : 0u)); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "A %02X fl %02X", c->af >> 8, fl);
    }
}
static void k_204e(void)                  /* 0x204E: CH_ADD (E000) at ';' ',' '\'' 'a' ENTER ')' then 'b' ENTER, run mode and
                                         * syntax, upper screen */
{
    static const uint8_t C[] = {';', ',', '\'', 'a', 0x0D, ')', ':', 0x20};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t t[3] = {C[i & 7u], 'b', 0x0D}, ch[2] = {0x00, 0xE0}, fl = (uint8_t)(i & 8u ? 0x0C : 0x8C);
        sv_poke(c, 0xE000, t, 3); sv_poke(c, 0x5C5D, ch, 2); sv_poke(c, 0x5C3B, &fl, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "'%c' fl %02X", t[0] >= 0x20 ? t[0] : '~', fl);
    }
}
static void k_rst18(void)                 /* RST 18 / RST 20: CH_ADD (E000) at a letter, spaces, colour controls and their
                                         * values, AT, 0E, ENTER, other codes below 20 */
{
    static const uint8_t T[][6] = {{'a', 'b'}, {' ', 'a'}, {' ', ' ', ' ', 'b'}, {0x10, 0x02, 'a'}, {0x16, 0x01, 0x02, 'c'},
                                   {0x0E, 0, 0, 1, 0, 0}, {0x0D, 'a'}, {0x06, 'a'}, {0x01, 'a'}, {0x1F, 'a'}, {0x20, 0x11, 0x03, ' ', 'z'},
                                   {'"', 'a'}, {0x80, 'a'}, {0xA5, 'a'}, {0x17, 0x05, 0x00, 'd'}, {0x15, 0x01, 0x20, 'e'}};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t ch[2] = {0x00, 0xE0};
        sv_poke(c, 0xE000, T[i], 6); sv_poke(c, 0x5C5D, ch, 2);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "%02X %02X %02X", T[i][0], T[i][1], T[i][2]);
    }
}
static void k_rst18c(void)                /* RST 18: CH_ADD (E000) at each code 00-20 then 'q' 'q' 'a' (the values a code takes
                                         * pass over the 'q's) */
{
    for (uint32_t i = 0; i < 0x21u; i++) {
        case_t *c = add("");
        uint8_t t[4] = {(uint8_t)i, 'q', 'q', 'a'}, ch[2] = {0x00, 0xE0};
        sv_poke(c, 0xE000, t, 4); sv_poke(c, 0x5C5D, ch, 2);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "code %02X", i);
    }
}
static void k_calc2(void)                 /* two numbers at E000 (HL) and E005 (DE): small integers and 5-byte forms, zero and
                                         * not, positive and negative */
{
    static const uint8_t N[8][5] = {{0, 0, 0, 0, 0}, {0, 0, 5, 0, 0}, {0, 0xFF, 0xFB, 0xFF, 0}, {0x81, 0x40, 0, 0, 0},
                                    {0x82, 0xC0, 0, 0, 0}, {0, 0, 0x34, 0x12, 0}, {0x90, 0x12, 0x34, 0x56, 0x78}, {0x7F, 0x00, 0, 0, 1}};
    for (uint32_t i = 0; i < 64u; i++) {
        case_t *c = add("");
        sv_poke(c, 0xE000, N[i & 7u], 5); sv_poke(c, 0xE005, N[i >> 3], 5);
        c->hl = 0xE000; c->de = 0xE005; c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u);
        snprintf(c->label, sizeof c->label, "x %u y %u", i & 7u, i >> 3);
    }
}
static void k_1f5a(void)                  /* 0x1F5A: no key or each half-row's bit-0 key held, A (a port's high byte?) and the
                                         * carry varied */
{
    static const uint8_t K[] = {0xFF, ZK_CAPS, ZK_A, ZK_Q, ZK_1, ZK_0, ZK_P, ZK_ENTER, ZK_SPACE, ZK_Z};
    static const uint8_t A[] = {0x00, 0x7F, 0xFE, 0xFF, 0x55};
    for (uint32_t i = 0; i < 50u; i++) {
        case_t *c = add("");
        uint32_t k = K[i % 10u];
        if (k != 0xFFu) zxk_set(&c->keys, k, 1);
        c->af = (uint16_t)(A[i / 10u] << 8 | (i & 1u ? 0x45u : 0x18u)); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC;
        snprintf(c->label, sizeof c->label, "key %s A %02X F %02X", k == 0xFFu ? "-" : ZK_NAME[k], A[i / 10u], c->af & 0xFFu);
    }
}
static void k_15ef(void)                  /* 0x15EF: A 0-9 (and 10, 17: past the digits), upper or lower screen, DE / HL varied */
{
    static const uint8_t A[] = {0, 1, 5, 9, 10, 17, 3, 7};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i >> 3);
        sv_poke(c, 0x5C3C, &tv, 1);
        c->af = (uint16_t)(A[i & 7u] << 8 | (i * 0x15u & 0xFFu)); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "A %u tv %u", A[i & 7u], tv);
    }
}
static void k_2314(void)                  /* 0x2314: one number on the calculator stack: 0, 5, 255, 256, -5, -255, 2.5, -1 */
{
    static const uint8_t N[8][5] = {{0, 0, 0, 0, 0}, {0, 0, 5, 0, 0}, {0, 0, 0xFF, 0, 0}, {0, 0, 0, 1, 0}, {0, 0xFF, 0xFB, 0xFF, 0},
                                    {0, 0xFF, 0x01, 0xFF, 0}, {0x82, 0x20, 0, 0, 0}, {0, 0xFF, 0xFF, 0xFF, 0}};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        c->nstk = 1; memcpy(c->stkv, N[i & 7u], 5);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "n %u", i & 7u);
    }
}
static void k_207c(void)                  /* 0x207C: a stream on the calculator stack: 0-3, 4 and 15 (not open), 16, 256 */
{
    static const uint16_t V[] = {0, 1, 2, 3, 4, 15, 16, 256};
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        c->nstk = 1; c->stkv[0] = 0; c->stkv[1] = 0; c->stkv[2] = (uint8_t)V[i]; c->stkv[3] = (uint8_t)(V[i] >> 8); c->stkv[4] = 0;
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "#%u", V[i]);
    }
}
static void k_1a28(void)                  /* 0x1A28: HL at a line number's two bytes (high first) at E000: 10, 1000, 9999,
                                         * 8000h, 5; upper and lower screen */
{
    static const uint16_t V[] = {10, 1000, 9999, 0x8000, 5, 0, 1, 2, 9, 20, 90, 100, 200, 900, 2000, 9000, 1001, 1010, 1100, 101};
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint8_t n[2] = {(uint8_t)(V[i % 20u] >> 8), (uint8_t)V[i % 20u]}, tv = (uint8_t)(i / 20u), chars[2] = {0x00, 0xDF}, f[48];
        for (uint32_t k = 0; k < 16u; k++) {   /* (a font in RAM: CHARS DF00, each character's 8 bytes its code: the ROMs'
                                         * own fonts differ) */
            for (uint32_t j = 0; j < 48u; j++) f[j] = (uint8_t)(32u + (k * 48u + j) / 8u);
            sv_poke(c, (uint16_t)(0xE000u + k * 48u), f, 48);
        }
        sv_poke(c, 0x5C36, chars, 2);
        sv_poke(c, 0xE800, n, 2); sv_poke(c, 0x5C3C, &tv, 1);
        c->hl = 0xE800; c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "n %u tv %u", V[i % 20u], tv);
    }
}
static void k_15f2(void)                  /* 0x15F2: A printable characters, upper and lower screen */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u);
        sv_poke(c, 0x5C3C, &tv, 1);
        c->af = (uint16_t)((0x41u + i * 5u) << 8 | (i * 0x15u & 0xFFu)); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "'%c' tv %u", 0x41u + i * 5u, tv);
    }
}
static void k_1eed(void)                  /* 0x1EED (GO SUB): the line on the calculator stack, PPC and SUBPPC varied; the
                                         * harness's return is popped into DE, where TEST-ROOM's RET then goes */
{
    static const uint16_t V[] = {10, 100, 9999, 1};
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        uint16_t v = V[i & 3u];
        uint8_t ppc[2] = {(uint8_t)(i * 13u + 5u), (uint8_t)(i & 1u)}, sub = (uint8_t)(i + 1u);
        c->nstk = 1; c->stkv[0] = 0; c->stkv[1] = 0; c->stkv[2] = (uint8_t)v; c->stkv[3] = (uint8_t)(v >> 8); c->stkv[4] = 0;
        sv_poke(c, 0x5C45, ppc, 2); sv_poke(c, 0x5C47, &sub, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "n %u ppc %02X%02X sub %u", v, ppc[1], ppc[0], sub);
    }
}
static void k_1661(void)                  /* 0x1661: BC 0-40 bytes moved down from HL (E000 on, patterned) to DE (E100 on) */
{
    static const uint16_t B[] = {1, 2, 5, 17, 40, 3, 9, 33};
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        uint8_t src[48];
        for (uint32_t j = 0; j < 48u; j++) src[j] = (uint8_t)(j * 11u + i + 1u);
        sv_poke(c, 0xE000, src, 48);
        c->bc = B[i]; c->hl = (uint16_t)(0xE000u + B[i] - 1u + (i & 1u)); c->de = (uint16_t)(0xE100u + B[i] + 3u);
        c->af = (uint16_t)(i * 0x2B3Fu);
        snprintf(c->label, sizeof c->label, "BC %u", B[i]);
    }
}
static void k_1e6c(void)                  /* 0x1E6C / 0x1E73: HL a line (0 to F0xx), D a statement, NSPPC FF */
{
    static const uint16_t V[] = {1, 20, 9999, 0xEFFF, 0xF000, 0x0102, 0x1F5E, 300};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t ns = 0xFF;
        sv_poke(c, 0x5C44, &ns, 1);
        c->hl = V[i & 7u]; c->de = (uint16_t)((i >> 1) << 8 | 0x46u); c->bc = 0x1B76; c->af = (uint16_t)(i * 0x2B3Fu);
        snprintf(c->label, sizeof c->label, "HL %04X D %u", c->hl, c->de >> 8);
    }
}
static void k_0d9f(void)                  /* 0x0D9F / 0x0DCF: HL a channel's output word (K 5CB6, S 5CBB), DE an address,
                                         * TV_FLAG and DF_SZ varied */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u), dsz = (uint8_t)(i & 2u ? 3 : 2);
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C6B, &dsz, 1);
        c->hl = (uint16_t)(i & 4u ? 0x5CBBu : 0x5CB6u); c->de = (uint16_t)(0x09F4u + i * 0x1111u);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u);
        snprintf(c->label, sizeof c->label, "HL %04X tv %u df %u", c->hl, tv, dsz);
    }
}
static void k_09fc(void)                  /* 0x09FC: A a control code 10-17 (and 06, 0D, 41), BC / DE / HL varied, upper or
                                         * lower */
{
    static const uint8_t A[] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x06, 0x0D, 0x41, 0x16};
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i / 12u);
        sv_poke(c, 0x5C3C, &tv, 1);
        c->af = (uint16_t)(A[i % 12u] << 8 | 0xA3u); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(0x4800u + i * 0x21u);
        snprintf(c->label, sizeof c->label, "A %02X tv %u", A[i % 12u], tv);
    }
}
static void k_16b3(void)                  /* 0x16B3: HL an editing area's start (5CCC to 5CD8), the others varied */
{
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        c->hl = (uint16_t)(0x5CCCu + i * 2u); c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "HL %04X", c->hl);
    }
}
static void k_2220(void)                  /* 0x2220: A 01 / 04 / 03 / 0C, D 0-2, P_FLAG 00 / FF */
{
    static const uint8_t A[] = {0x01, 0x04, 0x03, 0x0C};
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t pf = (uint8_t)(i & 1u ? 0xFFu : 0x00u);
        sv_poke(c, 0x5C91, &pf, 1);
        c->af = (uint16_t)(A[(i >> 1) & 3u] << 8 | 0x93u); c->de = (uint16_t)((i / 8u) << 8 | 0xA7u); c->bc = (uint16_t)(i * 0x1D07u); c->hl = 0xE012;
        snprintf(c->label, sizeof c->label, "A %02X D %u pf %02X", A[(i >> 1) & 3u], i / 8u, pf);
    }
}
static void k_1c22(void)                  /* 0x1C22: BC DE HL varied, FLAGS (bits 6, 7) and FLAGX (bits 0, 1, 5, 7) varied */
{
    static const uint8_t FL[] = {0x0C, 0x4C, 0x8C, 0xCC}, FX[] = {0x00, 0x01, 0x02, 0x20, 0x80, 0xA3};
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t fl = FL[i & 3u], fx = FX[i / 4u];
        sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C71, &fx, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(0xCC66u + i * 0x101u); c->de = (uint16_t)(0x66F8u + i * 0x111u); c->hl = (uint16_t)(0x7929u + i * 0x21u);
        snprintf(c->label, sizeof c->label, "fl %02X fx %02X", fl, fx);
    }
}
static void k_2bec(void)                  /* 0x2BEC: PROG, VARS, E_LINE, WORKSP, CH_ADD all different */
{
    for (uint32_t i = 0; i < 4u; i++) {
        case_t *c = add("");
        uint8_t p[2] = {(uint8_t)(0x10u + i), 0x91}, v[2] = {(uint8_t)(0x20u + i), 0x92}, e[2] = {(uint8_t)(0x30u + i), 0x93}, w[2] = {(uint8_t)(0x40u + i), 0x94}, ch[2] = {(uint8_t)(0x50u + i), 0x95};
        sv_poke(c, 0x5C53, p, 2); sv_poke(c, 0x5C4B, v, 2); sv_poke(c, 0x5C59, e, 2); sv_poke(c, 0x5C61, w, 2); sv_poke(c, 0x5C5D, ch, 2);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "set %u", i);
    }
}
static void k_regs_d(void)                /* registers only, varied without rn() */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "regs %u", i);
    }
}
static void k_006f(void)                  /* 0x006F: HL the caller's return (F000) or a RET at E000 */
{
    for (uint32_t i = 0; i < 8u; i++) {
        case_t *c = add("");
        uint8_t ret = 0xC9;
        if (i & 1u) sv_poke(c, 0xE000, &ret, 1);
        c->hl = (uint16_t)(i & 1u ? 0xE000u : 0xF000u);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "HL %04X", c->hl);
    }
}
static void k_1e67(void)                  /* 0x1E67: a number on the calculator stack (0 to 65535), run mode or not, NSPPC
                                         * FF or 3 */
{
    static const uint16_t V[] = {0, 10, 100, 9999, 61439, 61440, 65535, 1};
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint16_t v = V[i & 7u];
        uint8_t fl = (uint8_t)(i & 8u ? 0x0C : 0x8C), ns = (uint8_t)(i & 1u ? 0xFF : 0x03);
        c->nstk = 1; c->stkv[0] = 0; c->stkv[1] = 0; c->stkv[2] = (uint8_t)v; c->stkv[3] = (uint8_t)(v >> 8); c->stkv[4] = 0;
        sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C44, &ns, 1);
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "n %u fl %02X ns %02X", v, fl, ns);
    }
}
static void k_0030(void)                  /* RST 30 (BC-SPACES): BC 1 to 46 */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        c->bc = (uint16_t)(1u + i * 3u); c->af = (uint16_t)(i * 0x2B3Fu); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        c->nstk = (uint8_t)(i & 3u);
        for (uint32_t k = 0; k < c->nstk * 5u; k++) c->stkv[k] = (uint8_t)(k * 23u + i + 1u);
        snprintf(c->label, sizeof c->label, "BC %u stack %u", c->bc, c->nstk);
    }
}
static void k_35d0(void)                  /* 0x35D0: A every value */
{
    for (uint32_t i = 0; i < 256u; i += 5u) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)(i & 1u ? 0x4C : 0x8C);
        sv_poke(c, 0x5C3B, &fl, 1);
        c->af = (uint16_t)(i << 8 | ((i * 7u) & 0xFFu)); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu); c->hl = (uint16_t)(i * 0x3C21u);
        snprintf(c->label, sizeof c->label, "A %02X fl %02X", i, fl);
    }
}
static void k_1615(void)                  /* 0x1615: HL each of the start's channels (K S R P at 5CB6, 5CBB, 5CC0, 5CC5),
                                         * TV_FLAG, FLAGS, FLAGS2 and P_FLAG varied */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 4u ? 0x01 : 0x00), fl = (uint8_t)(i & 8u ? 0x2E : 0x0C), f2 = (uint8_t)(i & 4u ? 0x10 : 0x00), pf = (uint8_t)(i & 8u ? 0x0F : 0xA0);
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C6A, &f2, 1); sv_poke(c, 0x5C91, &pf, 1);
        c->hl = (uint16_t)(0x5CB6u + 5u * (i & 3u));
        c->af = (uint16_t)(i * 0x2B3Fu); c->bc = (uint16_t)(i * 0x1D07u); c->de = (uint16_t)(i * 0x0F3Bu);
        snprintf(c->label, sizeof c->label, "HL %04X tv %u fl %02X", c->hl, tv, fl);
    }
}
static void k_1ff8(void)                  /* 0x1FF8: TV_FLAG bit 0, DF_SZ, S_POSN and S_POSNL varied (FLAGS bit 1, the
                                         * printer's ENTER whatever the channel, not: RST 10's) */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u), dsz = (uint8_t)(i & 2u ? 3 : 2), fl = (uint8_t)(i & 4u ? 0x0D : 0x0C);
        uint8_t sp[2] = {(uint8_t)(0x21u - i), (uint8_t)(0x18u - (i & 7u))}, spl[2] = {(uint8_t)(0x21u - 2u * i), (uint8_t)(i & 8u ? 0x16 : 0x17)};
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C6B, &dsz, 1); sv_poke(c, 0x5C3B, &fl, 1);
        sv_poke(c, 0x5C88, sp, 2); sv_poke(c, 0x5C8A, spl, 2);
        c->af = (uint16_t)(i * 0x3B17u); c->bc = (uint16_t)(i * 0x1F03u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "tv %u df %u fl %02X sp %02X%02X spl %02X%02X", tv, dsz, fl, sp[1], sp[0], spl[1], spl[0]);
    }
}
static void k_0e88(void)                  /* 0x0E88: B, C, H and L each through all values, A F D E varied (no rn()) */
{
    for (uint32_t i = 0; i < 1024u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)(i * 0x3B17u); c->bc = (uint16_t)((i & 0xFFu) << 8 | ((i * 0x95u + (i >> 8)) & 0xFFu));
        c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(((i * 0x4Du + (i >> 8) * 0x11u) & 0xFFu) << 8 | ((i * 0x2Bu) & 0xFFu));
        snprintf(c->label, sizeof c->label, "BC %04X HL %04X", c->bc, c->hl);
    }
}
static void k_1ff8_lp(void)              /* 0x1FF8 with FLAGS bit 1 set, whatever the channel: the printer's line (cases 0-7
                                         * the printer attached, 8-15 none) */
{
    for (uint32_t i = 0; i < 16u; i++) {
        case_t *c = add("");
        uint8_t tv = (uint8_t)(i & 1u), dsz = (uint8_t)(i & 2u ? 3 : 2), fl = (uint8_t)(i & 4u ? 0x0F : 0x0E);
        uint8_t sp[2] = {(uint8_t)(0x21u - i), (uint8_t)(0x18u - (i & 7u))};
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C6B, &dsz, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C88, sp, 2);
        c->nolp = (uint8_t)(i >> 3);
        c->af = (uint16_t)(i * 0x3B17u); c->bc = (uint16_t)(i * 0x1F03u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "tv %u df %u fl %02X %s", tv, dsz, fl, c->nolp ? "no printer" : "printer");
    }
}
static void k_a_all_d(void)               /* A every value, F every 4th (no rn(): the later entries' cases kept) */
{
    for (uint32_t i = 0; i < 1024u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)((i >> 2) << 8 | ((i & 3u) * 0x55u)); c->bc = (uint16_t)(i * 0x1F03u); c->de = (uint16_t)(i * 0x0B71u); c->hl = (uint16_t)(i * 0x4E09u);
        snprintf(c->label, sizeof c->label, "A %02X F %02X", i >> 2, c->af & 0xFFu);
    }
}
static void k_a_all(void)                 /* A every value, F with carry set and reset */
{
    for (uint32_t i = 0; i < 512u; i++) { case_t *c = add(""); c->af = (uint16_t)((i >> 1) << 8 | (i & 1u ? 0xFFu : 0x00u)); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn(); snprintf(c->label, sizeof c->label, "A %02X F %02X", i >> 1, c->af & 0xFFu); }
}
static const char *regs_file;
static uint32_t regs_addr;
static void k_file(void)                  /* (--regs FILE: this entry's lines of it) */
{
    FILE *f = regs_file ? fopen(regs_file, "r") : 0;
    char line[256];
    unsigned a, af, bc, de, hl, ix;
    if (!f) return;
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "%x %x %x %x %x %x", &a, &af, &bc, &de, &hl, &ix) == 6 && a == regs_addr) {
            case_t *c = add("");
            c->af = (uint16_t)af; c->bc = (uint16_t)bc; c->de = (uint16_t)de; c->hl = (uint16_t)hl; c->ix = (uint16_t)ix;
            snprintf(c->label, sizeof c->label, "AF %04X BC %04X DE %04X HL %04X", af, bc, de, hl);
        }
    fclose(f);
}
static void k_pomsg(void)                 /* PO-MSG (0C0A): A the message, DE the table (the reports 1391, 1536, the tape's 09A1,
                                         * the keywords 0095, one in RAM) */
{
    static const uint16_t T[] = {0x1391, 0x1536, 0x09A1, 0x0095};
    static const uint8_t own[] = {0x80, 'H', 'E', 'L', 'L', 'O' | 0x80, 'A', 'B' | 0x80, ' ', 'C', 'D', ' ' | 0x80};
    uint32_t i;
    for (i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint32_t t = i < 30u ? 0u : i < 32u ? 1u : i < 36u ? 2u : 3u;
        uint32_t a = t == 0u ? i : t == 1u ? i - 30u : t == 2u ? i - 32u : (i - 36u) * 17u;
        c->af = (uint16_t)(a << 8 | 0x44u); c->de = T[t]; c->bc = 0x1234; c->hl = 0x5678;
        snprintf(c->label, sizeof c->label, "A %02X DE %04X", a, c->de);
    }
    for (i = 0; i < 4u; i++) {
        case_t *c = add("");
        sv_poke(c, 0xE000, own, sizeof own);
        c->af = (uint16_t)(i << 8 | 0x44u); c->de = 0xE000; c->bc = 0x1234; c->hl = 0x5678;
        snprintf(c->label, sizeof c->label, "A %02X DE E000 (own)", i);
    }
}
static void k_pofetch(void)               /* PO-FETCH (0B03): the position by the channel: FLAGS bit 1 (the printer), TV_FLAG
                                         * bit 0 (the lower screen); S_POSN, S_POSNL, P_POSN, DF_CC, DF_CCL, PR_CC varied */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)((rn() & ~2u) | (i & 1u ? 2u : 0u)), tv = (uint8_t)((rn() & ~1u) | (i & 2u ? 1u : 0u));
        uint8_t pos[2] = {(uint8_t)(1u + rn() % 33u), (uint8_t)(1u + rn() % 24u)}, posl[2] = {(uint8_t)(1u + rn() % 33u), (uint8_t)(1u + rn() % 24u)};
        uint8_t dfcc[2] = {(uint8_t)rn(), (uint8_t)(0x40u + rn() % 0x18u)}, dfccl[2] = {(uint8_t)rn(), (uint8_t)(0x40u + rn() % 0x18u)};
        uint8_t pp = (uint8_t)(1u + rn() % 33u), prcc[2] = {(uint8_t)rn(), 0x5B};
        sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C88, pos, 2); sv_poke(c, 0x5C8A, posl, 2);
        sv_poke(c, 0x5C84, dfcc, 2); sv_poke(c, 0x5C86, dfccl, 2); sv_poke(c, 0x5C7F, &pp, 1); sv_poke(c, 0x5C80, prcc, 2);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "fl %02X tv %02X", fl, tv);
    }
}
static void k_poattr(void)                /* PO-ATTR (0BDB): HL a picture byte's address (any), the cell's attribute, ATTR_T,
                                         * MASK_T, P_FLAG's INK 9 / PAPER 9 bits varied */
{
    for (uint32_t i = 0; i < 64u; i++) {
        case_t *c = add("");
        uint16_t hl = (uint16_t)(0x4000u + rn() % 0x1800u);
        uint16_t aa = (uint16_t)(0x5800u + ((hl >> 3) & 0x300u) + (hl & 0xFFu));
        uint8_t at = (uint8_t)rn(), tm[2] = {(uint8_t)rn(), (uint8_t)(i & 1u ? rn() : 0u)}, pf = (uint8_t)(rn() & 0xFFu);
        sv_poke(c, aa, &at, 1); sv_poke(c, 0x5C8F, tm, 2); sv_poke(c, 0x5C91, &pf, 1);
        c->hl = hl; c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "HL %04X at %02X t %02X m %02X p %02X", hl, at, tm[0], tm[1], pf);
    }
}
static void k_cd5(void)                   /* 0CD5: the census's contexts, the screen patterned; DF_SZ, B varied */
{
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        uint8_t df = (uint8_t)(2u + rn() % 12u), at = (uint8_t)rn(), bo = (uint8_t)rn(), ap = (uint8_t)rn(), atp[2] = {(uint8_t)rn(), (uint8_t)rn()};
        sv_poke(c, 0x5C6B, &df, 1); sv_poke(c, 0x5AE0, &at, 1); sv_poke(c, 0x5C48, &bo, 1); sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C8F, atp, 2);
        c->pattern = 1;
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "R DF_SZ %u at %02X bo %02X ap %02X t %02X", df, at, bo, ap, atp[0]);
    }
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        uint8_t df = (uint8_t)(2u + i % 4u);
        sv_poke(c, 0x5C6B, &df, 1);
        c->pattern = 1;
        c->af = (uint16_t)(i & 1u ? 0x0568u : 0x0768u); c->bc = (uint16_t)((1u + i / 4u) << 8 | 0x21u); c->de = 0x5B00; c->hl = 0x5AFF;
        snprintf(c->label, sizeof c->label, "DF_SZ %u B %u", df, 1u + i / 4u);
    }
}
static void k_a90_9(void)                 /* 0A90: INK / PAPER 9 and 8, FLASH / BRIGHT 8, with P_FLAG's bits set and clear */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint32_t l = 0x10u + (i % 4u), v = (i / 4u) & 1u ? 9u : 8u;
        uint8_t pf = (uint8_t)(i & 8u ? 0x50u | (rn() & 0xAFu) : rn() & 0xAFu), tm[2] = {(uint8_t)rn(), (uint8_t)rn()};
        if (l >= 0x12u) v = 8u;
        sv_poke(c, 0x5C91, &pf, 1); sv_poke(c, 0x5C8F, tm, 2);
        c->af = (uint16_t)(v << 8 | 0x44u); c->hl = (uint16_t)(rn() << 8 | l); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "L %02X A %02X t %02X m %02X p %02X", l, v, tm[0], tm[1], pf);
    }
}
static void k_a90_run(void);
static uint32_t a90_hi = 0x17u;           /* (k_a90's last code: 0x15 for the colours alone) */
static void k_a90_col(void) { a90_hi = 0x16u; k_a90_run(); a90_hi = 0x17u; }   /* (the colours and AT, measured exact) */
static void k_a90(void) { k_a90_run(); }
static void k_a90_run(void)               /* 0A90: L a control code (INK-OVER 0x10-0x15, AT 0x16, TAB 0x17), H its first operand, A
                                         * the operand: each code with A 0-11 and some beyond; P_FLAG, ATTR_T, MASK_T kept */
{
    static const uint8_t AV[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0x20, 0x1F, 0xFF};
    for (uint32_t l = 0x10u; l <= a90_hi; l++)
        for (uint32_t i = 0; i < sizeof AV; i++) {
            case_t *c;
            if (a90_hi == 0x16u && l == 0x16u && (AV[i] > 31u || (i * 5u) % 26u > 21u)) continue;   /* (AT's out of the screen: not yet) */
            c = add("");
            uint32_t h = l == 0x16u ? (i * 5u) % 26u : l == 0x17u ? i % 2u : (uint32_t)rn() & 0xFFu;
            uint8_t pf = (uint8_t)rn(), tm[2] = {(uint8_t)rn(), (uint8_t)rn()};
            sv_poke(c, 0x5C91, &pf, 1); sv_poke(c, 0x5C8F, tm, 2);
            if (l >= 0x16u) {           /* (AT, TAB on the upper screen, as programs' own channels print there: S open) */
                uint8_t cur[2] = {0xBB, 0x5C}, tv = 0, fl = 0;
                sv_poke(c, 0x5C51, cur, 2); sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1);
            }
            c->af = (uint16_t)(AV[i] << 8 | 0x44u); c->hl = (uint16_t)(h << 8 | l); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn();
            snprintf(c->label, sizeof c->label, "L %02X A %02X t %02X m %02X p %02X", l, AV[i], tm[0], tm[1], pf);
        }
}
static void k_ad9(void)                   /* 0AD9: a printable character A at the position BC / HL as PO-FETCH gives it, the upper
                                         * screen (S open): letters, a space, block graphics, UDGs, a keyword; columns 0-31
                                         * and the line's end (C 1) */
{
    static const uint8_t CH[] = {'A', 'z', ' ', '0', 0x80, 0x8F, 0x85, 0x90, 0xA4, 0xA5, 0xF5, 0xFE, 0x7F, 0x60};
    for (uint32_t i = 0; i < 3u * sizeof CH; i++) {
        case_t *c = add("");
        uint32_t ch = CH[i % sizeof CH], col = i / sizeof CH == 0u ? 0u : i / sizeof CH == 1u ? 13u : 31u, line = 5u;
        uint8_t cur[2] = {0xBB, 0x5C}, tv = 0, fl = 0, pos[2] = {(uint8_t)(33u - col), (uint8_t)(24u - line)};
        uint16_t hl = (uint16_t)(0x4000u | ((line & 0x18u) << 8) | ((line & 7u) << 5) | col);
        uint8_t dfcc[2] = {(uint8_t)hl, (uint8_t)(hl >> 8)};
        sv_poke(c, 0x5C51, cur, 2); sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C88, pos, 2); sv_poke(c, 0x5C84, dfcc, 2);
        c->af = (uint16_t)(ch << 8 | 0x22u); c->bc = (uint16_t)(pos[1] << 8 | pos[0]); c->hl = hl; c->de = 0x5CBC;
        snprintf(c->label, sizeof c->label, "%02X col %u", ch, col);
    }
}
static void k_setmin(void)                /* SET-MIN / SET-WORK / SET-STK: the editing area's pointers random (in order), MEM and
                                         * K_CUR / X_PTR random, the bytes there random */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint32_t e = 0x6000u + rn() % 0x400u, w = e + 2u + rn() % 0x100u, sb = w + rn() % 0x100u, se = sb + 5u * (rn() % 20u);
        uint8_t v[2], m[2] = {(uint8_t)rn(), (uint8_t)rn()}, kc[2] = {(uint8_t)rn(), (uint8_t)rn()}, xp[2] = {(uint8_t)rn(), (uint8_t)rn()}, b[8];
        v[0] = (uint8_t)e; v[1] = (uint8_t)(e >> 8); sv_poke(c, 0x5C59, v, 2);
        v[0] = (uint8_t)w; v[1] = (uint8_t)(w >> 8); sv_poke(c, 0x5C61, v, 2);
        v[0] = (uint8_t)sb; v[1] = (uint8_t)(sb >> 8); sv_poke(c, 0x5C63, v, 2);
        v[0] = (uint8_t)se; v[1] = (uint8_t)(se >> 8); sv_poke(c, 0x5C65, v, 2);
        sv_poke(c, 0x5C68, m, 2); sv_poke(c, 0x5C5B, kc, 2); sv_poke(c, 0x5C5F, xp, 2);
        for (uint32_t j = 0; j < 8u; j++) b[j] = (uint8_t)rn();
        sv_poke(c, (uint16_t)e, b, 8);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "E %04X W %04X SB %04X SE %04X", e, w, sb, se);
    }
}
static const uint8_t NUMS[][5] = {        /* (numbers for the calculator's entries: small integers, floats, big, negative) */
    {0, 0, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0xFF, 0, 0}, {0, 0, 0x00, 1, 0}, {0, 0, 0xFF, 0xFF, 0}, {0, 0xFF, 0xFF, 0xFF, 0},
    {0, 0xFF, 0x00, 0xFF, 0}, {0, 0xFF, 0x01, 0xFF, 0}, {0x82, 0x20, 0, 0, 0}, {0x81, 0x40, 0, 0, 0}, {0x80, 0x00, 0, 0, 0},
    {0x7F, 0x7F, 0xFF, 0xFF, 0xFF}, {0x88, 0x7F, 0x80, 0, 0}, {0x88, 0x7F, 0xC0, 0, 0}, {0x89, 0x00, 0, 0, 0}, {0x90, 0x7F, 0xFF, 0, 0},
    {0x91, 0x00, 0, 0, 0}, {0x91, 0x80, 0, 0, 0}, {0x90, 0xFF, 0xFF, 0, 0}, {0x88, 0xFF, 0x80, 0, 0}, {0x81, 0xC0, 0, 0, 0},
    {0x8E, 0x12, 0x34, 0x56, 0}, {0xA0, 0x40, 0, 0, 1}, {0, 0, 0, 0, 1}, {0x00, 0xFF, 0x80, 0xFF, 0}, {0, 0, 0x80, 0, 0}, {0x90, 0x00, 0x00, 0x01, 0},
    {0x8F, 0x7F, 0xFF, 0xFF, 0xFF}, {0x90, 0x7F, 0xFF, 0x80, 0}, {0x87, 0x7F, 0xFF, 0x80, 0}, {0x88, 0x00, 0x00, 0x00, 0x01},
};
static void k_printfp(void)               /* PRINT-FP: the numbers of NUMS (the new cases' own generator) */
{
    for (uint32_t i = 0; i < sizeof NUMS / 5u; i++) {
        case_t *c = add("");
        c->nstk = 1; memcpy(c->stkv, NUMS[i], 5);
        c->af = (uint16_t)rn2(); c->bc = (uint16_t)rn2(); c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2();
        snprintf(c->label, sizeof c->label, "n %02X %02X %02X %02X %02X", NUMS[i][0], NUMS[i][1], NUMS[i][2], NUMS[i][3], NUMS[i][4]);
    }
}
static void k_stkn(void)                  /* a number on top of the calculator stack (NUMS), registers random */
{
    for (uint32_t i = 0; i < sizeof NUMS / 5u; i++) {
        case_t *c = add("");
        c->nstk = 1; memcpy(c->stkv, NUMS[i], 5);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "n %02X %02X %02X %02X %02X", NUMS[i][0], NUMS[i][1], NUMS[i][2], NUMS[i][3], NUMS[i][4]);
    }
}
static void k_pix_in(void)                /* PIXEL-ADD's inner entries: A, B, C random (A the line counted from the bottom) */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)((i < 40u ? rn() % 192u : rn() % 256u) << 8 | (rn() & 0xFFu)); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "A %02X BC %04X", c->af >> 8, c->bc);
    }
}
static void k_border_in(void)             /* BORDER's entries: A 0-9 and more, or a number on the stack */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint8_t v[5] = {0, 0, (uint8_t)(i < 12u ? i : rn()), 0, 0};
        c->nstk = 1; memcpy(c->stkv, v, 5);
        c->af = (uint16_t)((i < 12u ? i : rn() & 0xFFu) << 8 | (rn() & 0xFFu)); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        c->at = 1000u;
        snprintf(c->label, sizeof c->label, "A %02X n %u", c->af >> 8, v[2]);
    }
}
static void k_pause(void)                 /* PAUSE: BC frames (0: till a key), interrupts on, no key */
{
    static const uint16_t BC[] = {1, 2, 3, 5, 10, 0x96, 0x100};
    for (uint32_t i = 0; i < sizeof BC / 2u; i++) {
        case_t *c = add("");
        c->bc = BC[i]; c->af = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        c->di = 0; c->tcmp = 1; c->at = 1000u + i * 3000u;
        snprintf(c->label, sizeof c->label, "BC %u at %u", BC[i], c->at);
    }
}
static void k_pause_key(void)             /* PAUSE with a key held from the call on, FLAGS bit 5 set or not before; BC 0 too */
{
    static const uint16_t BC[] = {1, 2, 5, 0, 100, 0};
    for (uint32_t i = 0; i < 12u; i++) {
        case_t *c = add("");
        uint8_t fl = (uint8_t)(i & 1u ? 0x20u : 0x00u) | (uint8_t)(rn() & 0xDFu & 0x0Cu);
        c->bc = BC[i / 2u]; c->af = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        c->di = 0; c->tcmp = 1; c->at = 1000u + i * 4000u;
        if (i < 10u) zxk_set(&c->keys, (uint32_t)(i * 7u) % ZK_COUNT, 1);
        sv_poke(c, 0x5C3B, &fl, 1);
        snprintf(c->label, sizeof c->label, "BC %u at %u fl %02X key %s", BC[i / 2u], c->at, fl, i < 10u ? ZK_NAME[(i * 7u) % ZK_COUNT] : "-");
    }
}
static void k_areas(case_t *c, uint32_t *lo, uint32_t *hi)   /* (BASIC's areas laid out apart, the pointers into them random;
                                         * the call in the top border: its time uncontended) */
{
    c->at = 100u;
    uint8_t p[28];
    uint32_t prog = 0x5CCBu, vars = 0x5D80u + rn() % 0x100u, eline = vars + 0x40u + rn() % 0x80u, wk = eline + 0x10u + rn() % 0x40u,
             sb = wk + rn() % 0x40u, se = sb + 5u * (rn() % 10u), i;
    uint32_t v[14];
    v[0] = vars; v[1] = rn() % 2u ? eline : vars + rn() % 0x40u; /* VARS DEST */
    v[2] = 0x5CB6u; v[3] = 0x5CB6u + 5u * (rn() % 4u);            /* CHANS CURCHL */
    v[4] = prog; v[5] = prog + rn() % (vars - prog); v[6] = prog + rn() % (vars - prog);   /* PROG NXTLIN DATADD */
    v[7] = eline; v[8] = eline + rn() % (wk - eline); v[9] = rn() % 2u ? eline + rn() % (wk - eline) : prog + rn() % (vars - prog);   /* E_LINE K_CUR CH_ADD */
    v[10] = rn() % 3u ? 0u : eline + rn() % (wk - eline);           /* X_PTR */
    v[11] = wk; v[12] = sb; v[13] = se;
    for (i = 0; i < 14u; i++) { p[i * 2u] = (uint8_t)v[i]; p[i * 2u + 1u] = (uint8_t)(v[i] >> 8); }
    sv_poke(c, 0x5C4B, p, 28);
    c->fill = 1;
    *lo = prog; *hi = se;
}
static void k_makeroom(void)              /* MAKE-ROOM: HL in BASIC's areas, BC 1-64; and too much */
{
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint32_t lo, hi;
        k_areas(c, &lo, &hi);
        c->hl = (uint16_t)(lo + rn() % (hi - lo + 1u)); c->bc = (uint16_t)(1u + rn() % 64u);
        if (i >= 20u && i < 36u) {        /* (HL at one of the pointers: which move is seen) */
            uint32_t k = 0x5C4Bu + 2u * (i % 14u);
            c->hl = (uint16_t)(c->poke[0].v[k - 0x5C4Bu] | (uint32_t)c->poke[0].v[k - 0x5C4Bu + 1u] << 8);
            if (c->hl < 0x5CCBu) c->hl = 0x5CCB;
        }
        if (hi > c->hl + 440u) c->hl = (uint16_t)(hi - 440u);   /* (the whole call inside the top border) */
        if (i >= 36u) c->bc = (uint16_t)(0x9000u + rn() % 0x1000u);
        c->af = (uint16_t)rn(); c->de = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "HL %04X BC %04X", c->hl, c->bc);
    }
}
static uint32_t reclaim2;
static void k_reclaim(void)               /* RECLAIM-1 (DE to HL) / RECLAIM-2 (HL, BC): a stretch inside BASIC's areas */
{
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint32_t lo, hi, a, n;
        k_areas(c, &lo, &hi);
        a = lo + rn() % (hi - lo); n = 1u + rn() % (hi - a < 64u ? hi - a : 64u);
        if (i >= 20u) {                   /* (the stretch's ends at pointers: which move is seen) */
            uint32_t k = 0x5C4Bu + 2u * (i % 14u), p = c->poke[0].v[k - 0x5C4Bu] | (uint32_t)c->poke[0].v[k - 0x5C4Bu + 1u] << 8;
            if (p >= lo && p < hi) { if (i & 1u) a = p; else if (p > a) n = p - a; }
        }
        if (hi > a + 440u) a = hi - 440u;   /* (the whole call inside the top border) */
        if (a + n > hi) n = hi - a;
        if (!n) n = 1;
        c->de = (uint16_t)a; c->hl = (uint16_t)(a + n); c->bc = (uint16_t)n; c->af = (uint16_t)rn();
        if (reclaim2) c->hl = (uint16_t)a;
        snprintf(c->label, sizeof c->label, "DE %04X HL %04X BC %04X", c->de, c->hl, c->bc);
    }
}
static void k_reclaim2(void) { reclaim2 = 1; k_reclaim(); reclaim2 = 0; }
static void k_mult(void)                  /* HL=HL*DE: random, small, overflowing */
{
    for (uint32_t i = 0; i < 48u; i++) {
        case_t *c = add("");
        uint32_t h = rn() & 0xFFFFu, d = rn() & 0xFFFFu;
        if (i < 16u) { h &= 0xFFu; d &= 0xFFu; } else if (i < 32u) { h &= 0x3Fu; d &= 0x3FFu; }
        if (i == 0u) d = 0;
        else if (i == 1u) h = 0;
        else if (i == 2u) { h = 1; d = 0xFFFF; }
        else if (i == 3u) { h = 0x100; d = 0x100; }
        c->hl = (uint16_t)h; c->de = (uint16_t)d; c->af = (uint16_t)rn(); c->bc = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "HL %04X DE %04X", h, d);
    }
}
static void k_stkbig(void)                /* a number too big for FP-TO-BC on the stack: exponents 0x91 up, mantissas random */
{
    for (uint32_t i = 0; i < 40u; i++) {
        case_t *c = add("");
        uint8_t v[5] = {(uint8_t)(0x91u + i % 16u), (uint8_t)rn(), (uint8_t)rn(), (uint8_t)rn(), (uint8_t)rn()};
        if (i < 8u) { v[1] = 0; v[2] = (uint8_t)(i * 37u); v[3] = 0; v[4] = 0; }
        c->nstk = 1; memcpy(c->stkv, v, 5);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "n %02X %02X %02X %02X %02X", v[0], v[1], v[2], v[3], v[4]);
    }
}
static void k_stkhl(void)                 /* HL at a number (NUMS in RAM at 7000), registers random; STKEND varied, and close to
                                         * the stack (no room) */
{
    for (uint32_t i = 0; i < sizeof NUMS / 5u + 8u; i++) {
        case_t *c = add("");
        uint32_t k = i % (sizeof NUMS / 5u), se = 0x5CCBu + 5u * (rn() % 8u);
        uint8_t v[2];
        if (i >= sizeof NUMS / 5u) se = STACK - 0x50u - 2u * (i - sizeof NUMS / 5u) - 6u;
        sv_poke(c, 0x7000, NUMS[k], 5);
        v[0] = (uint8_t)se; v[1] = (uint8_t)(se >> 8); sv_poke(c, 0x5C65, v, 2);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = 0x7000;
        snprintf(c->label, sizeof c->label, "n %02X %02X %02X %02X %02X SE %04X", NUMS[k][0], NUMS[k][1], NUMS[k][2], NUMS[k][3], NUMS[k][4], se);
    }
}
static void k_basic(void)                 /* BASIC's helpers: registers random, the calculator stack holding two numbers (17 and
                                         * 2.5) and a string's parameters */
{
    for (uint32_t i = 0; i < 6u; i++) {
        case_t *c = add("");
        c->af = (uint16_t)rn(); c->bc = (uint16_t)(i < 3u ? rn() : (uint32_t)(i * 3u)); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        c->stk = 1;
        snprintf(c->label, sizeof c->label, "regs %u", i);
    }
}
static void k_po_more(void)               /* 0BDB 0C3B 0CD5: the census's contexts */
{
    static const struct { uint16_t af, bc, de, hl; } K[] = {
        {0x005C, 0x0000, 0xFEDD, 0x4731}, {0x0002, 0x0042, 0x0000, 0x47E1}, {0x475C, 0x0042, 0x0047, 0x47E0},
        {0x0E5C, 0x0044, 0x0008, 0x4B68}, {0x0941, 0xAF00, 0x5C9A, 0x4020}, {0x079B, 0x1821, 0xDF9A, 0x0000},
        {0x281A, 0x1721, 0xDF9B, 0x0000}, {0x0768, 0x0121, 0x5B00, 0x5AFF}, {0x0568, 0x0121, 0x5B00, 0x5AFF},
        {0x0768, 0x0221, 0x5B00, 0x5AFF}, {0x0768, 0x1721, 0x5B00, 0x5AFF}};
    for (uint32_t i = 0; i < sizeof K / sizeof K[0]; i++) {
        case_t *c = add("");
        c->af = K[i].af; c->bc = K[i].bc; c->de = K[i].de; c->hl = K[i].hl;
        snprintf(c->label, sizeof c->label, "AF %04X BC %04X DE %04X HL %04X", c->af, c->bc, c->de, c->hl);
    }
}
static void k_po_inner(void)              /* PRINT-OUT's inner entries programs' own channels jump to (0A7D 0A80 0A90 0AD9): A a
                                         * code, DE an address, BC the position, HL the screen's byte (the census's contexts) */
{
    static const struct { uint16_t af, bc, de, hl; } K[] = {
        {0x1642, 0x1821, 0xFC7E, 0x4040}, {0x165C, 0x1821, 0xFED2, 0x4000}, {0x0242, 0x1821, 0xFC87, 0xFC7E},
        {0x1142, 0x1821, 0xE000, 0x4000}, {0x095C, 0x1221, 0x8B3E, 0x0010}, {0x005C, 0x1221, 0x8B3E, 0x0011},
        {0xCE22, 0x181C, 0x5F02, 0x4005}, {0x4A22, 0x1821, 0x5CBC, 0x4000}, {0x5A22, 0x181F, 0x5CBC, 0x4002},
        {0x4122, 0x1721, 0x5CBC, 0x50E0}};
    for (uint32_t i = 0; i < sizeof K / sizeof K[0]; i++) {
        case_t *c = add("");
        c->af = K[i].af; c->bc = K[i].bc; c->de = K[i].de; c->hl = K[i].hl;
        snprintf(c->label, sizeof c->label, "AF %04X BC %04X DE %04X HL %04X", c->af, c->bc, c->de, c->hl);
    }
}
static void k_kdecode(void)               /* K-DECODE: E each key's main code, B the shift, C the mode (0-4), FLAGS' bit 3, FLAGS2's
                                         * bit 3 (CAPS LOCK) */
{
    static const uint8_t SH[3] = {0xFF, 0x27, 0x18};
    for (uint32_t i = 0; i < 400u; i++) {
        case_t *c = add("");
        uint8_t key = (uint8_t)("BHY65TGVNJU74RFCMKI83EDX\rLO92WSZ PQ01AQ"[rn() % 39u]), sh = SH[rn() % 3u], mode = (uint8_t)(rn() % 5u);
        uint8_t fl = (uint8_t)(rn() & 8u ? 0x08 : 0x00), f2 = (uint8_t)(rn() & 8u ? 0x08 : 0x00);
        sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C6A, &f2, 1);
        c->de = (uint16_t)(0xFF00u | key); c->bc = (uint16_t)(sh << 8 | mode); c->af = (uint16_t)(key << 8 | 0x21u); c->hl = 0x0225;
        snprintf(c->label, sizeof c->label, "E %02X B %02X C %u fl %02X f2 %02X", key, sh, mode, fl, f2);
    }
}
static void k_int(void)                   /* the interrupt (0038): no key, a key, KSTATE's slots in each state, FRAMES' carries */
{
    for (uint32_t i = 0; i < 160u; i++) {
        case_t *c = add("");
        uint8_t ks[8], fr[3], lk = (uint8_t)rn(), fl = (uint8_t)(rn() & 0x28u), rd = 35, rp = 5;
        uint32_t k, nk = i < 40u ? 0u : i < 120u ? 1u : 2u;
        for (k = 0; k < 8u; k++) ks[k] = 0xFF;
        if (i % 4u == 1u) { ks[0] = 'a'; ks[1] = (uint8_t)(rn() % 6u); ks[2] = (uint8_t)(rn() % 36u); ks[3] = 'a'; }
        if (i % 4u == 2u) { ks[4] = 'q'; ks[5] = (uint8_t)(rn() % 6u); ks[6] = (uint8_t)(rn() % 36u); ks[7] = 'q'; }
        if (i % 4u == 3u) { ks[0] = 'a'; ks[1] = 5; ks[2] = 1; ks[3] = 'a'; ks[4] = 'q'; ks[5] = 2; ks[6] = 0; ks[7] = 'q'; }
        fr[0] = (uint8_t)(i % 7u == 0u ? 0xFF : rn()); fr[1] = (uint8_t)(i % 14u == 0u ? 0xFF : rn()); fr[2] = (uint8_t)rn();
        sv_poke(c, 0x5C00, ks, 8); sv_poke(c, 0x5C78, fr, 3); sv_poke(c, 0x5C08, &lk, 1); sv_poke(c, 0x5C3B, &fl, 1);
        sv_poke(c, 0x5C09, &rd, 1); sv_poke(c, 0x5C0A, &rp, 1);
        for (k = 0; k < nk; k++) zxk_set(&c->keys, (i * 7u + k * 13u) % ZK_COUNT, 1);
        c->at = 1u + i;                   /* (at the frame's start, as the interrupt comes) */
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "keys %u ks %u fr %02X%02X", nk, i % 4u, fr[1], fr[0]);
    }
}
static uint8_t kb_main(uint32_t key)      /* (a key's main code, K-TEST's: its legend; ENTER 0D, SPACE 20; a shift 0x0E) */
{
    const char *n = ZK_NAME[key];
    if (!n[1]) return (uint8_t)(n[0] >= 'a' && n[0] <= 'z' ? n[0] - 32 : n[0]);
    if (!strcmp(n, "SPACE")) return 0x20;
    if (!strcmp(n, "ENTER")) return 0x0D;
    return 0x0E;
}
static void k_kbd(void)                   /* KEYBOARD (02BF): KSTATE's two sets each free or a key's (the one down or
                                         * another), their counters; no key, one, a shift with one, two, three; the mode,
                                         * FLAGS, FLAGS2's CAPS LOCK, REPDEL, REPPER varied */
{
    static const uint8_t CODES[] = {'A', 'Q', '1', '0', ' ', 0x0D, 'M', 'Z'};
    for (uint32_t i = 0; i < 2000u; i++) {
        case_t *c = add("");
        uint8_t ks[8], lk = (uint8_t)rn(), fl = (uint8_t)rn(), f2 = (uint8_t)rn(), md = (uint8_t)(rn() % 3u), rd = (uint8_t)(1u + rn() % 40u),
                rp = (uint8_t)(1u + rn() % 10u);
        uint32_t k, nk = rn() % 6u, key = rn() % ZK_COUNT, s;
        for (s = 0; s < 2u; s++) {
            uint32_t w = rn() % 4u;
            ks[s * 4u] = w == 0u ? 0xFFu : w == 1u ? (uint8_t)(0x80u | rn()) : w == 2u ? CODES[rn() % 8u] : kb_main(key);
            ks[s * 4u + 1u] = (uint8_t)(rn() % 4u == 0u ? 1u : rn() % 6u);
            ks[s * 4u + 2u] = (uint8_t)(rn() % 4u == 0u ? 1u : rn() % 40u);
            ks[s * 4u + 3u] = (uint8_t)rn();
        }
        sv_poke(c, 0x5C00, ks, 8); sv_poke(c, 0x5C08, &lk, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C6A, &f2, 1);
        sv_poke(c, 0x5C41, &md, 1); sv_poke(c, 0x5C09, &rd, 1); sv_poke(c, 0x5C0A, &rp, 1);
        if (nk == 1u || nk == 2u) zxk_set(&c->keys, key, 1);
        if (nk == 2u) zxk_set(&c->keys, rn() & 1u ? ZK_CAPS : ZK_SYM, 1);   /* (a shift with it: CAPS, SYMBOL) */
        if (nk >= 3u) for (k = 0; k < nk - 1u; k++) zxk_set(&c->keys, (key + k * 11u) % ZK_COUNT, 1);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "n%u k%u %02X%02X%02X%02X %02X%02X%02X%02X fl%02X md%u", nk, key, ks[0], ks[1], ks[2], ks[3], ks[4], ks[5], ks[6], ks[7], fl, md);
    }
}
static void k_chan(void)                  /* CHAN-OPEN: A the stream (-3..15: the open ones and some closed), the flags varied */
{
    static const uint8_t A[] = {0xFD, 0xFE, 0xFF, 0x00, 0x01, 0x02, 0x03, 0x04, 0x0F};
    for (uint32_t i = 0; i < 72u; i++) {
        case_t *c = add("");
        uint8_t a = A[i % 9u], tv = (uint8_t)rn(), fl = (uint8_t)rn(), f2 = (uint8_t)rn(), pf = (uint8_t)rn(), ap = (uint8_t)rn(), mp = (uint8_t)rn();
        sv_poke(c, 0x5C3C, &tv, 1); sv_poke(c, 0x5C3B, &fl, 1); sv_poke(c, 0x5C6A, &f2, 1); sv_poke(c, 0x5C91, &pf, 1);
        sv_poke(c, 0x5C8D, &ap, 1); sv_poke(c, 0x5C8E, &mp, 1);
        c->af = (uint16_t)(a << 8 | (rn() & 0xFFu)); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "A %02X tv %02X fl %02X f2 %02X", a, tv, fl, f2);
    }
}
static void k_chadd(void)                 /* CH_ADD's helpers: HL and CH_ADD in RAM, as programs use them */
{
    for (uint32_t i = 0; i < 24u; i++) {
        case_t *c = add("");
        uint16_t p = (uint16_t)(0x6000u + rn() % 0x8000u);
        uint8_t v[2] = {(uint8_t)p, (uint8_t)(p >> 8)};
        sv_poke(c, 0x5C5D, v, 2);
        c->hl = (uint16_t)(0x6000u + rn() % 0x8000u); c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "HL %04X CH_ADD %04X", c->hl, p);
    }
}
static void k_rst10(void)                 /* RST 10: A each kind of character, the upper screen (S) or the lower (K), at a
                                         * place on the screen */
{
    static const uint8_t A[] = {'A', 'z', ' ', '0', 0x7F, 0x80, 0x8F, 0x90, 0xA4, 0xA5, 0xC5, 0xFF, 0x0D, 0x06, 0x08, 0x09, 0x10, 0x16, 0x17};
    for (uint32_t i = 0; i < 76u; i++) {
        case_t *c = add("");
        uint8_t a = A[i % 19u], lo = (uint8_t)(i / 19u & 1u), cur[2], spos[2];
        uint16_t ch = lo ? 0x5CB6u : 0x5CBBu;
        cur[0] = (uint8_t)ch; cur[1] = (uint8_t)(ch >> 8);
        sv_poke(c, 0x5C51, cur, 2);
        if (!lo) {
            uint8_t col = (uint8_t)(i / 38u ? 5u : 30u), line = (uint8_t)(i / 38u ? 10u : 3u);
            uint16_t dfcc = (uint16_t)(0x4000u | ((line & 0x18u) << 8) | ((line & 7u) << 5) | col);
            uint8_t df[2] = {(uint8_t)dfcc, (uint8_t)(dfcc >> 8)}, tv = 0;
            spos[0] = (uint8_t)(33u - col); spos[1] = (uint8_t)(24u - line);
            sv_poke(c, 0x5C88, spos, 2); sv_poke(c, 0x5C84, df, 2); sv_poke(c, 0x5C3C, &tv, 1);
        }
        c->af = (uint16_t)(a << 8 | (rn() & 0xFFu)); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "A %02X %s", a, lo ? "K" : "S");
    }
}
static void k_ktest(void)                 /* K-TEST: E every code KEY-SCAN gives and none, D no shift / CAPS / SYMBOL */
{
    static const uint8_t SH[3] = {0xFF, 0x27, 0x18};
    for (uint32_t i = 0; i < 41u * 3u; i++) {
        case_t *c = add("");
        uint32_t e = i / 3u < 40u ? i / 3u : 0xFFu, s = SH[i % 3u];
        c->de = (uint16_t)(s << 8 | e); c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "E %02X D %02X", e, s);
    }
}
static void k_kdecode_all(void)           /* K-DECODE: every main code K-TEST gives, B the shift, C 0-4, D 0 / 8 */
{
    static const uint8_t SH[3] = {0xFF, 0x27, 0x18};
    for (uint32_t e = 0; e < 39u; e++) for (uint32_t s = 0; s < 3u; s++) for (uint32_t m = 0; m < 5u; m++) for (uint32_t d = 0; d < 4u; d++) {
        case_t *c = add("");
        uint8_t key = zx_mem_rom_key(e), f2 = (uint8_t)(d & 2u ? 0x08u : 0x00u);
        sv_poke(c, 0x5C6A, &f2, 1);
        c->de = (uint16_t)((d & 1u ? 0x08u : 0x00u) << 8 | key); c->bc = (uint16_t)(SH[s] << 8 | m); c->af = (uint16_t)(key << 8 | 0x21u);
        c->hl = getenv("EH_KHL") ? (uint16_t)rn() : 0x0225;
        snprintf(c->label, sizeof c->label, "E %02X B %02X C %u D %02X L%u", key, SH[s], m, d & 1u ? 8u : 0u, d >> 1);
    }
}
static void k_dfsz(void)                  /* CLS-LOWER: DF_SZ 2 to 24 (the lower screen's lines) */
{
    for (uint32_t i = 0; i < 23u; i++) {
        case_t *c = add("");
        uint8_t d = (uint8_t)(2u + i);
        sv_poke(c, 0x5C6B, &d, 1);
        c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "DF_SZ %u", d);
    }
}
static void k_none(void) { for (uint32_t i = 0; i < 6u; i++) { case_t *c = add(""); c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->de = (uint16_t)rn(); c->hl = (uint16_t)rn(); snprintf(c->label, sizeof c->label, "regs %u", i); } }
static void k_flags(void)                 /* each flag alone, then all, none */
{
    static const uint8_t F[] = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x80, 0xBF, 0x81, 0x85};   /* (Z reset: 1FC6 with Z set
                                         * RETs to the stack's next word, the caller's own) */
    for (uint32_t i = 0; i < sizeof F; i++) { case_t *c = add(""); c->af = (uint16_t)(0x5500u | F[i]); c->bc = 0x1234; c->de = 0x5678; c->hl = 0x9ABC; snprintf(c->label, sizeof c->label, "F %02X", F[i]); }
}
static void k_stack_n(case_t *c, uint32_t i)   /* (STACK-BC / STACK-A: 0-3 numbers on the stack first, so STKEND varies) */
{
    c->nstk = (uint8_t)(i & 3u);
    for (uint32_t k = 0; k < 15u; k++) c->stkv[k] = (uint8_t)rn2();
    c->de = (uint16_t)rn2(); c->hl = (uint16_t)rn2(); c->iy = (uint16_t)(i < 8u ? 0x5C3Au : rn2());
}
static void k_stack_bc(void) { for (uint32_t i = 0; i < 12u; i++) { case_t *c = add(""); c->bc = (uint16_t)(i < 4u ? i * 0x5555u : rn()); c->af = (uint16_t)rn(); k_stack_n(c, i); snprintf(c->label, sizeof c->label, "BC %04X n%u", c->bc, i & 3u); } }
static void k_stack_a(void) { for (uint32_t i = 0; i < 12u; i++) { case_t *c = add(""); c->af = (uint16_t)(rn() & 0xFFFFu); k_stack_n(c, i); snprintf(c->label, sizeof c->label, "A %02X n%u", c->af >> 8, i & 3u); } }
static void k_beeper(void)                /* BEEPER: HL the period, DE the cycles (short ones) */
{
    for (uint32_t i = 0; i < 6u; i++) { case_t *c = add(""); c->hl = (uint16_t)(100u + rn() % 2000u); c->de = (uint16_t)(1u + rn() % 40u); snprintf(c->label, sizeof c->label, "HL %u DE %u", c->hl, c->de); }
}
static uint8_t tap_ok[64], tap_bad[64];   /* (a block of 20 bytes, flag FF: its checksum right; wrong) */
static uint32_t tap_n;
static void tap_make(void)
{
    uint32_t i, x = 0xFFu;
    tap_ok[0] = 22; tap_ok[1] = 0; tap_ok[2] = 0xFF;
    for (i = 0; i < 20u; i++) { tap_ok[3u + i] = (uint8_t)(i * 37u + 5u); x ^= tap_ok[3u + i]; }
    tap_ok[23] = (uint8_t)x;
    tap_n = 24;
    memcpy(tap_bad, tap_ok, tap_n);
    tap_bad[23] ^= 0x10u;
}
static uint8_t tzx_pause[128];            /* (a TZX: 300 ms of silence, then the block) */
static uint32_t tzx_pause_n;
static void tzx_make(void)
{
    static const uint8_t H[10] = {'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1A, 1, 20};
    uint32_t n = 0;
    memcpy(tzx_pause, H, 10); n = 10;
    tzx_pause[n++] = 0x20; tzx_pause[n++] = 44; tzx_pause[n++] = 1;   /* (pause 300 ms) */
    tzx_pause[n++] = 0x10; tzx_pause[n++] = 0xE8; tzx_pause[n++] = 3;   /* (a standard block, 1,000 ms after) */
    tzx_pause[n++] = 22; tzx_pause[n++] = 0;
    memcpy(tzx_pause + n, tap_ok + 2, 22); n += 22;
    tzx_pause_n = n;
}
static uint8_t tzx_t[24][96];             /* (TZX turbo blocks: the ROM's timings, one changed) */
static uint32_t tzx_t_n[24];
static uint32_t tzx_turbo(uint32_t k, uint16_t pilot, uint16_t s1, uint16_t s2, uint16_t zero, uint16_t one, uint16_t npilot)
{
    static const uint8_t H[10] = {'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1A, 1, 20};
    uint8_t *d = tzx_t[k];
    uint32_t n = 10;
    memcpy(d, H, 10);
    d[n++] = 0x11;
    d[n++] = (uint8_t)pilot; d[n++] = (uint8_t)(pilot >> 8); d[n++] = (uint8_t)s1; d[n++] = (uint8_t)(s1 >> 8);
    d[n++] = (uint8_t)s2; d[n++] = (uint8_t)(s2 >> 8); d[n++] = (uint8_t)zero; d[n++] = (uint8_t)(zero >> 8);
    d[n++] = (uint8_t)one; d[n++] = (uint8_t)(one >> 8); d[n++] = (uint8_t)npilot; d[n++] = (uint8_t)(npilot >> 8);
    d[n++] = 8;                                                 /* (the last byte's bits) */
    d[n++] = 0xE8; d[n++] = 3;                                  /* (1,000 ms after) */
    d[n++] = 22; d[n++] = 0; d[n++] = 0;
    memcpy(d + n, tap_ok + 2, 22); n += 22;
    tzx_t_n[k] = n;
    return n;
}
static void k_ld_t(void)                  /* LD-BYTES: blocks whose pilot, sync and bit pulses are longer or shorter than the
                                         * ROM's own (2168; 667, 735; 855, 1710; 3223 pilot pulses), across its limits */
{
    static const struct { uint16_t p, s1, s2, z, o, np; const char *what; } K[] = {
        {2168, 667, 735, 855, 1710, 3223, "the ROM's"}, {1500, 667, 735, 855, 1710, 3223, "pilot 1500"},
        {1700, 667, 735, 855, 1710, 3223, "pilot 1700"}, {1800, 667, 735, 855, 1710, 3223, "pilot 1800"},
        {3000, 667, 735, 855, 1710, 3223, "pilot 3000"}, {2168, 667, 735, 855, 1710, 300, "pilot 300 pulses"},
        {2168, 1000, 1000, 855, 1710, 3223, "sync 1000"}, {2168, 1200, 1200, 855, 1710, 3223, "sync 1200"},
        {2168, 667, 735, 600, 1200, 3223, "bits 600/1200"}, {2168, 667, 735, 1100, 1300, 3223, "bits 1100/1300"},
        {2168, 667, 735, 1200, 1400, 3223, "bits 1200/1400"}, {2168, 667, 735, 855, 2600, 3223, "one 2600"},
        {2168, 667, 735, 855, 4000, 3223, "one 4000"}, {2168, 400, 400, 855, 1710, 3223, "sync 400"}};
    tap_make();
    for (uint32_t i = 0; i < sizeof K / sizeof K[0]; i++) {
        case_t *c = add("");
        tzx_turbo(i, K[i].p, K[i].s1, K[i].s2, K[i].z, K[i].o, K[i].np);
        c->tape = tzx_t[i]; c->tape_n = tzx_t_n[i];
        c->af = 0xFF01; c->de = 20; c->ix = 0xC000; c->bc = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "%s", K[i].what);
    }
}
static uint32_t ld_entry_addr;            /* (LD-ENTRY: the address the cases start at) */
static void k_ld_entry(void)              /* LD-BYTES's inner entries: the usual block, LOAD 20 bytes at C000, C 0x22 / 0x02 */
{
    tap_make();
    for (uint32_t i = 0; i < 4u; i++) {
        case_t *c = add("");
        c->tape = tap_ok; c->tape_n = tap_n;
        c->af = (uint16_t)(i == 2u ? 0xFF00u : i == 3u ? 0xFF40u : 0xFF01u); c->de = 20; c->ix = 0xC000;
        c->bc = (uint16_t)(i & 1u ? 0x0002u : 0x7022u); c->hl = (uint16_t)(i == 3u ? 0x0563u : 0x0000u);
        c->af2 = (uint16_t)(i == 1u ? 0xFF00u : 0xFF01u);   /* (the flag, LOAD; Z reset: the first byte the flag's) */
        if (ld_entry_addr == 0x0561u) c->hl = (uint16_t)RET_AT;   /* (its HL pushed: the program's own return there) */
        snprintf(c->label, sizeof c->label, "%04X C %02X", ld_entry_addr, c->bc & 0xFFu);
    }
}
static void k_ld_break(void)              /* LD-BYTES with SPACE down: report D (what comes after it ZX/FM's own; observed) */
{
    case_t *c;
    tap_make();
    tzx_make();
    c = add("BREAK");
    c->tape = tzx_pause; c->tape_n = tzx_pause_n;
    zxk_set(&c->keys, ZK_SPACE, 1); zxk_set(&c->keys, ZK_CAPS, 1);
    c->af = 0xFF01; c->de = 20; c->ix = 0xC000;
}
static void k_ld(void)                    /* LD-BYTES (0556): a block of 20 bytes played at the tape's speed: LOAD, VERIFY, the
                                         * flag wanted not the block's, the length shorter / longer, the checksum wrong */
{
    static const struct { uint8_t flag, carry, bad; uint16_t len; const char *what; } K[] = {
        {0xFF, 1, 0, 20, "LOAD"}, {0xFF, 0, 0, 20, "VERIFY"}, {0x00, 1, 0, 20, "flag 00"}, {0xFF, 1, 0, 19, "DE 19"},
        {0xFF, 1, 0, 21, "DE 21"}, {0xFF, 1, 1, 20, "checksum"}, {0xFF, 1, 2, 20, "silence first"}, {0xFF, 1, 4, 20, "no tape"},
        {0xFF, 1, 5, 20, "to the screen"}, {0xFF, 1, 6, 20, "stack contended"}, {0xFF, 0, 7, 20, "VERIFY wrong"}};
    tap_make();
    tzx_make();
    for (uint32_t i = 0; i < sizeof K / sizeof K[0]; i++) {
        case_t *c = add("");
        c->tape = K[i].bad == 1 ? tap_bad : K[i].bad == 2 ? tzx_pause : tap_ok; c->tape_n = K[i].bad == 2 ? tzx_pause_n : tap_n;
        if (K[i].bad == 4) { c->tape = 0; c->tape_n = 0; }
        if (K[i].bad == 5) c->ix = 0x4000;
        if (K[i].bad == 6) c->sp = 0x7000;
        if (K[i].bad == 7) { uint8_t w = 0x55; sv_poke(c, 0xC003, &w, 1); }
        if (K[i].bad == 3) { c->tape = tzx_pause; c->tape_n = tzx_pause_n; zxk_set(&c->keys, ZK_SPACE, 1); zxk_set(&c->keys, ZK_CAPS, 1); }
        c->af = (uint16_t)(K[i].flag << 8 | K[i].carry); c->de = K[i].len; c->ix = 0xC000; c->bc = (uint16_t)rn(); c->hl = (uint16_t)rn();
        snprintf(c->label, sizeof c->label, "%s", K[i].what);
    }
}
static void k_beeper_at(void)             /* BEEPER: one cycle, HL 0-5 and 256, 257, the start's T-state 14,300 to 14,427
                                         * (the contention) */
{
    static const uint16_t HL[] = {0, 1, 2, 3, 4, 5, 256, 257};
    for (uint32_t i = 0; i < 128u * 8u; i++) {
        case_t *c = add("");
        c->hl = HL[i >> 7]; c->de = (uint16_t)(i & 1u); c->at = 14300u + (i & 127u);
        snprintf(c->label, sizeof c->label, "HL %u DE %u at %u", c->hl, c->de, c->at);
    }
}
static void k_beeper_all(void)            /* BEEPER: HL 0-40 and some to 2,000, DE 0-3, BORDCR's border */
{
    static const uint16_t HL[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100, 254, 255,
                                  256, 257, 511, 512, 513, 1000, 1023, 1024, 1025, 2047, 2048};
    for (uint32_t h = 0; h < sizeof HL / sizeof HL[0]; h++) for (uint32_t d = 0; d < 4u; d++) {
        case_t *c = add("");
        uint8_t bc = (uint8_t)((h * 3u + d) % 8u << 3);
        sv_poke(c, 0x5C48, &bc, 1);
        c->hl = HL[h]; c->de = (uint16_t)d; c->af = (uint16_t)rn(); c->bc = (uint16_t)rn(); c->ix = (uint16_t)rn();
        c->at = 14000u + (uint32_t)rn() % 50000u;
        snprintf(c->label, sizeof c->label, "HL %u DE %u b%u", c->hl, c->de, bc >> 3);
    }
}

typedef struct { const char *name; uint16_t addr; void (*cases)(void); uint8_t font; uint8_t need; } entry_t;   /* (need: what
                                         * must be the same in every case: 1 the registers, 2 the memory, 4 the T-states and
                                         * R; 0 measured only) */   /* (font: it prints:
                                         * the picture's bytes compared as the character cells they are in, the glyphs being
                                         * ZX/FM's own) */
static const entry_t E[] = {
    {"KEY-SCAN", 0x028E, k_scan, 0, 15}, {"KEY-SCAN-ALL", 0x028E, k_scan_all, 0, 15}, {"BREAK-KEY", 0x1F54, k_break, 0, 15}, {"PIXEL-ADD", 0x22AA, k_pixel, 0, 15}, {"PIXEL-ADD+6", 0x22B0, k_pixel, 0, 0},
    {"PIXEL-ADD+7", 0x22B1, k_pixel, 0, 0}, {"BORDER-1", 0x229B, k_border, 0, 15}, {"PR-STRING", 0x203C, k_prstr, 1, 3}, {"PR-CTL", 0x203C, k_prctl, 1, 3}, {"CL-ADDR", 0x0E9E, k_cl_addr, 0, 15},
    {"CL-LINE", 0x0E44, k_cl_line, 0, 15}, {"CL-LINE2", 0x0E44, k_cl_line2, 0, 3}, {"CL-LINE-T", 0x0E44, k_cl_line_t, 0, 15}, {"CL-SCROLL2", 0x0E00, k_cl_scroll, 0, 15}, {"PLOT-SUB", 0x22E5, k_plot_sub, 0, 15}, {"PO-MSG-C", 0x0C0A, k_pomsg_c, 1, 0}, {"BEEP", 0x03F8, k_beep, 0, 0}, {"PRINT-FP", 0x2DE3, k_printfp, 1, 0}, {"OUT-NUM-1", 0x1A1B, k_outnum, 1, 3}, {"N-3008", 0x3008, k_two, 0, 15}, {"N-300F", 0x300F, k_two, 0, 0}, {"N-3014", 0x3014, k_two, 0, 0}, {"N-30CA", 0x30CA, k_two, 0, 0}, {"N-343C", 0x343C, k_two, 0, 15}, {"LINE-ADDR", 0x196E, k_lineaddr, 0, 15}, {"0708", 0x0708, k_0708, 0, 3}, {"CALC-B", 0xE100, k_calc_b, 0, 1}, {"2211", 0x2211, k_2211, 0, 15}, {"1EB7", 0x1EB7, k_1eb7, 0, 5}, {"039A", 0x039A, k_039a, 0, 15}, {"3008", 0x3008, k_3008, 0, 15}, {"162C", 0x162C, k_162c, 0, 15}, {"0CD2", 0x0CD2, k_cd5, 0, 15}, {"DRAW-LINE", 0x24BA, k_24ba, 0, 3}, {"DRAW-LINE-B", 0x24BA, k_24ba_edge, 0, 3}, {"2477", 0x2477, k_2477, 0, 3}, {"22F0", 0x22F0, k_22f0, 0, 3}, {"0802", 0x0802, k_ld, 0, 15}, {"335B", 0xE100, k_335b, 0, 1}, {"19B8", 0x19B8, k_19b8, 0, 15}, {"2307", 0x2307, k_2477, 0, 15}, {"2DA5", 0x2DA5, k_stkn, 0, 0}, {"0555", 0x0555, k_none, 0, 15}, {"1634", 0x1634, k_1634, 0, 15}, {"0D34", 0x0D34, k_0d34, 0, 0}, {"0EDF", 0x0EDF, k_0edf, 0, 3}, {"CL-SET-P", 0x0DD9, k_cl_set_p, 0, 15}, {"0E9B", 0x0E9B, k_0e9b, 0, 15}, {"24B7", 0x24B7, k_2477, 0, 3}, {"22CE", 0x22CE, k_22ce, 0, 7}, {"1C7A", 0x1C7A, k_1c7a, 0, 1}, {"2C8D", 0x2C8D, k_a_all_d, 0, 15}, {"1642", 0x1642, k_1634, 0, 15}, {"1FF8", 0x1FF8, k_1ff8, 0, 3}, {"1615", 0x1615, k_1615, 0, 15}, {"1F05", 0x1F05, k_1f05, 0, 15}, {"2048", 0x2048, k_a_all_d, 0, 15}, {"006F", 0x006F, k_006f, 0, 15}, {"0DFE", 0x0DFE, k_regs_d, 0, 15}, {"1E67", 0x1E67, k_1e67, 0, 7}, {"35D0", 0x35D0, k_35d0, 0, 7}, {"0030", 0x0030, k_0030, 0, 3}, {"0ADC", 0x0ADC, k_0adc, 0, 7}, {"18B6", 0x18B6, k_a_ram, 0, 15}, {"18BA", 0x18BA, k_a_ram, 0, 15}, {"1E56", 0x1E56, k_regs_d, 0, 15}, {"1E4F", 0x1E4F, k_1e67, 0, 7}, {"2D7F", 0x2D7F, k_2d7f, 0, 15}, {"2C88", 0x2C88, k_a_all_d, 0, 15}, {"2070", 0x2070, k_a_ram_nh, 0, 15}, {"2070-#", 0x2070, k_2070h, 0, 3}, {"2045", 0x2045, k_a_ram, 0, 15}, {"21D6", 0x21D6, k_a_ram, 0, 15}, {"0B38", 0x0B38, k_0b38, 0, 7}, {"0BE4", 0x0BE4, k_0be4, 0, 7}, {"11A7", 0x11A7, k_11a7, 0, 15}, {"1FF2", 0x1FF2, k_1ff2, 0, 3}, {"204E", 0x204E, k_204e, 0, 3}, {"RST 18", 0x0018, k_rst18, 0, 3}, {"RST 20", 0x0020, k_rst18, 0, 3}, {"RST 18-C", 0x0018, k_rst18c, 0, 7}, {"3297", 0x3297, k_calc2, 0, 0}, {"3524", 0x3524, k_calc2, 0, 0}, {"351B", 0x351B, k_calc2, 0, 0}, {"2D2F", 0x2D2F, k_regs_d, 0, 7}, {"0D94", 0x0D94, k_1ff8, 0, 7}, {"03D1", 0x03D1, k_03d1, 0, 15}, {"2B7F", 0x2B7F, k_2b7f, 0, 0}, {"19FB", 0x19FB, k_19fb, 0, 3}, {"2207", 0x2207, k_2207, 0, 3}, {"20A0", 0x20A0, k_1ff8, 0, 7}, {"0A9B", 0x0A9B, k_0a9b, 0, 3}, {"1EF9", 0x1EF9, k_1ef9, 0, 7}, {"2538", 0x2538, k_2538, 0, 3}, {"0E9F", 0x0E9F, k_a_all_d, 0, 15}, {"0DD6", 0x0DD6, k_cl_set_p, 0, 7}, {"0DD6-S", 0x0DD6, k_1ff8, 0, 7}, {"1F5A", 0x1F5A, k_1f5a, 0, 15}, {"15EF", 0x15EF, k_15ef, 0, 1}, {"2314", 0x2314, k_2314, 0, 3}, {"2D34", 0x2D34, k_regs_d, 0, 7}, {"207C", 0x207C, k_207c, 0, 3}, {"1A28", 0x1A28, k_1a28, 0, 3}, {"0603", 0x0603, k_a_all_d, 0, 15}, {"2D2E", 0x2D2E, k_regs_d, 0, 7}, {"15F2", 0x15F2, k_15f2, 0, 1}, {"1F1A", 0x1F1A, k_regs_d, 0, 15}, {"0BE8", 0x0BE8, k_0be4, 0, 7}, {"1EED", 0x1EED, k_1eed, 0, 3}, {"1113", 0x1113, k_a_all_d, 0, 15}, {"10F8", 0x10F8, k_a_all_d, 0, 15}, {"1661", 0x1661, k_1661, 0, 15}, {"0A4F", 0x0A4F, k_0a07, 0, 3}, {"1E6C", 0x1E6C, k_1e6c, 0, 7}, {"1E73", 0x1E73, k_1e6c, 0, 15}, {"0D9F", 0x0D9F, k_0d9f, 0, 7}, {"0DCF", 0x0DCF, k_0d9f, 0, 7}, {"16B3", 0x16B3, k_16b3, 0, 7}, {"2BEC", 0x2BEC, k_2bec, 0, 15}, {"2220", 0x2220, k_2220, 0, 7}, {"1FF8-LP", 0x1FF8, k_1ff8_lp, 0, 7}, {"0E88", 0x0E88, k_0e88, 0, 15}, {"22DC", 0x22DC, k_2477, 0, 3},{"2530", 0x2530, k_2530, 0, 15}, {"2297-K", 0x2297, k_2297_k, 0, 15}, {"192A", 0x192A, k_192a, 1, 3}, {"36AF", 0x36AF, k_36af, 0, 1}, {"03D4", 0x03D4, k_03d4, 0, 15}, {"0A5F", 0x0A5F, k_0a5f, 1, 2}, {"0A8A", 0x0A8A, k_0a8a, 1, 15}, {"0A8A-AT", 0x0A8A, k_0a8a_at, 1, 0}, {"1C82", 0x1C82, k_1c82, 0, 1}, {"24FB", 0x24FB, k_24fb, 0, 1}, {"22DF", 0x22DF, k_22df, 0, 15}, {"PLOT-SUB-B", 0x22E5, k_22df, 0, 15},{"CL-SCROLL-T", 0x0E00, k_cl_line_t, 0, 15}, {"TEMPS", 0x0D4D, k_temps, 0, 15}, {"1CAD", 0x1CAD, k_temps, 0, 15}, {"2D1B", 0x2D1B, k_a_all, 0, 15}, {"CL-SET", 0x0DD9, k_cl_set, 0, 15}, {"CLS", 0x0D6B, k_none, 0, 15}, {"CL-ALL", 0x0DAF, k_none, 0, 15}, {"CLS-LOWER", 0x0D6E, k_none, 0, 15},
    {"STACK-BC", 0x2D2B, k_stack_bc, 0, 15}, {"STACK-A", 0x2D28, k_stack_a, 0, 15}, {"BEEPER", 0x03B5, k_beeper, 0, 15}, {"BEEPER-ALL", 0x03B5, k_beeper_all, 0, 15}, {"BEEPER-AT", 0x03B5, k_beeper_at, 0, 15}, {"BORDER-AT", 0x229B, k_border_at, 0, 15}, {"KEYBOARD", 0x02BF, k_kbd, 0, 15}, {"LD-BYTES", 0x0556, k_ld, 0, 15}, {"LD-BREAK", 0x0556, k_ld_break, 0, 0}, {"PO-MSG", 0x0C0A, k_pomsg, 1, 0}, {"PO-FETCH", 0x0B03, k_pofetch, 0, 15}, {"0BDB", 0x0BDB, k_po_more, 0, 15}, {"PO-ATTR", 0x0BDB, k_poattr, 0, 15}, {"0C3B", 0x0C3B, k_po_more, 1, 3}, {"0CD5", 0x0CD5, k_cd5, 0, 15}, {"0A7D", 0x0A7D, k_po_inner, 0, 15}, {"0A80", 0x0A80, k_po_inner, 0, 15}, {"0A90", 0x0A90, k_po_inner, 1, 0}, {"B-16B0", 0x16B0, k_basic, 0, 0}, {"B-16BF", 0x16BF, k_basic, 0, 0}, {"B-1F3D", 0x1F3D, k_basic, 0, 0}, {"B-2BF1", 0x2BF1, k_basic, 0, 0}, {"B-2AB6", 0x2AB6, k_basic, 0, 0}, {"B-1E99", 0x1E99, k_basic, 0, 0}, {"B-33B4", 0x33B4, k_basic, 0, 0}, {"B-2DD5", 0x2DD5, k_basic, 0, 0}, {"B-30A9", 0x30A9, k_basic, 0, 0}, {"B-1E52", 0x1E52, k_basic, 0, 15}, {"B-1EB7", 0x1EB7, k_basic, 0, 0}, {"B-35BF", 0x35BF, k_basic, 0, 0}, {"B-34E9", 0x34E9, k_basic, 0, 0}, {"B-3008", 0x3008, k_basic, 0, 0}, {"B-2DE3", 0x2DE3, k_basic, 0, 0}, {"C-16B0", 0x16B0, k_setmin, 0, 15}, {"C-16BF", 0x16BF, k_setmin, 0, 15}, {"C-16C5", 0x16C5, k_setmin, 0, 15}, {"C-2BF1", 0x2BF1, k_stkn, 0, 15}, {"C-1E99", 0x1E99, k_stkn, 0, 3}, {"C-1E94", 0x1E94, k_stkn, 0, 3}, {"C-2DD5", 0x2DD5, k_stkn, 0, 3}, {"C-2DA2", 0x2DA2, k_stkn, 0, 3}, {"P-22B0", 0x22B0, k_pix_in, 0, 15}, {"P-22B1", 0x22B1, k_pix_in, 0, 15}, {"P-22B2", 0x22B2, k_pix_in, 0, 15}, {"R-2294", 0x2294, k_border_in, 0, 7}, {"R-2297", 0x2297, k_border_in, 0, 15}, {"PAUSE-1F3D", 0x1F3D, k_pause, 0, 7}, {"M-1655", 0x1655, k_makeroom, 0, 7}, {"M-19E5", 0x19E5, k_reclaim, 0, 7}, {"M-19E8", 0x19E8, k_reclaim2, 0, 7}, {"PAUSE-KEY", 0x1F3D, k_pause_key, 0, 7}, {"PAUSE-1F4F", 0x1F4F, k_pause_key, 0, 15}, {"PAUSE-1F3A", 0x1F3A, k_pause, 0, 0}, {"MULT-30A9", 0x30A9, k_mult, 0, 15}, {"C-2DA2-BIG", 0x2DA2, k_stkbig, 0, 0}, {"C-35BF", 0x35BF, k_stkn, 0, 15}, {"C-2AB6", 0x2AB6, k_stkhl, 0, 15}, {"C-2AB2", 0x2AB2, k_stkhl, 0, 15}, {"C-2AB1", 0x2AB1, k_stkhl, 0, 15}, {"C-33B4", 0x33B4, k_stkhl, 0, 15}, {"C-34E9", 0x34E9, k_stkhl, 0, 15}, {"0A90-ALL", 0x0A90, k_a90, 0, 0}, {"0A90-COL", 0x0A90, k_a90_col, 0, 15}, {"0A90-9", 0x0A90, k_a90_9, 0, 15}, {"0AD9", 0x0AD9, k_po_inner, 1, 0}, {"0AD9-S", 0x0AD9, k_ad9, 1, 0}, {"LD-053F", 0x053F, k_ld_entry, 0, 15}, {"LD-0557", 0x0557, k_ld_entry, 0, 15}, {"LD-0559", 0x0559, k_ld_entry, 0, 15}, {"LD-0561", 0x0561, k_ld_entry, 0, 15}, {"LD-0562", 0x0562, k_ld_entry, 0, 15}, {"LD-0569", 0x0569, k_ld_entry, 0, 15}, {"LD-056A", 0x056A, k_ld_entry, 0, 15}, {"LD-056B", 0x056B, k_ld_entry, 0, 15}, {"LD-056C", 0x056C, k_ld_entry, 0, 15}, {"LD-0580", 0x0580, k_ld_entry, 0, 15}, {"LD-058F", 0x058F, k_ld_entry, 0, 15}, {"LD-05A3", 0x05A3, k_ld_entry, 0, 15}, {"LD-05A9", 0x05A9, k_ld_entry, 0, 15}, {"LD-05E3", 0x05E3, k_ld_entry, 0, 15}, {"LD-05E7", 0x05E7, k_ld_entry, 0, 15}, {"LD-BYTES-T", 0x0556, k_ld_t, 0, 15},
    {"INT", 0x0038, k_int, 0, 15}, {"CHAN-OPEN", 0x1601, k_chan, 0, 15}, {"RST 10", 0x0010, k_rst10, 1, 3}, {"0052 (RET)", 0x0052, k_none, 0, 15}, {"1792", 0x1792, k_none, 0, 15}, {"1FC6", 0x1FC6, k_flags, 0, 15},
    {"K-TEST", 0x031E, k_ktest, 0, 15}, {"K-DECODE", 0x0333, k_kdecode, 0, 15}, {"K-DECODE-ALL", 0x0333, k_kdecode_all, 0, 15}, {"007C", 0x007C, k_none, 0, 15}, {"0074", 0x0074, k_chadd, 0, 15}, {"0077", 0x0077, k_chadd, 0, 15}, {"0078", 0x0078, k_chadd, 0, 15},
    {"007B", 0x007B, k_chadd, 0, 15}, {"007D", 0x007D, k_a_all, 0, 15}, {"007F", 0x007F, k_a_all, 0, 15}, {"PO-MSG", 0x0C0A, k_none, 0, 0},
    {"PO-FETCH", 0x0B03, k_none, 0, 0}, {"SET-MIN", 0x16B0, k_none, 0, 0}, {"24BA", 0x24BA, k_none, 0, 0}, {"PAUSE-1", 0x1F3D, k_none, 0, 0},
    {"CLS-LOWER", 0x0D6E, k_none, 0, 15}, {"CLS-LOWER-DF", 0x0D6E, k_dfsz, 0, 15}, {"CL-LINE", 0x0E44, k_none, 0, 0}, {"CL-SCROLL", 0x0E00, k_none, 0, 0}, {"SET-WORK", 0x16BF, k_none, 0, 0},
};

static uint32_t cell_of(uint32_t a) { uint32_t o = a - 0x4000u; return ((o >> 11) * 8u + ((o >> 5) & 7u)) * 32u + (o & 31u); }
static int same_cells(const res_t *a, const res_t *b)   /* (the picture's changes by character cell, the rest exact) */
{
    static uint8_t ca[768], cb[768];
    uint32_t k, na = 0, nb = 0;
    memset(ca, 0, sizeof ca); memset(cb, 0, sizeof cb);
    for (k = 0; k < a->nch; k++) if (a->ch_a[k] < 0x5800u) ca[cell_of(a->ch_a[k])] = 1;
    for (k = 0; k < b->nch; k++) if (b->ch_a[k] < 0x5800u) cb[cell_of(b->ch_a[k])] = 1;
    if (memcmp(ca, cb, sizeof ca)) return 0;
    {
        static uint16_t xa[EH_NCH], xb[EH_NCH]; static uint8_t va[EH_NCH], vb[EH_NCH];
        for (k = 0; k < a->nch; k++) if (a->ch_a[k] >= 0x5800u) { xa[na] = a->ch_a[k]; va[na++] = a->ch_v[k]; }
        for (k = 0; k < b->nch; k++) if (b->ch_a[k] >= 0x5800u) { xb[nb] = b->ch_a[k]; vb[nb++] = b->ch_v[k]; }
        return na == nb && !memcmp(xa, xb, na * 2u) && !memcmp(va, vb, na);
    }
}
static int same_but_frames(const res_t *a, const res_t *b)
{
    return a->nch == b->nch && !memcmp(a->ch_a, b->ch_a, a->nch * 2u) && !memcmp(a->ch_v, b->ch_v, a->nch);
}
static void reg_str(const res_t *r, char *o, size_t n)
{
    snprintf(o, n, "AF %04X BC %04X DE %04X HL %04X IX %04X IY %04X SP %04X%s%s T %u R %u mem %u", r->af, r->bc, r->de, r->hl, r->ix, r->iy, r->sp,
             r->back ? "" : " (NOT BACK)", r->iff ? " EI" : " DI", r->t, r->r, r->nch);
}
int main(int argc, char **argv)
{
    char p[1024];
    FILE *f;
    uint32_t e, i, all_same = 0, all = 0, first_name = 2;
    int dump = 0;
    if (argc < 2) { fprintf(stderr, "usage: entry_host ROMDIR [NAME ...]\n"); return 3; }
    snprintf(p, sizeof p, "%s/48.rom", argv[1]);
    if (!(f = fopen(p, "rb")) || fread(r48, 1, 16384, f) != 16384) { printf("entry_host: no 48.rom: skipped\n"); return 0; }
    fclose(f);
    if (argc > 2 && !strcmp(argv[2], "--dump")) { dump = 1; first_name = 3; }
    if (argc > (int)first_name + 1 && !strcmp(argv[first_name], "--regs")) {   /* (development: the cases of one entry
                                         * from a file, a line each: ADDR AF BC DE HL IX, hex; NAME the entry's) */
        regs_file = argv[first_name + 1];
        first_name += 2;
    }
    z80_tables();
    if (getenv("EH_TRC")) { trc[0] = calloc(NTRC, sizeof(trc_t)); trc[1] = calloc(NTRC, sizeof(trc_t)); }
    zxos_rom_make(own, zxfm_rom_font);
    start(0);
    start(1);
    {   /* the system variables both starts leave (23552-23733), and where they differ */
        uint32_t a, nd = 0;
        for (a = 0x5C00u; a < 0x5CB6u; a++)
            if (boot_ram[0][a - 0x4000u] != boot_ram[1][a - 0x4000u]) {
                if (nd < 24u) printf("  after the start: %u (%04X) original %02X, ZX/FM %02X\n", a, a, boot_ram[0][a - 0x4000u], boot_ram[1][a - 0x4000u]);
                nd++;
            }
        printf("after the start: %u system variable bytes differ\n", nd);
    }
    for (e = 0; e < sizeof E / sizeof E[0]; e++) {
        uint32_t same_r = 0, same_m = 0, same_t = 0, shown = 0, tcases = 0;
        static res_t ro, rz;
        if ((uint32_t)argc > first_name) {
            int w = 0;
            for (i = first_name; i < (uint32_t)argc; i++) if (!strcmp(argv[i], E[e].name)) w = 1;
            if (!w) continue;
        }
        ncs = 0;
        ld_entry_addr = getenv("EH_ADDR") ? (uint32_t)strtoul(getenv("EH_ADDR"), 0, 16) : E[e].addr;
        regs_addr = ld_entry_addr;
        eh_stack = (E[e].need & 8u) || getenv("EH_STACK");
        if (regs_file) k_file(); else E[e].cases();
        for (i = 0; i < ncs; i++) {
            int sr, sm, st;
            if (i == (getenv("EH_IN_CASE") ? (uint32_t)atoi(getenv("EH_IN_CASE")) : 0u) && getenv("EH_IN")) eh_in_f = fopen(getenv("EH_IN"), "w");
            zxt_noskip = getenv("EH_NOSKIP") ? 1u : 0u;
            run_case(0, getenv("EH_ADDR") ? ld_entry_addr : E[e].addr, &cs[i], &ro);
            if (eh_in_f) { fclose(eh_in_f); eh_in_f = 0; }
            if (dump) {
                char a[200];
                uint32_t k;
                reg_str(&ro, a, sizeof a);
                printf("  %-20s in AF %04X BC %04X DE %04X HL %04X | %s", cs[i].label, cs[i].af, cs[i].bc, cs[i].de, cs[i].hl, a);
                for (k = 0; k < ro.nch && k < (getenv("EH_MEMALL") ? EH_NCH : 6u); k++) printf(" %04X=%02X", ro.ch_a[k], ro.ch_v[k]);
                if (getenv("EH_EDGES")) { printf(" | out %u:", ro.ne); for (k = 0; k < ro.ne && k < 8u; k++) printf(" %u/%02X", ro.et[k] >> 5, ro.et[k] & 31u); }
                if (getenv("EH_SYS")) { printf(" | sys:"); for (k = 0; k < ro.nch; k++) if (ro.ch_a[k] >= 0x5B00u) printf(" %04X=%02X", ro.ch_a[k], ro.ch_v[k]); }
                printf("\n");
                continue;
            }
            eh_kb_path = 0;
            if (trc[0]) { trc_n[0] = trc_n[1] = 0; trc_side = 0; /* (side 0's events were taken above: run again) */ }
            if (trc[0]) { run_case(0, getenv("EH_ADDR") ? ld_entry_addr : E[e].addr, &cs[i], &ro); trc_side = 1; }
            run_case(1, getenv("EH_ADDR") ? ld_entry_addr : E[e].addr, &cs[i], &rz);
            if (trc[0] && getenv("EH_TRCDUMP") && i == (getenv("EH_IN_CASE") ? (uint32_t)atoi(getenv("EH_IN_CASE")) : 0u)) {
                FILE *df = fopen(getenv("EH_TRCDUMP"), "w");
                uint32_t k;
                for (k = 0; df && k < trc_n[0]; k++) fprintf(df, "%u %c %04X %02X\n", trc[0][k].t, trc[0][k].k, trc[0][k].a, trc[0][k].v);
                if (df) fclose(df);
            }
            if (trc[0]) {                   /* (the first bus event that differs, and the ones around it) */
                uint32_t k, m = trc_n[0] < trc_n[1] ? trc_n[0] : trc_n[1], d = m;
                for (k = 0; k < m; k++)
                    if (memcmp(&trc[0][k], &trc[1][k], sizeof(trc_t))) { d = k; break; }
                if (d < m || trc_n[0] != trc_n[1]) {
                    uint32_t from = d > 6u ? d - 6u : 0u;
                    printf("  TRC %s: %u / %u events, first difference at %u\n", cs[i].label, trc_n[0], trc_n[1], d);
                    for (k = from; k < d + 4u && (k < trc_n[0] || k < trc_n[1]); k++) {
                        char a[48] = "", b[48] = "";
                        if (k < trc_n[0]) snprintf(a, sizeof a, "%9u %c %04X %02X", trc[0][k].t, trc[0][k].k, trc[0][k].a, trc[0][k].v);
                        if (k < trc_n[1]) snprintf(b, sizeof b, "%9u %c %04X %02X", trc[1][k].t, trc[1][k].k, trc[1][k].a, trc[1][k].v);
                        printf("    %s%-28s | %s\n", k == d ? ">" : " ", a, b);
                    }
                } else
                    printf("  TRC %s: %u events, the same\n", cs[i].label, trc_n[0]);
            }
            sr = ro.af == rz.af && ro.bc == rz.bc && ro.de == rz.de && ro.hl == rz.hl && ro.ix == rz.ix && ro.iy == rz.iy && ro.sp == rz.sp &&
                 ro.back == rz.back && ro.iff == rz.iff;
            sm = ro.nch == rz.nch && !memcmp(ro.ch_a, rz.ch_a, ro.nch * 2u) && !memcmp(ro.ch_v, rz.ch_v, ro.nch);
            if (E[e].addr == 0x0038u) {      /* (the interrupt: FRAMES counted on both, compared apart) */
                sm = same_but_frames(&ro, &rz);
            }
            if (E[e].font) sm = same_cells(&ro, &rz);
            if (!ro.back && !rz.back) sr = sm = ro.err == rz.err;   /* (neither back: a report, or off somewhere: the report's
                                         * code compared, the ROMs' own ways to it not) */
            if (getenv("EH_FIT") && cs[i].npoke && cs[i].poke[0].a == 0x5C4Bu) {   /* (development: the memory movers' features) */
                const uint8_t *pv = cs[i].poke[0].v;
                uint32_t k, a = E[e].addr == 0x19E5u ? cs[i].de : cs[i].hl, n = E[e].addr == 0x19E5u ? (uint32_t)(cs[i].hl - cs[i].de) : cs[i].bc;
                uint32_t se = pv[26] | (uint32_t)pv[27] << 8, moved = 0, cnt = 0;
                for (k = 0; k < 14u; k++) { uint32_t p = pv[k * 2u] | (uint32_t)pv[k * 2u + 1u] << 8; if (p > a) cnt++; }
                moved = se - a + 1u;
                printf("FIT %04X a %04X n %u se %04X moved %u k %u T %u R %u back %u\n", E[e].addr, a, n, se, moved, cnt, ro.t, ro.r, ro.back);
            }
            if (getenv("EH_KB")) {
                char a[200], b[200];
                reg_str(&ro, a, sizeof a); reg_str(&rz, b, sizeof b);
                if (getenv("EH_STACK")) {
                    uint32_t k;
                    printf("KS p%u in AF %04X BC %04X DE %04X HL %04X:", eh_kb_path, cs[i].af, cs[i].bc, cs[i].de, cs[i].hl);
                    for (k = 0; k < ro.nch; k++) if (ro.ch_a[k] >= STACK - 256u && ro.ch_a[k] < STACK - 2u) printf(" %04X=%02X", ro.ch_a[k], ro.ch_v[k]);
                    printf(" | ZX/FM:");
                    for (k = 0; k < rz.nch; k++) if (rz.ch_a[k] >= STACK - 256u && rz.ch_a[k] < STACK - 2u) printf(" %04X=%02X", rz.ch_a[k], rz.ch_v[k]);
                    printf("\n");
                }
                printf("KB p%u dT %d dR %d r%d m%d | %s | %s | %s\n", eh_kb_path, (int)ro.t - (int)rz.t, (int)((ro.r - rz.r) & 0x7Fu) > 63 ? (int)((ro.r - rz.r) & 0x7Fu) - 128 : (int)((ro.r - rz.r) & 0x7Fu),
                       sr, sm, cs[i].label, a, b);
            }
            st = (!cs[i].di && !cs[i].tcmp) || (ro.t == rz.t && ro.r == rz.r && (!ro.back || (ro.ne == rz.ne &&
                               !memcmp(ro.et, rz.et, (ro.ne < NE ? ro.ne : NE) * sizeof ro.et[0]))));   /* (the port's writes: when
                                         * and what, with the time) */
            if (cs[i].di || cs[i].tcmp) tcases++;
            same_r += sr; same_m += sm; same_t += st && (cs[i].di || cs[i].tcmp);
            if ((getenv("EH_MEM") ? !sm : (!sr || !sm || !st)) && shown < (getenv("EH_SHOW") ? (uint32_t)atoi(getenv("EH_SHOW")) : 3u)) {
                char a[200], b[200];
                reg_str(&ro, a, sizeof a); reg_str(&rz, b, sizeof b);
                printf("    %-24s original %s\n    %-24s ZX/FM    %s\n", cs[i].label, a, "", b);
                if (ro.ne != rz.ne || memcmp(ro.et, rz.et, (ro.ne < NE ? ro.ne : NE) * sizeof ro.et[0])) {
                    uint32_t k;
                    printf("      port FE: original %u:", ro.ne);
                    for (k = 0; k < ro.ne && k < 8u; k++) printf(" %u/%02X", ro.et[k] >> 5, ro.et[k] & 31u);
                    printf("; ZX/FM %u:", rz.ne);
                    for (k = 0; k < rz.ne && k < 8u; k++) printf(" %u/%02X", rz.et[k] >> 5, rz.et[k] & 31u);
                    printf("\n");
                }
                if (!sm && E[e].font) {          /* (the changes outside the picture's bytes, both) */
                    uint32_t k;
                    printf("      original:");
                    for (k = 0; k < ro.nch; k++) if (ro.ch_a[k] >= 0x5800u) printf(" %04X=%02X", ro.ch_a[k], ro.ch_v[k]);
                    printf("\n      ZX/FM:   ");
                    for (k = 0; k < rz.nch; k++) if (rz.ch_a[k] >= 0x5800u) printf(" %04X=%02X", rz.ch_a[k], rz.ch_v[k]);
                    printf("\n");
                } else if (!sm) {
                    uint32_t k, q = 0;
                    for (k = 0; k < ro.nch && k < rz.nch && q < 4u; k++)
                        if (ro.ch_a[k] != rz.ch_a[k] || ro.ch_v[k] != rz.ch_v[k]) { printf("      mem: original %04X=%02X, ZX/FM %04X=%02X\n", ro.ch_a[k], ro.ch_v[k], rz.ch_a[k], rz.ch_v[k]); q++; }
                }
                shown++;
            }
            all++; all_same += sr && sm && st;
        }
        printf("%-12s %04X: %3u cases: registers %3u, memory %3u, T-states and R %u of %u\n", E[e].name, E[e].addr, ncs, same_r, same_m, same_t, tcases);
        if (!dump && !regs_file && (((E[e].need & 1u) && same_r != ncs) || ((E[e].need & 2u) && same_m != ncs) || ((E[e].need & 4u) && same_t != tcases))) {
            printf("FAILED %s: not as the original's in every case\n", E[e].name);
            fails++;
        }
    }
    printf("entry_host: %u of %u cases the same in all%s\n", all_same, all, fails ? "" : "; every entry as required");
    return fails ? 1 : 0;
}
