/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* The emulator's platform: the device layer's plat.h (fw/ptfm/fw/core/plat.h) for a browser. ZX/FM's app
 * (fw/app/zxfm.c) is compiled to WebAssembly with this file and runs in an AudioWorklet (worklet.js); the worklet asks
 * for audio, and making it runs the device's time: app_audio every 256 frames, app_poll every millisecond (the
 * SysEx that came first, in the main loop's context, as on the FM-1). One core: the AY's halves are rendered in
 * place (plat_c2_half says no). The page sends the panel's input and SysEx in and reads back the screen, the LEDs and
 * the SysEx the app sends. */
#include <stdint.h>
#include <string.h>
#include "plat.h"
#include "app.h"

#define WEB_EXPORT(name) __attribute__((export_name(name)))

/* ---------------------------------------------------------------- time --- */
static uint32_t ms_now;                  /* milliseconds since power-on */
static uint64_t frames_done;             /* frames made since power-on */
uint32_t plat_ms(void) { return ms_now; }
uint32_t plat_us(void) { return (uint32_t)(frames_done * 1000000u / PLAT_RATE); }

/* --------------------------------------------------------------- input --- */
static uint32_t buttons, notes;
static int32_t knobs[K_COUNT];
void plat_input(plat_input_t *in)
{
    int k;
    memset(in, 0, sizeof *in);
    in->buttons = buttons;
    in->notes = notes;
    for (k = 0; k < K_COUNT; k++) {
        in->knob[k] = (int16_t)knobs[k];
        knobs[k] = 0;
    }
    in->master = 1023;
}
uint32_t plat_notes(void) { return notes; }
WEB_EXPORT("web_button") void web_button(int id, int down)
{
    if (id >= 0 && id < B_COUNT)
        buttons = down ? buttons | 1u << id : buttons & ~(1u << id);
}
WEB_EXPORT("web_note") void web_note(int n, int down)
{
    if (n >= 0 && n < 27)
        notes = down ? notes | 1u << n : notes & ~(1u << n);
}
WEB_EXPORT("web_knob") void web_knob(int k, int step)
{
    if (k >= 0 && k < K_COUNT)
        knobs[k] += step;
}

/* ---------------------------------------------------------------- LEDs --- */
static uint8_t leds[LED_COUNT];
void plat_led(int id, uint8_t level)
{
    if (id >= 0 && id < LED_COUNT)
        leds[id] = level;
}
WEB_EXPORT("web_leds") uint8_t *web_leds(void) { return leds; }

/* -------------------------------------------------------------- screen --- */
static uint16_t fb[PLAT_W * PLAT_H];
static uint32_t dirty0 = PLAT_H, dirty1;  /* the rows changed since the page last read: [dirty0, dirty1) */
void plat_lcd_rows(int y, int h, const uint16_t *px)
{
    if (y < 0 || h <= 0 || y + h > PLAT_H)
        return;
    memcpy(fb + y * PLAT_W, px, (uint32_t)h * PLAT_W * 2u);
    if ((uint32_t)y < dirty0)
        dirty0 = (uint32_t)y;
    if ((uint32_t)(y + h) > dirty1)
        dirty1 = (uint32_t)(y + h);
}
int plat_screen_lost(void) { return 0; }
WEB_EXPORT("web_fb") uint16_t *web_fb(void) { return fb; }
WEB_EXPORT("web_fb_dirty") uint32_t web_fb_dirty(void)   /* y0 << 16 | y1, then clear; 0 none */
{
    uint32_t d = dirty0 < dirty1 ? dirty0 << 16 | dirty1 : 0u;
    dirty0 = PLAT_H;
    dirty1 = 0;
    return d;
}

/* --------------------------------------------------------- one core --- */
static plat_cpu_t cpu;
void plat_cpu(plat_cpu_t *c, int reset)
{
    *c = cpu;
    c->c2_state = PLAT_C2_OFF;
    if (reset) {
        cpu.max_us = 0;
        cpu.late = 0;
    }
}
int plat_c2_half(void) { return 0; }
void plat_c2_post(void (*job)(uint32_t), uint32_t j) { job(j); }
void plat_c2_enable(int on) { (void)on; }
uint32_t plat_lock(void) { return 0; }   /* (one thread: the audio context and the main loop take turns) */
void plat_unlock(uint32_t was) { (void)was; }

/* --------------------------------------------------------------- SysEx --- */
static uint8_t sx_stage[2048];           /* the page puts a message here, then pushes it */
static uint8_t sx_in[16384];             /* the messages waiting for the main loop, one after another */
static uint32_t sx_in_n;
static uint8_t sx_out[32768];            /* what the app sent, for the page */
static uint32_t sx_out_n;
WEB_EXPORT("web_sysex_stage") uint8_t *web_sysex_stage(void) { return sx_stage; }
WEB_EXPORT("web_sysex_push") int web_sysex_push(uint32_t n)   /* 0 queued, -1 full (again later) */
{
    if (n > sizeof sx_stage || sx_in_n + n > sizeof sx_in)
        return -1;
    memcpy(sx_in + sx_in_n, sx_stage, n);
    sx_in_n += n;
    return 0;
}
int plat_sysex_send(const uint8_t *msg, uint32_t n)
{
    if (sx_out_n + n > sizeof sx_out)
        return -1;
    memcpy(sx_out + sx_out_n, msg, n);
    sx_out_n += n;
    return 0;
}
WEB_EXPORT("web_sysex_out") uint8_t *web_sysex_out(void) { return sx_out; }
WEB_EXPORT("web_sysex_out_len") uint32_t web_sysex_out_len(void) { return sx_out_n; }
WEB_EXPORT("web_sysex_out_clear") void web_sysex_out_clear(void) { sx_out_n = 0; }

/* ---------------------------------------------------- the device's time --- */
static void main_pass(void)
{
    uint32_t s = 0, i;
    for (i = 0; i < sx_in_n; i++)        /* the SysEx that came, a message at a time (F0 ... F7) */
        if (sx_in[i] == 0xF7u) {
            if (sx_in[s] == 0xF0u)
                app_sysex(sx_in + s, i + 1u - s);
            s = i + 1u;
        }
    sx_in_n = 0;
    app_poll();
}

static int16_t half[2 * PLAT_HALF];
static uint32_t half_at = PLAT_HALF;
static int16_t out[2 * 1024];
WEB_EXPORT("web_out") int16_t *web_out(void) { return out; }
WEB_EXPORT("web_render") void web_render(uint32_t n)   /* n frames (1024 at most) into web_out, 16-bit stereo */
{
    uint32_t i;
    if (n > 1024u)
        n = 1024u;
    for (i = 0; i < n; i++) {
        if (half_at == PLAT_HALF) {
            app_audio(half, PLAT_HALF);
            cpu.halves++;
            cpu.half_us = 5804u;
            half_at = 0;
        }
        out[2 * i] = half[2 * half_at];
        out[2 * i + 1] = half[2 * half_at + 1];
        half_at++;
        frames_done++;
        while (ms_now < (uint32_t)(frames_done * 1000u / PLAT_RATE)) {
            ms_now++;
            main_pass();
        }
    }
}
/* ---------------------------------------------------------------- flash --- */
/* The FM-1's user area (two regions, read in place: zxlib.h's library) in this page's memory, while the page is open:
 * erasing makes a 4 KB block 0xFF, programming only clears bits, as on the FM-1. Zeros at first: no file there (the
 * library erases what it writes). */
static uint8_t flash[0x00100000u - 0x00093000u];
static uint32_t flash_gen;               /* its changes, counted: the page keeps the image when it changed */
WEB_EXPORT("web_flash") uint8_t *web_flash(void) { return flash; }   /* (the page writes a kept image before web_init) */
WEB_EXPORT("web_flash_len") uint32_t web_flash_len(void) { return (uint32_t)sizeof flash; }
WEB_EXPORT("web_flash_gen") uint32_t web_flash_gen(void) { return flash_gen; }
static int fl_user(uint32_t a, uint32_t n)
{
    return (a >= 0x00093000u && a < 0x000E0000u && n <= 0x000E0000u - a) ||
           (a >= 0x000E5000u && a < 0x000FF000u && n <= 0x000FF000u - a);   /* (the device's user area, its two regions) */
}
const uint8_t *plat_flash_ptr(uint32_t a) { return a >= 0x00093000u && a < 0x00100000u ? flash + (a - 0x00093000u) : 0; }
int plat_flash_read(uint32_t a, void *d, uint32_t n)
{
    const uint8_t *p = plat_flash_ptr(a);
    if (!n)
        return 0;
    if (!p || !plat_flash_ptr(a + n - 1u))
        return -1;
    memcpy(d, p, n);
    return 0;
}
int plat_flash_erase(uint32_t a)
{
    if ((a & 0xFFFu) || !fl_user(a, 4096u))
        return -1;
    memset(flash + (a - 0x00093000u), 0xFF, 4096u);
    flash_gen++;
    return 0;
}
int plat_flash_prog(uint32_t a, const void *s, uint32_t n)
{
    const uint8_t *p = s;
    uint32_t i;
    if (!n || n > 256u || (a & 0xFFu) + n > 256u || !fl_user(a, n))
        return -1;
    for (i = 0; i < n; i++)
        flash[a - 0x00093000u + i] &= p[i];
    flash_gen++;
    return 0;
}

WEB_EXPORT("web_init") void web_init(void)
{
    app_init();
}
