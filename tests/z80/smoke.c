/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* smoke.c: the Z80 core on a flat 64 KB with no contention: a short program's results and T-states, an interrupt
 * out of HALT, and a few instructions' flags worked out by hand. The full checks are ZEXDOC / ZEXALL (cpm.c). */
#include <stdio.h>
#include <string.h>

static unsigned char mem[65536];
#define Z80_CONT_M1(a)    (t += 4)
#define Z80_CONT_RD(a, n) (t += (n))
#define Z80_CONT_WR(a, n) (t += (n))
#define Z80_CONT_NR(a, n) (t += (n))
#define Z80_CONT_NW(a, n) (t += (n))
#define Z80_RD(a)         (mem[(a)])
#define Z80_WR(a, v)      (mem[(a)] = (unsigned char)(v))
#define Z80_IN(p)         (t += 4, (unsigned char)0xFF)
#define Z80_OUT(p, v)     (t += 4)
#include "z80/z80_core.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void load(z80_t *z, const unsigned char *p, unsigned n)
{
    memset(mem, 0, sizeof mem);
    memcpy(mem, p, n);
    z80_reset(z);
    z->t = 0; z->int_t = 0; z->int_len = 0; z->type = Z80_NMOS; z->bus = 0xFF;
}

/* one instruction from 0x0000 with A, F and B as given: the flags it leaves */
static unsigned flags1(unsigned char o1, unsigned char o2, unsigned a, unsigned f, unsigned b)
{
    z80_t z; unsigned char p[2]; p[0] = o1; p[1] = o2;
    load(&z, p, 2);
    z.af.b.h = (unsigned char)a; z.af.b.l = (unsigned char)f; z.bc.b.h = (unsigned char)b;
    z80_exec(&z, 1);
    return z.af.b.l;
}

int main(void)
{
    static const unsigned char prog[] = {
        0x31, 0xF0, 0xFF,       /* LD SP,0xFFF0 */
        0x06, 0x0A,             /* LD B,10 */
        0xAF,                   /* XOR A */
        0x80,                   /* loop: ADD A,B */
        0x10, 0xFD,             /* DJNZ loop */
        0x32, 0x00, 0x80,       /* LD (0x8000),A: 55 */
        0x21, 0x34, 0x12,       /* LD HL,0x1234 */
        0xE5, 0xD1,             /* PUSH HL, POP DE */
        0x3E, 0x15, 0xC6, 0x27, /* LD A,0x15; ADD A,0x27: 0x3C */
        0x27,                   /* DAA: 0x42 */
        0x32, 0x01, 0x80,       /* LD (0x8001),A */
        0xDD, 0x21, 0x00, 0x80, /* LD IX,0x8000 */
        0xDD, 0x7E, 0x01,       /* LD A,(IX+1) */
        0xDD, 0x34, 0x02,       /* INC (IX+2) */
        0x37, 0x3F,             /* SCF, CCF */
        0x21, 0x00, 0x90, 0x11, 0x00, 0x91, 0x01, 0x05, 0x00,
        0xED, 0xB0,             /* LDIR: 5 bytes from 0x9000 to 0x9100 */
        0x76                    /* HALT, at 0x0030 */
    };
    z80_t z;
    int i;
    z80_tables();

    load(&z, prog, sizeof prog);
    for (i = 0; i < 5; i++) mem[0x9000 + i] = (unsigned char)(i + 1);
    z80_exec(&z, 459);
    CHECK(z.t == 459);
    CHECK(z.halted == 1 && z.pc == 0x0030);
    CHECK(mem[0x8000] == 55);
    CHECK(mem[0x8001] == 0x42 && z.af.b.h == 0x42);
    CHECK(mem[0x8002] == 1);
    CHECK(z.bc.w == 0 && z.de.w == 0x9105 && z.hl.w == 0x9005);
    CHECK(memcmp(mem + 0x9000, mem + 0x9100, 5) == 0);
    CHECK(!(z.af.b.l & (Z80_FC | Z80_FP)));
    CHECK(z.sp.w == 0xFFF0 && z.ix.w == 0x8000);
    CHECK((z.r & 0x7F) == 53);              /* the fetches: 43 instructions (LDIR 5 times), 3 DD prefixes, LDIR's 5 EDs, ... */
    if ((z.r & 0x7F) != 53) printf("R = %u\n", z.r & 0x7F);

    {   /* IM 1, EI, HALT; INT from T-state 100: taken at 100, the handler at 0x0038 */
        static const unsigned char p[] = { 0xED, 0x56, 0xFB, 0x76 };
        load(&z, p, sizeof p);
        mem[0x38] = 0x3E; mem[0x39] = 0x77; mem[0x3A] = 0x76;   /* LD A,0x77; HALT */
        z.int_t = 100; z.int_len = 32;
        z80_exec(&z, 300);
        CHECK(z.t == 300);
        CHECK(z.af.b.h == 0x77 && z.iff1 == 0 && z.halted == 1 && z.pc == 0x003A);
        CHECK(z.sp.w == 0xFFFD && mem[0xFFFD] == 0x04 && mem[0xFFFE] == 0x00);
    }

    CHECK(flags1(0xAF, 0, 0x55, 0, 0) == (Z80_FZ | Z80_FP));                             /* XOR A */
    CHECK(flags1(0x80, 0, 0x7F, 0, 0x01) == (Z80_FS | Z80_FH | Z80_FP));                 /* ADD A,B: 0x80 */
    CHECK(flags1(0x90, 0, 0x00, 0, 0x01) == 0xBB);                                        /* SUB B: 0xFF */
    CHECK(flags1(0xB8, 0, 0x00, 0, 0x01) == (Z80_FS | Z80_FH | Z80_FN | Z80_FC));         /* CP B */
    CHECK(flags1(0xB8, 0, 0x00, 0, 0x28) == (Z80_FS | Z80_F5 | Z80_FN | Z80_FC | Z80_F3 | Z80_FH)); /* CP: 3, 5 of B */
    CHECK(flags1(0xCB, 0x7F, 0x80, Z80_FC, 0) == (Z80_FS | Z80_FH | Z80_FC));            /* BIT 7,A */
    CHECK(flags1(0xCB, 0x47, 0x00, 0, 0) == (Z80_FZ | Z80_FP | Z80_FH));                 /* BIT 0,A on 0 */
    CHECK(flags1(0x37, 0, 0x00, 0x28, 0) == (Z80_FC | Z80_F3 | Z80_F5));                 /* SCF after none: (Q ^ F) | A */
    CHECK(flags1(0x27, 0, 0x9A, 0, 0) == (Z80_FC | Z80_FH | Z80_FZ | Z80_FP));           /* DAA: 0x9A -> 0x00 */
    CHECK(flags1(0x3C, 0, 0x7F, 0, 0) == (Z80_FS | Z80_FH | Z80_FP));                    /* INC A: 0x80 */
    CHECK(flags1(0x3D, 0, 0x80, 0, 0) == (Z80_FH | Z80_FP | Z80_FN | Z80_F5 | Z80_F3));  /* DEC A: 0x7F */

    printf(fails ? "z80 smoke: %d FAILED\n" : "z80 smoke: ok\n", fails);
    return fails != 0;
}
