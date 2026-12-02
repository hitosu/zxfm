/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* z80.h: the Z80's state, for the core in z80_core.h. */
#ifndef Z80_H
#define Z80_H
#include <stdint.h>

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "z80.h: the register pairs are laid out for a little-endian machine"
#endif

typedef union { uint16_t w; struct { uint8_t l, h; } b; } z80_pair_t;

enum {                                  /* the flags */
    Z80_FC = 0x01, Z80_FN = 0x02, Z80_FP = 0x04, Z80_F3 = 0x08,
    Z80_FH = 0x10, Z80_F5 = 0x20, Z80_FZ = 0x40, Z80_FS = 0x80
};
enum { Z80_NMOS, Z80_CMOS };            /* z80_t.type: OUT (C),0 sends 0x00 (NMOS) or 0xFF (CMOS) */

typedef struct z80 {
    z80_pair_t af, bc, de, hl, ix, iy, sp;
    z80_pair_t af2, bc2, de2, hl2;
    z80_pair_t wz;                      /* MEMPTR: the bits 3 and 5 of BIT n,(HL) come from its high byte */
    uint16_t pc;
    uint8_t i;
    uint8_t r, r7;                      /* R: its low 7 bits count the fetches (r), bit 7 is what LD R,A left (r7) */
    uint8_t iff1, iff2, im;
    uint8_t halted;                     /* in HALT: its fetch repeats until an interrupt */
    uint8_t q;                          /* the flags the last instruction set, 0 if it set none (SCF, CCF) */
    uint8_t ei;                         /* the last instruction was EI: no interrupt before the next one */
    uint8_t ldair;                      /* the last instruction was LD A,I or LD A,R: an interrupt now clears P/V */
    uint8_t nmi;                        /* an NMI waits */
    uint8_t type;                       /* Z80_NMOS, Z80_CMOS */
    uint8_t bus;                        /* the byte on the data bus at an interrupt's acknowledge (0xFF: a Spectrum) */
    uint8_t irq, irq_bus;               /* a device's INT, held low till acknowledged (a Z80 PIO's), and the byte it puts on
                                         * the bus then (its vector) */
    int32_t t;                          /* T-states from the frame's start */
    int32_t int_t, int_len;             /* INT is held low from int_t for int_len T-states (int_len 0: never) */
} z80_t;

#endif
