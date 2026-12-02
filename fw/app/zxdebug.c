/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxdebug.c: ZX/FM's debug app on PT/FM's device layer (plat.h, app.h), so the start check, the update loader, USB
 * and the update path are PT/FM's own, built as PT/FM builds them. A 48K Spectrum and TEST: every figure the current
 * step needs, as a report of lines read back over SysEx.
 *
 * TEST (SAVE on the FM-1, or the SysEx below) runs these steps:
 *   INFO          the build, where the Z80's instances lie
 *   INSTRUCTIONS  each program's instructions a frame (the counting instance)
 *   Z80 IN RAM    each program's microseconds a frame: the core in RAM, with contention (the real one)
 *   Z80 IN FLASH  the same core run from the flash
 *   NO CONTENTION the core in RAM without the contention's checks: what they cost
 *   SCREEN        the picture converted (FIT), text in the ZX font
 *   LCD           a full frame through plat_lcd_rows, the picture converted and sent at once
 *   LIVE x 3      the machine at 1x in the audio context, the main loop sending its frames to the LCD: the audio
 *                 context's time a half, halves over, frames a second
 *   SUMMARY       the figures that decide
 * The programs: the ROM starting, the ROM's editor waiting, then CPU MIX, SCREEN WRITES, HALT LOOP (zx/zxbench.h).
 *
 * SysEx (PT/FM's prefix F0 7D 50 54, then 5A): 5A 01 the state; 5A 02 TEST; 5A 03 i(2) the report's piece i.
 * Answers: F0 7D 50 54 5A 01|02 state step steps <the step's name>\n<the report's last lines> F7;
 *          F0 7D 50 54 5A 03 i(2) more <up to 512 bytes of the report> F7.
 * The Z80's instances in RAM go into .data, which the device's start copies into RAM; the rest stays in the flash.
 * The 48K ROM and its font come from zx_rom48.h (tools/gen_rom.py). */
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include "plat.h"
#include "app.h"
#include "eng/juno/juno.h"

volatile juno_mark_t juno_mark PLAT_NOINIT;   /* (the device's freeze record reads it: the Juno-106's, none here) */
/* the spare zone's own array (PT/FM's core/spare.c): the data region's last object, 24 KB */
static PLAT_SPARE __attribute__((used)) uint32_t zx_spare32[24576u / 4u];

#ifndef ZX_FW_ID
#define ZX_FW_ID "FM-1_9089"
#endif
#define ZX_POOL PLAT_POOL
#define ZX_RAM_ATTR __attribute__((section(".data.zx_ram")))
#include "zx/zx48.h"
#include "zx/zxscreen.h"
#include "zx/zxbench.h"
#include "zx_rom48.h"                    /* zx_rom48[16384], zx_font (its 96 glyphs from ' ') */

#define HALF_US 5804u                    /* a half at ~44,145 Hz */
#define FRAME_US 19968u                  /* a 48K frame: 69,888 T-states at 3.5 MHz */

/* ------------------------------------------------------------ the report --- */
#define REP_MAX 24576u
static char rep[REP_MAX] PLAT_POOL;
static uint32_t rep_len, rep_dropped;

static uint32_t z_vfmt(char *b, uint32_t max, const char *f, va_list ap)
{
    uint32_t n = 0;
#define ZPUT(c) do { if (n + 1u < max) b[n] = (char)(c); n++; } while (0)
    while (*f) {
        char c = *f++, pad = ' ', d[12];
        uint32_t w = 0, left = 0, k = 0, i;
        const char *s = d;
        if (c != '%') {
            ZPUT(c);
            continue;
        }
        if (*f == '-') { left = 1; f++; }
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9')
            w = w * 10u + (uint32_t)(*f++ - '0');
        c = *f ? *f++ : 0;
        if (c == 's') {
            s = va_arg(ap, const char *);
            if (!s)
                s = "?";
            while (s[k]) k++;
        } else if (c == 'c') {
            d[0] = (char)va_arg(ap, int);
            k = 1;
        } else if (c == 'u' || c == 'd' || c == 'x') {
            uint32_t v, neg = 0, base = c == 'x' ? 16u : 10u;
            char r[12];
            uint32_t m = 0;
            if (c == 'd') {
                int32_t sv = va_arg(ap, int32_t);
                neg = sv < 0;
                v = neg ? 0u - (uint32_t)sv : (uint32_t)sv;
            } else
                v = va_arg(ap, uint32_t);
            do {
                uint32_t dg = v % base;
                r[m++] = (char)(dg < 10u ? '0' + dg : 'a' + dg - 10u);
                v /= base;
            } while (v);
            if (neg)
                d[k++] = '-';
            if (pad == '0')
                while (k + m < w) d[k++] = '0';
            while (m) d[k++] = r[--m];
        } else {
            d[0] = c ? c : '%';
            k = 1;
        }
        if (!left && pad != '0')
            for (i = k; i < w; i++) ZPUT(' ');
        for (i = 0; i < k; i++) ZPUT(s[i]);
        if (left)
            for (i = k; i < w; i++) ZPUT(' ');
    }
#undef ZPUT
    if (max)
        b[n < max ? n : max - 1u] = 0;
    return n < max ? n : max - 1u;
}
static uint32_t z_fmt(char *b, uint32_t max, const char *f, ...)
{
    va_list ap;
    uint32_t n;
    va_start(ap, f);
    n = z_vfmt(b, max, f, ap);
    va_end(ap);
    return n;
}
static void say(const char *f, ...)
{
    char l[200];
    va_list ap;
    uint32_t n, i;
    va_start(ap, f);
    n = z_vfmt(l, sizeof l, f, ap);
    va_end(ap);
    if (rep_len + n + 1u > REP_MAX) {
        rep_dropped++;
        return;
    }
    for (i = 0; i < n; i++)
        rep[rep_len++] = l[i];
    rep[rep_len++] = '\n';
}
/* the report's last n lines (pointers to their starts; each ends at '\n') */
static uint32_t rep_tail(uint32_t n, const char **out)
{
    uint32_t got = 0, e = rep_len, i;
    while (got < n && e > 0) {
        uint32_t s = e - 1u;
        while (s > 0 && rep[s - 1u] != '\n') s--;
        out[got++] = rep + s;
        e = s;
    }
    for (i = 0; i < got / 2u; i++) {
        const char *t = out[i];
        out[i] = out[got - 1u - i];
        out[got - 1u - i] = t;
    }
    return got;
}

/* ------------------------------------------------------------ the screen --- */
static uint16_t band[240u * 24u] PLAT_POOL;   /* rows for plat_lcd_rows (it swaps them into its own buffer) */
#define C_TITLE_INK zx_pal[15]
#define C_TITLE_BG zx_pal[1]
#define C_TEXT zx_pal[7]
#define C_HI zx_pal[14]
#define C_DIM zx_pal[5]
#define C_BG zx_pal[0]

/* a line of up to 30 characters in the ZX font, 8 x 8 (sy 1) or 8 x 16 (sy 2), at y; ends at '\n' too */
static void scr_line(uint32_t y, const char *s, uint32_t sy, uint16_t ink, uint16_t paper)
{
    char l[31];
    uint32_t r, k = 0;
    while (s && s[k] && s[k] != '\n' && k < 30u) {
        l[k] = s[k];
        k++;
    }
    l[k] = 0;
    for (r = 0; r < 8u * sy; r++)
        zx_text_row(zx_font, l, r, sy, ink, paper, 0, band + r * 240u);
    plat_lcd_rows((int)y, (int)(8u * sy), band);
}

static void scr_fill(uint32_t y, uint32_t h, uint16_t c)
{
    uint32_t i, r;
    for (i = 0; i < 240u * 24u; i++)
        band[i] = c;
    for (r = 0; r < h; r += 24u)
        plat_lcd_rows((int)(y + r), (int)(h - r < 24u ? h - r : 24u), band);
}

enum { T_READY, T_RUNNING, T_DONE };
static uint32_t t_state, t_step, t_req;
enum { S_INFO, S_COUNT, S_RAM, S_XIP, S_FLAT, S_SCREEN, S_LCD, S_LIVE1, S_LIVE2, S_LIVE3, S_SUMMARY, S_N };
static const char *const STEP_NAME[S_N] = {
    "INFO", "INSTRUCTIONS", "Z80 IN RAM", "Z80 IN FLASH", "NO CONTENTION", "SCREEN", "LCD", "LIVE: ROM",
    "LIVE: CPU MIX", "LIVE: SCREEN WRITES", "SUMMARY"};

static void scr_show(void)
{
    char b[40];
    const char *lines[19];
    uint32_t n, i;
    scr_line(0, " ZX/FM DEBUG", 2, C_TITLE_INK, C_TITLE_BG);
    z_fmt(b, sizeof b, "%s  %s", ZX_FW_ID, PTFM_VERSION);
    scr_line(16, b, 1, C_DIM, C_BG);
    if (t_state == T_RUNNING)
        z_fmt(b, sizeof b, "TESTING %u OF %u", t_step + 1u, (uint32_t)S_N);
    else if (t_state == T_DONE)
        z_fmt(b, sizeof b, "DONE");
    else
        z_fmt(b, sizeof b, "READY: SAVE TESTS");
    scr_line(28, b, 2, C_TEXT, C_BG);
    scr_line(44, t_state == T_RUNNING ? STEP_NAME[t_step] : "", 2, C_HI, C_BG);
    n = rep_tail(19, lines);
    for (i = 0; i < 19u; i++)
        scr_line(64u + i * 8u, i < n ? lines[i] : "", 1, C_TEXT, C_BG);
    z_fmt(b, sizeof b, "USB %s, RESETS %u", plat_usb_up() ? "UP" : "DOWN", plat_usb_resets());
    scr_line(216, b, 1, C_DIM, C_BG);
    scr_fill(224, 16, C_BG);
}

/* the Spectrum's picture: the border above and below, the 192 lines in FIT, a band of 24 at a time */
static void scr_picture(const uint8_t *scr, uint32_t border, uint32_t flash)
{
    uint32_t b, y;
    scr_fill(0, 24, zx_pal[border & 7u]);
    for (b = 0; b < 8u; b++) {
        for (y = 0; y < 24u; y++)
            zx_fit_row(scr, b * 24u + y, flash, 0, band + y * 240u);
        plat_lcd_rows((int)(24u + b * 24u), 24, band);
    }
    scr_fill(216, 24, zx_pal[border & 7u]);
}

/* ----------------------------------------------------------- the sound --- */
/* LIVE: the machine at 1x in the audio context, a half's T-states at a time (3,500,000 a second at the codec's
 * ~44,145 samples a second); each finished frame's picture copied for the main loop unless it is reading. The half
 * stays silent (the device clears it first). */
static volatile uint8_t live_on, snap_ready, snap_busy;
static uint8_t snap[6912] PLAT_POOL;
static volatile uint8_t snap_border;
static uint32_t live_rem;
static volatile uint32_t live_n, live_sum, live_max, live_over, live_frames;
static zx_exec_fn *volatile live_ex = zx_exec;   /* (in RAM: called through a pointer) */

static void live_half(void)
{
    uint32_t t0 = plat_us(), q, us;
    int32_t goal;
    live_rem += 896000000u;              /* 3,500,000 x 256 */
    q = live_rem / 44145u;
    live_rem -= q * 44145u;
    goal = zx.cpu.t + (int32_t)q;
    if (goal >= ZX_FRAME_T) {
        live_ex(&zx.cpu, ZX_FRAME_T);
        zx.cpu.t -= ZX_FRAME_T;
        goal -= ZX_FRAME_T;
        zx.frames++;
        live_frames++;
        if (!snap_busy) {
            memcpy(snap, zx_mem[1], 6912);
            snap_border = zx.border;
            snap_ready = 1;
        }
    }
    live_ex(&zx.cpu, goal);
    us = plat_us() - t0;
    live_n++;
    live_sum += us;
    if (us > live_max)
        live_max = us;
    if (us > HALF_US)
        live_over++;
}

void app_audio(int16_t *lr, int frames)
{
    int i;
    if (lr)
        for (i = 0; i < 2 * frames; i++)
            lr[i] = 0;
    if (live_on)
        live_half();
}
void app_audio_out(void (*out)(const int32_t *lr, int at, int n)) { (void)out; }
void app_audio_usb(void (*usb)(const int32_t *lr, const int16_t *click, int n)) { (void)usb; }

/* ------------------------------------------------------------------ TEST --- */
static void z_idle(void) { plat_idle(); }    /* between frames: the watchdog (the main loop waits meanwhile) */

enum { W_START, W_IDLE, W_CPU, W_SCREEN, W_HALT, W_N };
static const char *const W_NAME[W_N] = {"ROM START", "ROM IDLE", "CPU MIX", "SCREEN WRITES", "HALT LOOP"};
static uint32_t w_insns[W_N], w_mean[3][W_N];

static uint32_t w_frames(uint32_t w) { return w == W_START ? 150u : 250u; }
static void w_prepare(zx_exec_fn *ex, uint32_t w)
{
    uint32_t f;
    zx_reset(zx_rom48);
    if (w != W_START)
        for (f = 0; f < ZX_BOOT_FRAMES; f++) {
            zx_frame(ex);
            if (!(f & 7u))
                z_idle();
        }
    if (w >= W_CPU)
        zx_work_start(&ZX_WORKS[w - W_CPU]);
}
static void pct(char *b, uint32_t n, uint32_t us, uint32_t whole)   /* "12.3 %" */
{
    uint32_t p = (us * 1000u + whole / 2u) / whole;
    z_fmt(b, n, "%u.%u %%", p / 10u, p % 10u);
}

static void s_info(void)
{
    say("ZX/FM debug %s, %s, on PT/FM's device layer", ZX_FW_ID, PTFM_VERSION);
    say("the Z80's instances: in RAM %x (contention) and %x (none); in the flash %x, counting %x",
        (uint32_t)(uintptr_t)zx_exec, (uint32_t)(uintptr_t)zx_exec_flat, (uint32_t)(uintptr_t)zx_exec_xip,
        (uint32_t)(uintptr_t)zx_exec_cnt);
    say("a 48K frame: 69,888 T-states at 3.5 MHz = %u us (real time); a half: %u us", FRAME_US, HALF_US);
    say("times below: one frame's emulation in us on core 1, mean and most; %% of real time; x = how much faster");
    say("than real time it could run flat out. Interrupts stay on (USB at 2 kHz, the panel's scan at 10 kHz, audio).");
}
static void s_count(void)
{
    uint32_t w, f, i0;
    say("");
    say("INSTRUCTIONS a frame (the same on every instance: the emulation is exact):");
    for (w = 0; w < W_N; w++) {
        w_prepare(zx_exec_cnt, w);
        i0 = zx.insns;
        for (f = 0; f < w_frames(w); f++) {
            zx_frame(zx_exec_cnt);
            if (!(f & 7u))
                z_idle();
        }
        w_insns[w] = (zx.insns - i0) / w_frames(w);
        say("  %-14s %6u", W_NAME[w], w_insns[w]);
    }
}
static void s_z80(uint32_t inst)
{
    static const char *const TITLE[3] = {"Z80 IN RAM, with contention (the real one):", "Z80 IN THE FLASH, with contention:",
                                         "Z80 IN RAM, NO CONTENTION CHECKS:"};
    zx_exec_fn *const EX[3] = {zx_exec, zx_exec_xip, zx_exec_flat};
    uint32_t w, f;
    say("");
    say("%s", TITLE[inst]);
    for (w = 0; w < W_N; w++) {
        uint32_t n = w_frames(w), sum = 0, most = 0, over = 0, mean, x10;
        char p[16];
        w_prepare(EX[inst], w);
        for (f = 0; f < n; f++) {
            uint32_t t0 = plat_us(), us;
            zx_frame(EX[inst]);
            us = plat_us() - t0;
            sum += us;
            if (us > most)
                most = us;
            if (us > FRAME_US)
                over++;
            z_idle();
        }
        mean = sum / n;
        w_mean[inst][w] = mean;
        x10 = mean ? (FRAME_US * 10u + mean / 2u) / mean : 0;
        pct(p, sizeof p, mean, FRAME_US);
        say("  %-14s %5u us  most %5u  %7s  x%u.%u%s", W_NAME[w], mean, most, p, x10 / 10u, x10 % 10u,
            over ? "  OVER REAL TIME" : "");
        if (inst == 0 && w_insns[w])
            say("  %-14s %u cycles an instruction (360 MHz)", "", mean * 360u / w_insns[w]);
    }
}
static void s_screen(void)
{
    uint32_t k, y, t0, us;
    say("");
    say("SCREEN (the picture in the Spectrum's memory now):");
    t0 = plat_us();
    for (k = 0; k < 20u; k++) {
        for (y = 0; y < 192u; y++)
            zx_fit_row(zx_mem[1], y, 0, 0, band + (y % 24u) * 240u);
        z_idle();
    }
    us = (plat_us() - t0) / 20u;
    say("  FIT, 192 lines into 240 x 192:  %u us a frame", us);
    t0 = plat_us();
    for (k = 0; k < 20u; k++) {
        for (y = 0; y < 240u; y++)
            zx_text_row(zx_font, "THE QUICK BROWN FOX JUMPS OVER", y % 8u, 1, C_TEXT, C_BG, 0, band + (y % 24u) * 240u);
        z_idle();
    }
    us = (plat_us() - t0) / 20u;
    say("  text, 30 x 30 characters (8 x 8):  %u us a screen", us);
}
static void s_lcd(void)
{
    uint32_t k, i, t0, us;
    say("");
    say("LCD (240 x 240 through plat_lcd_rows: swapped into the device's buffer, sent by DMA):");
    for (i = 0; i < 240u * 24u; i++)
        band[i] = zx_pal[(i / 240u) & 7u];
    t0 = plat_us();
    for (k = 0; k < 10u; k++) {
        for (i = 0; i < 10u; i++)
            plat_lcd_rows((int)(i * 24u), 24, band);
        z_idle();
    }
    us = (plat_us() - t0) / 10u;
    say("  a full frame sent:  %u us (%u frames a second)", us, us ? 1000000u / us : 0);
    t0 = plat_us();
    for (k = 0; k < 10u; k++) {
        scr_picture(zx_mem[1], zx.border, 0);
        z_idle();
    }
    us = (plat_us() - t0) / 10u;
    say("  the picture converted and sent at once:  %u us (%u frames a second)", us, us ? 1000000u / us : 0);
}
static uint32_t live_fps[3], live_mean[3], live_most[3], live_overs[3], live_late[3];
static void s_live(uint32_t k)
{
    static const uint32_t SECS[3] = {12, 8, 8};
    uint32_t end, lcd_frames = 0, busy = 0, t_all, mean;
    plat_cpu_t cpu;
    char p[16], q[16];
    if (k == 0) {
        live_on = 0;
        zx_reset(zx_rom48);              /* the ROM starts on the LCD */
    } else
        zx_work_start(&ZX_WORKS[k == 1 ? 0 : 1]);
    live_n = live_sum = live_max = live_over = live_frames = 0;
    snap_ready = snap_busy = 0;
    plat_cpu(&cpu, 1);                   /* the device's own figures from here */
    t_all = plat_us();
    live_on = 1;
    end = plat_ms() + SECS[k] * 1000u;
    while ((int32_t)(plat_ms() - end) < 0) {
        if (snap_ready) {
            uint32_t t0 = plat_us();
            snap_busy = 1;
            snap_ready = 0;
            scr_picture(snap, snap_border, (zx.frames >> 4) & 1u);
            snap_busy = 0;
            busy += plat_us() - t0;
            lcd_frames++;
        }
        z_idle();
    }
    live_on = 0;
    t_all = plat_us() - t_all;
    plat_cpu(&cpu, 0);
    mean = live_n ? live_sum / live_n : 0;
    live_fps[k] = lcd_frames / SECS[k];
    live_mean[k] = mean;
    live_most[k] = live_max;
    live_overs[k] = live_over;
    live_late[k] = cpu.late;
    pct(p, sizeof p, mean, HALF_US);
    pct(q, sizeof q, live_max, HALF_US);
    say("");
    say("LIVE %u s, %s at 1x in the audio context:", SECS[k], k == 0 ? "the ROM starting, then waiting" :
        W_NAME[k == 1 ? W_CPU : W_SCREEN]);
    say("  the machine: %u us a half (%s), most %u us (%s); %u halves over a half", mean, p, live_max, q, live_over);
    say("  the audio context (the device's figures): most %u us; %u halves late", cpu.max_us, cpu.late);
    say("  %u frames emulated (%u a second); %u sent to the LCD (%u a second); the main loop busy %u %%",
        live_frames, live_frames / SECS[k], lcd_frames, lcd_frames / SECS[k],
        t_all >= 100u ? busy / (t_all / 100u) : 0u);
}
static void s_summary(void)
{
    char a[16], b[16], c[16];
    uint32_t i;
    say("");
    say("SUMMARY");
    pct(a, sizeof a, w_mean[0][W_IDLE], FRAME_US);
    pct(b, sizeof b, w_mean[0][W_CPU], FRAME_US);
    pct(c, sizeof c, w_mean[0][W_SCREEN], FRAME_US);
    say("  the Z80 at 1x, in RAM: ROM idle %s, CPU mix %s, screen writes %s of core 1", a, b, c);
    if (w_mean[0][W_CPU])
        say("  in the flash: x%u.%02u the RAM's time (CPU MIX); contention's checks: +%u %% (SCREEN WRITES)",
            w_mean[1][W_CPU] / w_mean[0][W_CPU], (w_mean[1][W_CPU] % w_mean[0][W_CPU]) * 100u / w_mean[0][W_CPU],
            w_mean[2][W_SCREEN] ? (w_mean[0][W_SCREEN] * 100u / w_mean[2][W_SCREEN]) - 100u : 0u);
    for (i = 0; i < 3u; i++)
        say("  live %u: the machine %u us a half, most %u; %u over, %u late; the LCD %u frames a second", i + 1u,
            live_mean[i], live_most[i], live_overs[i], live_late[i], live_fps[i]);
    if (rep_dropped)
        say("  (%u lines did not fit the report)", rep_dropped);
    say("DONE");
}

static void test_run(void)
{
    rep_len = rep_dropped = 0;
    t_state = T_RUNNING;
    for (t_step = 0; t_step < S_N; t_step++) {
        scr_show();
        z_idle();
        switch (t_step) {
        case S_INFO: s_info(); break;
        case S_COUNT: s_count(); break;
        case S_RAM: s_z80(0); break;
        case S_XIP: s_z80(1); break;
        case S_FLAT: s_z80(2); break;
        case S_SCREEN: s_screen(); break;
        case S_LCD: s_lcd(); break;
        case S_LIVE1: s_live(0); break;
        case S_LIVE2: s_live(1); break;
        case S_LIVE3: s_live(2); break;
        default: s_summary(); break;
        }
    }
    t_state = T_DONE;
    scr_show();
}

/* ------------------------------------------------------------- SysEx --- */
static uint8_t sx_out[600];
static void sx_head(uint32_t cmd, uint32_t *n)
{
    sx_out[0] = 0xF0u;
    sx_out[1] = 0x7Du;
    sx_out[2] = 0x50u;
    sx_out[3] = 0x54u;
    sx_out[4] = 0x5Au;
    sx_out[5] = (uint8_t)cmd;
    *n = 6;
}
static void status_reply(uint32_t cmd)
{
    const char *lines[4];
    const char *s;
    uint32_t n, i, got;
    sx_head(cmd, &n);
    sx_out[n++] = (uint8_t)t_state;
    sx_out[n++] = (uint8_t)(t_step & 0x7Fu);
    sx_out[n++] = (uint8_t)S_N;
    s = t_state == T_RUNNING && t_step < S_N ? STEP_NAME[t_step] : "";
    while (*s)
        sx_out[n++] = (uint8_t)(*s++ & 0x7F);
    sx_out[n++] = '\n';
    got = rep_tail(4, lines);
    for (i = 0; i < got; i++) {
        uint32_t k = 0;
        while (lines[i][k] && lines[i][k] != '\n' && k < 120u)
            sx_out[n++] = (uint8_t)(lines[i][k++] & 0x7F);
        sx_out[n++] = '\n';
    }
    sx_out[n++] = 0xF7u;
    plat_sysex_send(sx_out, n);
}
#define CHUNK 512u
static void report_reply(uint32_t i)
{
    uint32_t n, k, off = i * CHUNK, len;
    sx_head(3, &n);
    sx_out[n++] = (uint8_t)(i & 0x7Fu);
    sx_out[n++] = (uint8_t)(i >> 7 & 0x7Fu);
    len = off < rep_len ? rep_len - off : 0;
    if (len > CHUNK)
        len = CHUNK;
    sx_out[n++] = (uint8_t)(off + len < rep_len);
    for (k = 0; k < len; k++)
        sx_out[n++] = (uint8_t)(rep[off + k] & 0x7F);
    sx_out[n++] = 0xF7u;
    plat_sysex_send(sx_out, n);
}

void app_sysex(const uint8_t *msg, uint32_t n)
{
    uint32_t arg;
    if (n < 7u || msg[4] != 0x5Au)
        return;
    arg = n >= 9u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u;
    switch (msg[5]) {
    case 1:
        status_reply(1);
        break;
    case 2:
        if (t_state != T_RUNNING)
            t_req = 1;
        status_reply(2);
        break;
    case 3:
        report_reply(arg);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------ the app --- */
static uint32_t shown_key = 0xFFFFFFFFu;

void app_init(void)
{
    z80_tables();
    zx_reset(zx_rom48);
    scr_show();
}

void app_poll(void)
{
    static uint32_t prev;
    plat_input_t in;
    uint32_t key;
    plat_input(&in);
    if ((in.buttons & ~prev & (1u << B_SAVE)) && t_state != T_RUNNING)
        t_req = 1;
    prev = in.buttons;
    plat_led(B_SAVE, t_state == T_DONE ? 255 : 0);
    if (t_req) {
        t_req = 0;
        test_run();
    }
    key = t_state | (uint32_t)plat_usb_up() << 4 | plat_usb_resets() << 8;
    if (plat_screen_lost() || key != shown_key) {
        shown_key = key;
        scr_show();
    }
}
