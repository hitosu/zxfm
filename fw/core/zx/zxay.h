/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxay.h: the AY-3-8912 (General Instrument's sound chip of the 128K; on a 48K through an interface), as its data sheet
 * describes it: three tone generators (12-bit periods), a noise generator (5-bit period, a 17-bit shift register), the
 * mixer (R7: a tone and a noise switch a channel), three amplitudes (4 bits, or the envelope), the envelope (16-bit
 * period, 16 shapes: CONTINUE, ATTACK, ALTERNATE, HOLD), all counting at the chip's clock / 16. Rendered here a half at
 * a time from the register writes the machine logged with their T-states: the chip runs tick by tick, each write at
 * its moment, and each output sample is the ticks' mean over its span (a box filter). Integer arithmetic only.
 * The renderer may run on core 2: ZXAY_FN places zxay_half (PLAT_C2 on the FM-1), ZXAY_RO its tables (PLAT_C2_RO);
 * everything it calls is inline.
 *   zxay_init(ay, p_tick, p_sample)        the chip reset; a tick of it (16 of its clock) and an output sample in
 *                                          Q8 T-states of the machine (worked out by the caller: no division here)
 *   zxay_half(ay, ev, n, out, side)        ZXB_N samples (mono: A + B + C), written into out; with them into side
 *                                          (A - C) / 2, the stereo's difference (ABC: left mono + side, right mono -
 *                                          side: A leans left, C right, B in the middle); ev: the half's writes */
#ifndef ZXAY_FN
#define ZXAY_FN
#endif
#ifndef ZXAY_RO
#define ZXAY_RO
#endif
#define ZXAY_INLINE static inline __attribute__((always_inline))
#define ZXAY_LEVEL 5400                 /* a channel at full volume (16-bit units: three, and the beeper, below 32767) */
#define ZXAY_N 256                      /* samples a half */

typedef struct { uint32_t uq8; uint8_t reg, val; } zxay_ev_t;   /* a write at T-state uq8 / 256 of the half */

typedef struct {
    uint8_t reg[16];
    uint32_t tone_cnt[3], tone_out[3], tone_per[3];
    uint32_t noise_cnt, noise_rng, noise_out, noise_per;
    uint32_t env_cnt, env_pos, env_up, env_holding, env_hold_level, env_per;
    int32_t level, side;                /* the mix now, and (A - C) / 2 (worked out again when anything they depend on
                                         * changes) */
    uint32_t dirty;
    int32_t a, b;                       /* the next tick's start, the next sample's end (Q8 T-states from the half) */
    int32_t acc, acc_s;                 /* the sample being made: level x span, side x span */
    uint32_t p_tick, p_sample;          /* a tick's and a sample's length (Q8 T-states) */
    uint32_t inv;                       /* 2^24 / p_sample */
    uint32_t chip;                      /* TurboSound: which (0, 1): the writes whose reg >> 4 is it (zxay_half) */
    uint32_t ym;                        /* the YM2149 (Yamaha's): its envelope 32 steps a cycle, 1.5 dB apart */
    uint32_t acb;                       /* ACB stereo: the side (A - B) / 2 (B leans right, C in the middle); else ABC's */
} zx_ay_t;

static ZXAY_RO const uint16_t ZXAY_VOL[16] = {   /* the DAC: logarithmic, 3 dB a step (x 0.7071); full = ZXAY_LEVEL */
    0, 42, 60, 84, 119, 169, 239, 338, 477, 675, 955, 1350, 1909, 2700, 3818, 5400};
static ZXAY_RO const uint16_t ZXAY_YM[32] = {   /* the YM2149's: 1.5 dB a step; its odd ones the AY's (a fixed
                                                 * amplitude n is level 2n + 1, 0 silent) */
    0, 0, 35, 42, 50, 60, 71, 84, 100, 119, 142, 169, 201, 239, 284, 338,
    401, 477, 568, 675, 803, 955, 1135, 1350, 1605, 1909, 2270, 2700, 3211, 3818, 4541, 5400};
static ZXAY_RO const uint8_t ZXAY_MASK[16] = {0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F, 0xFF, 0x1F, 0x1F, 0x1F, 0xFF,
                                               0xFF, 0x0F, 0xFF, 0xFF};

static void zxay_init(zx_ay_t *ay, uint32_t p_tick, uint32_t p_sample)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        ay->reg[i] = 0;
    ay->reg[7] = 0xFF;                  /* (all off at reset) */
    for (i = 0; i < 3u; i++) {
        ay->tone_cnt[i] = ay->tone_out[i] = 0;
        ay->tone_per[i] = 1;
    }
    ay->noise_cnt = 0;
    ay->noise_rng = 1;
    ay->noise_out = 0;
    ay->noise_per = 1;
    ay->env_cnt = ay->env_pos = ay->env_up = ay->env_holding = ay->env_hold_level = 0;
    ay->env_per = 1;
    ay->level = ay->side = 0;
    ay->dirty = 1;
    ay->p_tick = p_tick;
    ay->p_sample = p_sample;
    ay->inv = (1u << 24) / ay->p_sample;
    ay->a = 0;
    ay->b = (int32_t)ay->p_sample;
    ay->acc = ay->acc_s = 0;
}

ZXAY_INLINE void zxay_write(zx_ay_t *ay, uint32_t r, uint32_t v)
{
    uint32_t p;
    r &= 15u;
    ay->reg[r] = (uint8_t)(v & ZXAY_MASK[r]);
    ay->dirty = 1;
    if (r < 6u) {
        p = (uint32_t)ay->reg[r & ~1u] | (uint32_t)ay->reg[r | 1u] << 8;
        ay->tone_per[r >> 1] = p ? p : 1u;
    } else if (r == 6u) {
        ay->noise_per = ay->reg[6] ? ay->reg[6] : 1u;
    } else if (r == 11u || r == 12u) {
        p = (uint32_t)ay->reg[11] | (uint32_t)ay->reg[12] << 8;
        ay->env_per = p ? p : 1u;
    } else if (r == 13u) {              /* a new shape: the envelope starts again */
        ay->env_cnt = 0;
        ay->env_pos = 0;
        ay->env_up = (v >> 2) & 1u;
        ay->env_holding = 0;
    }
}

static void zxay_set_ym(zx_ay_t *ay, uint32_t ym)   /* the chip switched: the envelope's place and held level carried
                                                      * over (the AY's n is the YM's 2n + 1) */
{
    if (!ay->ym == !ym)
        return;
    if (ym) {
        ay->env_pos = ay->env_pos * 2u + (ay->env_up ? 1u : 0u);
        ay->env_hold_level = ay->env_hold_level ? ay->env_hold_level * 2u + 1u : 0u;
    } else {
        ay->env_pos /= 2u;
        ay->env_hold_level /= 2u;
    }
    ay->env_cnt = 0;
    ay->ym = ym ? 1u : 0u;
    ay->dirty = 1;
}
ZXAY_INLINE uint32_t zxay_env_level(const zx_ay_t *ay)   /* 0-15 (the YM's 0-31) */
{
    return ay->env_holding ? ay->env_hold_level : ay->env_up ? ay->env_pos : (ay->ym ? 31u : 15u) - ay->env_pos;
}

ZXAY_INLINE int32_t zxay_mix(const zx_ay_t *ay, int32_t *side)
{
    uint32_t ch, m = ay->reg[7];
    int32_t s = 0, d = 0;
    for (ch = 0; ch < 3u; ch++) {
        uint32_t on = (ay->tone_out[ch] | (m >> ch)) & (ay->noise_out | (m >> (3u + ch))) & 1u;
        if (on) {
            uint32_t r = ay->reg[8u + ch];
            int32_t v = ay->ym ? ZXAY_YM[(r & 16u) ? zxay_env_level(ay) : (r & 15u) ? (r & 15u) * 2u + 1u : 0u] :
                                 ZXAY_VOL[(r & 16u) ? zxay_env_level(ay) : (r & 15u)];
            s += v;
            d += ch == 0u ? v : ch == (ay->acb ? 1u : 2u) ? -v : 0;
        }
    }
    *side = d / 2;
    return s;
}

ZXAY_INLINE void zxay_tick(zx_ay_t *ay)
{
    uint32_t ch;
    for (ch = 0; ch < 3u; ch++)
        if (++ay->tone_cnt[ch] >= ay->tone_per[ch]) {
            ay->tone_cnt[ch] = 0;
            ay->tone_out[ch] ^= 1u;
            ay->dirty = 1;
        }
    if (++ay->noise_cnt >= ay->noise_per) {
        uint32_t o = ay->noise_out;
        ay->noise_cnt = 0;
        ay->noise_rng = (ay->noise_rng >> 1) | (((ay->noise_rng ^ (ay->noise_rng >> 3)) & 1u) << 16);
        ay->noise_out = ay->noise_rng & 1u;
        ay->dirty |= o ^ ay->noise_out;
    }
    {                                   /* the envelope: a step each period (the YM: two, of 32 a cycle) */
        uint32_t k, steps = ay->ym ? 2u : 1u, top = ay->ym ? 31u : 15u;
        for (k = 0; k < steps && !ay->env_holding; k++)
            if (++ay->env_cnt >= ay->env_per * (ay->ym ? 2u : 1u) / steps) {
                ay->env_cnt = 0;
                ay->dirty = 1;
                if (++ay->env_pos > top) {   /* a cycle's end: the shape decides */
                    uint32_t s = ay->reg[13];
                    if (!(s & 8u)) {    /* not CONTINUE: down to 0, held */
                        ay->env_holding = 1;
                        ay->env_hold_level = 0;
                    } else if (s & 1u) {   /* HOLD: the end level, or its opposite with ALTERNATE */
                        ay->env_holding = 1;
                        ay->env_hold_level = (ay->env_up ? top : 0u) ^ ((s & 2u) ? top : 0u);
                    } else {
                        if (s & 2u)     /* ALTERNATE: the other way each cycle */
                            ay->env_up ^= 1u;
                        ay->env_pos = 0;
                    }
                }
            }
    }
}

static ZXAY_FN void zxay_half(zx_ay_t *ay, const zxay_ev_t *ev, uint32_t n, int32_t *out, int32_t *side)
{
    uint32_t e = 0, k = 0;
    int32_t span = (int32_t)(ZXAY_N * ay->p_sample), pt = (int32_t)ay->p_tick;
    while (k < ZXAY_N) {
        while (e < n && (int32_t)ev[e].uq8 <= ay->a) {
            if ((uint32_t)(ev[e].reg >> 4) == ay->chip)
                zxay_write(ay, ev[e].reg, ev[e].val);
            e++;
        }
        if (ay->dirty) {
            ay->level = zxay_mix(ay, &ay->side);
            ay->dirty = 0;
        }
        if (ay->a + pt <= ay->b) {
            ay->acc += ay->level * pt;
            ay->acc_s += ay->side * pt;
        } else {                        /* (a sample ends inside this tick) */
            int32_t part = ay->b - ay->a;
            ay->acc += ay->level * part;
            ay->acc_s += ay->side * part;
            side[k] = (int32_t)(((int64_t)ay->acc_s * ay->inv) >> 24);
            out[k++] = (int32_t)(((int64_t)ay->acc * ay->inv) >> 24);
            ay->acc = ay->level * (pt - part);
            ay->acc_s = ay->side * (pt - part);
            ay->b += (int32_t)ay->p_sample;
        }
        ay->a += pt;
        zxay_tick(ay);
    }
    while (e < n) {                     /* (writes at the half's very end) */
        if ((uint32_t)(ev[e].reg >> 4) == ay->chip)
            zxay_write(ay, ev[e].reg, ev[e].val);
        e++;
    }
    ay->a -= span;
    ay->b -= span;
}
