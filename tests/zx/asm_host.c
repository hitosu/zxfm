/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* asm_host.c: tools/zxasm.py's run test. asm_run.asm, assembled by tests/zx/run.sh into asm_run.h (the image, and a
 * #define AR_... for each name), runs on the Z80 core from 0x0000 on a flat 64 KB, an interrupt at each frame's start,
 * until a HALT with interrupts off. Then what each of its routines left in memory is checked against the same work
 * done here in C, the ports' accesses against the order they come in, and the directives' bytes as written.
 *   asm_host        (asm_run.h through -I) */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static uint8_t mem[65536];
typedef struct { char k; uint16_t port; uint8_t v; } io_t;
#define IO_MAX 64
static io_t io_log[IO_MAX];
static int io_n;

static uint8_t io_value(uint32_t p) { return (uint8_t)((p >> 8) * 13u + (p & 0xFFu) * 7u + 0x11u); }
static void io_note(char k, uint32_t p, uint8_t v)
{
    if (io_n < IO_MAX) { io_log[io_n].k = k; io_log[io_n].port = (uint16_t)p; io_log[io_n].v = v; }
    io_n++;
}
static uint8_t io_in(uint32_t p) { uint8_t v = io_value(p); io_note('I', p, v); return v; }
static void io_out(uint32_t p, uint8_t v) { io_note('O', p, v); }

#define Z80_CONT_M1(a)    (t += 4)
#define Z80_CONT_RD(a, n) (t += (n))
#define Z80_CONT_WR(a, n) (t += (n))
#define Z80_CONT_NR(a, n) (t += (n))
#define Z80_CONT_NW(a, n) (t += (n))
#define Z80_RD(a)         (mem[(a)])
#define Z80_WR(a, v)      (mem[(a)] = (uint8_t)(v))
#define Z80_IN(p)         (t += 4, io_in(p))
#define Z80_OUT(p, v)     (t += 4, io_out((p), (uint8_t)(v)))
#include "z80/z80_core.h"
#include "asm_run.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static unsigned w16(unsigned a) { return mem[a & 0xFFFFu] | (unsigned)mem[(a + 1) & 0xFFFFu] << 8; }
static int same(unsigned a, const uint8_t *want, unsigned n) { return memcmp(mem + a, want, n) == 0; }

/* ---- the Z80's work in C ---- */

static unsigned even(unsigned v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1u); }

/* ADD ADC SUB SBC AND XOR OR CP (0-7): A and the documented flags (S Z H P/V N C) */
static void alu(int op, unsigned a, unsigned b, unsigned cin, uint8_t *ra, uint8_t *rf)
{
    unsigned r, f;
    if (op <= 1) {
        r = a + b + (op == 1 ? cin : 0u);
        f = ((a ^ b ^ r) & 0x10u) | ((~(a ^ b) & (a ^ r) & 0x80u) ? 0x04u : 0u) | (r > 0xFFu ? 0x01u : 0u);
    } else if (op == 2 || op == 3 || op == 7) {
        int d = (int)a - (int)b - (int)(op == 3 ? cin : 0u);
        r = (unsigned)d & 0xFFu;
        f = ((a ^ b ^ (unsigned)d) & 0x10u) | (((a ^ b) & (a ^ r) & 0x80u) ? 0x04u : 0u) | 0x02u | (d < 0 ? 0x01u : 0u);
    } else {
        r = op == 4 ? (a & b) : op == 5 ? (a ^ b) : (a | b);
        f = (op == 4 ? 0x10u : 0u) | (even(r & 0xFFu) ? 0x04u : 0u);
    }
    r &= 0xFFu;
    f |= (r & 0x80u) | (r ? 0u : 0x40u);
    *ra = (uint8_t)(op == 7 ? a : r);
    *rf = (uint8_t)f;
}

/* ADC HL (sbc 0) and SBC HL (sbc 1): HL and the documented flags */
static void alu16(int sbc, unsigned x, unsigned y, unsigned c, unsigned *r, unsigned *f)
{
    int32_t d = sbc ? (int32_t)x - (int32_t)y - (int32_t)c : (int32_t)(x + y + c);
    unsigned s = (unsigned)d & 0xFFFFu, ov = sbc ? ((x ^ y) & (x ^ s) & 0x8000u) : (~(x ^ y) & (x ^ s) & 0x8000u);
    *r = s;
    *f = (s & 0x8000u ? 0x80u : 0u) | (s ? 0u : 0x40u) | ((x ^ y ^ (unsigned)d) & 0x1000u ? 0x10u : 0u) |
         (ov ? 0x04u : 0u) | (sbc ? 0x02u : 0u) | ((sbc ? d < 0 : d > 0xFFFF) ? 0x01u : 0u);
}

/* RLC RRC RL RR SLA SRA SLL SRL (0-7) */
static uint8_t rot(int op, unsigned v, unsigned cin, unsigned *cout)
{
    *cout = (op & 1) ? (v & 1u) : (v >> 7);
    switch (op) {
    case 0: return (uint8_t)(v << 1 | v >> 7);
    case 1: return (uint8_t)(v >> 1 | v << 7);
    case 2: return (uint8_t)(v << 1 | cin);
    case 3: return (uint8_t)(v >> 1 | cin << 7);
    case 4: return (uint8_t)(v << 1);
    case 5: return (uint8_t)(v >> 1 | (v & 0x80u));
    case 6: return (uint8_t)(v << 1 | 1u);
    default: return (uint8_t)(v >> 1);
    }
}

/* NZ Z NC C PO PE P M (0-7) */
static int taken(unsigned f, int cc)
{
    static const unsigned bit[4] = { 0x40, 0x01, 0x04, 0x80 };
    return !!(f & bit[cc >> 1]) == (cc & 1);
}

static long bcd(const uint8_t *p)
{
    long v = 0;
    int i;
    for (i = 3; i >= 0; i--) v = v * 100 + (p[i] >> 4) * 10 + (p[i] & 15);
    return v;
}
static void to_bcd(long v, uint8_t *p)
{
    int i;
    for (i = 0; i < 4; i++, v /= 100) p[i] = (uint8_t)((v % 100 / 10) << 4 | v % 10);
}

/* ---- the routines' results ---- */

static void check_regs(void)
{
    const unsigned r = AR_R_REGS;
    uint8_t b = 0x11, c = 0x22, d = 0x33, e = 0x44, h = 0x55, l = 0x66, a = 0x77, w[21];
    b = c; c = d; d = e; e = h; h = l; l = a; a = b;
    w[0] = c; w[1] = b; w[2] = e; w[3] = d; w[4] = l; w[5] = h; w[6] = a;
    w[7] = b; w[8] = c; w[9] = d; w[10] = e; w[11] = a; w[12] = (uint8_t)((r + 12) >> 8); w[13] = (uint8_t)(r + 13);
    w[14] = w[7]; w[15] = w[8];
    w[16] = (uint8_t)(w[9] * 3);
    w[17] = w[9]; w[18] = (uint8_t)((r + 9) >> 8);
    w[19] = (uint8_t)(r + 10); w[20] = w[10];
    CHECK(same(r, w, sizeof w));
}

static void check_arith(void)
{
    static const uint8_t mul_in[16] = { 0, 0, 1, 1, 255, 255, 17, 15, 200, 3, 13, 250, 128, 2, 99, 101 };
    static const unsigned div_in[6][2] = { { 1000, 7 }, { 65535, 255 }, { 12345, 1 }, { 0, 9 }, { 54321, 200 },
                                           { 40000, 129 } };
    uint16_t s = 0;
    uint8_t buf[64], x = 0x31;
    unsigned k, crc = 0xFFFF;
    for (k = 0; k < 200; k++) s = (uint16_t)(s + 1000 + k);
    CHECK(w16(AR_R_SUM) == s);
    CHECK(same(AR_MUL_IN, mul_in, 16));
    for (k = 0; k < 8; k++) CHECK(w16(AR_R_MUL + 2 * k) == (unsigned)mul_in[2 * k] * mul_in[2 * k + 1]);
    for (k = 0; k < 6; k++) {
        CHECK(w16(AR_DIV_IN + 3 * k) == div_in[k][0] && mem[AR_DIV_IN + 3 * k + 2] == div_in[k][1]);
        CHECK(w16(AR_R_DIV + 3 * k) == div_in[k][0] / div_in[k][1]);
        CHECK(mem[AR_R_DIV + 3 * k + 2] == div_in[k][0] % div_in[k][1]);
    }
    for (k = 0; k < 64; k++) { buf[k] = x; x = (uint8_t)(x * 5 + 0x17); }
    CHECK(same(AR_R_CRCBUF, buf, 64));
    for (k = 0; k < 64; k++) {
        int i;
        crc ^= (unsigned)buf[k] << 8;
        for (i = 0; i < 8; i++) crc = (crc & 0x8000u) ? ((crc << 1) ^ 0x1021u) & 0xFFFFu : (crc << 1) & 0xFFFFu;
    }
    CHECK(w16(AR_R_CRC) == crc);
}

static void check_sort_block(void)
{
    static const uint8_t in[16] = { 0x5A, 3, 0xFF, 0, 0x80, 0x7F, 17, 17, 200, 1, 99, 0x42, 0xC3, 8, 250, 64 };
    static const char blk[] = "ABCDEFGHIJ";
    uint8_t s[16], b[10];
    unsigned i, j;
    CHECK(AR_N_SORT == 16 && same(AR_SORT_IN, in, 16));
    memcpy(s, in, 16);
    for (i = 1; i < 16; i++)
        for (j = i; j > 0 && s[j - 1] > s[j]; j--) { uint8_t t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; }
    CHECK(same(AR_R_SORT, s, 16));
    CHECK(same(AR_BLK_IN, (const uint8_t *)blk, 10));
    memcpy(b, blk, 10);
    memmove(b + 2, b, 8);
    CHECK(same(AR_R_BLK, b, 10));
    {   /* CPIR / CPDR: where each search stops, BC, Z and P/V */
        const char *e = strchr(blk, 'E'), *bb = strchr(blk, 'B');
        unsigned ei = (unsigned)(e - blk), bi = (unsigned)(bb - blk);
        CHECK(w16(AR_R_CPIR) == AR_BLK_IN + ei + 1 && w16(AR_R_CPIR + 2) == 10 - ei - 1);
        CHECK(mem[AR_R_CPIR + 4] == 0x44);
        CHECK(w16(AR_R_CPIR + 5) == AR_BLK_IN + bi - 1 && w16(AR_R_CPIR + 7) == 10 - (10 - bi));
        CHECK(w16(AR_R_CPIR + 9) == AR_BLK_IN + 10 && mem[AR_R_CPIR + 11] == 0);
    }
    {   /* LDI LDI, LDD, CPI CPI, CPD CPD */
        const uint8_t w[4] = { (uint8_t)blk[2], (uint8_t)blk[3], 0, (uint8_t)blk[9] };
        CHECK(same(AR_R_LDI, w, 4) && w16(AR_R_LDI + 4) == 0 && w16(AR_R_LDI + 6) == 0);
        CHECK(w16(AR_R_LDI + 8) == AR_BLK_IN - 1);
    }
}

static void check_rot_bit(void)
{
    static const uint8_t in[8] = { 0x00, 0x01, 0x80, 0x81, 0x5A, 0xA5, 0xFF, 0x7E };
    unsigned i, c;
    int op;
    CHECK(same(AR_ROT_IN, in, 8));
    for (i = 0; i < 8; i++) {
        uint8_t w[14];
        unsigned e = 0;
        for (op = 0; op < 8; op++) {
            w[op] = rot(op, in[i], op == 2 || op == 3, &c);
            e = e << 1 | c;
        }
        w[8] = (uint8_t)e;
        e = 0;
        for (op = 0; op < 4; op++) {                    /* RLCA RRCA RLA (carry 0) RRA (carry 1) */
            w[9 + op] = rot(op, in[i], op == 3, &c);
            e = e << 1 | c;
        }
        w[13] = (uint8_t)e;
        CHECK(same(AR_R_ROT + 14 * i, w, 14));
    }
    {
        uint8_t w[16];
        memset(w, 0, sizeof w);
        w[0] = rot(0, 0x81, 0, &c); w[1] = rot(1, 0x81, 0, &c); w[2] = rot(2, 0x40, 0, &c); w[3] = rot(3, 0x02, 1, &c);
        for (op = 4; op < 8; op++) w[op] = rot(op, 0x81, 0, &c);
        w[8] = w[9] = rot(0, 0x0F, 0, &c);
        w[10] = (uint8_t)(0x34 << 4 | (0x12 & 15)); w[11] = (uint8_t)((0x12 & 0xF0) | 0x34 >> 4);      /* RLD */
        w[12] = (uint8_t)(0x12 << 4 | 0x34 >> 4); w[13] = (uint8_t)((0x12 & 0xF0) | (0x34 & 15));     /* RRD */
        CHECK(same(AR_R_ROTM, w, 16));
    }
    {
        uint8_t w[10];
        w[0] = 0x01 | 0x80 | 0x08;
        w[1] = (uint8_t)(0xFF & ~0x01 & ~0x80 & ~0x10);
        w[2] = 0x5A;
        w[3] = w[4] = mem[AR_BIT_IN];
        w[5] = (uint8_t)(0xFF & ~0x02 & ~0x40);
        w[6] = 0x20;
        w[8] = 0x0F | 0x80;
        w[7] = w[9] = (uint8_t)(w[8] & ~0x01);
        CHECK(mem[AR_BIT_IN] == 0xC3 && same(AR_R_BIT, w, 10));
    }
}

static void check_alu(void)
{
    static const uint8_t in[8][3] = { { 0x00, 0x00, 0 }, { 0x7F, 0x01, 0 }, { 0x80, 0x80, 1 }, { 0xFF, 0x01, 1 },
                                      { 0x0F, 0x01, 0 }, { 0x10, 0x01, 1 }, { 0x5A, 0xA5, 0 }, { 0x3C, 0xC3, 1 } };
    static const unsigned in16[4][3] = { { 0x7FFF, 0x0001, 0 }, { 0xFFFF, 0x0001, 0 }, { 0x1234, 0x4321, 1 },
                                         { 0x8000, 0x8000, 1 } };
    unsigned i, r, f;
    int op;
    CHECK(same(AR_ALU_IN, &in[0][0], 24));
    for (i = 0; i < 8; i++)
        for (op = 0; op < 8; op++) {
            uint8_t a, fl;
            unsigned at = AR_R_ALU + 16 * i + 2 * (unsigned)op;
            alu(op, in[i][0], in[i][1], in[i][2], &a, &fl);
            CHECK(mem[at] == a && (mem[at + 1] & 0xD7) == fl);
            if (mem[at] != a || (mem[at + 1] & 0xD7) != fl)
                printf("  case %u op %d: %02X %02X, not %02X %02X\n", i, op, mem[at], mem[at + 1] & 0xD7, a, fl);
        }
    for (i = 0; i < 4; i++) {
        CHECK(w16(AR_ALU16_IN + 5 * i) == in16[i][0] && w16(AR_ALU16_IN + 5 * i + 2) == in16[i][1]);
        alu16(0, in16[i][0], in16[i][1], in16[i][2], &r, &f);
        CHECK(w16(AR_R_ALU16 + 6 * i) == r && (mem[AR_R_ALU16 + 6 * i + 2] & 0xD7) == f);
        alu16(1, in16[i][0], in16[i][1], in16[i][2], &r, &f);
        CHECK(w16(AR_R_ALU16 + 6 * i + 3) == r && (mem[AR_R_ALU16 + 6 * i + 5] & 0xD7) == f);
    }
    CHECK(w16(AR_R_ADD16) == ((0x1234 + 0x1111) & 0xFFFF) && w16(AR_R_ADD16 + 2) == ((0x8000 + 0x9000) & 0xFFFF));
    CHECK(w16(AR_R_ADD16 + 4) == 0x0180 * 2 && w16(AR_R_ADD16 + 6) == 0xFFFE && w16(AR_R_ADD16 + 8) == 0x0303);
    {   /* BCD: 8 digits added and subtracted */
        long x = bcd(mem + AR_BCD_X), y = bcd(mem + AR_BCD_Y), s = x + y, d = x - y;
        uint8_t w[10];
        CHECK(x == 12345678 && y == 98765432);
        to_bcd(s % 100000000, w);
        w[4] = s >= 100000000;
        to_bcd(d < 0 ? d + 100000000 : d, w + 5);
        w[9] = d < 0;
        CHECK(same(AR_R_BCD, w, 10));
    }
    {   /* NEG, CPL, SCF, CCF, DAA */
        uint8_t w[8], a;
        alu(2, 0, 0x80, 0, &a, &w[2]);
        w[0] = (uint8_t)(0 - 1);
        w[1] = a;
        w[3] = (uint8_t)~0x5A;
        w[4] = 1;
        w[5] = 0;
        w[6] = 0x42;                                    /* 15 + 27 */
        w[7] = 0x27;                                    /* 42 - 15 */
        CHECK(same(AR_R_MISC, w, 8));
    }
}

static void check_stack_cc(void)
{
    unsigned st[8], sp = 0, bc, de, hl, ix, iy, k;
    int s, cc;
    uint8_t w[29];
    st[sp++] = 0x1122; st[sp++] = 0x3344; st[sp++] = 0x5566; st[sp++] = 0x7788; st[sp++] = 0x99AA;
    bc = st[--sp]; de = st[--sp]; ix = st[--sp]; iy = st[--sp]; hl = st[--sp];
    w[0] = (uint8_t)bc; w[1] = (uint8_t)(bc >> 8); w[2] = (uint8_t)de; w[3] = (uint8_t)(de >> 8);
    w[4] = (uint8_t)hl; w[5] = (uint8_t)(hl >> 8); w[6] = (uint8_t)ix; w[7] = (uint8_t)(ix >> 8);
    w[8] = (uint8_t)iy; w[9] = (uint8_t)(iy >> 8);
    w[10] = 0xEF; w[11] = 0xBE;                         /* EX (SP),HL: the BEEF pushed */
    w[12] = 0xFE; w[13] = 0xCA;                         /* EX (SP),IX: the CAFE HL left there */
    w[14] = 0x34; w[15] = 0x12;                         /* EX (SP),IY: IX's 1234 */
    w[16] = 0x56;                                       /* POP AF: IY's 5678 */
    w[17] = 0x04; w[18] = 0x03; w[19] = 0x02; w[20] = 0x01;     /* EX DE,HL */
    w[21] = w[22] = 0x11; w[23] = w[24] = 0x33; w[25] = w[26] = 0x55;   /* EXX */
    w[27] = 0x77; w[28] = 0x88;                         /* EX AF,AF' */
    CHECK(same(AR_R_STACK, w, sizeof w));
    CHECK(w16(AR_R_SP) == 0xFFFE && w16(AR_R_SP + 2) == AR_R_STK + 2 && w16(AR_R_SP + 4) == AR_R_STK + 6 &&
          w16(AR_R_SP + 6) == AR_R_STK + 10);
    for (k = 0; k < 12; k++) CHECK(mem[AR_R_STK + k] == ((k & 3) == 2 ? 0xB2 : (k & 3) == 3 ? 0xA1 : 0));
    for (s = 0; s < 2; s++) {                           /* the flags of XOR A; of OR 0x80 then SCF */
        uint8_t a, f;
        unsigned at = AR_R_CC + 18 * (unsigned)s, jp = 0, jr = 0;
        if (s == 0) alu(5, 0, 0, 0, &a, &f); else { alu(6, 0x80, 0x80, 0, &a, &f); f |= 1; }
        for (cc = 0; cc < 8; cc++) {
            jp |= (unsigned)taken(f, cc) << cc;
            if (cc < 4) jr |= (unsigned)taken(f, cc) << cc;
            CHECK(mem[at + 2 + (unsigned)cc] == (taken(f, cc) ? 0xC1 : 0));
            CHECK(mem[at + 10 + (unsigned)cc] == (taken(f, cc) ? 0 : 0xE1));
        }
        CHECK(mem[at] == jp && mem[at + 1] == jr);
    }
    CHECK(w16(AR_R_DJNZ) == 256 && mem[AR_R_JPI] == 0x3A);
    CHECK(mem[AR_R_RST] == 2 * 1 + 0x10);               /* RST 8 twice, RST 10h once */
}

static void check_io(void)
{
    const uint8_t *o = mem + AR_IO_OUT;
    static const uint8_t out[5] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5 };
    io_t w[] = { { 'O', 0x12FE, 0x12 }, { 'O', 0x34FD, 0x56 }, { 'O', 0x34FD, 0x00 }, { 'I', 0x121F, 0 },
                 { 'I', 0x34FD, 0 }, { 'I', 0x34FD, 0 }, { 'O', 0x02FE, o[0] }, { 'O', 0x01FE, o[1] },
                 { 'O', 0x00FE, o[2] }, { 'I', 0x0280, 0 }, { 'I', 0x0180, 0 }, { 'I', 0x0A81, 0 },
                 { 'O', 0x0AFF, o[3] }, { 'O', 0x00EF, o[4] }, { 'I', 0x02C0, 0 }, { 'I', 0x01C0, 0 },
                 { 'O', 0x01DD, o[2] }, { 'O', 0x00DD, o[1] }, { 'I', 0x0133, 0 } };
    const unsigned n = sizeof w / sizeof w[0];
    unsigned i;
    uint8_t r[8];
    CHECK(same(AR_IO_OUT, out, 5));
    for (i = 0; i < n; i++)
        if (w[i].k == 'I') w[i].v = io_value(w[i].port);
    CHECK(io_n == (int)n);
    for (i = 0; i < n && i < (unsigned)io_n; i++) {
        CHECK(io_log[i].k == w[i].k && io_log[i].port == w[i].port && io_log[i].v == w[i].v);
        if (io_log[i].k != w[i].k || io_log[i].port != w[i].port || io_log[i].v != w[i].v)
            printf("  port access %u: %c %04X %02X, not %c %04X %02X\n", i, io_log[i].k, io_log[i].port, io_log[i].v,
                   w[i].k, w[i].port, w[i].v);
    }
    r[0] = io_value(0x121F); r[1] = io_value(0x34FD); r[2] = io_value(0x0280); r[3] = io_value(0x0180);
    r[4] = io_value(0x0133); r[5] = io_value(0x0A81); r[6] = io_value(0x01C0); r[7] = io_value(0x02C0);
    CHECK(same(AR_R_IO, r, 8));
}

static void check_index_loads(void)
{
    unsigned ix = 0x1234, iy, a, b, c;
    uint8_t w[19], m[16];
    a = ix >> 8; b = ix & 0xFF;
    ix = 0x5600 | (ix & 0xFF); ix = (ix & 0xFF00) | b;
    ix = ((ix + 0x100) & 0xFF00) | (ix & 0xFF); ix = (ix & 0xFF00) | ((ix - 1) & 0xFF);
    iy = 0xA0B0; iy = (iy & 0xFF00) | (iy >> 8);
    a = (a + (iy & 0xFF)) & 0xFF;
    c = a;
    w[0] = (uint8_t)ix; w[1] = (uint8_t)(ix >> 8); w[2] = (uint8_t)a; w[3] = (uint8_t)iy; w[4] = (uint8_t)(iy >> 8);
    ix = c << 8 | 0x01;
    w[5] = (uint8_t)ix; w[6] = (uint8_t)(ix >> 8); w[7] = (uint8_t)(a ^ (ix & 0xFF));
    CHECK(same(AR_R_IXH, w, 8));
    memset(m, 0, sizeof m);                             /* (IX+d) (IY+d), IX at m + 8, IY at m */
    m[0] = 0x11; m[15] = 0x22; m[7] = 0x33;
    m[0]++; m[15]--;
    m[8] = (uint8_t)(m[7] + m[0]);
    m[1] = m[0]; m[2] = m[15]; m[3] = 0x99;
    a = 0x40u - m[1];
    a = (a - m[0] - (0x40u < m[1])) & 0xFF;
    a = ((a & m[8]) ^ m[0]) | m[3];
    m[4] = (uint8_t)a;
    CHECK(same(AR_R_IND, m, 16));
    w[0] = w[4] = w[8] = w[17] = 0x57; w[1] = w[5] = w[9] = w[18] = 0x13;
    w[2] = w[6] = w[10] = 0x68; w[3] = w[7] = w[11] = 0x24;
    w[12] = 0xAB; w[13] = 0xCD; w[14] = 0xEF; w[15] = 0xEF + 1; w[16] = 0xAB - 1;
    CHECK(same(AR_R_LD16, w, 19));
    CHECK(mem[AR_R_IR] == 0x5C && mem[AR_R_IR + 1] == 0x80);
    CHECK(mem[AR_R_INT] == 2 && mem[AR_R_INT + 1] == 2);   /* IM 1 and IM 0 at 0x0038, IM 2 at its vector */
}

static void check_directives(void)
{
    static const uint8_t db[6] = { 1, 0xFF, 'A', 'B', 'C', 0x7F }, ds[3] = { 0xE7, 0xE7, 0xE7 };
    const uint8_t dw[6] = { 0x34, 0x12, 0xFE, 0xFF, (uint8_t)AR_D_DB, (uint8_t)(AR_D_DB >> 8) };
    const uint8_t dc[2] = { 'H', 'I' | 0x80 };
    CHECK(same(AR_D_DB, db, 6) && same(AR_D_DW, dw, 6) && same(AR_D_DC, dc, 2) && same(AR_D_DS, ds, 3));
    CHECK(same(AR_D_INC, (const uint8_t *)"SPDX-License-Identifier:", 24));
    CHECK(AR_D_ALIGNED % 256 == 0 && mem[AR_D_ALIGNED] == 0xA1 && AR_D_SPAN == AR_D_ALIGNED - AR_D_DB);
    CHECK((AR_IM2_VEC & 0xFF) == 0xFF && AR_VEC_I == AR_IM2_VEC >> 8 && w16(AR_IM2_VEC) == AR_ISR2);
    CHECK(sizeof asm_run == AR_IM2_VEC + 2);
    CHECK(asm_run[0x08] == 0xC3 && (asm_run[0x09] | asm_run[0x0A] << 8) == AR_RST08);   /* the ORG areas */
    CHECK(asm_run[0x38] == 0xC3 && (asm_run[0x39] | asm_run[0x3A] << 8) == AR_ISR1);
    CHECK(asm_run[0x05] == 0xFF && asm_run[0x0F] == 0xFF && asm_run[0xFF] == 0xFF);    /* never written: the fill */
    CHECK(asm_run[AR_RESULTS_END] == 0xFF && asm_run[AR_V_SP + 2] == 0xFF);
}

int main(void)
{
    z80_t z;
    int frame;
    long long total = 0;
    memcpy(mem, asm_run, sizeof asm_run);
    z80_tables();
    z80_reset(&z);
    z.type = Z80_NMOS; z.bus = 0xFF; z.int_t = 0; z.int_len = 32;
    for (frame = 0; frame < 100; frame++) {             /* an INT for 32 T-states at each frame's start */
        z.t = 0;
        z80_exec(&z, 69888);
        total += z.t;
        if (z.halted && !z.iff1) break;
    }
    CHECK(z.halted && !z.iff1 && z.pc == AR_DONE);
    CHECK(z.sp.w == 0);
    check_regs();
    check_arith();
    check_sort_block();
    check_rot_bit();
    check_alu();
    check_stack_cc();
    check_io();
    check_index_loads();
    check_directives();
    printf("asm run: %d frames, %lld T-states, %u bytes, %d port accesses\n", frame + 1, total,
           (unsigned)sizeof asm_run, io_n);
    if (fails) printf("asm run: %d of %d checks FAILED\n", fails, checks);
    else printf("asm run: %d checks ok\n", checks);
    return fails != 0;
}
