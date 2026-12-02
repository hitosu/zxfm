/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxbench.h: what the FM-1 is timed on: the 48K ROM starting, then its editor waiting for a key, and three programs
 * of our own put into RAM and jumped to with the ROM's interrupt running (IM 1, every frame):
 *   CPU MIX        uncontended work: a 256-byte LDIR, an IX-indexed loop, a CALL with shifts, ADC, DJNZ
 *   SCREEN WRITES  contended work: 4 KB filled with LDIR in the picture's memory, then 256 bytes XORed in place
 *   HALT LOOP      a game's frame: EI, HALT, then a 512-byte LDIR
 * Needs zx48.h. */
typedef struct {
    const char *name;
    uint16_t at;
    const uint8_t *code;
    uint16_t len;
} zx_work_t;

static const uint8_t ZXW_CPU[] = {
    0x21, 0x00, 0xC0,               /* 8000 LD HL,0xC000 */
    0x11, 0x00, 0xC1,               /* 8003 LD DE,0xC100 */
    0x01, 0x00, 0x01,               /* 8006 LD BC,0x0100 */
    0xED, 0xB0,                     /* 8009 LDIR */
    0xDD, 0x21, 0x00, 0xD0,         /* 800B LD IX,0xD000 */
    0x06, 0x40,                     /* 800F LD B,0x40 */
    0xDD, 0x7E, 0x00,               /* 8011 loop: LD A,(IX+0) */
    0xDD, 0x86, 0x01,               /* 8014 ADD A,(IX+1) */
    0xDD, 0x77, 0x02,               /* 8017 LD (IX+2),A */
    0xDD, 0x23,                     /* 801A INC IX */
    0x07,                           /* 801C RLCA */
    0xA8,                           /* 801D XOR B */
    0xCD, 0x30, 0x80,               /* 801E CALL 0x8030 */
    0x10, 0xEE,                     /* 8021 DJNZ loop */
    0xC3, 0x00, 0x80,               /* 8023 JP 0x8000 */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,   /* 8026 */
    0xC5,                           /* 8030 PUSH BC */
    0x06, 0x04,                     /* 8031 LD B,4 */
    0xCB, 0x3F,                     /* 8033 sub: SRL A */
    0x89,                           /* 8035 ADC A,C */
    0x10, 0xFB,                     /* 8036 DJNZ sub */
    0xC1,                           /* 8038 POP BC */
    0xC9                            /* 8039 RET */
};
static const uint8_t ZXW_SCREEN[] = {
    0x3A, 0x80, 0x90,               /* 9000 LD A,(0x9080) */
    0x3C,                           /* 9003 INC A */
    0x32, 0x80, 0x90,               /* 9004 LD (0x9080),A */
    0x21, 0x00, 0x40,               /* 9007 LD HL,0x4000 */
    0x77,                           /* 900A LD (HL),A */
    0x11, 0x01, 0x40,               /* 900B LD DE,0x4001 */
    0x01, 0xFF, 0x0F,               /* 900E LD BC,0x0FFF */
    0xED, 0xB0,                     /* 9011 LDIR */
    0x21, 0x00, 0x48,               /* 9013 LD HL,0x4800 */
    0x06, 0x00,                     /* 9016 LD B,0 */
    0x7E,                           /* 9018 x: LD A,(HL) */
    0xEE, 0x55,                     /* 9019 XOR 0x55 */
    0x77,                           /* 901B LD (HL),A */
    0x23,                           /* 901C INC HL */
    0x10, 0xF9,                     /* 901D DJNZ x */
    0xC3, 0x00, 0x90                /* 901F JP 0x9000 */
};
static const uint8_t ZXW_HALT[] = {
    0xFB,                           /* A000 EI */
    0x76,                           /* A001 HALT */
    0x21, 0x00, 0xC0,               /* A002 LD HL,0xC000 */
    0x11, 0x00, 0xC8,               /* A005 LD DE,0xC800 */
    0x01, 0x00, 0x02,               /* A008 LD BC,0x0200 */
    0xED, 0xB0,                     /* A00B LDIR */
    0xC3, 0x00, 0xA0                /* A00D JP 0xA000 */
};
static const zx_work_t ZX_WORKS[] = {
    {"CPU MIX", 0x8000, ZXW_CPU, sizeof ZXW_CPU},
    {"SCREEN WRITES", 0x9000, ZXW_SCREEN, sizeof ZXW_SCREEN},
    {"HALT LOOP", 0xA000, ZXW_HALT, sizeof ZXW_HALT},
};
#define ZX_NWORKS 3u
#define ZX_BOOT_FRAMES 200u             /* the ROM's start, to its editor (it is there after ~90: tests/zx) */

/* a program into RAM, the CPU sent to it (its stack and interrupts as the ROM left them) */
static void zx_work_start(const zx_work_t *w)
{
    uint32_t i;
    for (i = 0; i < w->len; i++)
        zx.wr[(uint32_t)(w->at + i) >> 14][(w->at + i) & 0x3FFFu] = w->code[i];
    zx.cpu.pc = w->at;
    zx.cpu.halted = 0;
}
