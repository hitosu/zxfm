/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxlive.h: the machine (zx48.h: the 48K or the 128K) at its own speed, a half of the sound at a time (what the audio
 * context runs): the T-states of ZXB_N samples (the model's clock against the codec's ~44,145 samples: the remainder
 * carried from half to half),
 * the beeper's steps from the ULA port's changes, the border's colour line by line, TYPE a frame at a time, and each
 * finished frame's picture handed to the main loop (two buffers: the newest it has not read, the one it reads), with
 * the frame before it when glow asks (the afterglow: the main loop draws it under the frame).
 *   zxl_reset_model(m, rom0, rom1)   a model at power-on (zx48.h's zx_reset_model), the sound and the frames cleared
 *   zxl_reset(rom)         the 48K so
 *   zxl_retime()           the runner's numbers for the model now and the border's colour (after a snapshot)
 *   zxl_half(out)          one half: ZXB_N 16-bit samples (silence while paused)
 *   zxl_take() / zxl_done(i)   the main loop: the newest finished frame (-1 none new), then let it go (or keep it
 *                          till the next zxl_take: the frames go into the other buffer meanwhile)
 *   zx_screen_row(f, y, flash, out)   the LCD's row y (240 pixels): the border's 24 lines above, the picture in FIT,
 *                                      the 24 below
 * The AY's half is rendered one half behind (ZXL_AY_RENDER(i): its writes ay_ev[i] into ay_out[i], at once by default;
 * the FM-1 hands it to core 2 while core 1 goes on), so the AY sounds one half (5.8 ms) after the beeper.
 * Needs zx48.h (ZX_LIVE), zxbeep.h, zxay.h, zxkeys.h, zxtape.h. */
#ifndef ZXL_AY_RENDER
#define ZXL_AY_DEFAULT                  /* (zxl_ay_render, below: both chips, TurboSound's summed in) */
#define ZXL_AY_RENDER(i) zxl_ay_render(i)
#endif
#ifndef ZXL_RATE
#define ZXL_RATE 44145u                 /* the FM-1's codec's own rate, measured (not 44,100) */
#endif
#define ZXL_LINES 320u                  /* the most lines a frame (the Pentagon's; the 48K's 312, the 128K's 311) */
#define ZXL_BARRIER() __asm__ volatile("" ::: "memory")   /* (a frame's bytes before its flag, either way) */

typedef struct {
    uint8_t scr[6912];                  /* the picture: its bitmap and attributes */
    uint8_t top[24], bottom[24];        /* the border's colour on the lines shown above and below */
    uint8_t side[192];                  /* and beside each of the picture's lines (BORDER) */
    uint32_t number;                    /* the frame's number */
} zx_frame_t;

#define ZXL_AY_EV 1024u                 /* the AY's writes a half, at most */
typedef struct {
    zx_beep_t beep;
    zx_ay_t ay, ay2;                    /* (ay2: TurboSound's second, zx.ts_on) */
    zxay_ev_t ay_ev[2][ZXL_AY_EV];      /* this half's writes and the last half's (being rendered) */
    uint32_t ay_n[2];
    int32_t ay_out[2][ZXB_N];           /* the AY's samples: the last half's (mixed now), this half's (being made) */
    int32_t ay_side[2][ZXB_N];          /* with them, (A - C) / 2: the stereo's difference */
    uint32_t stereo;                    /* ABC stereo wanted: side filled each half */
    int16_t side[ZXB_N];                /* the half's difference, its DC taken away: left out + side, right out - side */
    int32_t sd_x, sd_y;                 /* (its DC blocker) */
    uint32_t half_n;                    /* halves run (its low bit: which buffers are this half's) */
    uint32_t rem;                       /* the T-states' remainder, in 44,145ths */
    uint8_t line[ZXL_LINES];            /* the border's colour at each line this frame */
    uint32_t line_next;                 /* the next line to fill */
    uint8_t colour;                     /* the border's colour now */
    zx_frame_t fr[2];
    zx_frame_t prev[2];                 /* with each, the frame before it (the afterglow's; kept while glow) */
    volatile uint32_t glow;             /* the afterglow: the frame before kept (the main loop's weight; 0 none) */
    int32_t newest;                     /* the buffer written last (-1 none) */
    volatile int32_t fresh;             /* the newest frame the main loop has not taken (-1 none) */
    volatile int32_t reading;           /* the one it reads (-1 none) */
    zx_keys_t keys_in;                  /* the keys held from outside (the map; the main loop writes it) */
    volatile uint32_t paused;           /* the machine stands (a snapshot or a tape going in) */
    uint32_t fast;                      /* FAST ran (the tape's signal, the machine faster and silent) */
    uint32_t user_fast;                 /* FAST by hand (the maps' FAST): the machine as fast as it goes, silent */
    uint32_t xq;                        /* the model's T-state in 32ths of a sample, << 24 (44,145 * 32 * 2^24 / its clock) */
    uint32_t xq_b, ps_b;                /* (xq and the AY's sample in Q8 T-states at 100 %: EMULATION SPEED scales them) */
    uint32_t top, bottom, lines;        /* the frame's lines shown above the picture and below it (24 each); a frame's */
    uint32_t frame_flash;               /* (FLASH: every 16 frames) */
} zx_live_t;
static zx_live_t zxl;

/* the live runner's numbers for the model the machine is now (after a reset, or a snapshot of another model) */
static void zxl_retime(void)
{
    if (zx.kind == ZXK_PENT) {          /* (the picture from line 80, 320 lines of 224 T-states) */
        zxl.xq = 6771422u; zxl.top = 56u; zxl.bottom = 272u; zxl.lines = 320u;
    } else if (zx.model == ZX_128K) {   /* (the picture from line 63, 311 lines of 228 T-states) */
        zxl.xq = 6681938u; zxl.top = 39u; zxl.bottom = 255u; zxl.lines = 311u;
    } else {                            /* (from line 64, 312 lines of 224) */
        zxl.xq = 6771422u; zxl.top = 40u; zxl.bottom = 256u; zxl.lines = 312u;
    }
    zxl.line_next = 0;
    zxl.rem = 0;
    zxl.colour = (uint8_t)(zx.border & 7u);   /* (a snapshot's border: the lines drawn from it on) */
}

static uint32_t zxl_speed = 100u;        /* GLO > MACHINE > SPEED: the machine's time a half in percent of its own; its sound
                                         * (the beeper, the AY) and the tape's signal go with it, as on a faster Spectrum */
static void zxl_speed_apply(void)        /* (the sound's T-states a sample scaled: xq down, the AY's sample up) */
{
    uint32_t s = zxl_speed ? zxl_speed : 100u;
    zxl.xq = (uint32_t)(((uint64_t)zxl.xq_b * 100u) / s);
    zxl.ay.p_sample = zxl.ay2.p_sample = (uint32_t)(((uint64_t)zxl.ps_b * s) / 100u);
    zxl.ay.inv = zxl.ay2.inv = (1u << 24) / zxl.ay.p_sample;
}
static uint8_t zxl_ay_none;              /* GLO > SOUND > CHIP NONE: no sound chip on any machine (its ports as if none were
                                         * there, nothing of it in the sound), kept through resets */
static void zxl_reset_roms(uint32_t m, const uint8_t *const *roms)   /* (zx48.h's zx_reset_roms: the +3's four) */
{
    uint32_t i;
    zx_reset_roms(m, roms);
    zxl_retime();
    for (i = 0; i < ZXL_LINES; i++)
        zxl.line[i] = 7;
    zxl.line_next = 0;
    zxl.colour = 7;
    zxl.rem = 0;
    zxl.fresh = -1;                     /* (reading stays: the main loop's, the buffer it holds and draws, never written
                                         * while it holds it, a reset too) */
    zxl.newest = -1;
    zxl.fast = 0;
    {
        zx_beep_t z0 = {{0}, {0}, 0, 0, 0, 0};
        zxl.beep = z0;
    }
    if (zx.kind == ZXK_PENT)            /* the AY at 1.75 MHz: a tick and a sample in Q8 T-states of the model */
        zxay_init(&zxl.ay, 8192u, 20297u);
    else if (zx.model == ZX_128K)       /* (1.7734 MHz) */
        zxay_init(&zxl.ay, 8192u, 20569u);
    else
        zxay_init(&zxl.ay, 8084u, 20297u);
    zxay_init(&zxl.ay2, zxl.ay.p_tick, zxl.ay.p_sample);
    zxl.ay.chip = 0;
    zxl.ay2.chip = 1;
    zxl.ay_n[0] = zxl.ay_n[1] = 0;
    for (i = 0; i < ZXB_N; i++)
        zxl.ay_out[0][i] = zxl.ay_out[1][i] = zxl.ay_side[0][i] = zxl.ay_side[1][i] = 0;
    zxl.sd_x = zxl.sd_y = 0;
    zxl.xq_b = zxl.xq;
    zxl.ps_b = zxl.ay.p_sample;
    zxl_speed_apply();
    zx.ay_on = !zxl_ay_none;            /* (the 48K with an AY interface: programs that look for one find it; NONE: no
                                         * chip on any machine) */
}
static void zxl_reset_model(uint32_t m, const uint8_t *rom0, const uint8_t *rom1)
{
    const uint8_t *r[4];
    r[0] = rom0;
    r[1] = rom1;
    r[2] = r[3] = 0;
    zxl_reset_roms(m, r);
}
static void zxl_reset(const uint8_t *rom) { zxl_reset_model(ZX_48K, rom, 0); }

static inline void zxl_lines_to(uint32_t t)   /* the lines that start before T-state t keep the colour now */
{
    while (zxl.line_next < zxl.lines && zxl.line_next * zx.line_t < t)
        zxl.line[zxl.line_next++] = zxl.colour;
}

#ifdef ZXL_AY_DEFAULT
static int32_t zxl_ts_out[ZXB_N], zxl_ts_side[ZXB_N];
static void zxl_ay_render(uint32_t i)    /* the half's AY writes into its samples: the first chip, TurboSound's added */
{
    uint32_t k;
    zxay_half(&zxl.ay, zxl.ay_ev[i], zxl.ay_n[i], zxl.ay_out[i], zxl.ay_side[i]);
    if (!zx.ts_on)
        return;
    zxay_half(&zxl.ay2, zxl.ay_ev[i], zxl.ay_n[i], zxl_ts_out, zxl_ts_side);
    for (k = 0; k < ZXB_N; k++) {
        zxl.ay_out[i][k] += zxl_ts_out[k];
        zxl.ay_side[i][k] += zxl_ts_side[k];
    }
}
#endif

/* the port's changes of a run: base the half's T-state at the run's frame-relative 0; quiet: the border's lines only
 * (FAST: the sound's events dropped) */
static void zxl_events(int32_t base, int quiet)
{
    uint32_t i, n = zx.ev_n;
    for (i = 0; i < n; i++) {
        uint32_t e = zx.ev[i], t = e >> 6, v = e & 0x3Fu;
        int32_t u;
        if (e & 0x80000000u) {          /* the AY's write: kept for its renderer */
            uint32_t h = zxl.half_n & 1u, k = zxl.ay_n[h];
            if (quiet)
                continue;
            u = (int32_t)((e >> 12) & 0x3FFFFu) + base;
            if (k < ZXL_AY_EV) {
                zxl.ay_ev[h][k].uq8 = (uint32_t)(u < 0 ? 0 : u) << 8;
                zxl.ay_ev[h][k].reg = (uint8_t)(((e >> 8) & 15u) | ((e >> 26) & 16u));   /* (TurboSound's chip: bit 4) */
                zxl.ay_ev[h][k].val = (uint8_t)e;
                zxl.ay_n[h] = k + 1u;
            }
            continue;
        }
        u = (int32_t)t + base;
        if (u < 0)
            u = 0;
        if (!quiet)
            zxb_step(&zxl.beep, (uint32_t)(((uint64_t)(uint32_t)u * zxl.xq) >> 24), zxb_level(v));
        if ((v & 7u) != zxl.colour) {
            zxl_lines_to(t);
            zxl.colour = (uint8_t)(v & 7u);
        }
    }
    zx.ev_n = 0;
}

static void zxl_frame_end(void)
{
    zx_keys_t k;
    uint32_t i;
    int32_t slot;
    zx_tape_frame();                    /* (AUTO PLAY; the tape's signal moved with the frame) */
    if (zx.amx_on && (zx.amx_dx | zx.amx_dy))   /* (the AMX: the knobs' steps, given as its ports are free) */
        zx_amx_step();
    if (zx.rec_real && zx.cpu.sp.w > zx.rec_sp)   /* (a SAVE at its own speed left without returning, the stack above
                                         * its call: BREAK's report) */
        zx_tape_save_gone();
    zxl_lines_to(zxl.lines * zx.line_t);
    slot = zxl.fresh >= 0 ? zxl.fresh : (zxl.reading == 0 ? 1 : 0);   /* (never the one being read) */
    if (slot != zxl.reading) {
        zx_frame_t *f = &zxl.fr[slot];
        if (zxl.glow)                   /* (the frame before: the buffer written last, this one before it is written) */
            memcpy(&zxl.prev[slot], &zxl.fr[zxl.newest >= 0 ? zxl.newest : slot], sizeof *f);
        memcpy(f->scr, zx_screen(), 6912u);
        for (i = 0; i < 24u; i++) {
            f->top[i] = zxl.line[zxl.top + i];
            f->bottom[i] = zxl.line[zxl.bottom + i];
        }
        for (i = 0; i < 192u; i++)      /* (the picture's lines' border: BORDER's sides) */
            f->side[i] = zxl.line[zxl.top + 24u + i];
        f->number = zx.frames;
        zxl.newest = slot;
        ZXL_BARRIER();
        zxl.fresh = slot;
    }
    zxl.line_next = 0;
    k = zxl.keys_in;                    /* the keys for the frame to come: the map's and TYPE's */
    zxt_frame(&k);
    zxk_rows(&k, zx.keys);
}

/* q T-states of the machine, a frame's end among them handled; quiet: FAST's (zxl_events) */
static void zxl_heard(int32_t end)       /* REAL+SOUND: the tape's edges up to the run's end into its log: the run's own end,
                                         * not the CPU's (its last instruction may go past it, and a loader run in C
                                         * (zxload.h) has its next read past the run's end but before that instruction's:
                                         * an edge taken there would come before the read that should see it) */
{
    if (zx.tape_heard && zx.tape_play)
        zx_tape_ear(zx.cpu.t < end ? zx.cpu.t : end);
}
static void zxl_run(int32_t q, int quiet)
{
    int32_t t0 = zx.cpu.t, goal = t0 + q;
    zx.ev_n = 0;
    if (goal >= (int32_t)zx.frame_t) {
        zx_exec_live(&zx.cpu, zx.frame_t);
        zxl_heard((int32_t)zx.frame_t);
        zxl_events(-t0, quiet);
        zx.cpu.t -= zx.frame_t;
        goal -= zx.frame_t;
        zx.frames++;
        zxl_frame_end();
        zx_exec_live(&zx.cpu, goal);
        zxl_heard(goal);
        zxl_events(zx.frame_t - t0, quiet);
    } else {
        zx_exec_live(&zx.cpu, goal);
        zxl_heard(goal);
        zxl_events(-t0, quiet);
    }
}

/* FAST: while the tape's signal runs, more of the machine's time a half, silent. ZXL_FAST(k), the includer's: 1 while
 * a k-th more half's T-states may run (the time left in the half); without it, never */
#ifndef ZXL_FAST
#define ZXL_FAST(k) 0
#endif
static void zxl_half(int16_t *out)
{
    uint32_t q, k = 0, i;
    uint32_t cur = zxl.half_n & 1u;
    if (zxl.paused) {
        zx.ev_n = 0;
        zxb_half(&zxl.beep, 0, out);    /* (the steps' tails die away) */
        for (i = 0; i < ZXB_N; i++)
            zxl.side[i] = 0;
        return;
    }
    zxl.ay_n[cur] = 0;
    if (zxl.fast && (!zx.tape_play || zx.tape_heard) && !zxl.user_fast) {   /* FAST is over (the signal stopped, or REAL+SOUND now): the
                                         * AY's registers as the program left them (13 only when it changed: writing it
                                         * restarts the envelope) */
        for (i = 0; i < 28u; i++) {     /* (the first chip's 0-13, then TurboSound's second's) */
            uint32_t c = i >= 14u, r = c ? i - 14u : i;
            const uint8_t *now = c ? zx.ay_reg1 : zx.ay_reg;
            if ((c && !zx.ts_on) || (r == 13u && now[13] == (c ? zxl.ay2 : zxl.ay).reg[13]))
                continue;
            zxl.ay_ev[cur][zxl.ay_n[cur]].uq8 = 0;
            zxl.ay_ev[cur][zxl.ay_n[cur]].reg = (uint8_t)(r | c << 4);
            zxl.ay_ev[cur][zxl.ay_n[cur]].val = now[r];
            zxl.ay_n[cur]++;
        }
        zxl.fast = 0;
    }
    zxl.rem += (uint32_t)((uint64_t)zx.cpu_hz * ZXB_N * zxl_speed / 100u);   /* (EMULATION SPEED's share of its time) */
    q = zxl.rem / ZXL_RATE;
    zxl.rem -= q * ZXL_RATE;
    zxl_run((int32_t)q, zxl.fast);
    while (((zx.tape_play && !zx.tape_heard) || zxl.user_fast) && ZXL_FAST(k)) {   /* (REAL+SOUND: at its own speed, heard) */
        zxl_run((int32_t)q, 1);
        k++;
    }
    if (k)
        zxl.fast = 1;
    zxb_half(&zxl.beep, zx.ay_on ? zxl.ay_out[cur ^ 1u] : 0, out);   /* (the AY: the last half's, made meanwhile) */
    for (i = 0; i < ZXB_N; i++) {       /* ABC stereo: the difference, its DC taken away as the mono's is */
        int32_t x = zxl.stereo && zx.ay_on ? zxl.ay_side[cur ^ 1u][i] : 0;
        int32_t y = x - zxl.sd_x + zxb_q15z(zxl.sd_y * 32604);
        zxl.sd_x = x;
        zxl.sd_y = y;
        zxl.side[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
    if (zxl.fast)
        for (i = 0; i < ZXB_N; i++)     /* (FAST: silent) */
            out[i] = zxl.side[i] = 0;
    if (zx.ay_on)
        ZXL_AY_RENDER(cur);
    zxl.half_n++;
}

static int32_t zxl_take(void)           /* the main loop */
{
    int32_t f = zxl.fresh;
    if (f < 0)
        return -1;
    zxl.reading = f;
    zxl.fresh = -1;
    ZXL_BARRIER();
    return f;
}
static void zxl_done(void) { ZXL_BARRIER(); zxl.reading = -1; }

/* The screen's fits (zx_scr_mode): FIT the width at 15/16 (FIT's filter), the 192 lines and 24 of border above and
 * below at 1:1; STRETCH the width so and the 192 lines at 1.25 (nearest), no border; CROP 240 of the 256 columns at
 * 1:1 (from the 8th), the lines as FIT; ZOOM 1.25 both ways, the middle 192 columns; BORDER all at 0.75: 320 x 240 (32
 * columns of side border each side, 24 lines above and below) into 240 x 180, black above and below */
enum { ZXS_FIT, ZXS_STRETCH, ZXS_CROP, ZXS_ZOOM, ZXS_BORDER, ZXS_N };
static uint8_t zx_scr_mode;
/* CROP's and ZOOM's pan: the first of the 32 cells (8 pixels) shown, CROP 0-2 (1: centred), ZOOM 0-8 (4) */
#define ZX_PAN_CROP_MAX 2u
#define ZX_PAN_ZOOM_MAX 8u
static uint8_t zx_pan_crop = 1, zx_pan_zoom = 4;

/* where the LCD's row y comes from: 0 black (BORDER's above and below), else 1 and the source line *a (0-239: the 24
 * border lines above, the picture's 192, the 24 below), mixed with line *a + 1 by *w / 16 of *a (16: *a alone) */
static uint32_t zx_row_src(uint32_t y, uint32_t *a, uint32_t *w)
{
    const uint8_t *t;
    if (zx_scr_mode == ZXS_STRETCH || zx_scr_mode == ZXS_ZOOM) {
        t = zx_up[zx_fit_filter][y % 5u];
        *a = 24u + (y / 5u) * 4u + t[0];
        *w = t[1];
        return 1;
    }
    if (zx_scr_mode == ZXS_BORDER) {
        if (y < 30u || y >= 210u)
            return 0;
        t = zx_down[zx_fit_filter][(y - 30u) % 3u];
        *a = ((y - 30u) / 3u) * 4u + t[0];
        *w = t[1];
        return 1;
    }
    *a = y;
    *w = 16;
    return 1;
}

static uint16_t zx_line_src[320], zx_line_b[240];   /* (the main loop's: drawing) */

/* the source line s (zx_row_src's) as 240 pixels, the columns by the fit */
static void zx_line_row(const zx_frame_t *f, uint32_t s, uint32_t flash, uint16_t *out)
{
    uint32_t i, c, l = s - 24u;
    if (s < 24u || s >= 216u) {         /* (a border line: its colour across) */
        c = zx_pic[(s < 24u ? f->top[s] : f->bottom[s - 216u]) & 7u];
        for (i = 0; i < 240u; i++)
            out[i] = (uint16_t)c;
        return;
    }
    switch (zx_scr_mode) {
    case ZXS_CROP:                      /* (columns 8-247, panned: from cell zx_pan_crop) */
        zx_cells(f->scr, l, zx_pan_crop, 30, flash, out);
        break;
    case ZXS_ZOOM:                      /* (columns 32-223, 4 to 5, panned: from cell zx_pan_zoom) */
        zx_cells(f->scr, l, zx_pan_zoom, 24, flash, zx_line_src);
        zx_scale(zx_line_src, 48, zx_up[zx_fit_filter], 5, out);
        break;
    case ZXS_BORDER:                    /* (32 of side border, the 256, 32 more: 4 to 3) */
        c = zx_pic[f->side[l] & 7u];
        for (i = 0; i < 32u; i++)
            zx_line_src[i] = zx_line_src[288u + i] = (uint16_t)c;
        zx_cells(f->scr, l, 0, 32, flash, zx_line_src + 32);
        zx_scale(zx_line_src, 80, zx_down[zx_fit_filter], 3, out);
        break;
    default:                            /* (FIT, STRETCH: 16 to 15) */
        zx_fit_row(f->scr, l, flash, 0, out);
    }
}

static void zx_screen_row(const zx_frame_t *f, uint32_t y, uint32_t flash, uint16_t *out)
{
    uint32_t i, a, w;
    if (!zx_row_src(y, &a, &w)) {
        for (i = 0; i < 240u; i++)
            out[i] = zx_pic[0];
        return;
    }
    zx_line_row(f, a, flash, out);
    if (w < 16u) {
        zx_line_row(f, a + 1u, flash, zx_line_b);
        for (i = 0; i < 240u; i++)
            out[i] = (uint16_t)zx_mix(out[i], zx_line_b[i], w);
    }
}
