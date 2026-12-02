/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* bench_host.c: the 48K machine on the PC, as the FM-1's debug build runs it: the contention's table checked against
 * plain division at every T-state; the ROM started until its copyright line shows (read back from the picture's
 * memory against the ROM's own glyphs); each bench program run, its instructions a frame counted, the counting
 * instance's state equal to the plain one's; the picture written as a PNG in FIT, and a text screen in the ZX font.
 *   bench_host ROM48 OUT_DIR */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zx/zx48.h"
#include "zx/zxscreen.h"
#include "zx/zxbench.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#include "png.h"

/* the text of the picture's character row r, read against the font (0x7F, the ROM's copyright sign, as @) */
static void row_text(const uint8_t *font, uint32_t r, char *out)
{
    const uint8_t *scr = zx_mem[1];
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

static uint32_t ram_sum(void)
{
    uint32_t s = 2166136261u, p, i;
    for (p = 1; p < 4; p++) for (i = 0; i < 16384; i++) s = (s ^ zx_mem[p][i]) * 16777619u;
    return s;
}

static uint16_t img[240 * 240];

static void fit_image(const uint8_t *font, const char *title)
{
    uint32_t y, x;
    for (y = 0; y < 240; y++) for (x = 0; x < 240; x++) img[y * 240 + x] = zx_pal[zx.border];
    for (y = 0; y < 192; y++) zx_fit_row(zx_mem[1], y, 0, 0, img + (24 + y) * 240);
    for (y = 0; y < 16; y++) zx_text_row(font, title, y, 2, zx_pal[15], zx_pal[1], 0, img + (4 + y) * 240);
}

int main(int argc, char **argv)
{
    static uint8_t rom[16384];
    const uint8_t *font = rom + 0x3D00;
    char line[40], path[1024];
    uint32_t f, w, seen = 0;
    int32_t t;
    FILE *fr;
    if (argc != 3 || !(fr = fopen(argv[1], "rb")) || fread(rom, 1, sizeof rom, fr) != sizeof rom) {
        fprintf(stderr, "usage: bench_host ROM48 OUT_DIR\n");
        return 3;
    }
    fclose(fr);
    z80_tables();
    zx_timing(ZX_48K);                  /* (the 48K's timing before the table is checked) */

    for (t = -300; t < 80000; t++) {    /* the contention table against plain arithmetic */
        uint32_t want = 0;
        if (t >= 14335 && t < 14335 + 192 * 224) {
            uint32_t d = (uint32_t)t - 14335, x = d % 224;
            want = x < 128 ? zx_pat[x & 7] : 0;
        }
        if (zx_delay(t) != want) { printf("FAILED zx_delay(%d) = %u, want %u\n", t, zx_delay(t), want); fails++; break; }
    }

    zx_reset(rom);
    for (f = 0; f < ZX_BOOT_FRAMES; f++) {
        zx_frame(zx_exec);
        row_text(font, 23, line);
        if (!seen && strstr(line, "1982 Sinclair Research Ltd")) seen = f + 1;
    }
    row_text(font, 23, line);
    printf("48K ROM: its copyright line at frame %u: \"%s\"\n", seen, line);
    CHECK(seen && seen < ZX_BOOT_FRAMES);
    fit_image(font, "ZX/FM DEBUG: 48K");
    snprintf(path, sizeof path, "%s/boot-fit.png", argv[2]);
    png(path, img, 240, 240);
    {   /* the ROM's editor waiting: instructions a frame */
        uint32_t i0 = zx.insns;
        for (f = 0; f < 50; f++) zx_frame(zx_exec_cnt);
        printf("  the editor waiting: %u instructions a frame\n", (zx.insns - i0) / 50);
    }
    for (w = 0; w < ZX_NWORKS; w++) {
        uint32_t sum_a, sum_b, pc_a, i0;
        z80_t ca;
        zx_reset(rom);
        for (f = 0; f < ZX_BOOT_FRAMES; f++) zx_frame(zx_exec);
        zx_work_start(&ZX_WORKS[w]);
        for (f = 0; f < 250; f++) zx_frame(zx_exec);
        sum_a = ram_sum(); pc_a = zx.cpu.pc; ca = zx.cpu;
        zx_reset(rom);
        for (f = 0; f < ZX_BOOT_FRAMES; f++) zx_frame(zx_exec);
        zx_work_start(&ZX_WORKS[w]);
        i0 = zx.insns;
        for (f = 0; f < 250; f++) zx_frame(zx_exec_cnt);
        sum_b = ram_sum();
        printf("%-14s %6u instructions a frame; pc %04x; the counting instance %s\n", ZX_WORKS[w].name,
               (zx.insns - i0) / 250, pc_a, sum_a == sum_b && pc_a == zx.cpu.pc && ca.t == zx.cpu.t &&
               ca.af.w == zx.cpu.af.w && ca.hl.w == zx.cpu.hl.w ? "the same" : "DIFFERS");
        CHECK(sum_a == sum_b && pc_a == zx.cpu.pc && ca.t == zx.cpu.t);
        CHECK((pc_a >= ZX_WORKS[w].at && pc_a < ZX_WORKS[w].at + 0x40u) || pc_a < 0x4000u);
        if (w == 1) {
            fit_image(font, "SCREEN WRITES");
            snprintf(path, sizeof path, "%s/screen-writes.png", argv[2]);
            png(path, img, 240, 240);
        }
    }
    {   /* the other two instances: the flash one is the same code, the flat one just has to run */
        uint32_t s1, s2;
        zx_reset(rom);
        for (f = 0; f < 120; f++) zx_frame(zx_exec);
        s1 = ram_sum();
        zx_reset(rom);
        for (f = 0; f < 120; f++) zx_frame(zx_exec_xip);
        s2 = ram_sum();
        CHECK(s1 == s2);
        zx_reset(rom);
        for (f = 0; f < 120; f++) zx_frame(zx_exec_flat);
        printf("the flash instance: %s; the flat one ran %u frames\n", s1 == s2 ? "the same" : "DIFFERS", zx.frames);
    }
    {   /* a text screen in the ZX font, 8 x 16 and 8 x 8 */
        static const char *const L[] = {"ZX/FM DEBUG FM-1_9089", "TEST: Z80 BENCH", "  1. ROM START   2. ROM IDLE",
            "  3. CPU MIX     4. SCREEN", "  5. HALT LOOP   6. LCD", "abcdefghijklmnopqrstuvwxyz",
            "0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_\x60{|}~"};
        uint32_t y, l;
        for (y = 0; y < 240 * 240; y++) img[y] = zx_pal[0];
        for (l = 0; l < 7; l++)
            for (y = 0; y < 16; y++)
                zx_text_row(font, L[l], y, 2, l ? zx_pal[7] : zx_pal[15], zx_pal[l ? 0 : 1], 0, img + (8 + l * 20 + y) * 240);
        for (l = 0; l < 7; l++)
            for (y = 0; y < 8; y++) zx_text_row(font, L[l], y, 1, zx_pal[13], zx_pal[0], 0, img + (160 + l * 10 + y) * 240);
        snprintf(path, sizeof path, "%s/text.png", argv[2]);
        png(path, img, 240, 240);
    }
    printf(fails ? "zx bench (host): %d FAILED\n" : "zx bench (host): ok\n", fails);
    return fails != 0;
}
