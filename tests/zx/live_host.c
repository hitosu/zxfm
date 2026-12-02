/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* live_host.c: the 48K as the FM-1 runs it (zxlive.h: a half of the sound at a time), on the PC:
 *   - the ROM starting, its editor's mode read (K at a new line);
 *   - TYPE: a BASIC line with BORDER, PRINT and BEEP typed and run: the text on the picture, the border's colour on
 *     the lines shown, the beeper's tone in the sound (its WAV kept);
 *   - snapshots: the machine saved as a .sna and as .z80s (version 1 plain and coded, version 3), run on, loaded back:
 *     the same RAM and registers;
 *   - each tape given: LOAD "" typed, the tape loaded INSTANT, pictures along the way, the sound as a WAV;
 *   - ZX/FM's own demo (tools/zxfm_demo.py, a tape named zxfm-demo*.tap) on the 48K and the 128K: its text, the border's
 *     stripes moving, the AY's tune, SPACE back to BASIC.
 *   live_host ROM48 OUT_DIR [TAPE.tap ...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ZX_NO_BENCH
#define ZX_LIVE
#define ZX_PAGES 12
#include "zx/zx48.h"
#include "zx/zxscreen.h"
#include "zx/zxbeep.h"
#include "zx/zxay.h"
#include "zx/zxkeys.h"
#include "zx/zxtape.h"
#include "zx/zxos.h"                     /* ZX/FM's own ROM: its hand-overs */
#include "zx/zxsnap.h"
static uint32_t fast_n;                 /* FAST: more halves' T-states a half while the tape's signal runs (0: none) */
#define ZXL_FAST(k) ((k) < fast_n)
#include "zx/zxlive.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#include "png.h"
#include <math.h>
#include <dirent.h>

static uint8_t rom[16384], rom0[16384], rom1[16384], rom2_0[16384], rom2_1[16384], rom3[4][16384];
static int have128, have_plus2, have_plus3;
static const char *out_dir;
#define WAV_MAX (44145u * 120u)
static int16_t wav[WAV_MAX];
static uint32_t wav_n;
static uint32_t halves_run;

static void halves(uint32_t n)
{
    int16_t b[ZXB_N];
    while (n--) {
        zxl_half(b);
        halves_run++;
        if (wav_n + ZXB_N <= WAV_MAX) {
            memcpy(wav + wav_n, b, sizeof b);
            wav_n += ZXB_N;
        }
    }
}
static void frames(uint32_t f)
{
    halves((uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u);
}

static void wav_save(const char *name)
{
    char path[1024];
    FILE *f;
    uint8_t h[44];
    uint32_t bytes = wav_n * 2u, i;
    snprintf(path, sizeof path, "%s/%s", out_dir, name);
    if (!(f = fopen(path, "wb"))) { fails++; return; }
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data\0\0\0\0", 44);
    for (i = 0; i < 4; i++) {
        h[4 + i] = (uint8_t)((36u + bytes) >> (8 * i));
        h[24 + i] = (uint8_t)(ZXL_RATE >> (8 * i));
        h[28 + i] = (uint8_t)((ZXL_RATE * 2u) >> (8 * i));
        h[40 + i] = (uint8_t)(bytes >> (8 * i));
    }
    fwrite(h, 1, 44, f);
    fwrite(wav, 2, wav_n, f);
    fclose(f);
}

static uint16_t img[240 * 240];
static void shot(const char *name)
{
    char path[1024];
    int32_t i = zxl_take();
    uint32_t y;
    const zx_frame_t *f = &zxl.fr[i < 0 ? 0 : i];
    for (y = 0; y < 240u; y++)
        zx_screen_row(f, y, (f->number >> 4) & 1u, img + y * 240u);
    zxl_done();
    snprintf(path, sizeof path, "%s/%s", out_dir, name);
    png(path, img, 240, 240);
}

/* the picture's character row r as text, read against the ROM's glyphs */
static void row_text(uint32_t r, char *out)
{
    const uint8_t *scr = zx_mem[1], *font = rom + 0x3D00;
    uint32_t c, ch, k;
    for (c = 0; c < 32; c++) {
        out[c] = '.';
        for (ch = 32; ch < 128; ch++) {
            for (k = 0; k < 8; k++) {
                uint32_t y = r * 8 + k, a = ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2) | c;
                if (scr[a] != font[(ch - 32) * 8 + k]) break;
            }
            if (k == 8) { out[c] = (char)(ch == 127 ? '@' : ch); break; }
        }
    }
    out[32] = 0;
}
static int screen_has(const char *s)
{
    char line[40];
    uint32_t r;
    for (r = 0; r < 24; r++) {
        row_text(r, line);
        if (strstr(line, s))
            return 1;
    }
    return 0;
}
static void screen_print(void)
{
    char line[40];
    uint32_t r;
    for (r = 0; r < 24; r++) {
        row_text(r, line);
        if (strspn(line, ".") != 32 && strspn(line, " ") != 32)
            printf("    |%s|\n", line);
    }
}

static uint32_t ram_sum(void)
{
    uint32_t s = 2166136261u, p, i;
    for (p = 1; p < 4; p++) for (i = 0; i < 16384; i++) s = (s ^ zx_mem[p][i]) * 16777619u;
    return s;
}

static int32_t rms(uint32_t from, uint32_t to)
{
    double s = 0;
    uint32_t i;
    if (to > wav_n) to = wav_n;
    for (i = from; i < to; i++) s += (double)wav[i] * wav[i];
    return to > from ? (int32_t)__builtin_sqrt(s / (to - from)) : 0;
}

static void type_and_wait(const char *s, uint32_t after)
{
    if (*s)
        zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active)
        frames(1);
    frames(after);
}

/* a .z80 of the machine now: version 1 (coded or plain) or version 3 (three coded pages), a 48K's */
static uint32_t rle(const uint8_t *s, uint32_t n, uint8_t *o)
{
    uint32_t i = 0, k = 0;
    while (i < n) {
        uint32_t r = 1;
        while (i + r < n && s[i + r] == s[i] && r < 255) r++;
        if (r >= 5 || (s[i] == 0xED && r >= 2)) { o[k++] = 0xED; o[k++] = 0xED; o[k++] = (uint8_t)r; o[k++] = s[i]; i += r; }
        else { o[k++] = s[i++]; if (s[i - 1] == 0xED && i < n) o[k++] = s[i++]; }   /* (ED then one byte: as is) */
    }
    return k;
}
static uint32_t z80_save(uint8_t *o, int version, int coded)
{
    const z80_t *z = &zx.cpu;
    uint32_t k, i;
    memset(o, 0, 87);
    o[0] = z->af.b.h; o[1] = z->af.b.l; o[2] = z->bc.b.l; o[3] = z->bc.b.h; o[4] = z->hl.b.l; o[5] = z->hl.b.h;
    o[6] = version == 1 ? (uint8_t)z->pc : 0; o[7] = version == 1 ? (uint8_t)(z->pc >> 8) : 0;
    o[8] = z->sp.b.l; o[9] = z->sp.b.h; o[10] = z->i; o[11] = z->r & 0x7F;
    o[12] = (uint8_t)((z->r7 >> 7) | (zx.border << 1) | (coded && version == 1 ? 0x20 : 0));
    o[13] = z->de.b.l; o[14] = z->de.b.h; o[15] = z->bc2.b.l; o[16] = z->bc2.b.h; o[17] = z->de2.b.l; o[18] = z->de2.b.h;
    o[19] = z->hl2.b.l; o[20] = z->hl2.b.h; o[21] = z->af2.b.h; o[22] = z->af2.b.l;
    o[23] = z->iy.b.l; o[24] = z->iy.b.h; o[25] = z->ix.b.l; o[26] = z->ix.b.h;
    o[27] = z->iff1; o[28] = z->iff2; o[29] = z->im;
    if (version == 1) {
        static uint8_t ram[49152];
        for (i = 0; i < 49152; i++) ram[i] = zx_mem[1 + i / 16384][i % 16384];
        if (coded) { k = 30 + rle(ram, 49152, o + 30); o[k++] = 0; o[k++] = 0xED; o[k++] = 0xED; o[k++] = 0; }
        else { memcpy(o + 30, ram, 49152); k = 30 + 49152; }
        return k;
    }
    o[30] = 54; o[31] = 0; o[32] = (uint8_t)z->pc; o[33] = (uint8_t)(z->pc >> 8); o[34] = 0;
    k = 32 + 54;
    {
        static const uint8_t PG[3] = {8, 4, 5};
        for (i = 0; i < 3; i++) {
            uint32_t n = rle(zx_mem[i + 1], 16384, o + k + 3);
            o[k] = (uint8_t)n; o[k + 1] = (uint8_t)(n >> 8); o[k + 2] = PG[i];
            k += 3 + n;
        }
    }
    return k;
}

static uint32_t ram128_sum(void)
{
    uint32_t s = 2166136261u, p, i;
    for (p = 0; p < 8; p++) for (i = 0; i < 16384; i++) s = (s ^ zx_ram_page(p)[i]) * 16777619u;
    return s;
}
/* a 128K's .z80 (version 3, hardware 4): the eight RAM pages coded, 7FFD, the AY's registers */
static uint32_t z80_save128(uint8_t *o)
{
    uint32_t k, i;
    k = z80_save(o, 3, 1);              /* (the 48K header; its pages replaced below) */
    o[34] = 4; o[35] = zx.p7ffd; o[38] = zx.ay_sel;
    for (i = 0; i < 16; i++) o[39 + i] = zx.ay_reg[i];
    k = 32 + 54;
    for (i = 0; i < 8; i++) {
        uint32_t n = rle(zx_ram_page(i), 16384, o + k + 3);
        o[k] = (uint8_t)n; o[k + 1] = (uint8_t)(n >> 8); o[k + 2] = (uint8_t)(3 + i);
        k += 3 + n;
    }
    return k;
}
#define NO_SHIFT 0xFFu
static void hold_key(uint32_t key, uint32_t shift, uint32_t f)   /* a key held f frames, then let go 3 */
{
    zxk_set(&zxl.keys_in, key, 1);
    if (shift != NO_SHIFT) zxk_set(&zxl.keys_in, shift, 1);
    frames(f);
    zxk_clear(&zxl.keys_in);
    frames(3);
}

static void test128(void)
{
    static uint8_t z[300000];
    uint32_t n, sum;
    z80_t c;
    zx_tape_insert(z, 0);               /* (no tape in) */
    zxl_reset_model(ZX_128K, rom0, rom1);
    frames(150);
    printf("128K: after 150 frames (pc %04x, 7FFD %02x):\n", zx.cpu.pc, zx.p7ffd);
    screen_print();
    shot("128k-menu.png");
    CHECK(zx.model == ZX_128K);
    hold_key(ZK_6, ZK_CAPS, 3);         /* (down: 128 BASIC) */
    hold_key(ZK_ENTER, NO_SHIFT, 3);
    frames(60);
    type_and_wait("10 PRINT \"HELLO 128K\": BEEP .2,7\nRUN\n", 80);
    printf("128 BASIC: TYPE + RUN (ROM %s):\n", zx.rd[0] == zx_mem[0] ? "0" : "1");
    screen_print();
    shot("128k-basic.png");
    CHECK(screen_has("HELLO 128K") && screen_has("0 OK"));
    /* a 128K's .z80, round trip: the machine paged (page 3 at 0xC000, the shadow screen) and the AY's registers set */
    zx_page(0x0B);
    zx.ay_reg[7] = 0x38; zx.ay_reg[8] = 15; zx.ay_sel = 7;
    zx_ram_page(3)[100] = 0xA5; zx_ram_page(7)[200] = 0x5A;
    n = z80_save128(z);
    sum = ram128_sum(); c = zx.cpu;
    frames(10);
    zxl_reset_model(ZX_128K, rom0, rom1);
    CHECK(zx_snap_load(z, n) == 0);
    CHECK(ram128_sum() == sum && zx.cpu.pc == c.pc && zx.p7ffd == 0x0B && zx.rd[3] == zx_ram_page(3) && zx.ay_reg[8] == 15);
    printf("snapshot .z80 128K (%u B): %s\n", n, ram128_sum() == sum && zx.cpu.pc == c.pc && zx.p7ffd == 0x0B ?
           "the same: its pages, 7FFD, the AY's registers" : "DIFFERS");
    {   /* the 128K as a .z80 written by zxsnap.h (what SysEx 32 sends), back in after a reset */
        static uint8_t h[87], f[140000];
        uint32_t len = zx_snap_z80_head(h);
        zx_snap_z80_read(h, 0, f, len);
        sum = ram128_sum(); c = zx.cpu;
        zxl_reset_model(ZX_128K, rom0, rom1);
        CHECK(len == 86u + 8u * 16387u && zx_snap_load(f, len) == 0);
        CHECK(ram128_sum() == sum && zx.cpu.pc == c.pc && zx.p7ffd == 0x0B && zx.ay_reg[8] == 15 && zx.ay_sel == 7);
        printf("snapshot .z80 128K written here (%u B): %s\n", len, ram128_sum() == sum && zx.cpu.pc == c.pc ?
               "the same: its pages, 7FFD, the AY's registers" : "DIFFERS");
    }
    {   /* the 128K as a coded .z80 (a snapshot into the library), made in pieces of 256, back in after a reset */
        static uint8_t f[140000];
        zx_z80c_t e;
        uint32_t len = zx_snap_z80c_begin(&e), at;
        for (at = 0; at < len; at += 256u)
            zx_snap_z80c_next(&e, f + at, len - at < 256u ? len - at : 256u);
        sum = ram128_sum(); c = zx.cpu;
        zxl_reset_model(ZX_128K, rom0, rom1);
        CHECK(len < 86u + 8u * 16387u && zx_snap_check(f, len) == 0 && zx_snap_load(f, len) == 0);
        CHECK(ram128_sum() == sum && zx.cpu.pc == c.pc && zx.p7ffd == 0x0B && zx.ay_reg[8] == 15 && zx.ay_sel == 7);
        printf("snapshot .z80 128K coded here (%u B): %s\n", len, ram128_sum() == sum && zx.cpu.pc == c.pc ?
               "the same: its pages, 7FFD, the AY's registers" : "DIFFERS");
    }
}

/* a tape through the 128K's menu (Tape Loader: ENTER), a key for a title that waits, its AY */
/* the floating bus (zx48.h's zx_float): the ULA's fetches at their T-states on the 48K and the 128K, 0xFF in the border
 * and on the Pentagon */
static void amx_mouse(void)
{   /* the AMX mouse (zx.amx_on: a map's MOUSE AMX): a program of its own sets the PIO up as AMX's control program does
       (I 81, IM 2, vectors D0 / D2, mode 1, interrupt word 87), counts each step's sign (data bit 0: 0 up the count)
       at 9000 (X) and 9001 (Y), copies the buttons' port (DF) to 9002; without the AMX the same program counts nothing */
    static const uint8_t MAIN[] = {0xF3, 0x3E, 0x81, 0xED, 0x47, 0xED, 0x5E, 0x3E, 0xD0, 0xD3, 0x5F, 0x3E, 0x4F, 0xD3, 0x5F,
                                   0x3E, 0x87, 0xD3, 0x5F, 0x3E, 0xD2, 0xD3, 0x7F, 0x3E, 0x4F, 0xD3, 0x7F, 0x3E, 0x87, 0xD3,
                                   0x7F, 0xFB, 0xDB, 0xDF, 0x32, 0x02, 0x90, 0x18, 0xF9};
    static const uint8_t HX[] = {0xF5, 0xDB, 0x1F, 0x1F, 0x3A, 0x00, 0x90, 0x38, 0x03, 0x3C, 0x18, 0x01, 0x3D, 0x32, 0x00,
                                 0x90, 0xF1, 0xFB, 0xED, 0x4D};
    uint32_t pass, ok = 1, i;
    uint8_t got[2][8];
    for (pass = 0; pass < 2u; pass++) {
        zxl_reset(rom);
        frames(50);
        zx.amx_on = (uint8_t)!pass;
        for (i = 0; i < sizeof MAIN; i++) zx_mem[2][i] = MAIN[i];               /* (0x8000) */
        for (i = 0; i < sizeof HX; i++) {
            zx_mem[2][0x400u + i] = HX[i];                                     /* (X: 0x8400) */
            zx_mem[2][0x420u + i] = HX[i];                                     /* (Y: 0x8420, its port 3F, its count 9001) */
        }
        zx_mem[2][0x422u] = 0x3F;
        zx_mem[2][0x425u] = 0x01; zx_mem[2][0x42Eu] = 0x01;
        zx_mem[2][0x1D0u] = 0x00; zx_mem[2][0x1D1u] = 0x84;                    /* (the vectors: D0 X, D2 Y, FF the frame's) */
        zx_mem[2][0x1D2u] = 0x20; zx_mem[2][0x1D3u] = 0x84;
        zx_mem[2][0x1FFu] = 0x83; zx_mem[2][0x200u] = 0x83;
        zx_mem[2][0x383u] = 0xFB; zx_mem[2][0x384u] = 0xED; zx_mem[2][0x385u] = 0x4D;   /* (0x8383: EI, RETI) */
        zx_mem[2][0x1000u] = zx_mem[2][0x1001u] = zx_mem[2][0x1002u] = 0;
        zx.cpu.pc = 0x8000;
        frames(5);
        zx.amx_dx = 5; frames(5); got[pass][0] = zx_mem[2][0x1000u];
        zx.amx_dx = -3; frames(5); got[pass][1] = zx_mem[2][0x1000u];
        zx.amx_dy = 4; frames(5); got[pass][2] = zx_mem[2][0x1001u];
        zx.amx_dy = -1; zx.amx_dx = 2; frames(5); got[pass][3] = zx_mem[2][0x1001u]; got[pass][4] = zx_mem[2][0x1000u];
        zx.amx_b = 2; frames(2); got[pass][5] = zx_mem[2][0x1002u];   /* (left: EXECUTE, bit 7) */
        zx.amx_b = 4; frames(2); got[pass][6] = zx_mem[2][0x1002u];   /* (middle: MOVE, bit 6) */
        zx.amx_b = 1; frames(2); got[pass][7] = zx_mem[2][0x1002u];   /* (right: CANCEL, bit 5) */
        zx.amx_b = 0; zx.amx_dx = zx.amx_dy = 0;
        zx.amx_on = 0;
    }
    ok = got[0][0] == 5 && got[0][1] == 2 && got[0][2] == 4 && got[0][3] == 3 && got[0][4] == 4 && got[0][5] == 0x7F &&
         got[0][6] == 0xBF && got[0][7] == 0xDF && got[1][0] == 0 && got[1][4] == 0 && got[1][2] == 0;
    printf("the AMX mouse: X +5 %u, -3 %u, Y +4 %u, -1 %u (X +2 %u); buttons EXECUTE %02X MOVE %02X CANCEL %02X; "
           "without it: X %u, Y %u\n", got[0][0], got[0][1], got[0][2], got[0][3], got[0][4], got[0][5], got[0][6],
           got[0][7], got[1][4], got[1][2]);
    CHECK(ok);
    zxl_reset(rom);
}

static void floating_bus(void)
{
    uint8_t *s;
    uint32_t ok48, ok128, okp;
    zxl_reset(rom);
    frames(10);
    s = zx_mem[1];
    s[0] = 0x5A; s[6144] = 0x38; s[1] = 0xA5; s[6145] = 0x07;   /* (line 0: columns 0 and 1, their attributes) */
    s[((9u & 7u) << 8) | ((9u & 0x38u) << 2) | 4u] = 0x3C;        /* (line 9, column 4) */
    ok48 = zx_float(14338) == 0x5A && zx_float(14339) == 0x38 && zx_float(14340) == 0xA5 && zx_float(14341) == 0x07 &&
           zx_float(14342) == 0xFF && zx_float(14000) == 0xFF && zx_float(14338 + 9 * 224 + 16) == 0x3C &&
           zx_float(14338 + 128) == 0xFF;
    zxl_reset_model(ZX_128K, rom0, rom1);
    frames(10);
    s = zx_mem[1];
    s[0] = 0x5A; s[6144] = 0x38;
    ok128 = zx_float(14364) == 0x5A && zx_float(14365) == 0x38 && zx_float(14363) == 0xFF;
    zxl_reset_model(ZXK_PENT, rom0, rom1);
    frames(10);
    zx_mem[1][0] = 0x5A;
    okp = zx_float(17920 + 3) == 0xFF;
    printf("the floating bus: the 48K's fetches %s, the 128K's %s, the Pentagon none %s\n", ok48 ? "right" : "WRONG",
           ok128 ? "right" : "WRONG", okp ? "right" : "WRONG");
    CHECK(ok48 && ok128 && okp);
}

/* (a trace: THE_LAST REAL+SOUND, blocks 4-7: each change of the block, the signal's phase, the tape's playing, where the
 * CPU is (LD-BYTES 0x0556-0x0605 or not)) */
/* THE_LAST at its own speed (REAL): its BASIC asks for "last48_i" first, near the tape's end, so the ROM looks for that
 * header through the blocks before it: a block's data plays on while it waits unread (LD-WAIT); then FAST FORWARD (the
 * TAPE overlay's SEL): INSTANT, the ROM's LD-BYTES started again through the trap (zx_tape_ff) */
static void last_ff(const char *path)
{
    static uint8_t t[200000];
    uint32_t n, f, f4, b4, ff;
    FILE *fi = fopen(path, "rb");
    if (!fi) return;
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    zxl_reset(rom);
    frames(150);
    zx.tape_real = 1;
    zx_tape_insert(t, n);
    type_and_wait("LOAD \"\"\n", 0);
    for (f = 0; f < 3000u && !(zx_tape.block == 4u && zx_tape.phase == ZTP_DATA); f++)
        frames(1);
    f4 = f;
    frames(800);                        /* (block 4's data, 1,963 bytes: ~9 s, the ROM waiting for a header) */
    b4 = zx_tape.block;
    zx.tape_real = 0;
    zx.tape_on = 1;
    ff = (uint32_t)zx_tape_ff();
    fast_n = 4;
    for (f = 0; f < 1500u && !screen_has("POSITION"); f++)
        frames(1);
    fast_n = 0;
    printf("THE_LAST REAL: block 4's data at frame %u, the ROM looking for its header; 800 frames on: block %u (the data "
           "played on, unread); FAST FORWARD (%s): the intro after %u frames, %u blocks given at once\n", f4, b4,
           ff ? "LD-BYTES started again" : "NOT IN LD-BYTES", f, zx_tape.loaded);
    CHECK(f4 < 3000u && b4 >= 5u && ff && f < 1500u);
    zx_tape_insert(t, 0);
}

/* the +2A / +3's menu to 48 BASIC (cursor down three times, ENTER: ROM 3 paged and locked), then THE_LAST from there:
 * it loads, then its IM 2 (I 0x3A) reads its vector from ROM 3 at 0x3AFF, 00 00 there where the 48K's ROM has FF FF:
 * a jump to 0, 48 BASIC's start again, as on a real +2A / +3 (told, not checked) */
static void plus3_48(const char *path)
{
    static uint8_t t[200000];
    const uint8_t *r[4];
    uint32_t n, k;
    FILE *fi = fopen(path, "rb");
    if (!fi) return;
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    r[0] = rom3[0]; r[1] = rom3[1]; r[2] = rom3[2]; r[3] = rom3[3];
    zxl_reset_roms(ZXK_PLUS3, r);
    frames(150);
    shot("p3-menu0.png");
    for (k = 0; k < 3u; k++) {
        hold_key(ZK_6, ZK_CAPS, 6);
        frames(10);
    }
    shot("p3-menu1.png");
    hold_key(ZK_ENTER, NO_SHIFT, 6);
    frames(100);
    shot("p3-48basic.png");
    printf("+3 menu to 48 BASIC: pc %04x 7FFD %02x 1FFD %02x\n", zx.cpu.pc, zx.p7ffd, zx.p1ffd);
    CHECK(zx.p7ffd == 0x30u && zx.p1ffd == 0x04u && zx.rd[0] == zx.rom48);
    zx_tape_insert(t, n);
    type_and_wait("LOAD \"\"\n", 0);
    for (k = 0; k < 8u; k++) {
        frames(250);
        if (k == 1u)
            hold_key(ZK_X, NO_SHIFT, 3);
    }
    shot("p3-48-last.png");
    printf("+3 48 BASIC, THE_LAST: %u of %u blocks, pc %04x 7FFD %02x 1FFD %02x\n", zx_tape.loaded, zx_tape.blocks,
           zx.cpu.pc, zx.p7ffd, zx.p1ffd);
    zx_tape_insert(t, 0);
}

/* TurboSound: FFFD 0xFE picks the second AY, 0xFF the first; each its own register selected; the second heard (a tone
 * on its A), the first's registers untouched; off: the same writes are the first's */
static void turbosound(void)
{
    static const char prog[] = "OUT 65533,254: OUT 65533,7: OUT 49149,62: OUT 65533,8: OUT 49149,15: OUT 65533,0: "
                               "OUT 49149,100: OUT 65533,1: OUT 49149,0: OUT 65533,255\n";
    int32_t r_on, r_off;
    uint32_t on0, on1, off0;
    zxl_reset(rom);
    frames(150);
    zx.ts_on = 1;
    type_and_wait(prog, 0);
    frames(20);
    wav_n = 0;
    frames(50);
    r_on = rms(0, wav_n);
    on0 = zx.ay_reg[8];
    on1 = zx.ay_reg1[8];
    zxl_reset(rom);
    frames(150);
    zx.ts_on = 0;
    type_and_wait(prog, 0);
    frames(20);
    wav_n = 0;
    frames(50);
    r_off = rms(0, wav_n);
    off0 = zx.ay_reg[8];
    {                                   /* (then the first's A silenced: off, every write was the first's: quiet) */
        static const char quiet[] = "OUT 65533,8: OUT 49149,0\n";
        int32_t q_off, q_on;
        type_and_wait(quiet, 0);
        frames(20);
        wav_n = 0;
        frames(50);
        q_off = rms(0, wav_n);
        zxl_reset(rom);
        frames(150);
        zx.ts_on = 1;
        type_and_wait(prog, 0);
        type_and_wait(quiet, 0);
        frames(20);
        wav_n = 0;
        frames(50);
        q_on = rms(0, wav_n);
        zx.ts_on = 0;
        printf("TurboSound: on, the second AY's A at 15 (the first's %u, the second's %u), rms %d; off, the first's %u, rms "
               "%d; the first's A silenced then: off rms %d, on rms %d\n", on0, on1, r_on, off0, r_off, q_off, q_on);
        CHECK(on0 == 0u && on1 == 15u && r_on > 300 && off0 == 15u && r_off > 300 && q_off < 100 && q_on > 300);
    }
}

/* TYPE: a long line (the 48K's editor reprints it at each key, slower and slower): no key lost (FLAGS bit 5: each key
 * taken before the next) */
static void type_long(void)
{
    static char line[256];
    uint32_t k = 0, i;
    const char *s = "10 LET a$=\"";
    while (*s) line[k++] = *s++;
    for (i = 0; i < 150u; i++)
        line[k++] = (char)('a' + i % 26u);
    s = "\": PRINT LEN a$\nRUN\n";
    while (*s) line[k++] = *s++;
    line[k] = 0;
    zxl_reset(rom);
    frames(150);
    type_and_wait(line, 0);
    frames(100);
    printf("TYPE, a line of %u characters: LEN a$ %s\n", k, screen_has("150") ? "150" : "NOT 150");
    CHECK(screen_has("150"));
}

/* TYPE right after a command ran (the report shown): the 128K's editor clears the screen and draws it again at the next
 * key, the keys after it wait till it takes that one (FLAGS bit 5), over a listing too; the 48K the same */
static void type_after_run(void)
{
    static char prog[2048];
    uint32_t m, gap, i, k = 0, ok = 1;
    for (m = 0; m < 2u; m++)
        for (gap = 0; gap <= 50u; gap += 50u) {
            if (m) {
                zxl_reset_model(ZX_128K, rom0, rom1);
                frames(150);
                hold_key(ZK_6, ZK_CAPS, 3);   /* (128 BASIC) */
                hold_key(ZK_ENTER, NO_SHIFT, 3);
                frames(60);
            } else {
                zxl_reset(rom);
                frames(150);
            }
            type_and_wait("OUT 65533,7: OUT 49149,255\n", gap);
            type_and_wait("PRINT 6*7\n", 80);
            if (!screen_has("42")) {
                printf("  TYPE after a command, %s, %u frames later: PRINT 6*7 LOST\n", m ? "128K" : "48K", gap);
                ok = 0;
            }
        }
    zxl_reset_model(ZX_128K, rom0, rom1);
    frames(150);
    hold_key(ZK_6, ZK_CAPS, 3);
    hold_key(ZK_ENTER, NO_SHIFT, 3);
    frames(60);
    for (i = 1; i <= 20u; i++)
        k += (uint32_t)snprintf(prog + k, sizeof prog - k, "%u PRINT \"LINE %u OF A LONG LISTING\"\n", i * 10u, i);
    type_and_wait(prog, 80);
    type_and_wait("BORDER 1\nPRINT 6*7\n", 80);   /* (one TYPE: the first key after ENTER) */
    ok &= screen_has("42");
    printf("TYPE right after a command ran (48K, 128K; 0 and 50 frames later; over a listing of 20): %s\n",
           ok ? "PRINT 6*7 whole" : "KEYS LOST");
    CHECK(ok);
}

/* a +3 disk made here: CPCEMU's standard .dsk, 40 tracks of 9 sectors of 512 bytes (R 1-9), the +3's format (one
 * reserved track, 1 KB blocks, a directory of two), the spec in the boot sector (not bootable: its sum is not 3); one
 * file, DISK, a BASIC program with +3DOS's header that starts at line 10: 10 BORDER 2 */
static uint32_t make_disk(uint8_t *img)
{
    static const uint8_t prog[13] = {0x00, 0x0A, 0x09, 0x00, 0xE7, 0x32, 0x0E, 0x00, 0x00, 0x02, 0x00, 0x00, 0x0D};
    uint32_t t, i, s, n = 0x100u + 40u * 0x1300u;
    uint8_t *d;
    memset(img, 0, n);
    memcpy(img, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34);
    memcpy(img + 0x22, "ZX/FM TEST    ", 14);
    img[0x30] = 40;
    img[0x31] = 1;
    img[0x32] = 0x00;
    img[0x33] = 0x13;
    for (t = 0; t < 40u; t++) {
        uint8_t *tr = img + 0x100u + t * 0x1300u;
        memcpy(tr, "Track-Info\r\n", 12);
        tr[0x10] = (uint8_t)t;
        tr[0x14] = 2;
        tr[0x15] = 9;
        tr[0x16] = 0x52;
        tr[0x17] = 0xE5;
        for (s = 0; s < 9u; s++) {
            tr[0x18u + 8u * s] = (uint8_t)t;
            tr[0x1Au + 8u * s] = (uint8_t)(s + 1u);
            tr[0x1Bu + 8u * s] = 2;
        }
        memset(tr + 0x100, 0xE5, 9u * 512u);
    }
    d = img + 0x100u + 0x100u;          /* (track 0, sector 1: the spec) */
    memset(d, 0, 512);
    d[2] = 40; d[3] = 9; d[4] = 2; d[5] = 1; d[6] = 3; d[7] = 2; d[8] = 0x2A; d[9] = 0x52;
    d = img + 0x100u + 0x1300u + 0x100u;   /* (track 1, sectors 1-4: the directory) */
    d[0] = 0;
    memcpy(d + 1, "DISK       ", 11);
    d[12] = 0; d[13] = 0; d[14] = 0;
    d[15] = 2;                          /* (records of 128: the header and the program) */
    d[16] = 2;                          /* (its block: the first after the directory's two) */
    for (i = 17; i < 32u; i++)
        d[i] = 0;
    d = img + 0x100u + 0x1300u + 0x100u + 4u * 512u;   /* (block 2: track 1, sectors 5-6) */
    memset(d, 0, 1024);
    memcpy(d, "PLUS3DOS", 8);
    d[8] = 0x1A; d[9] = 1; d[10] = 0;
    d[11] = 128 + 13; d[12] = 0; d[13] = 0; d[14] = 0;
    d[15] = 0;                          /* (a program: 13 bytes, line 10, no variables) */
    d[16] = 13; d[17] = 0; d[18] = 10; d[19] = 0; d[20] = 13; d[21] = 0;
    for (i = 0, s = 0; i < 127u; i++)
        s += d[i];
    d[127] = (uint8_t)s;
    memcpy(d + 128, prog, sizeof prog);
    return n;
}
/* the +3 with that disk in drive A: its menu's Loader runs DISK (the border red); +3 BASIC's CAT lists it */
/* the YM2149 (zxay.h's ym): an envelope's cycle (ATTACK, CONTINUE) with the channel always on: the AY's 16 levels, the
 * YM's 31 (its 0 and 1 both silent), the cycle as long; its odd levels the AY's */
static void ym_envelope(void)
{
    static zx_ay_t a;
    static int32_t out[ZXAY_N], side[ZXAY_N];
    uint32_t chip, h, i, k, lv[2];
    for (chip = 0; chip < 2u; chip++) {
        int32_t seen[64];
        uint32_t ns = 0, cnt[64];
        zxay_init(&a, 32u * 256u, 20569u);
        a.ym = chip;
        zxay_write(&a, 7, 0xFF);        /* (the mixer all off: the channels always on, their levels heard) */
        zxay_write(&a, 8, 16);          /* (A: the envelope) */
        zxay_write(&a, 11, 120);
        zxay_write(&a, 12, 0);
        zxay_write(&a, 13, 0x0E);       /* (CONTINUE, ATTACK, ALTERNATE: up, down, up ...) */
        for (h = 0; h < 8u; h++) {
            zxay_half(&a, 0, 0, out, side);
            for (i = 0; i < ZXAY_N; i++) {
                for (k = 0; k < ns && seen[k] != out[i]; k++)
                    ;
                if (k == ns && ns < 64u) {
                    seen[ns] = out[i];
                    cnt[ns++] = 0;
                }
                if (k < 64u)
                    cnt[k]++;
            }
        }
        for (lv[chip] = 0, k = 0; k < ns; k++)
            if (cnt[k] >= 20u)         /* (a level held, not a sample across two) */
                lv[chip]++;
    }
    printf("the YM2149: an envelope's levels held: the AY %u, the YM %u\n", lv[0], lv[1]);
    CHECK(lv[0] == 16u && lv[1] == 31u);
    {   /* the chip switched with an envelope held at its top (CONTINUE, ATTACK, HOLD): the level carried over (YM 31 is
           the AY's 15), in the table's range */
        int32_t m0 = 0, m1 = 0;
        zxay_init(&a, 32u * 256u, 20569u);
        a.ym = 1;
        zxay_write(&a, 7, 0xFF);
        zxay_write(&a, 8, 16);
        zxay_write(&a, 11, 4);
        zxay_write(&a, 12, 0);
        zxay_write(&a, 13, 0x0D);
        for (h = 0; h < 4u; h++)
            zxay_half(&a, 0, 0, out, side);
        m0 = out[ZXAY_N - 1u];
        zxay_set_ym(&a, 0);
        zxay_half(&a, 0, 0, out, side);
        m1 = out[ZXAY_N - 1u];
        printf("the chip switched, an envelope held at its top: the YM %d, then the AY %d (held level %u)\n", m0, m1,
               a.env_hold_level);
        CHECK(a.env_hold_level == 15u && m0 > 5390 && m1 > 5390);
    }
}
/* ACB stereo (zxay.h's acb): a tone on B alone: ABC's side 0 (B in the middle), ACB's -B / 2 (B leans right); on A alone
 * both A / 2 */
static void acb_stereo(void)
{
    static zx_ay_t a;
    static int32_t out[ZXAY_N], side[ZXAY_N];
    uint32_t acb, ch, i;
    int32_t s[2][2];
    for (acb = 0; acb < 2u; acb++)
        for (ch = 0; ch < 2u; ch++) {
            int32_t m = 0;
            zxay_init(&a, 32u * 256u, 20569u);
            a.acb = acb;
            zxay_write(&a, 7, 0xFF);    /* (the mixer off: the channel's level steady) */
            zxay_write(&a, 8u + ch, 15);
            zxay_half(&a, 0, 0, out, side);
            for (i = 0; i < ZXAY_N; i++)
                m += side[i];
            s[acb][ch] = m / (int32_t)ZXAY_N;
        }
    printf("ACB stereo: A alone, the side ABC %d / ACB %d; B alone, ABC %d / ACB %d\n", s[0][0], s[1][0], s[0][1], s[1][1]);
    CHECK(s[0][0] > 2690 && s[0][0] < 2710 && s[1][0] > 2690 && s[1][0] < 2710 && s[0][1] == 0 &&
          s[1][1] < -2690 && s[1][1] > -2710);   /* (the box filter's rounding: a few units) */
}
static void plus3_disk(void)
{
    static uint8_t img[0x100u + 40u * 0x1300u];
    uint32_t n = make_disk(img), k, b;
    const uint8_t *r[4];
    int cat;
    r[0] = rom3[0]; r[1] = rom3[1]; r[2] = rom3[2]; r[3] = rom3[3];
    CHECK(zx_fdc_insert(img, n) == 0);  /* (in before the start: the drive there) */
    zxl_reset_roms(ZXK_PLUS3, r);
    frames(150);
    shot("p3-disk-menu.png");
    hold_key(ZK_ENTER, NO_SHIFT, 6);    /* (Loader: DISK from drive A) */
    for (k = 0; k < 600u && zx.border != 2u; k++)
        frames(1);
    b = zx.border;
    shot("p3-disk-loader.png");
    zxl_reset_roms(ZXK_PLUS3, r);
    frames(150);
    hold_key(ZK_6, ZK_CAPS, 6);         /* (+3 BASIC: the menu's second) */
    frames(10);
    hold_key(ZK_ENTER, NO_SHIFT, 6);
    frames(100);
    type_and_wait("CAT\n", 0);
    frames(200);
    cat = screen_has("DISK");
    shot("p3-disk-cat.png");
    printf("+3 disk: the Loader ran DISK (the border %u after %u frames); CAT lists DISK: %s\n", b, k,
           cat ? "yes" : "NO");
    CHECK(b == 2u && cat);
    {   /* writes: SAVE "TEST" to the disk, CAT lists it (the changes in RAM); the changes written out as the app does
           (ZXFMCHG1, a count, the records), the disk in again with them kept: CAT lists it still */
        static uint8_t chg[12u + ZXF_CHG * ZXF_REC];
        uint32_t nw, i, saved, kept;
        frames(100);
        type_and_wait("\n", 0);         /* (the editor back from CAT's listing first) */
        frames(100);
        type_and_wait("SAVE \"TEST\" CODE 16384,600\n", 0);
        frames(400);
        nw = zxf_nram;
        type_and_wait("\n", 0);
        frames(100);
        type_and_wait("CAT\n", 0);
        frames(250);
        saved = (uint32_t)screen_has("TEST");
        shot("p3-disk-saved.png");
        memcpy(chg, "ZXFMCHG1", 8);
        chg[8] = (uint8_t)nw; chg[9] = chg[10] = chg[11] = 0;
        for (i = 0; i < nw; i++)
            memcpy(chg + 12u + i * ZXF_REC, &zxf_ram[i], ZXF_REC);
        zx_fdc_eject();
        CHECK(zx_fdc_insert(img, n) == 0);
        zx_fdc_kept(chg, 12u + nw * ZXF_REC);
        zxl_reset_roms(ZXK_PLUS3, r);
        frames(150);
        hold_key(ZK_6, ZK_CAPS, 6);
        frames(10);
        hold_key(ZK_ENTER, NO_SHIFT, 6);
        frames(100);
        type_and_wait("CAT\n", 0);
        frames(250);
        kept = (uint32_t)screen_has("TEST");
        shot("p3-disk-kept.png");
        printf("+3 disk writes: SAVE \"TEST\" wrote %u sectors; CAT lists it: %s; with the changes kept, in again: %s\n", nw,
               saved ? "yes" : "NO", kept ? "yes" : "NO");
        CHECK(nw >= 2u && saved && kept);
    }
    {   /* FORMAT TRACK straight to the controller: cylinder 3 formatted (9 sectors, filler 0xAA), READ DATA of its sector 5:
           0xAA; the image's own bytes there before: 0xE5 */
        static const uint8_t seek[3] = {0x0F, 0x00, 3}, fmt[6] = {0x4D, 0x00, 2, 9, 0x2A, 0xAA};
        uint8_t rd[9] = {0x46, 0x00, 3, 0, 5, 2, 5, 0x2A, 0xFF}, first = 0, st0;
        uint32_t s, k, n0 = zxf_nram;
        for (k = 0; k < 3u; k++)
            zx_fdc_wr(seek[k]);
        for (k = 0; k < 6u; k++)
            zx_fdc_wr(fmt[k]);
        for (s = 0; s < 9u; s++) {        /* (the IDs: C H R N each) */
            zx_fdc_wr(3); zx_fdc_wr(0); zx_fdc_wr((uint8_t)(s + 1u)); zx_fdc_wr(2);
        }
        st0 = zx_fdc_rd();
        for (k = 1; k < 7u; k++)
            (void)zx_fdc_rd();
        for (k = 0; k < 9u; k++)
            zx_fdc_wr(rd[k]);
        first = zx_fdc_rd();
        for (k = 1; k < 512u; k++)
            (void)zx_fdc_rd();
        for (k = 0; k < 7u; k++)
            (void)zx_fdc_rd();
        printf("+3 disk FORMAT TRACK: ST0 %02x, %u sectors kept, sector 5 reads %02x\n", st0, zxf_nram - n0, first);
        CHECK((st0 & 0xC0u) == 0u && zxf_nram - n0 == 9u && first == 0xAAu);
    }

    zx_fdc_eject();
    zx_fdc_reset();                     /* (no drive again for the tests after) */
}

static void tape128k(const char *path, uint32_t kind)
{
    static uint8_t t[200000];
    FILE *f = fopen(path, "rb");
    uint32_t n, k;
    if (!f) return;
    n = (uint32_t)fread(t, 1, sizeof t, f);
    fclose(f);
    if (kind == ZXK_PLUS3) {
        const uint8_t *r[4];
        r[0] = rom3[0]; r[1] = rom3[1]; r[2] = rom3[2]; r[3] = rom3[3];
        zxl_reset_roms(ZXK_PLUS3, r);
    } else
        zxl_reset_model(ZX_128K, rom0, rom1);
    frames(150);
    CHECK(zx_tape_insert(t, n) == 0);
    wav_n = 0;
    hold_key(ZK_ENTER, NO_SHIFT, 3);    /* (Tape Loader) */
    for (k = 0; k < 4; k++) {
        frames(300);
        if (k == 0)
            hold_key(ZK_X, NO_SHIFT, 3);
    }
    shot(kind == ZXK_PLUS3 ? "plus3-tape.png" : "128k-tape.png");
    printf("%s, Tape Loader: %u of %u blocks loaded, pc %04x, 7FFD %02x 1FFD %02x; the AY: R7 %02x, A %u B %u C %u; the sound "
           "rms %d\n", kind == ZXK_PLUS3 ? "+3" : "128K", zx_tape.loaded, zx_tape.blocks, zx.cpu.pc, zx.p7ffd, zx.p1ffd,
           zxl.ay.reg[7], zxl.ay.reg[8], zxl.ay.reg[9], zxl.ay.reg[10], rms(0, wav_n));
    if (kind != ZXK_PLUS3) {            /* (the +3: told, not checked: THE_LAST through its Loader ends at 48 BASIC's
                                         * start, an open question: the demo in +3 BASIC, or the emulation) */
        CHECK(zx_tape.loaded >= 4);
        wav_save("128k-tape.wav");
    }
}
static void tape128(const char *path) { tape128k(path, ZXK_128K); }

static void snapshots(void)
{
    static uint8_t sna[ZX_SNA_LEN], z1[100000];
    uint32_t sum, n;
    int v;
    z80_t c;
    {
        uint8_t keep[2];
        uint32_t sp = (zx.cpu.sp.w - 2u) & 0xFFFFu;
        zx_snap_save_sna(sna);
        keep[0] = zx_peek(sp);           /* (the machine untouched by SAVE: the RAM compared as the .sna has it, PC
                                          * under SP, as a load leaves it) */
        keep[1] = zx_peek(sp + 1u);
        CHECK(sna[27u + sp - 0x4000u] == (uint8_t)zx.cpu.pc);
        zx_poke(sp, (uint8_t)zx.cpu.pc);
        zx_poke(sp + 1u, (uint8_t)(zx.cpu.pc >> 8));
        sum = ram_sum();
        zx_poke(sp, keep[0]);
        zx_poke(sp + 1u, keep[1]);
    }
    c = zx.cpu;
    frames(30);
    CHECK(zx_snap_load(sna, ZX_SNA_LEN) == 0);
    CHECK(ram_sum() == sum && zx.cpu.pc == c.pc && zx.cpu.sp.w == c.sp.w && zx.cpu.af.w == c.af.w && zx.cpu.ix.w == c.ix.w);
    printf("snapshot .sna: saved, run on 30 frames, loaded: %s\n", ram_sum() == sum && zx.cpu.pc == c.pc ? "the same" : "DIFFERS");
    {   /* the machine as a .z80 written by zxsnap.h (what SysEx 32 sends), back in */
        static uint8_t h[87], f[140000];
        uint32_t len = zx_snap_z80_head(h);
        zx_snap_z80_read(h, 0, f, len);
        sum = ram_sum();
        c = zx.cpu;
        frames(25);
        CHECK(len == 86u + 3u * 16387u && zx_snap_check(f, len) == 0 && zx_snap_load(f, len) == 0);
        CHECK(ram_sum() == sum && zx.cpu.pc == c.pc && zx.cpu.sp.w == c.sp.w && zx.cpu.iy.w == c.iy.w && zx.cpu.af2.w == c.af2.w);
        printf("snapshot .z80 written here (%u B): %s\n", len, ram_sum() == sum && zx.cpu.pc == c.pc ? "the same" : "DIFFERS");
    }
    {   /* the same coded (the library's), with the code's hard cases in RAM: EDs in runs and alone, a lone ED before a run,
         * runs over 255, an ED at a page's end; made in odd pieces */
        static const uint8_t hard[] = {0xED, 0xED, 0xED, 0, 0, 0, 0, 0, 0xED, 1, 0xED, 0xED, 5, 0xED, 7, 7, 7, 7, 0xED,
                                       0, 0, 0, 0, 0, 0, 0xED, 0xED, 0x12, 0xED};
        static uint8_t f[60000];
        zx_z80c_t e;
        uint32_t len, at, i;
        for (i = 0; i < sizeof hard; i++)
            zx_poke(0x9000u + i, hard[i]);
        for (i = 0; i < 600u; i++)
            zx_poke(0xA000u + i, 0x55);
        zx_poke(0xBFFFu, 0xED);
        zx_poke(0xFFFFu, 0xED);
        zx_poke(0xFFFEu, 0xED);
        len = zx_snap_z80c_begin(&e);
        for (at = 0; at < len; at += 7u)
            zx_snap_z80c_next(&e, f + at, len - at < 7u ? len - at : 7u);
        sum = ram_sum();
        c = zx.cpu;
        frames(25);
        CHECK(len < 86u + 3u * 16387u && zx_snap_check(f, len) == 0 && zx_snap_load(f, len) == 0);
        CHECK(ram_sum() == sum && zx.cpu.pc == c.pc && zx.cpu.sp.w == c.sp.w && zx.cpu.iy.w == c.iy.w);
        printf("snapshot .z80 coded here (%u B, its hard cases in): %s\n", len, ram_sum() == sum && zx.cpu.pc == c.pc ? "the same" : "DIFFERS");
    }
    for (v = 0; v < 3; v++) {
        n = z80_save(z1, v == 2 ? 3 : 1, v != 0);
        sum = ram_sum();
        c = zx.cpu;
        frames(20);
        CHECK(zx_snap_load(z1, n) == 0);
        CHECK(ram_sum() == sum && zx.cpu.pc == c.pc && zx.cpu.sp.w == c.sp.w && zx.cpu.hl2.w == c.hl2.w && zx.cpu.iy.w == c.iy.w);
        printf("snapshot .z80 version %d %s (%u B): %s\n", v == 2 ? 3 : 1, v ? "coded" : "plain", n,
               ram_sum() == sum && zx.cpu.pc == c.pc ? "the same" : "DIFFERS");
    }
    CHECK(zx_snap_load(z1, 20) == ZX_SNAP_SHORT);
    z1[34] = 2;                         /* (a SamRam's) */
    CHECK(zx_snap_load(z1, n) == ZX_SNAP_MACHINE);
}

static void tape(const char *path)
{
    static uint8_t t[200000];
    char name[256], line[64];
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    FILE *f = fopen(path, "rb");
    uint32_t n, k, i;
    if (!f) { printf("tape %s: not there (skipped)\n", path); return; }
    n = (uint32_t)fread(t, 1, sizeof t, f);
    fclose(f);
    zxl_reset(rom);
    frames(200);
    CHECK(zx_tape_insert(t, n) == 0);
    printf("tape %s: %u blocks, %u B\n", base, zx_tape.blocks, n);
    wav_n = 0;
    type_and_wait("LOAD \"\"\n", 50);
    for (k = 0; k < 6; k++) {
        frames(250);
        if (k == 1)
            type_and_wait("x", 0);      /* (a key: a title waiting for one goes on) */
        snprintf(name, sizeof name, "%.*s-%u.png", (int)(strchr(base, '.') ? strchr(base, '.') - base : (long)strlen(base)), base, k + 1);
        for (i = 0; name[i]; i++) if (name[i] >= 'A' && name[i] <= 'Z') name[i] = (char)(name[i] + 32);
        shot(name);
        printf("  after %u s: %u of %u blocks loaded, pc %04x, %s\n", 1 + (k + 1) * 5, zx_tape.loaded, zx_tape.blocks,
               zx.cpu.pc, name);
    }
    row_text(23, line);
    printf("  the bottom line: |%s|\n", line);
    CHECK(zx_tape.loaded >= 2);
    snprintf(name, sizeof name, "%.*s.wav", (int)(strchr(base, '.') ? strchr(base, '.') - base : (long)strlen(base)), base);
    for (i = 0; name[i]; i++) if (name[i] >= 'A' && name[i] <= 'Z') name[i] = (char)(name[i] + 32);
    wav_save(name);
    printf("  the sound: rms %d over %u s -> %s; the AY's registers now: R7 %02x, A %u B %u C %u\n", rms(0, wav_n),
           wav_n / ZXL_RATE, name, zxl.ay.reg[7], zxl.ay.reg[8], zxl.ay.reg[9], zxl.ay.reg[10]);
}

/* ZX/FM's own demo, loaded INSTANT (LOAD "" on the 48K, Tape Loader on the 128K) */
static void demo(const char *path, uint32_t m)
{
    static uint8_t t[8192];
    uint8_t top0[24];
    uint32_t n, k, colours = 0, moved = 0;
    int32_t i, r;
    FILE *f = fopen(path, "rb");
    if (!f) { printf("demo %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, f);
    fclose(f);
    if (m == ZXK_PLUS3) {
        const uint8_t *r[4];
        r[0] = rom3[0]; r[1] = rom3[1]; r[2] = rom3[2]; r[3] = rom3[3];
        zxl_reset_roms(ZXK_PLUS3, r);
    } else if (m == ZXK_PLUS2)
        zxl_reset_model(ZXK_PLUS2, rom2_0, rom2_1);
    else if (m != ZXK_48K)
        zxl_reset_model(m, rom0, rom1);
    else
        zxl_reset(rom);
    frames(150);
    CHECK(zx_tape_insert(t, n) == 0);
    if (m != ZXK_48K)
        hold_key(ZK_ENTER, NO_SHIFT, 3);   /* (Tape Loader) */
    else
        type_and_wait("LOAD \"\"\n", 0);
    wav_n = 0;
    frames(200);
    CHECK(zx_tape.loaded == 4);
    CHECK(screen_has("Z X / F M") && screen_has("written from scratch"));
    i = zxl_take();
    CHECK(i >= 0);
    if (i >= 0) {
        for (k = 0; k < 24u; k++) {
            colours |= 1u << zxl.fr[i].top[k];
            top0[k] = zxl.fr[i].top[k];
        }
        zxl_done();
    }
    frames(1);
    i = zxl_take();
    if (i >= 0) {
        moved = memcmp(top0, zxl.fr[i].top, 24) != 0;
        zxl_done();
    }
    CHECK(__builtin_popcount(colours) >= 4 && moved);
    CHECK(zxl.ay.reg[7] == 0xF8 && zxl.ay.reg[8] == 13 && zxl.ay.reg[9] == 10);
    r = rms(wav_n - 44145u, wav_n);
    CHECK(r > 300);
    shot(m == ZX_128K ? "demo-128k.png" : "demo-48k.png");
    {   /* ABC stereo: the AY's A (the tune) leans left, C (silent here) right: a difference to hear */
        int16_t b[ZXB_N];
        double s2 = 0;
        uint32_t h, i2;
        zxl.stereo = 1;
        for (h = 0; h < 200u; h++) {
            zxl_half(b);
            for (i2 = 0; i2 < ZXB_N; i2++)
                s2 += (double)zxl.side[i2] * zxl.side[i2];
        }
        zxl.stereo = 0;
        printf("  ABC stereo: the difference's rms %d (the mono's %d)\n", (int)__builtin_sqrt(s2 / (200.0 * ZXB_N)), r);
        CHECK(s2 / (200.0 * ZXB_N) > 100.0 * 100.0);
    }
    hold_key(ZK_SPACE, NO_SHIFT, 3);
    frames(20);
    if (m == ZXK_PLUS3 && !screen_has("0 OK")) {   /* (a look) */
        shot("demo-plus3-after.png");
        frames(200);
        shot("demo-plus3-later.png");
        printf("  (+3 after SPACE: pc %04x, 0 OK %s later; AY R8 %u; the disk controller's last commands:", zx.cpu.pc,
               screen_has("0 OK") ? "came" : "not", zxl.ay.reg[8]);
        {
            uint32_t q;
            for (q = 0; q < 16u && q < zx_fdc.logn; q++) {
                uint32_t j = (zx_fdc.logn - (zx_fdc.logn < 16u ? zx_fdc.logn : 16u) + q) & 15u;
                printf(" %02x>%02x", zx_fdc.log[j], zx_fdc.logr[j]);
            }
            printf(", %u in all)\n", zx_fdc.logn);
        }
    }
    CHECK(zxl.ay.reg[8] == 0 && screen_has("0 OK"));
    printf("ZX/FM's demo, %s: %u of %u blocks, %d border colours %s, the AY's tune rms %d, SPACE: %s\n",
           m == ZXK_PENT ? "the Pentagon" : m == ZXK_PLUS2 ? "+2" : m == ZXK_PLUS3 ? "+3" : m == ZXK_128K ? "128K" : "48K",
           zx_tape.loaded,
           zx_tape.blocks, __builtin_popcount(colours),
           moved ? "moving" : "STILL", r, screen_has("0 OK") ? "back to BASIC" : "STILL RUNNING");
}

/* what the review of the tapes asked for: a loop waiting for a key does not start the tape's signal; BREAK stops an
 * INSTANT search for a file the tape does not hold; a cut-short snapshot is refused by its check, the machine
 * untouched */
static void tape_guards(const char *demo_tap)
{
    static uint8_t t[8192], z1[100000];
    static const uint8_t keyloop[8] = {0xAF, 0xDB, 0xFE, 0x2F, 0xE6, 0x1F, 0x28, 0xF8};   /* XOR A: IN A,(254): CPL:
                                                                                         * AND 31: JR Z,loop */
    uint32_t n, i, pc, n_tap;
    FILE *fi = fopen(demo_tap, "rb");
    if (!fi) { fails++; return; }
    n = n_tap = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    zxl_reset(rom);
    frames(150);
    CHECK(zx_tape_insert(t, n) == 0);
    for (i = 0; i < 8u; i++)
        zx_poke(0x8000u + i, keyloop[i]);
    zx.cpu.pc = 0x8000u;
    frames(100);
    printf("a loop waiting for a key (1,800 reads of the port a frame): the tape %s\n",
           zx.tape_play ? "PLAYING" : "still");
    CHECK(!zx.tape_play && zx.cpu.pc >= 0x8000u && zx.cpu.pc < 0x8008u);
    zxl_reset(rom);
    frames(150);
    CHECK(zx_tape_insert(t, n) == 0);
    type_and_wait("LOAD \"nothing\"\n", 0);
    frames(100);
    hold_key(ZK_SPACE, ZK_CAPS, 10);
    frames(20);
    printf("LOAD \"nothing\", then BREAK: %s\n", screen_has("BREAK") ? "the BREAK report" : "STILL SEARCHING");
    CHECK(screen_has("BREAK - CONT repeats"));
    n = z80_save(z1, 3, 1);
    pc = zx.cpu.pc;
    CHECK(zx_snap_check(z1, n) == 0 && zx_snap_check(z1, n - 100u) != 0 && zx_snap_check(z1, 20u) != 0);
    CHECK(zx.cpu.pc == pc);
    printf("a cut-short .z80: refused by its check, the machine untouched\n");
    {   /* TAPE: PLAY by hand runs the whole tape once and stops at its end */
        uint32_t f;
        zxl_reset(rom);
        frames(50);
        CHECK(zx_tape_insert(t, n_tap) == 0);
        zx_tape_play(1);
        for (f = 0; f < 2000u && zx.tape_play; f += 50u)
            frames(50);
        printf("TAPE: PLAY by hand: the whole tape, then %s after ~%u s\n",
               !zx.tape_play && zx_tape.pos == 0u ? "stopped at its start again" : "STILL PLAYING", f / 50u);
        CHECK(!zx.tape_play && zx_tape.pos == 0u && f > 600u && f < 2000u);
    }
    {   /* a tape whose blocks make no signal (a pure data block of 0 bytes, no pause): it stops, nothing hangs */
        static const uint8_t empty[21] = {'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1A, 1, 20,
                                          0x14, 0x57, 0x03, 0xAE, 0x06, 8, 0, 0, 0, 0, 0};
        CHECK(zx_tape_insert(empty, sizeof empty) == 0);
        zx_tape_play(1);
        frames(5);
        printf("a tape of one empty block, played: %s\n", zx.tape_play ? "STILL PLAYING" : "stopped");
        CHECK(!zx.tape_play);
    }
    zx_tape_insert(t, 0);
}

/* REAL: the own demo (a .tap, or the .tzx of five kinds of block) loaded through the ROM's own loader from the tape's
 * signal (TAPE: REAL, the trap off): AUTO PLAY starts it when the loader polls; the demo runs */
/* a custom loader's tape (tools/zxfm_demo.py --turbo): INSTANT for the ROM's loads, then the small loader of its own
 * polls the port: AUTO PLAY plays the turbo block's signal */
static void demo_turbo(const char *path, uint32_t fast)
{
    static uint8_t t[8192];
    uint32_t n, f;
    FILE *fi = fopen(path, "rb");
    if (!fi) { printf("turbo %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    zxl_reset(rom);
    frames(150);
    fast_n = fast;
    CHECK(zx_tape_insert(t, n) == 0);
    type_and_wait("LOAD \"\"\n", 0);
    for (f = 0; f < 1500u && !screen_has("Z X / F M"); f += 10u)
        frames(10);
    printf("a custom loader's turbo block%s: %u of %u blocks (%u INSTANT), the demo %s after %.1f s\n",
           fast ? " (FAST)" : "", zx_tape.block, zx_tape.blocks, zx_tape.loaded,
           screen_has("Z X / F M") ? "running" : "NOT RUNNING", f / 50.0);
    CHECK(screen_has("Z X / F M") && zx_tape.loaded == 4u);
    if (!fast)
        shot("demo-turbo.png");
    fast_n = 0;
    zx_tape_insert(t, 0);
}

/* general loop skipping (zxtape.h zx_gs_*): the turbo tape's own loader (not the ROM's loop), its edge loop learned
 * and run ahead in C, and not: the same moment the demo starts, the same pc, RAM and registers but MEMPTR / Q */
static void turbo_gskip(const char *path)
{
    static uint8_t t[8192];
    uint32_t n, f[2], pc[2], sum[2], bc[2], de[2], hl[2], af[2], gs = 0, i;
    FILE *fi = fopen(path, "rb");
    if (!fi) { printf("general loop skipping %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    for (i = 0; i < 2u; i++) {
        zxt_nogs = (uint8_t)i;
        zxt_gskipped = 0;
        zxl_reset(rom);
        frames(150);
        zx_tape_insert(t, n);
        type_and_wait("LOAD \"\"\n", 0);
        for (f[i] = 0; f[i] < 3000u && !screen_has("Z X / F M"); f[i]++)
            frames(1);
        pc[i] = zx.cpu.pc;
        sum[i] = ram_sum();
        bc[i] = zx.cpu.bc.w; de[i] = zx.cpu.de.w; hl[i] = zx.cpu.hl.w; af[i] = zx.cpu.af.w;
        if (!i)
            gs = zxt_gskipped;
    }
    zxt_nogs = 0;
    printf("general loop skipping, the turbo tape's own loader: %u passes in C; the demo at frame %u / %u (without), pc "
           "%04x / %04x, RAM %s, registers %s\n", gs, f[0], f[1], pc[0], pc[1], sum[0] == sum[1] ? "the same" : "DIFFERS",
           bc[0] == bc[1] && de[0] == de[1] && hl[0] == hl[1] && af[0] == af[1] ? "the same" : "DIFFER");
    CHECK(gs > 1000u && f[0] == f[1] && pc[0] == pc[1] && sum[0] == sum[1] && bc[0] == bc[1] && de[0] == de[1] &&
          hl[0] == hl[1] && af[0] == af[1]);
    zx_tape_insert(t, 0);
}

/* general loop skipping on the corpus's .tzx tapes (ZXFM_CORPUS, every folder; the 48K's: none named 128K): each loaded
 * 9,000 frames with it and without, the same pc, registers, RAM and place on the tape. On the reference ROM: most
 * protected loaders read its bytes */
static void corpus_gskip_tape(const char *path)
{
    static uint8_t t[400000];
    uint32_t n, pc[2], sum[2], at[2], rg[2], gs = 0, i, f;
    const char *nm = strrchr(path, '/');
    FILE *fi = fopen(path, "rb");
    if (!fi)
        return;
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    for (i = 0; i < 2u; i++) {
        zxt_nogs = (uint8_t)i;
        zxt_gskipped = 0;
        zxl_reset(rom);
        frames(150);
        zx_tape_insert(t, n);
        type_and_wait("LOAD \"\"\n", 0);
        for (f = 0; f < 9000u; f += 100u)
            frames(100);
        pc[i] = zx.cpu.pc;
        sum[i] = ram_sum();
        at[i] = zx_tape.block << 20 ^ zx_tape.pos;
        rg[i] = (uint32_t)zx.cpu.bc.w * 31u ^ (uint32_t)zx.cpu.de.w * 131u ^ (uint32_t)zx.cpu.hl.w * 1031u ^ zx.cpu.af.w ^
                (uint32_t)zx.cpu.ix.w << 16 ^ (uint32_t)zx.cpu.iy.w << 8 ^ (uint32_t)zx.cpu.sp.w << 12;
        if (!i)
            gs = zxt_gskipped;
        zx_tape_insert(t, 0);
    }
    zxt_nogs = 0;
    printf("general loop skipping, %-50.50s %8u passes in C, %s\n", nm ? nm + 1 : path, gs,
           pc[0] == pc[1] && sum[0] == sum[1] && at[0] == at[1] && rg[0] == rg[1] ? "the same" : "DIFFERS");
    CHECK(pc[0] == pc[1] && sum[0] == sum[1] && at[0] == at[1] && rg[0] == rg[1]);
}
static int corpus_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void corpus_gskip(const char *dir, int depth)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char *names[256];
    int nn = 0, i;
    if (!d || depth > 6)
        return;
    while ((e = readdir(d)) != NULL && nn < 256) {
        size_t l = strlen(e->d_name);
        char p[2048];
        DIR *sub;
        if (e->d_name[0] == '.')
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        sub = opendir(p);
        if (sub || (l > 4u && (!strcmp(e->d_name + l - 4, ".tzx") || !strcmp(e->d_name + l - 4, ".TZX")) &&
                    !strstr(e->d_name, "128"))) {
            if (sub)
                closedir(sub);
            names[nn] = malloc(strlen(p) + 2u);
            if (!names[nn])
                break;
            names[nn][0] = sub ? 'd' : 'f';
            strcpy(names[nn] + 1, p);
            nn++;
        }
    }
    closedir(d);
    qsort(names, (size_t)nn, sizeof names[0], corpus_cmp);   /* (one order on every file system: the outputs compared) */
    for (i = 0; i < nn; i++) {
        if (names[i][0] == 'd')
            corpus_gskip(names[i] + 1, depth + 1);
        else
            corpus_gskip_tape(names[i] + 1);
        free(names[i]);
    }
}

/* edge skipping (zxtape.h): the demo through the ROM's loader from its signal, the loop run in C and not: the same
 * moment the demo starts, the same registers and RAM */
static void real_skip(const char *path)
{
    static uint8_t t[8192];
    uint32_t n, f[2], pc[2], sum[2], sk = 0, i;
    FILE *fi = fopen(path, "rb");
    if (!fi) { printf("edge skipping %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    for (i = 0; i < 2u; i++) {
        zxt_noskip = (uint8_t)i;
        zxt_skipped = 0;
        zxl_reset(rom);
        frames(150);
        zx.tape_real = 1;
        zx_tape_insert(t, n);
        type_and_wait("LOAD \"\"\n", 0);
        for (f[i] = 0; f[i] < 2000u && !screen_has("Z X / F M"); f[i]++)
            frames(1);
        pc[i] = zx.cpu.pc;
        sum[i] = ram_sum();
        if (!i)
            sk = zxt_skipped;
    }
    zxt_noskip = 0;
    printf("edge skipping, the ROM's loader from the signal: %u passes in C; the demo at frame %u / %u (without), pc %04x / "
           "%04x, RAM %s\n", sk, f[0], f[1], pc[0], pc[1], sum[0] == sum[1] ? "the same" : "DIFFERS");
    CHECK(sk > 10000u && f[0] == f[1] && pc[0] == pc[1] && sum[0] == sum[1]);
    zx.tape_real = 0;
    zx_tape_insert(t, 0);
}

/* REAL+SOUND (zx.tape_heard): the tape's signal heard (its pilot's tone in the sound), playing on as a cassette does
 * (not waiting for the program between blocks: the load ends sooner than plain REAL's), the demo loaded */
static void real_heard(const char *path)
{
    static uint8_t t[8192];
    uint32_t n, f[2], i, j, cross = 0;
    double rms[2];
    FILE *fi = fopen(path, "rb");
    if (!fi) { printf("REAL+SOUND %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    for (i = 0; i < 2u; i++) {
        double s = 0;
        zxl_reset(rom);
        frames(150);
        zx.tape_real = 1;
        zx.tape_heard = (uint8_t)!i;
        zx_tape_insert(t, n);
        type_and_wait("LOAD \"\"\n", 0);
        wav_n = 0;
        frames(100);                    /* (2 s: the header's pilot, the header) */
        for (j = 0; j < wav_n; j++)
            s += (double)wav[j] * wav[j];
        rms[i] = sqrt(s / (wav_n ? wav_n : 1u));
        if (!i)
            for (j = 1; j < 44100u && j < wav_n; j++)
                cross += (wav[j - 1] < 0) != (wav[j] < 0);
        for (f[i] = 100; f[i] < 2000u && !screen_has("Z X / F M"); f[i]++)
            frames(1);
    }
    zx.tape_heard = 0;
    zx.tape_snd = 0;
    printf("REAL+SOUND: the tape heard (rms %.0f; %u crossings in its first second: %u Hz, the pilot's 807), not heard (rms %.0f); "
           "the demo at frame %u / %u\n", rms[0], cross, cross / 2u, rms[1], f[0], f[1]);
    CHECK(rms[0] > 1000.0 && rms[1] < 200.0 && cross / 2u > 700u && cross / 2u < 900u && f[0] < 2000u && f[1] < 2000u);
    zx.tape_real = 0;
    zx_tape_insert(t, 0);
}

static void demo_real(const char *path, uint32_t fast)
{
    static uint8_t t[8192];
    uint32_t n, f;
    FILE *fi = fopen(path, "rb");
    if (!fi) { printf("REAL %s: not there\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, fi);
    fclose(fi);
    zxl_reset(rom);
    frames(150);
    zx.tape_real = 1;
    fast_n = fast;
    CHECK(zx_tape_insert(t, n) == 0);
    type_and_wait("LOAD \"\"\n", 0);
    for (f = 0; f < 2000u && !screen_has("Z X / F M"); f += 10u)
        frames(10);
    printf("REAL%s, %s: %u of %u blocks played, the demo %s after %.1f s%s\n", fast ? " and FAST" : "",
           strstr(path, "-g19") ? ".tzx (19: generalized data)" : strstr(path, ".tzx") ? ".tzx (10, 11, 12, 13, 14, 30)" : ".tap", zx_tape.block, zx_tape.blocks,
           screen_has("Z X / F M") ? "running" : "NOT RUNNING", f / 50.0, zx.tape_play ? ", the tape still playing" : "");
    CHECK(!fast || f < 400u);           /* (FAST at 5x: the 22 s load in under 8) */
    fast_n = 0;
    CHECK(screen_has("Z X / F M") && zx_tape.loaded == 0);
    if (strstr(path, ".tzx"))
        shot("demo-real-tzx.png");
    frames(60);                         /* (the demo reads its keys once a frame: not a loader's reads) */
    printf("  the demo running a second: the tape %s\n", zx.tape_play ? "STILL PLAYING" : "stopped where it was");
    CHECK(!zx.tape_play);
    zx.tape_real = 0;
    zx_tape_insert(t, 0);
}

/* --render FRAME.raw OUT.png: a frame the FM-1 sent (6,960 bytes: the picture, the border's 24 + 24 lines) drawn as
 * the FM-1 draws it */
static int render(const char *raw, const char *png_path)
{
    static zx_frame_t f;
    uint8_t b[6960];
    uint32_t y;
    FILE *fi = fopen(raw, "rb");
    if (!fi || fread(b, 1, sizeof b, fi) != sizeof b) { fprintf(stderr, "render: %s is not a frame\n", raw); return 3; }
    fclose(fi);
    memcpy(f.scr, b, 6912); memcpy(f.top, b + 6912, 24); memcpy(f.bottom, b + 6936, 24);
    for (y = 0; y < 240u; y++)
        zx_screen_row(&f, y, 0, img + y * 240u);
    png(png_path, img, 240, 240);
    return fails != 0;
}

int main(int argc, char **argv)
{
    FILE *fr;
    char line[40];
    int a;
    uint8_t flags;
    if (argc == 4 && !strcmp(argv[1], "--render"))
        return render(argv[2], argv[3]);
    if (argc < 3 || !(fr = fopen(argv[1], "rb")) || fread(rom, 1, sizeof rom, fr) != sizeof rom) {
        fprintf(stderr, "usage: live_host ROM48 OUT_DIR [TAPE.tap ...]\n");
        return 3;
    }
    fclose(fr);
    out_dir = argv[2];
    z80_tables();

    zxl_reset(rom);
    frames(200);
    row_text(23, line);
    printf("48K, live: after 200 frames (%u halves): |%s|\n", halves_run, line);
    CHECK(strstr(line, "1982 Sinclair Research Ltd") != NULL);
    flags = zx_peek(0x5C3B);
    printf("  the editor: FLAGS %02x MODE %02x FLAGS2 %02x, the mode read %c\n", flags, zx_peek(0x5C41), zx_peek(0x5C6A),
           (char)zxt_mode());
    CHECK(zxt_mode() == 'K');
    shot("live-boot.png");

    CHECK(rms(wav_n - 44145u, wav_n) < 50);    /* (the editor waiting: silence) */
    printf("  the sound of the editor waiting: rms %d\n", rms(wav_n - 44145u, wav_n));
    wav_n = 0;
    {
        uint32_t t0;
        static const char *const prog = "10 BORDER 1: PRINT \"HELLO ZX/FM\": BEEP .5,12\nRUN\n";
        zxt_start(prog, (uint32_t)strlen(prog));   /* (one TYPE, as the FM-1 gets it) */
        while (zxt.active && !(zxt.pos >= zxt.n - 4u))
            frames(1);
        t0 = wav_n;
        type_and_wait("", 60);
        screen_print();
        CHECK(screen_has("HELLO ZX/FM"));
        CHECK(screen_has("0 OK, 10:3"));
        {
            int32_t f = zxl_take();
            CHECK(f >= 0 && zxl.fr[f].top[0] == 1 && zxl.fr[f].bottom[23] == 1);   /* (BORDER 1: blue) */
            zxl_done();
        }
        printf("TYPE + RUN: \"HELLO ZX/FM\" %s; the sound while it ran (the BEEP): rms %d\n",
               screen_has("HELLO ZX/FM") ? "on the picture" : "MISSING", rms(t0, wav_n));
        CHECK(rms(t0, wav_n) > 1000);
    }
    shot("live-type.png");
    wav_save("live-type.wav");
    zx.kempston = 0x11;                 /* (right and fire) */
    CHECK((zx_in_xip(0, 0x001Fu) & 0xFFu) == 0x11u && (zx_in_xip(0, 0xFEFEu) & 0x40u) != 0);
    printf("Kempston: port 31 reads %02x, the ULA's port as before\n", zx_in_xip(0, 0x001Fu) & 0xFFu);
    zx.kempston = 0;

    snapshots();
    {   /* the 16K: the 48K's ROM, nothing above 0x8000 (reads 0xFF, writes lost): the ROM's RAMTOP 7FFF; a .z80 of it
           says so (byte 37 bit 7) and loads back as a 16K */
        static uint8_t h[87], f[60000];
        uint32_t len;
        int ok;
        zxl_reset_model(ZXK_16K, rom, 0);
        frames(150);
        zx.wr[2][0] = 0x12;              /* (a write lost) */
        ok = zx_peek(23733) == 0x7F && zx.rd[2][0] == 0xFF && zx.rd[3][100] == 0xFF && zx.model == ZX_48K;
        len = zx_snap_z80_head(h);
        zx_snap_z80_read(h, 0, f, len);
        zxl_reset(rom);
        ok = ok && (f[37] & 0x80u) && zx_snap_model(f, len) == ZXK_16K && zx_snap_load(f, len) == 0 && zx.kind == ZXK_16K &&
             zx.rd[2][0] == 0xFF;
        printf("the 16K: RAMTOP %02X%02X, 0x8000 reads %02X; its .z80 (%u B) back as a 16K: %s\n", zx_peek(23733),
               zx_peek(23732), zx.rd[2][0], len, ok ? "yes" : "NO");
        CHECK(ok);
        zxl_reset(rom);
        frames(150);
    }
    for (a = 3; a < argc; a++) {
        if (strstr(argv[a], "zxfm-demo-turbo")) {
            demo_turbo(argv[a], 0);
            demo_turbo(argv[a], 4);
            turbo_gskip(argv[a]);
        } else if (strstr(argv[a], "zxfm-demo")) {
            if (!strstr(argv[a], ".tzx") || strstr(argv[a], "-g19")) {   /* (19: INSTANT takes its bytes as they stand) */
                demo(argv[a], ZX_48K);
                if (!strstr(argv[a], ".tzx"))
                    tape_guards(argv[a]);
            }
            demo_real(argv[a], 0);
            if (strstr(argv[a], ".tzx"))
                demo_real(argv[a], 4);
            else {
                real_skip(argv[a]);
                real_heard(argv[a]);
            }
        } else
            tape(argv[a]);
    }
    if (getenv("ZXFM_CORPUS"))
        corpus_gskip(getenv("ZXFM_CORPUS"), 0);
    {   /* the 128K, when its ROMs lie beside the 48K's */
        char p0[1024], p1[1024];
        const char *slash = strrchr(argv[1], '/');
        int dl = slash ? (int)(slash - argv[1]) : 0;
        FILE *f0, *f1;
        snprintf(p0, sizeof p0, "%.*s%s128-0.rom", dl, argv[1], slash ? "/" : "");
        snprintf(p1, sizeof p1, "%.*s%s128-1.rom", dl, argv[1], slash ? "/" : "");
        f0 = fopen(p0, "rb"); f1 = fopen(p1, "rb");
        if (f0 && f1 && fread(rom0, 1, 16384, f0) == 16384 && fread(rom1, 1, 16384, f1) == 16384) {
            have128 = 1;
            test128();
            floating_bus();
            turbosound();
            ym_envelope();
            acb_stereo();
            type_long();
            type_after_run();
            {   /* the Pentagon 128: its frame, no contention, the 128K's ROMs */
                zxl_reset_model(ZXK_PENT, rom0, rom1);
                frames(150);
                printf("Pentagon: %u T-states a frame, contention at 14,400 %u, the 128 menu %s\n", (unsigned)zx.frame_t,
                       zx_delay(14400), screen_has("Tape Loader") ? "up" : "NOT UP");
                CHECK(zx.frame_t == 71680 && zx_delay(14400) == 0 && !zx.cont[1] && screen_has("Tape Loader"));
            }
            {   /* the +2, when its ROMs lie beside the 48K's too */
                char q0[1024], q1[1024];
                FILE *g0, *g1;
                snprintf(q0, sizeof q0, "%.*s%splus2-0.rom", dl, argv[1], slash ? "/" : "");
                snprintf(q1, sizeof q1, "%.*s%splus2-1.rom", dl, argv[1], slash ? "/" : "");
                g0 = fopen(q0, "rb"); g1 = fopen(q1, "rb");
                if (g0 && g1 && fread(rom2_0, 1, 16384, g0) == 16384 && fread(rom2_1, 1, 16384, g1) == 16384) {
                    have_plus2 = 1;
                    zxl_reset_model(ZXK_PLUS2, rom2_0, rom2_1);
                    frames(150);
                    printf("+2: the menu %s, the copyright: %s\n", screen_has("Tape Loader") ? "up" : "NOT UP",
                           screen_has("Amstrad") ? "Amstrad's" : "not Amstrad's");
                    CHECK(screen_has("Tape Loader") && zx.kind == ZXK_PLUS2);
                } else
                    printf("+2: skipped (no plus2-0.rom, plus2-1.rom beside the 48K's)\n");
                if (g0) fclose(g0);
                if (g1) fclose(g1);
            }
            {   /* the +3 (no disk), when its four ROMs lie beside: its menu, 1FFD's maps */
                unsigned k;
                int ok = 1;
                for (k = 0; k < 4u && ok; k++) {
                    char q[1024];
                    FILE *g;
                    snprintf(q, sizeof q, "%.*s%splus3-%u.rom", dl, argv[1], slash ? "/" : "", k);
                    g = fopen(q, "rb");
                    ok = g && fread(rom3[k], 1, 16384, g) == 16384;
                    if (g)
                        fclose(g);
                }
                if (ok) {
                    const uint8_t *r[4];
                    r[0] = rom3[0]; r[1] = rom3[1]; r[2] = rom3[2]; r[3] = rom3[3];
                    have_plus3 = 1;
                    zxl_reset_roms(ZXK_PLUS3, r);
                    frames(200);
                    printf("+3: the menu %s (%s), 48 BASIC's ROM 3 the trap's: %s\n", screen_has("Loader") ? "up" : "NOT UP",
                           screen_has("+3 BASIC") ? "+3 BASIC" : "no +3 BASIC", zx.rom48 == zx_mem[ZX_ROM3] ? "yes" : "NO");
                    CHECK(screen_has("Loader") && zx.kind == ZXK_PLUS3 && zx.rom48 == zx_mem[ZX_ROM3]);
                    zx_mem[ZX_PI[4]][0] = 0xA5;
                    zx_mem[ZX_PI[7]][0] = 0x5A;
                    zx.p7ffd = 0;
                    zx_page3(1u | 3u << 1);     /* (all RAM, map 3: 4 7 6 3) */
                    printf("+3, 1FFD all RAM 4 7 6 3: 0x0000 %02x (page 4's), 0x4000 %02x (page 7's), contended %u%u%u%u\n",
                           zx.rd[0][0], zx.rd[1][0], zx.cont[0], zx.cont[1], zx.cont[2], zx.cont[3]);
                    CHECK(zx.rd[0][0] == 0xA5 && zx.rd[1][0] == 0x5A && zx.wr[0] == zx.rd[0] && zx.cont[0] && zx.cont[1] &&
                          zx.cont[2] && !zx.cont[3]);
                    zx_page3(1u << 2);           /* (ROM 2: +3DOS) */
                    CHECK(zx.rd[0] == zx_mem[ZX_ROM2] && !zx.cont[0]);
                } else
                    printf("+3: skipped (no plus3-0..3.rom beside the 48K's)\n");
            }
            if (have_plus3)
                plus3_disk();
            for (a = 3; a < argc; a++) {
                if (strstr(argv[a], "zxfm-demo") && !strstr(argv[a], ".tzx")) {
                    demo(argv[a], ZXK_128K);
                    demo(argv[a], ZXK_PENT);
                    if (have_plus2)
                        demo(argv[a], ZXK_PLUS2);
                    if (have_plus3)
                        demo(argv[a], ZXK_PLUS3);
                }
                if (strstr(argv[a], "LAST") || strstr(argv[a], "last")) {
                    tape128(argv[a]);
                    last_ff(argv[a]);
                    if (have_plus3)
                        plus3_48(argv[a]);
                    if (have_plus3)
                        tape128k(argv[a], ZXK_PLUS3);
                }
            }
        } else
            printf("128K: skipped (no 128-0.rom, 128-1.rom beside the 48K's)\n");
        if (f0) fclose(f0);
        if (f1) fclose(f1);
    }
    amx_mouse();                         /* (last: it starts the machine again) */
    printf(fails ? "zx live (host): %d FAILED\n" : "zx live (host): ok\n", fails);
    return fails != 0;
}
