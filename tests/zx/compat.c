/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* compat.c: the measure of ZX/FM's own ROM (specs/rom.md, the measure): each program given run the same way on the
 * reference ROMs and on ZX/FM's, side by side, and a table of what came of it: a tape LOAD "" typed (the 48K; the 128K
 * models too with --128), 25 s with a key at 10 s; a snapshot loaded, 10 s. For each: the blocks loaded, how it ended
 * (running, or back in BASIC with a report: its line read with that ROM's characters), and how much of the screen's
 * memory came out the same.
 *   compat ROMDIR [--128] [--png DIR] FILE... | @LIST   (ROMDIR: 48.rom, 128-0.rom, 128-1.rom; LIST: a file a line) */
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
#include "zx/zxos.h"
#include "zx/zxsnap.h"
#define ZXL_FAST(k) 0
#include "zx/zxlive.h"
#include "zxfm_font.h"
static int fails;
#include "png.h"
static const char *png_dir;               /* --png DIR: each run's last picture */

static uint8_t own[16384], ref48[16384], ref0[16384], ref1[16384];
static uint8_t scr[2][6912];

static void frames(uint32_t f)
{
    int16_t b[ZXB_N];
    uint32_t n = (uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u;
    while (n--) zxl_half(b);
}
static void row_text(uint32_t r, const uint8_t *font, char *out)
{
    const uint8_t *s = zx.rd[1];
    uint32_t c, ch, k;
    for (c = 0; c < 32; c++) {
        out[c] = '.';
        for (ch = 32; ch < 128; ch++) {
            for (k = 0; k < 8; k++) {
                uint32_t y = r * 8 + k, a = ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2) | c;
                if (s[a] != font[(ch - 32) * 8 + k]) break;
            }
            if (k == 8) { out[c] = (char)ch; break; }
        }
    }
    out[32] = 0;
    for (c = 32; c > 0 && (out[c - 1] == ' ' || out[c - 1] == '.'); c--) out[c - 1] = 0;
}
static int report_line(const char *l)   /* "C Nonsense in BASIC, 19:1" */
{
    const char *comma = strrchr(l, ',');
    return ((l[0] >= '0' && l[0] <= '9') || (l[0] >= 'A' && l[0] <= 'R')) && l[1] == ' ' && comma && strchr(comma, ':');
}
static void one(const char *path, int with128);
static void type_wait(const char *s)
{
    zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active) frames(1);
}
/* one run: m the machine, ours 0 the reference ROMs, 1 ZX/FM's; the outcome into out */
static void run(const char *path, const uint8_t *d, uint32_t n, uint32_t m, int ours, int snap, int idx, char *out)
{
    char line[40];
    const uint8_t *font = ours ? own + 0x3D00 : ref48 + 0x3D00;
    uint32_t r;
    if (m == ZXK_48K) zxl_reset_model(m, ours ? own : ref48, 0);
    else zxl_reset_model(m, ours ? own : ref0, ours ? own : ref1);
    frames(100);
    char seen[40] = "", blocks[16] = "";
    zxos.unknown = 0;
    zxos.unknown_n = 0;
    if (snap) {
        if (zx_snap_load(d, n)) { strcpy(out, "not loaded"); memset(scr[idx], 0, 6912); return; }
        zxl_retime();
        frames(500);
    } else {
        if (zx_tape_insert(d, n)) { strcpy(out, "no tape"); memset(scr[idx], 0, 6912); return; }
        if (m == ZXK_48K) type_wait("LOAD \"\"\n");
        else type_wait("\n");           /* (the 128's menu, either ROM's: Tape Loader) */
        frames(500);
        row_text(23, font, line);       /* (a report before the key, which clears it) */
        if (!report_line(line)) row_text(22, font, line);
        if (report_line(line)) strcpy(seen, line);
        type_wait("x");
        frames(750);
    }
    for (r = 0; r < 6912u; r++) scr[idx][r] = zx.rd[1][r];
    if (png_dir) {
        static uint16_t img[240 * 240];
        char pp[1100];
        const char *b0 = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
        int32_t fi = zxl_take();
        uint32_t y;
        const zx_frame_t *fr = &zxl.fr[fi < 0 ? 0 : fi];
        for (y = 0; y < 240u; y++)
            zx_screen_row(fr, y, 0, img + y * 240u);
        zxl_done();
        snprintf(pp, sizeof pp, "%s/%s-%s-%s.png", png_dir, b0, m == ZXK_48K ? "48k" : "128k", ours ? "zxfm" : "ref");
        png(pp, img, 240, 240);
    }
    row_text(23, font, line);
    if (!report_line(line)) row_text(22, font, line);
    if (report_line(line)) strcpy(seen, line);
    if (!snap) snprintf(blocks, sizeof blocks, "%u/%u ", zx_tape.loaded > zx_tape.blocks ? zx_tape.blocks : zx_tape.loaded,
                        zx_tape.blocks);
    if (*seen)
        snprintf(out, 64, "%s%.30s", blocks, seen);
    else
        snprintf(out, 64, "%srunning, pc %04X in %s", blocks, zx.cpu.pc, zx.cpu.pc < 0x4000u ? "the ROM" : "RAM");
    if (ours && zxos.unknown_n)
        snprintf(out + strlen(out), 24, " [?%04X x%u]", zxos.unknown, zxos.unknown_n);
}


/* BASIC's pace: programs typed and run on both ROMs, the frames from BORDER 1 to BORDER 2 */
static void pace(void)
{
    static const char *const P[] = {
        "10 BORDER 1: FOR i=1 TO 1000: NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 300: LET a=i*2+1: NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 100: PRINT AT 0,0;\"ABCDEFGHIJKLMNOPQRSTUVWXYZ\": NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 200: PRINT AT 0,0;i: NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 300: GO SUB 100: NEXT i: BORDER 2: STOP\n100 RETURN\n",
        "10 BORDER 1: FOR i=1 TO 100: LET a=SIN i: NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 100: PLOT i,i: DRAW 50,0: NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 300: IF i=0 THEN PRINT i\n20 NEXT i: BORDER 2\n",
        "10 BORDER 1: LET a$=\"\": FOR i=1 TO 200: LET a$=a$+\"x\": NEXT i: BORDER 2\n",
        "10 BORDER 1: FOR i=1 TO 100: LET a=SQR i: LET b=a*a/3.5: NEXT i: BORDER 2\n",
        "10 BORDER 1: CLS: FOR i=1 TO 20: PRINT \"LINE \";i;\" OF THE TEXT\": NEXT i: BORDER 2\n"};
    uint32_t i, which;
    printf("\nBASIC's pace (frames from BORDER 1 to BORDER 2: the reference ROM's, ZX/FM's)\n");
    for (i = 0; i < sizeof P / sizeof P[0]; i++) {
        uint32_t fr[2];
        for (which = 0; which < 2u; which++) {
            uint32_t k, start = 0, seen = 0;
            zxl_reset_model(ZXK_48K, which ? own : ref48, 0);
            frames(100);
            type_wait(P[i]);
            zxt_start("RUN\n", 4);
            for (k = 0; k < 40000u; k++) {
                frames(1);
                if (!seen && zx.border == 1u) { seen = 1; start = k; }
                if (seen && zx.border == 2u) break;
            }
            fr[which] = k - start;
        }
        printf("%5u %5u  %4.2f  %.*s\n", fr[0], fr[1], fr[1] ? (double)fr[0] / fr[1] : 0.0,
               (int)(strchr(P[i], '\n') - P[i]), P[i]);
    }
}
static uint8_t d[200000];
static void one(const char *path, int with128)
{
    char a[64], b[64];
    const char *base, *dot;
    uint32_t n, k, mi;
    int snap;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    n = (uint32_t)fread(d, 1, sizeof d, f);
    fclose(f);
    base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    dot = strrchr(base, '.');
    snap = dot && (dot[1] == 'z' || dot[1] == 'Z' || dot[1] == 's' || dot[1] == 'S');
    for (mi = 0; mi < (with128 ? 2u : 1u); mi++) {
        uint32_t m = mi ? ZXK_128K : ZXK_48K, same = 0;
        if (snap) {                     /* (a snapshot: its own model) */
            int sm = zx_snap_model(d, n);
            if (sm < 0 || mi) break;
            m = (uint32_t)sm;
        }
        zx_tape_insert((const uint8_t *)"", 0);   /* (the tape out between runs) */
        run(path, d, n, m, 0, snap, 0, a);
        zx_tape_insert((const uint8_t *)"", 0);
        run(path, d, n, m, 1, snap, 1, b);
        for (k = 0; k < 6912u; k++) same += scr[0][k] == scr[1][k];
        printf("%-28.28s %-5s | %-40.40s | %-40.40s | %3u%%\n", base, m == ZXK_48K ? "48K" : m == ZXK_16K ? "16K" : "128K", a, b,
               same * 100u / 6912u);
        if (png_dir) {                  /* (with --png: where they differ, by character rows: bitmap bytes, attributes) */
            uint32_t row, c2, px, at;
            for (row = 0; row < 24u; row++) {
                px = at = 0;
                for (c2 = 0; c2 < 32u; c2++) {
                    uint32_t l;
                    for (l = 0; l < 8u; l++) {
                        uint32_t y = row * 8u + l, ad = ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | c2;
                        px += scr[0][ad] != scr[1][ad];
                    }
                    at += scr[0][6144u + row * 32u + c2] != scr[1][6144u + row * 32u + c2];
                }
                if (px || at) printf("    row %2u: %3u bytes, %2u attributes differ\n", row, px, at);
            }
        }
    }
}

int main(int argc, char **argv)
{
    char p[1024];
    FILE *f;
    int i, with128 = 0;
    if (argc < 3) { fprintf(stderr, "usage: compat ROMDIR [--128] [--png DIR] FILE... | @LIST\n"); return 3; }
    snprintf(p, sizeof p, "%s/48.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(ref48, 1, 16384, f) != 16384) return 3; fclose(f);
    snprintf(p, sizeof p, "%s/128-0.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(ref0, 1, 16384, f) != 16384) return 3; fclose(f);
    snprintf(p, sizeof p, "%s/128-1.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(ref1, 1, 16384, f) != 16384) return 3; fclose(f);
    z80_tables();
    zxos_rom_make(own, zxfm_rom_font);
    printf("%-28s %-5s | %-40s | %-40s | screen\n", "program", "model", "the reference ROMs", "ZX/FM's ROM");
    for (i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--128")) { with128 = 1; continue; }
        if (!strcmp(argv[i], "--png") && i + 1 < argc) { png_dir = argv[++i]; continue; }
        if (argv[i][0] == '@') {        /* (a list: a file a line) */
            char line[1100];
            FILE *l = fopen(argv[i] + 1, "r");
            if (!l) return 3;
            while (fgets(line, sizeof line, l)) {
                line[strcspn(line, "\r\n")] = 0;
                if (*line) one(line, with128);
            }
            fclose(l);
            continue;
        }
        one(argv[i], with128);
    }
    pace();
    return fails;
}
