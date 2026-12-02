/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxprint.h: the ZX Printer, on any port with A2 low (0xFB) of the 16K, the 48K, the 128K and the +2 (their edge
 * connector's), as its hardware works: a belt of two styli crossing the paper, a pixel row a pass while the motor
 * runs, the paper fed on all the while. Written: bit 7 the stylus on (a dot burnt where it is), bit 2 the motor off,
 * bit 1 slow (the last rows, so the paper stops where it should). Read: bit 0 the encoder (the stylus at its next dot),
 * bit 7 a stylus at the paper's left edge (a pass starts), bit 6 low (a printer there); the others high. A pass:
 * ZXP_EDGE T-states of the edge, then 256 dots of ZXP_DOT each (ZXP_DOT2 slow), then the rest of the belt, ZXP_PASS
 * (ZXP_PASS2) in all: 50 characters a second at full speed, the printer's own figure. A dot is the next of the pass's
 * 256 once the stylus reaches it (bit 0 high till a write takes it); a dot not written is white. The paper: the rows
 * passed, kept in a ring of ZXP_ROWS (the newest last) for the caller to take (zxp_take), each 32 bytes, bit 7 the
 * leftmost dot, 1 black.
 *   zxp_reset()               at the machine's start: the motor off, the paper kept (the caller's to take)
 *   zxp_in(now) / zxp_out(now, v)   the port (now: the T-state counted since any fixed point, 32 bits wrapping)
 *   zxp_idle(now)             T-states since the motor stopped (0 while it runs; 0xFFFFFFFF before it ever ran)
 *   zxp_rows()                rows waiting; zxp_row(i) the i-th of them (0 the oldest); zxp_take(n) takes n
 *   zxp_put(now, row)         a row printed by ZX/FM's own ROM (its driver in C: the printer's time it spends itself,
 *                             ZXP_RUN_*): onto the paper, the motor taken as stopped at now
 * A run of k rows (k >= 3) printed by the original ROM on this printer takes ZXP_RUN_FIRST + (k - 3) ZXP_PASS + 2
 * ZXP_RUN_SLOW + ZXP_RUN_STOP T-states (measured: its 48 BASIC's LPRINT 8 rows 2,803,947, COPY 176 rows 49,843,965) */
#ifndef ZXP_ROWS
#define ZXP_ROWS 256u                   /* (a power of 2) */
#endif
#define ZXP_EDGE 4000u                  /* the edge's signal, at a pass's start */
#define ZXP_DOT 1000u                   /* a dot's time at full speed (3.5 MHz: 280,000 T-states a row of 256 + the belt's
                                         * way round: 80 ms, 8 rows a character line, 50 characters a second) */
#define ZXP_PASS 280000u
#define ZXP_DOT2 2000u                  /* slow: half the speed */
#define ZXP_PASS2 560000u
#define ZXP_RUN_FIRST 259152u           /* a run's first row (the motor started: a pass at once) */
#define ZXP_RUN_SLOW 559877u            /* each of its last two (slow) */
#define ZXP_RUN_STOP 25041u             /* the motor stopped */
typedef struct {
    uint8_t on;                         /* the printer attached */
    uint8_t motor, slow, stylus;        /* the motor running; slow; the stylus's power (the last written) */
    uint8_t dot;                        /* the next dot of this pass (256: the pass's dots done) */
    uint16_t ndot;
    uint32_t pass_t;                    /* the pass's start (the T-state) */
    uint32_t stop_t;                    /* when the motor stopped */
    uint8_t ever;                       /* it ran once at least */
    uint8_t row[32];                    /* the pass's row so far */
    uint32_t head, n;                   /* the ring: the next row's place, rows waiting */
    uint32_t lost;                      /* rows the ring had no room for (the caller too slow) */
} zxp_t;
static zxp_t zxp;
static uint8_t zxp_attach = 1;          /* the printer attached at the machine's start, on the machines that take it (the
                                         * app's MACHINE > ZX PRINTER) */
#define ZXP_FITS(k) ((k) == ZXK_48K || (k) == ZXK_16K || (k) == ZXK_128K || (k) == ZXK_PLUS2)
static ZX_POOL uint8_t zxp_paper[ZXP_ROWS][32];

static void zxp_reset(void)
{
    zxp.motor = zxp.slow = zxp.stylus = 0;
    zxp.ndot = 0;
    zxp.ever = 0;
    memset(zxp.row, 0, sizeof zxp.row);
}
static uint32_t zxp_pass(void) { return zxp.slow ? ZXP_PASS2 : ZXP_PASS; }
static void zxp_feed(void)              /* the pass ends: its row onto the paper, the next pass starts */
{
    if (zxp.n < ZXP_ROWS) {
        memcpy(zxp_paper[zxp.head], zxp.row, 32u);
        zxp.head = (zxp.head + 1u) & (ZXP_ROWS - 1u);
        zxp.n++;
    } else
        zxp.lost++;
    memset(zxp.row, 0, sizeof zxp.row);
    zxp.ndot = 0;
}
static void zxp_run(uint32_t now)       /* the belt moved on to now: each pass ended feeds its row */
{
    while (zxp.motor && now - zxp.pass_t >= zxp_pass() && now - zxp.pass_t < 0x80000000u) {
        zxp.pass_t += zxp_pass();
        zxp_feed();
    }
}
static uint32_t zxp_at(uint32_t now)    /* the stylus's place in its pass: 0 the edge, 1-256 the dot it is at or past + 1
                                         * (its next to write when reached), 257 past the paper */
{
    uint32_t d = now - zxp.pass_t, dt = zxp.slow ? ZXP_DOT2 : ZXP_DOT;
    if (d < ZXP_EDGE) return 0;
    d = (d - ZXP_EDGE) / dt;
    return d >= 256u ? 257u : d + 1u;
}
static uint8_t zxp_in(uint32_t now)
{
    uint8_t v = 0x3E;                   /* (bits 1-5 high, 6 low: there) */
    if (!zxp.motor)
        return v;
    zxp_run(now);
    {
        uint32_t a = zxp_at(now);
        if (a == 0u) v |= 0x80u;        /* (the paper's edge) */
        else if (zxp.ndot < 256u && a > zxp.ndot) v |= 1u;   /* (the next dot reached) */
    }
    return v;
}
#ifndef ZXP_TRACE
#define ZXP_TRACE(now, v) ((void)0)    /* (a host tool's look at the writes) */
#endif
static void zxp_out(uint32_t now, uint8_t v)
{
    ZXP_TRACE(now, v);
    if (zxp.motor) {
        uint32_t a;
        zxp_run(now);
        a = zxp_at(now);
        if (a > 0u && zxp.ndot < 256u && a > zxp.ndot) {   /* (a dot reached: written, the stylus's power its colour) */
            if (v & 0x80u)
                zxp.row[zxp.ndot >> 3] |= (uint8_t)(0x80u >> (zxp.ndot & 7u));
            zxp.ndot++;
        }
    }
    if (!(v & 4u) && !zxp.motor) {      /* (the motor starts: a pass begins) */
        zxp.motor = 1;
        zxp.ever = 1;
        zxp.pass_t = now;
        zxp.ndot = 0;
        memset(zxp.row, 0, sizeof zxp.row);
    } else if ((v & 4u) && zxp.motor) { /* (it stops: the pass under way fed if it printed) */
        if (zxp.ndot)
            zxp_feed();
        zxp.motor = 0;
        zxp.stop_t = now;
    }
    if (zxp.motor && (uint8_t)((v >> 1) & 1u) != zxp.slow) {   /* (the speed changes: the pass's time so far kept) */
        uint32_t d = now - zxp.pass_t, a = zxp.slow ? ZXP_DOT2 : ZXP_DOT, b = zxp.slow ? ZXP_DOT : ZXP_DOT2;
        if (d > ZXP_EDGE) d = ZXP_EDGE + (uint32_t)(((uint64_t)(d - ZXP_EDGE) * b) / a);
        zxp.pass_t = now - d;
    }
    zxp.slow = (uint8_t)((v >> 1) & 1u);
    zxp.stylus = (uint8_t)(v >> 7);
}
static inline uint32_t zxp_idle(uint32_t now)
{
    if (!zxp.ever) return 0xFFFFFFFFu;
    return zxp.motor ? 0u : now - zxp.stop_t;
}
static inline uint32_t zxp_rows(void) { return zxp.n; }
static inline const uint8_t *zxp_row(uint32_t i) { return zxp_paper[(zxp.head - zxp.n + i) & (ZXP_ROWS - 1u)]; }
static inline void zxp_take(uint32_t n) { zxp.n = n < zxp.n ? zxp.n - n : 0u; }
static inline void zxp_put(uint32_t now, const uint8_t *row)
{
    memcpy(zxp.row, row, 32u);
    zxp_feed();
    zxp.ever = 1;
    zxp.stop_t = now;
}
