/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* cpm.c: a CP/M .COM program (ZEXDOC, ZEXALL) on the Z80 core: loaded at 0x0100, the BDOS's console calls (2, 9)
 * answered at 0x0005, the end at 0x0000. Prints what the program prints; exits 1 when it says ERROR, 2 when it never
 * says it is complete. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char mem[65536];
static char outbuf[1 << 16];
static size_t outlen;
static int done;

static void put(int c)
{
    putchar(c);
    if (outlen + 1 < sizeof outbuf) outbuf[outlen++] = (char)c;
}

#define Z80_CONT_M1(a)    (t += 4)
#define Z80_CONT_RD(a, n) (t += (n))
#define Z80_CONT_WR(a, n) (t += (n))
#define Z80_CONT_NR(a, n) (t += (n))
#define Z80_CONT_NW(a, n) (t += (n))
#define Z80_RD(a)         (mem[(a)])
#define Z80_WR(a, v)      (mem[(a)] = (unsigned char)(v))
#define Z80_IN(p)         (t += 4, (unsigned char)0xFF)
#define Z80_OUT(p, v)     (t += 4)
#define Z80_HOOK_M1() do { \
    if (pc == 0x0005) { \
        if (z->bc.b.l == 2) put(z->de.b.l); \
        else if (z->bc.b.l == 9) { unsigned a_ = z->de.w; while (mem[a_ & 0xFFFF] != '$') put(mem[a_++ & 0xFFFF]); } \
        fflush(stdout); \
    } else if (pc == 0x0000) { done = 1; t_end = t; } \
} while (0)
#include "z80/z80_core.h"

int main(int argc, char **argv)
{
    FILE *f;
    long n;
    z80_t z;
    unsigned long long total = 0;
    if (argc != 2 || !(f = fopen(argv[1], "rb"))) { fprintf(stderr, "usage: cpm FILE.COM\n"); return 3; }
    n = (long)fread(mem + 0x100, 1, 0xFE00 - 0x100, f);
    fclose(f);
    if (n <= 0) { fprintf(stderr, "cpm: %s is empty\n", argv[1]); return 3; }
    z80_tables();
    z80_reset(&z);
    z.type = Z80_NMOS; z.bus = 0xFF; z.int_len = 0;
    mem[0x0000] = 0x76;                         /* the end: the hook stops before it runs */
    mem[0x0005] = 0xC9;                         /* the BDOS: a RET after the hook has answered */
    mem[0x0006] = 0x00; mem[0x0007] = 0xFE;     /* the top of memory, which the exercisers take for their stack */
    z.pc = 0x0100; z.sp.w = 0xFE00;
    while (!done) {
        z.t = 0;
        z80_exec(&z, 1 << 30);
        total += (unsigned long long)z.t;
    }
    printf("\n[%llu T-states]\n", total);
    if (strstr(outbuf, "ERROR")) return 1;
    if (!strstr(outbuf, "complete")) return 2;
    return 0;
}
