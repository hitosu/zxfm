/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxbeep.h: the beeper: the ULA port's EAR and MIC into 44.1 kHz samples, one half (ZXB_N samples) at a time. Each
 * change of the speaker's level goes in as a band-limited step (zxblep.h: a windowed sinc's integral, ZXB_P fractions
 * of a sample, ZXB_K taps; the level itself from the tap after), so the edges come out without aliasing; a DC blocker
 * after (the speaker's level is 0 or more, never centred). Integer arithmetic only.
 *   zxb_level(port)        the speaker's level for the ULA port's value (EAR the most, MIC a little) and bit 5, the
 *                          tape's signal heard (REAL+SOUND)
 *   zxb_step(b, xq, level) the level from position xq (Q5: 32ths of a sample from the half's start)
 *   zxb_half(b, add, out)  the half's ZXB_N samples, 16-bit (add: other sound's samples mixed in before the DC blocker,
 *                          the AY's; 0 none); the steps' tails kept for the next half */
#include "zxblep.h"

#define ZXB_N 256
#define ZXB_EAR 12000                   /* the speaker's level from EAR, and from MIC (16-bit units) */
#define ZXB_MIC 1500
#define ZXB_TAPE 5000                   /* the tape's signal heard (REAL+SOUND: bit 5 of the port's events) */

typedef struct {
    int32_t part[ZXB_N + ZXB_K];        /* the steps' band-limited rises, sample by sample */
    int32_t lev[ZXB_N + ZXB_K + 1];     /* each step whole, from the sample after its window on */
    int32_t level;                      /* the level after the last step given */
    int32_t run;                        /* the level the samples reached so far */
    int32_t dc_x, dc_y;                 /* the DC blocker's last input and output */
} zx_beep_t;

static inline int32_t zxb_level(uint32_t port)
{
    return ((port >> 4) & 1u) * ZXB_EAR + ((port >> 3) & 1u) * ZXB_MIC + ((port >> 5) & 1u) * ZXB_TAPE;
}

static void zxb_step(zx_beep_t *b, uint32_t xq, int32_t level)
{
    uint32_t i = xq / ZXB_P, f = xq % ZXB_P, k;
    int32_t d = level - b->level;
    if (!d)
        return;
    b->level = level;
    if (i >= ZXB_N) {                   /* (the half's very end: its last sample) */
        i = ZXB_N - 1;
        f = ZXB_P - 1;
    }
    for (k = 0; k < ZXB_K; k++)
        b->part[i + k] += (d * zxb_tab[f][k]) >> 15;
    b->lev[i + ZXB_K] += d;
}

/* v / 32768 rounded toward zero (a feedback path: rounding down would leave it at a small negative value for good) */
static inline int32_t zxb_q15z(int32_t v) { return v >= 0 ? v >> 15 : -((-v) >> 15); }

static void zxb_half(zx_beep_t *b, const int32_t *add, int16_t *out)
{
    int32_t run = b->run, x, y;
    uint32_t n, k;
    for (n = 0; n < ZXB_N; n++) {
        run += b->lev[n];
        x = run + b->part[n] + (add ? add[n] : 0);
        y = x - b->dc_x + zxb_q15z(b->dc_y * 32604);   /* (a pole at 0.995: ~35 Hz) */
        b->dc_x = x;
        b->dc_y = y;
        out[n] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
    for (k = 0; k < ZXB_K; k++)
        b->part[k] = b->part[ZXB_N + k];
    for (k = ZXB_K; k < ZXB_N + ZXB_K; k++)
        b->part[k] = 0;
    for (k = 0; k <= ZXB_K; k++)
        b->lev[k] = b->lev[ZXB_N + k];
    for (k = ZXB_K + 1; k <= ZXB_N + ZXB_K; k++)
        b->lev[k] = 0;
    b->run = run;
}
