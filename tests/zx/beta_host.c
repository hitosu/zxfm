/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* tests/zx/beta_host.c: the Pentagon's Beta 128 (zxbeta.h). Its WD1793 alone through its ports, on ZX/FM's own TR-DOS
 * test disk (tools/zxfm_trd.py: a "boot" of 10 BORDER 2): RESTORE and SEEK timed by their steps, a command written while
 * one runs ignored, READ ADDRESS's IDs as the disk turns (their CRCs), READ SECTOR's bytes a byte's time apart and the
 * image's, the head's unload 15 turns on (NOT READY then), FORCE INTERRUPT, WRITE SECTOR kept over the image; then, with
 * the owner's TR-DOS ROM (ZXFM_CORPUS's: none, skipped), the Pentagon booting the disk: the border red. WRITE TRACK with
 * no byte given ends at the index pulse with LOST DATA, nothing written; a sector's bytes not read in time: LOST DATA.
 * With TR-DOS 5.04: RUN typed at its prompt runs "boot"; with 5.03: SAVE "v" puts the file in the catalogue.
 * ZX/FM's own TR-DOS (zxtrd.h) on a disk of files (FILES.trd: tools/zxfm_trd.py --code game:32768:1000 --code
 * data:40000:3000), on ZX/FM's ROM set (zxfm48 + zxfmtrd): the boot, LOAD CODE from a program and typed, a file not
 * there, 0x3D13's functions 05 08 13 0A 0E; what a program sees (the system's pointers, the report, TR-DOS's variables,
 * the bytes loaded, the registers back) checked, and with TR-DOS 5.04 the same session run there and compared item by
 * item (the frame count, SEED, and TR-DOS's own scratch bytes left out).
 *   beta_host REFS_ROMS_DIR OUT_DIR DISK.trd FILES.trd [TRDOS504.rom [TRDOS503.rom]] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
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
static void check(int ok, const char *what)
{
    printf("%-108s %s\n", what, ok ? "ok" : "FAILED");
    fails += !ok;
}
static uint8_t r0[16384], r1[16384], tr[16384], tr3[16384], disk[8192], copy[8192], files[16384];
static int nfiles;
static uint8_t cdisk[700000];            /* (a corpus disk) */
static int rd(const char *p, uint8_t *d, uint32_t max)
{
    FILE *f = fopen(p, "rb");
    int n;
    if (!f)
        return -1;
    n = (int)fread(d, 1, max, f);
    fclose(f);
    return n;
}
static uint8_t kept[300000];             /* (the disk's changes kept as the app keeps them: ZXFMCHG1, a count, the records) */
static uint32_t kept_n;
static void keep_changes(void)          /* (the app's: the controller's changes written out when 16 are waiting) */
{
    uint32_t i, c;
    if (zxf_nram < ZXF_CHG / 2u)
        return;
    if (!kept_n) { memcpy(kept, "ZXFMCHG1", 8); kept_n = 12; }
    for (i = 0; i < zxf_nram && kept_n + ZXF_REC <= sizeof kept; i++) {
        kept[kept_n] = zxf_ram[i].t; kept[kept_n + 1u] = zxf_ram[i].r; kept[kept_n + 2u] = zxf_ram[i].n; kept[kept_n + 3u] = 0;
        memcpy(kept + kept_n + 4u, zxf_ram[i].d, ZXF_SEC);
        kept_n += ZXF_REC;
    }
    c = (kept_n - 12u) / ZXF_REC;
    kept[8] = (uint8_t)c; kept[9] = (uint8_t)(c >> 8); kept[10] = 0; kept[11] = 0;
    zx_fdc_kept(kept, kept_n);
    zxf_nram = 0;
}
static void disk_in(const uint8_t *img, uint32_t n)   /* (a disk in, no changes kept) */
{
    zx_fdc_insert(img, n);
    kept_n = 0;
    zx_fdc_kept(0, 0);
}
static void frames(uint32_t f)
{
    int16_t b[ZXB_N];
    uint32_t n = (uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u;
    while (n--) {
        zxl_half(b);
        keep_changes();
    }
}
static uint32_t now;                     /* (the controller's own clock, T-states) */
static uint8_t st(void) { return zxw_in(0x1F, now); }
static uint8_t sys(void) { return zxw_in(0xFF, now); }
static void cmd(uint8_t c) { zxw_out(0x1F, c, now); }
static uint32_t until_intrq(uint32_t most)   /* (T-states till INTRQ, a poll each 100) */
{
    uint32_t t0 = now;
    while (!(sys() & 0x80u) && now - t0 < most)
        now += 100u;
    return now - t0;
}

static uint8_t pk(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void po(uint32_t a, uint8_t v) { a &= 0xFFFFu; zx.wr[a >> 14][a & 0x3FFFu] = v; }
static uint32_t pk2(uint32_t a) { return pk(a) | (uint32_t)pk(a + 1u) << 8; }
static void typeline(const char *s)     /* (typed, ENTER, then 4 s for it to run) */
{
    char b[256];
    uint32_t i;
    snprintf(b, sizeof b, "%s\n", s);
    zxt_start(b, (uint32_t)strlen(b));
    for (i = 0; i < 3000u && zxt.active; i++)
        frames(1);
    frames(200);
}
static uint32_t pattern_ok(uint32_t at, uint32_t n, uint32_t k)   /* (zxfm_trd.py's bytes: (i * 7 + k) & 255) */
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (pk(at + i) != ((i * 7u + k) & 0xFFu))
            return 0;
    return 1;
}
static uint32_t span(uint32_t a, uint32_t n)   /* (bytes a.. folded into a number, to compare two sessions) */
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < n; i++)
        h = (h ^ pk(a + i)) * 16777619u;
    return h;
}
static uint16_t cr[5];                   /* (0x3D13's registers back: AF, BC, DE, HL, IX) */
static uint32_t call_to = 0x3D13u;       /* (what the stub calls: 0x3D13, or a helper going through 0x3D2F) */
static int call3d13(uint32_t a, uint32_t bc, uint32_t de, uint32_t hl)   /* (from a stub at F000, interrupts off, its
                                         * registers saved: 0, -1 not back in 3000 frames) */
{
    uint8_t tail[] = {0xCD, (uint8_t)call_to, (uint8_t)(call_to >> 8), 0xF5, 0xC5, 0xD5, 0xE5, 0xDD, 0xE5, 0xED, 0x73, 0xF0, 0xF0, 0x18, 0xFE};
    uint32_t at = 0xF000u, k, f, sp0 = zx.cpu.sp.w, pc0 = zx.cpu.pc, iff = zx.cpu.iff1, n = 0, s;
    uint8_t stub[32];
    stub[n++] = 0xF3;                    /* (DI: the stub runs beside the editor, which a program's USR would leave) */
    stub[n++] = 0xDD; stub[n++] = 0x21; stub[n++] = 0x34; stub[n++] = 0x12;   /* (IX 1234: kept) */
    stub[n++] = 0x21; stub[n++] = (uint8_t)hl; stub[n++] = (uint8_t)(hl >> 8);
    stub[n++] = 0x11; stub[n++] = (uint8_t)de; stub[n++] = (uint8_t)(de >> 8);
    stub[n++] = 0x01; stub[n++] = (uint8_t)bc; stub[n++] = (uint8_t)(bc >> 8);
    stub[n++] = 0x3E; stub[n++] = (uint8_t)a;
    memcpy(stub + n, tail, sizeof tail);
    n += (uint32_t)sizeof tail;
    for (k = 0; k < n; k++)
        po(at + k, stub[k]);
    zx.cpu.pc = (uint16_t)at;
    for (f = 0; f < 3000u && zx.cpu.pc != at + n - 2u; f++)
        frames(1);
    s = pk2(0xF0F0u);
    for (k = 0; k < 5u; k++)
        cr[k] = (uint16_t)pk2(s + 8u - 2u * k);
    k = zx.cpu.pc == at + n - 2u;
    zx.cpu.sp.w = (uint16_t)sp0; zx.cpu.pc = (uint16_t)pc0; zx.cpu.iff1 = zx.cpu.iff2 = (uint8_t)iff;
    return k ? 0 : -1;
}
#define FP_N 192
static struct { const char *what; uint32_t v; } fp[2][FP_N];
static uint32_t fpn[2];
static void fp_add(int k, const char *what, uint32_t v);
static char scr_txt[2][8][24 * 33 + 1];  /* (the screens compared, as text, to show a difference) */
static uint32_t scr_n[2];
static uint32_t screen_text(char *out)  /* the screen read as text (each cell against the machine's own character set at
                                         * 3D00, inverse too; '?' none), rows ended by '|': its hash */
{
    uint32_t r, c, l, ch, h = 2166136261u, k = 0;
    for (r = 0; r < 24u; r++) {
        for (c = 0; c < 32u; c++) {
            uint8_t cell[8];
            int got = '?';
            for (l = 0; l < 8u; l++)
                cell[l] = pk(0x4000u + ((r & 0x18u) << 8) + ((r & 7u) << 5) + c + (l << 8));
            for (ch = 0x20; ch < 0x80u && got == '?'; ch++) {
                const uint8_t *g = zx_mem[ZX_ROM1] + 0x3D00u + (ch - 0x20u) * 8u;
                uint32_t m;
                if (!memcmp(cell, g, 8))
                    got = (int)ch;
                for (m = 0; m < 8u && (uint8_t)~cell[m] == g[m]; m++)
                    ;
                if (m == 8u && got == '?')
                    got = (int)ch;
            }
            out[k++] = (char)got;
            h = (h ^ (uint32_t)got) * 16777619u;
        }
        out[k++] = '|';
    }
    out[k] = 0;
    return h;
}
static void fp_screen(int k, const char *what)   /* (the screen's text as an item, kept to be shown) */
{
    uint32_t i = scr_n[k] < 8u ? scr_n[k]++ : 7u;
    fp_add(k, what, screen_text(scr_txt[k][i]));
}
static void fp_add(int k, const char *what, uint32_t v)
{
    if (fpn[k] >= FP_N) { printf("FAILED: the session's items past FP_N (%u): raise it\n", (unsigned)FP_N); exit(1); }
    fp[k][fpn[k]].what = what; fp[k][fpn[k]].v = v; fpn[k]++;
}
static uint32_t fp_get(int k, const char *what)
{
    uint32_t i;
    for (i = 0; i < fpn[k]; i++)
        if (!strcmp(fp[k][i].what, what))
            return fp[k][i].v;
    return 0xFFFFFFFFu;
}
static void trd_reset(int k, const uint8_t *img)   /* (the Pentagon reset with a disk in, TR-DOS booted) */
{
    disk_in(img, (uint32_t)nfiles);
    if (k == 0) {
        const uint8_t *roms[4] = {zxfm48_rom, zxfm48_rom, zxfmtrd_rom, 0};
        zxl_reset_roms(ZXK_PENT, roms);
        zxos_font(zxfm_rom_font);
    } else {
        const uint8_t *roms[4] = {r0, r1, tr, 0};
        zxl_reset_roms(ZXK_PENT, roms);
    }
    zx_beta_boot();
    frames(500);
}
/* TR-DOS's prompt (15616) on the files' disk: what is on the screen after each step, as text */
static void trd_prompt_session(int k)
{
    static uint8_t noboot[16384];
    trd_reset(k, files);
    typeline("20 PRINT 2");             /* MERGE: boot's line 10 over the program's, line 20 kept, the screen kept */
    typeline("LET q=7");
    typeline("RANDOMIZE USR 15619: REM : MERGE \"boot\"");
    fp_add(k, "MERGE: the program", span(pk2(23635), pk2(23627) - pk2(23635)));
    fp_add(k, "MERGE: the variables' length", pk2(23641) - pk2(23627));
    fp_add(k, "MERGE: 5D1E", pk(0x5D1E));
    fp_add(k, "MERGE: 5D0F-5D10", pk2(0x5D0F));
    fp_add(k, "MERGE: the descriptor", span(0x5CDD, 16));
    typeline("RANDOMIZE USR 15619: REM : VERIFY \"game\" CODE");
    fp_add(k, "VERIFY: 5D1E", pk(0x5D1E));
    fp_add(k, "VERIFY: 5D0F-5D10", pk2(0x5D0F));
    fp_add(k, "VERIFY: report", pk(23610));
    trd_reset(k, files);
    typeline("RANDOMIZE USR 15616");
    fp_screen(k, "prompt: A> under the screen as it was");
    typeline("CAT");
    fp_screen(k, "prompt: CAT");
    typeline("LIST");
    fp_screen(k, "prompt: LIST");
    typeline("LOAD \"game\" CODE");
    fp_add(k, "prompt: LOAD CODE's bytes", pattern_ok(32768, 1000, 1));
    typeline("*\"B:\"");
    typeline("CAT");
    fp_screen(k, "prompt: B>, CAT: No disk, the line kept");
    trd_reset(k, files);                 /* (a program under the prompt: a line entered, then RETURN: the rest of its line
                                         * passed over, the next line run) */
    typeline("10 PRINT \"x\": RANDOMIZE USR 15616: PRINT \"y\"");
    typeline("20 PRINT \"z\"");
    typeline("RUN");
    typeline("LIST");
    typeline("RETURN");
    fp_screen(k, "prompt: LIST, then RETURN (z after the listing; y passed over)");
    fp_add(k, "prompt: RETURN's report", pk(23610));
    fp_add(k, "prompt: RETURN's line", pk2(23621));
    trd_reset(k, files);
    typeline("10 PRINT \"x\": RANDOMIZE USR 15616: PRINT \"y\"");
    typeline("RUN");
    typeline("RETURN");
    fp_screen(k, "prompt: RETURN at once (y printed)");
    fp_add(k, "prompt: RETURN at once: SEED (BC 0x10)", pk2(23670));
    memcpy(noboot, files, sizeof noboot);   /* (no "boot": the boot shows the prompt) */
    noboot[0] = 'B';
    trd_reset(k, noboot);
    typeline("CAT");
    fp_screen(k, "the boot with no boot: CAT at its prompt");
    trd_reset(k, files);
    typeline("RANDOMIZE USR 15616");
    typeline("RUN \"boot\"");
    fp_add(k, "prompt: RUN \"boot\": border", zx.border);
    fp_add(k, "prompt: RUN \"boot\": line", pk2(23621));
    fp_add(k, "prompt: RUN \"boot\": report", pk(23610));
}
/* SAVE's session (from a program and typed, BASIC with and without LINE, CODE, SCREEN$ across two tracks, a name already
 * there, 0x3D13's 0B): what it leaves on the disk, as numbers: the catalogue's first sector, sector 9, each file's
 * bytes as far as it goes (a sector's rest is the memory after it on TR-DOS: left out). rom3: TR-DOS 5.03, else ZX/FM's */
static uint8_t save_cat[256], erase_cat[256], erase_s9[256];   /* (ZX/FM's catalogue after the saves, before ERASE and
                                         * NEW; after them, before MOVE) */
/* TR-DOS's streams on ZX/FM's TR-DOS (as 5.03's, measured): OPEN #4,"f",W, PRINT #4;"HELLO", CLOSE #4: a file of kind #,
 * 2000 at 9-10, its length 6, 16 sectors, its data HELLO and ENTER */
static int trd_stream_check(void)
{
    uint8_t b[256];
    uint32_t i;
    trd_reset(0, files);
    typeline("10 RANDOMIZE USR 15619: REM : OPEN #4,\"f\",W");
    typeline("20 PRINT #4;\"HELLO\"");
    typeline("30 RANDOMIZE USR 15619: REM : CLOSE #4");
    typeline("40 RANDOMIZE USR 15619: REM : OPEN #4,\"f\",R");
    typeline("50 INPUT #4;a$");
    typeline("60 RANDOMIZE USR 15619: REM : CLOSE #4");
    typeline("70 POKE 60000,LEN a$: POKE 60001,CODE a$");
    typeline("RUN");
    frames(1000);
    zxw_sector(0, 0, 1, b);
    for (i = 0; i < 16u; i++)
        if (!memcmp(b + i * 16u, "f       #\x00\x20\x06\x00\x10", 14)) {
            uint8_t d[256];
            zxw_sector(0, b[i * 16u + 15], b[i * 16u + 14] + 1u, d);
            return !memcmp(d, "HELLO\r", 6) && pk(23610) == 0xFFu && pk(60000) == 5u && pk(60001) == 'H';
        }
    return 0;
}
static void trd_save_session(const uint8_t *rom3, uint32_t out[4])
{
    uint8_t b[256], e[16];
    uint32_t i, h = 2166136261u;
    static const uint8_t D[16] = {'m', 'c', ' ', ' ', ' ', ' ', ' ', ' ', 'C', 0, 0, 0, 0, 0, 0, 0};
    disk_in(files, (uint32_t)nfiles);
    if (!rom3) {
        const uint8_t *roms[4] = {zxfm48_rom, zxfm48_rom, zxfmtrd_rom, 0};
        zxl_reset_roms(ZXK_PENT, roms);
        zxos_font(zxfm_rom_font);
    } else {
        const uint8_t *roms[4] = {r0, r1, rom3, 0};
        zxl_reset_roms(ZXK_PENT, roms);
    }
    zx_beta_boot();
    frames(500);
    typeline("10 PRINT 1");
    typeline("LET a=5");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"w\" LINE 10");
    typeline("20 RANDOMIZE USR 15619: REM : SAVE \"v\"");
    typeline("GO TO 20");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"c\" CODE 32768,300");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"boot\"");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"s\" SCREEN$");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"big\" CODE 24576,10000");
    typeline("RANDOMIZE USR 15616");     /* (SAVE typed at the prompt) */
    typeline("SAVE \"p\" CODE 32768,100");
    typeline("RETURN");
    typeline("RANDOMIZE USR 15619: REM : SAVE \"z\" CODE 32768,10");
    if (!rom3)
        zxw_sector(0, 0, 1, save_cat);
    typeline("RANDOMIZE USR 15619: REM : ERASE \"w\"");   /* (a file in the middle: marked deleted) */
    typeline("RANDOMIZE USR 15619: REM : NEW \"cc\",\"c\" CODE");
    typeline("RANDOMIZE USR 15619: REM : ERASE \"z\" CODE");   /* (the last: its room back) */
    if (!rom3) {
        zxw_sector(0, 0, 1, erase_cat);
        zxw_sector(0, 0, 9, erase_s9);
    }
    typeline("RANDOMIZE USR 15619: REM : MOVE");   /* (w's room taken back, the files after it moved up) */
    frames(4000);                        /* (TR-DOS 5.03 moves a sector a turn or two: 80 seconds for it) */
    for (i = 0; i < 16u; i++)            /* (0x3D13's 0B last: TR-DOS 5.03 takes no typed line after the stub) */
        po(0xC800u + i, D[i]);
    call3d13(0, 0x0013, 0, 0xC800);
    call3d13(0, 0x000B, 600, 0x8000);
    out[3] = cr[2];
    zxw_sector(0, 0, 1, b);
    for (i = 0; i < 256u; i++) h = (h ^ b[i]) * 16777619u;
    out[0] = h;
    zxw_sector(0, 0, 9, b);
    for (i = 0, h = 2166136261u; i < 256u; i++) h = (h ^ b[i]) * 16777619u;
    out[1] = h;
    for (i = 0, h = 2166136261u; i < 16u; i++) {   /* (each file's own bytes, a BASIC file's 80 AA and line too; not
                                         * the screen's and the one from 24576, which hold each ROM's own drawing) */
        uint32_t n, k;
        zxw_sector(0, 0, 1, b);
        memcpy(e, b + i * 16u, 16);
        if (!e[0])
            break;
        if (e[8] == 'C' && (e[9] | (uint32_t)e[10] << 8) < 32768u)
            continue;
        n = e[8] == 'B' ? (e[9] | (uint32_t)e[10] << 8) + 4u : (e[11] | (uint32_t)e[12] << 8);
        for (k = 0; k < n; k++) {
            uint32_t s = e[14] + k / 256u;
            if (k % 256u == 0u)
                zxw_sector((e[15] + s / 16u) >> 1, (e[15] + s / 16u) & 1u, s % 16u + 1u, b);
            h = (h ^ b[k % 256u]) * 16777619u;
        }
    }
    out[2] = h;
}
/* one session on the files' disk: k 0 ZX/FM's ROM set, 1 the owner's (128K's + TR-DOS 5.04) */
static void trd_session(int k)
{
    static const uint8_t DESC[16] = {'g', 'a', 'm', 'e', ' ', ' ', ' ', ' ', 'C', 0, 0, 0, 0, 0, 0, 0};
    uint32_t i;
    trd_reset(k, files);
    fp_add(k, "boot: border", zx.border);
    fp_add(k, "boot: the screen's top two thirds (cleared: the title gone)", span(0x4000, 4096));
    fp_add(k, "boot: CHANS", pk2(23631));
    fp_add(k, "boot: CURCHL", pk2(23633));
    fp_add(k, "boot: PROG", pk2(23635));
    fp_add(k, "boot: VARS", pk2(23627));
    fp_add(k, "boot: E_LINE", pk2(23641));
    fp_add(k, "boot: report (ERR_NR)", pk(23610));
    fp_add(k, "boot: PPC", pk2(23621));
    fp_add(k, "boot: SUBPPC", pk(23623));
    fp_add(k, "boot: NEWPPC", pk2(23618));
    fp_add(k, "boot: the channels' old bytes 5CB6-5CC1", span(0x5CB6, 12));
    fp_add(k, "boot: 5CC2 (C9)", pk(0x5CC2));
    fp_add(k, "boot: 5CC8-5CCB the drives' kinds", span(0x5CC8, 4));
    fp_add(k, "boot: 5CDD-5CEC the descriptor", span(0x5CDD, 16));
    fp_add(k, "boot: 5CFA-5CFD the step rates", span(0x5CFA, 4));
    fp_add(k, "boot: 5D06", pk(0x5D06));
    fp_add(k, "boot: 5D0C", pk(0x5D0C));
    fp_add(k, "boot: 5D0E", pk(0x5D0E));
    fp_add(k, "boot: 5D16", pk(0x5D16));
    fp_add(k, "boot: 5D17", pk(0x5D17));
    fp_add(k, "boot: 5D25", pk(0x5D25));
    typeline("10 RANDOMIZE USR 15619: REM : LOAD \"game\" CODE");
    typeline("RUN");
    fp_add(k, "LOAD CODE: the bytes at 32768", pattern_ok(32768, 1000, 1));
    fp_add(k, "LOAD CODE: report", pk(23610));
    fp_add(k, "LOAD CODE: PPC", pk2(23621));
    fp_add(k, "LOAD CODE: SUBPPC", pk(23623));
    fp_add(k, "LOAD CODE: the program's bytes", span(pk2(23635), pk2(23627) - pk2(23635)));
    fp_add(k, "LOAD CODE: 5CDD-5CEC the descriptor", span(0x5CDD, 16));
    fp_add(k, "LOAD CODE: 5CF4-5CF5 the next sector", pk2(0x5CF4));
    fp_add(k, "LOAD CODE: 5CFE", pk(0x5CFE));
    fp_add(k, "LOAD CODE: 5D0F-5D10", pk2(0x5D0F));
    fp_add(k, "LOAD CODE: 5D1E", pk(0x5D1E));
    typeline("RANDOMIZE USR 15619: REM : LOAD \"data\" CODE 50000");
    fp_add(k, "LOAD CODE at: the bytes at 50000", pattern_ok(50000, 3000, 2));
    fp_add(k, "LOAD CODE at: report", pk(23610));
    fp_add(k, "LOAD CODE at: PPC", pk2(23621));
    fp_add(k, "LOAD CODE at: SUBPPC", pk(23623));
    typeline("9998 RANDOMIZE USR 15619: REM : load \"da\"+\"ta\" code 50000");   /* (spelled in letters, the name an
                                         * expression that grows the work space; the next line reads its size) */
    typeline("9999 POKE 60000,PEEK 23651+256*PEEK 23652-PEEK 23649-256*PEEK 23650: POKE 60001,PEEK 23610: STOP");
    typeline("GO TO 9998");
    fp_add(k, "spelled LOAD CODE, a joined name: report", pk(60001));
    fp_add(k, "spelled LOAD CODE, a joined name: the work space's size on the next line", pk(60000));
    typeline("9998");
    typeline("9999");
    typeline("RANDOMIZE USR 15619: REM : LOAD \"nofile\" CODE");
    fp_add(k, "a file not there: report", pk(23610));
    fp_add(k, "a file not there: SUBPPC", pk(23623));
    fp_add(k, "a file not there: 5D0F-5D10", pk2(0x5D0F));
    for (i = 0; i < 1024u; i++)
        po(0xC000u + i, 0);
    fp_add(k, "05: back", (uint32_t)!call3d13(0, 0x0205, 0x0100, 0xC000));   /* 2 sectors, logical track 1, sector 0 */
    fp_add(k, "05: the sectors' bytes", span(0xC000, 512));
    fp_add(k, "05: A", cr[0] >> 8);
    fp_add(k, "05: F", cr[0] & 0xFFu);
    fp_add(k, "05: BC", cr[1]);
    fp_add(k, "05: DE", cr[2]);
    fp_add(k, "05: IX", cr[4]);
    fp_add(k, "05: 5CF4-5CF5", pk2(0x5CF4));
    call_to = 0x3D14u;                   /* 3D14: 0x3D13's function a byte on (a loader jumps there): 05, the catalogue's
                                         * first sector */
    fp_add(k, "3D14 05: back", (uint32_t)!call3d13(0, 0x0105, 0x0000, 0xC400));
    fp_add(k, "3D14 05: the sector's bytes", span(0xC400, 256));
    fp_add(k, "3D14 05: AF", cr[0]);
    fp_add(k, "3D14 05: BC", cr[1]);
    fp_add(k, "3D14 05: DE", cr[2]);
    fp_add(k, "3D14 05: 5D00-5D05, 5CFF (the last sector's place and number)", pk2(0x5D00) ^ (pk2(0x5D02) << 5) ^ (pk2(0x5D04) << 11) ^ ((uint32_t)zx_peek(0x5CFF) << 24));
    call_to = 0x3D13u;
    fp_add(k, "08: back", (uint32_t)!call3d13(1, 0x0008, 0, 0));       /* entry 1 into the descriptor */
    fp_add(k, "08: the descriptor", span(0x5CDD, 16));
    fp_add(k, "08: BC", cr[1]);
    fp_add(k, "08: DE", cr[2]);
    for (i = 0; i < 16u; i++)
        po(0xC800u + i, DESC[i]);
    fp_add(k, "13: back", (uint32_t)!call3d13(0, 0x0013, 0, 0xC800));  /* 16 bytes into the descriptor */
    fp_add(k, "13: the descriptor", span(0x5CDD, 16));
    fp_add(k, "13: DE", cr[2]);
    fp_add(k, "0A: back", (uint32_t)!call3d13(0, 0x000A, 0, 0));       /* found: its number */
    fp_add(k, "0A: BC", cr[1]);
    fp_add(k, "0A: DE", cr[2]);
    fp_add(k, "0A: 5D0F", pk(0x5D0F));
    fp_add(k, "0A: 5D1E", pk(0x5D1E));
    fp_add(k, "0E A=3: back", (uint32_t)!call3d13(3, 0x000E, 100, 0xD000));   /* 100 bytes of it at D000 */
    fp_add(k, "0E A=3: the bytes", pattern_ok(0xD000, 100, 1));
    fp_add(k, "0E A=3: DE", cr[2]);
    fp_add(k, "0E A=3: BC", cr[1]);
    fp_add(k, "0E A=3: the descriptor (the file's entry)", span(0x5CDD, 16));
    fp_add(k, "0E A=3: 5CF4-5CF5", pk2(0x5CF4));
    fp_add(k, "0E A=0: back", (uint32_t)!call3d13(0, 0x000E, 0, 0));   /* all of it where it was saved */
    fp_add(k, "0E A=0: the bytes", pattern_ok(32768, 1000, 1));
    fp_add(k, "0E A=0: DE", cr[2]);
    fp_add(k, "14: back", (uint32_t)!call3d13(0, 0x0014, 0, 0xC900));   /* the descriptor out */
    fp_add(k, "14: the bytes", span(0xC900, 16));
    fp_add(k, "14: DE", cr[2]);
    fp_add(k, "01: back", (uint32_t)!call3d13(0, 0x0001, 0, 0));   /* (its DE: TR-DOS's own leftovers, not compared) */
    {                                    /* TR-DOS's inner routines loaders enter through 0x3D2F (PUSH it; JP 3D2F) */
        static const uint16_t IN[6] = {0x1FF3, 0x2A53, 0x2FC3, 0x3EF5, 0x2F1B, 0x2F0C};
        uint32_t j;
        for (j = 0; j < 6u; j++) {       /* (helper j at F100 + 16 j: LD IX,routine; PUSH IX; JP 3D2F) */
            static const uint8_t HP[9] = {0xDD, 0x21, 0, 0, 0xDD, 0xE5, 0xC3, 0x2F, 0x3D};
            uint32_t q;
            for (q = 0; q < 9u; q++)
                po(0xF100u + 16u * j + q, q == 2u ? (uint8_t)IN[j] : q == 3u ? (uint8_t)(IN[j] >> 8) : HP[q]);
        }
        call_to = 0xF100u; call3d13(0x3C, 0, 0, 0);          /* 1FF3: port FF (drive A, side 0) */
        fp_add(k, "inner 1FF3: port FF", zxw.sys);
        call_to = 0xF110u; call3d13(20, 0x007F, 0, 0);       /* 2A53: OUT (C),A: the data register 20 */
        call_to = 0xF120u; call3d13(0x18, 0, 0, 0);          /* 2FC3: SEEK, not waited for */
        fp_add(k, "inner 2FC3: busy after", zxw.busy);
        call_to = 0xF130u; call3d13(0x18, 0x001F, 0, 0);     /* 3EF5: its end waited for */
        fp_add(k, "inner 3EF5: AF", cr[0]);
        fp_add(k, "inner 3EF5: the head", zxw.cyl[0]);
        call_to = 0xF110u; call3d13(0, 0x007F, 0, 0);
        call_to = 0xF120u; call3d13(0x18, 0, 0, 0);
        call_to = 0xF130u; call3d13(0x18, 0x001F, 0, 0);
        call_to = 0xF140u; call3d13(0, 0, 0x0008, 0xC100);   /* 2F1B: sector 9 into C100 */
        fp_add(k, "inner 2F1B: the sector's bytes", span(0xC100, 256));
        fp_add(k, "inner 2F1B: AF", cr[0]);
        fp_add(k, "inner 2F1B: BC", cr[1]);
        fp_add(k, "inner 2F1B: DE", cr[2]);
        fp_add(k, "inner 2F1B: HL", cr[3]);
        if (!k) {                        /* 2090 (ZX/FM's alone: what Black Raven's loader showed on 5.04; called out of
                                         * such a loop, 5.04's goes into its retries): a spare word pushed first */
            static const uint8_t H2[15] = {0xDD, 0x21, 0xF0, 0xF1, 0xDD, 0xE5, 0xDD, 0x21, 0x90, 0x20, 0xDD, 0xE5, 0xC3, 0x2F, 0x3D};
            uint8_t s9[256];
            uint32_t q, ok9 = 1;
            for (q = 0; q < 15u; q++)
                po(0xF160u + q, H2[q]);
            call_to = 0xF110u; call3d13(9, 0x005F, 0, 0);    /* (the sector register 9) */
            call_to = 0xF160u; call3d13(0x01, 0x017F, 0x0501, 0xC200);
            zxw_sector(0, 0, 9, s9);
            for (q = 0; q < 256u; q++)
                ok9 &= pk(0xC200u + q) == s9[q];
            check(ok9 && cr[0] == 0x0142u && cr[1] == 0x017Fu && cr[2] == 0x0501u && cr[3] == 0xF1F1u,
                  "ZX/FM's TR-DOS: inner 2090 (sector 9 into C200; the spare word plus one in HL, back under it; BC DE A kept, F 42)");
        }
        call_to = 0xF150u; call3d13(0, 0, 0, 0);             /* 2F0C: port FF 0 */
        fp_add(k, "inner 2F0C: port FF", zxw.sys);
        {                                /* 1FEB (port FF's copy OR 3C), 2FC1 (FORCE INTERRUPT), 3FE5 (a read's data till its
                                         * end): helpers at F1A0 + 16 j */
            static const uint16_t IN2[3] = {0x1FEB, 0x2FC1, 0x3FE5};
            static const uint8_t HP2[9] = {0xDD, 0x21, 0, 0, 0xDD, 0xE5, 0xC3, 0x2F, 0x3D};
            uint32_t j, q;
            for (j = 0; j < 3u; j++)
                for (q = 0; q < 9u; q++)
                    po(0xF1A0u + 16u * j + q, q == 2u ? (uint8_t)IN2[j] : q == 3u ? (uint8_t)(IN2[j] >> 8) : HP2[q]);
            po(0x5D16, 0x13);
            call_to = 0xF1A0u; call3d13(0, 0, 0, 0);
            fp_add(k, "inner 1FEB: port FF", zxw.sys);
            fp_add(k, "inner 1FEB: AF", cr[0]);
            fp_add(k, "inner 1FEB: 5D16", pk(0x5D16));
            call_to = 0xF1B0u; call3d13(0x80, 0x1D7F, 0x0103, 0x8000);
            fp_add(k, "inner 2FC1: AF", cr[0]);
            call_to = 0xF110u; call3d13(9, 0x005F, 0, 0);    /* (the sector register 9, READ SECTOR, then 3FE5) */
            call_to = 0xF120u; call3d13(0x80, 0, 0, 0);
            call_to = 0xF1C0u; call3d13(0, 0x1D7F, 0, 0xC300);
            fp_add(k, "inner 3FE5: the sector's bytes", span(0xC300, 256));
            fp_add(k, "inner 3FE5: AF", cr[0]);
            fp_add(k, "inner 3FE5: BC", cr[1]);
            fp_add(k, "inner 3FE5: HL", cr[3]);
            for (q = 0; q < 9u; q++)     /* 3F33 right after that read: its status checked (helper at F260) */
                po(0xF260u + q, q == 2u ? 0x33u : q == 3u ? 0x3Fu : HP2[q]);
            call_to = 0xF260u; call3d13(0x0A, 0x015F, 0x0108, 0x6100);
            fp_add(k, "inner 3F33: AF", cr[0]);
            fp_add(k, "inner 3F33: BC", cr[1]);
            fp_add(k, "inner 3F33: HL", cr[3]);
            for (q = 0; q < 9u; q++)     /* 1E3A: OUT (3F),A (helper at F270) */
                po(0xF270u + q, q == 2u ? 0x3Au : q == 3u ? 0x1Eu : HP2[q]);
            call_to = 0xF270u; call3d13(0x00, 0x005F, 0x5104, 0xC100);
            fp_add(k, "inner 1E3A: AF", cr[0]);
            fp_add(k, "inner 1E3A: the track register", zxw.trk);
        }
        {                                /* 2740 (SEEK to track D, its end waited for: E made D, 5D02 HL, 5D04 DE, 5D0F 07) and
                                         * 3D9A (a command, its end waited for): helpers at F1D0, F1E0 */
            static const uint16_t IN3[4] = {0x2740, 0x3D9A, 0x2F55, 0x2F4D};
            static const uint8_t HP3[9] = {0xDD, 0x21, 0, 0, 0xDD, 0xE5, 0xC3, 0x2F, 0x3D};
            uint32_t j, q;
            for (j = 0; j < 4u; j++)
                for (q = 0; q < 9u; q++)
                    po(0xF1D0u + 16u * j + q, q == 2u ? (uint8_t)IN3[j] : q == 3u ? (uint8_t)(IN3[j] >> 8) : HP3[q]);
            call_to = 0xF1D0u; call3d13(0x01, 0x1D7F, 0x0203, 0x6800);   /* 2740: track 2 */
            fp_add(k, "inner 2740: AF", cr[0]);
            fp_add(k, "inner 2740: BC", cr[1]);
            fp_add(k, "inner 2740: DE", cr[2]);
            fp_add(k, "inner 2740: HL", cr[3]);
            fp_add(k, "inner 2740: 5D02-5D05", span(0x5D02, 4));
            fp_add(k, "inner 2740: 5D0F", pk(0x5D0F));
            fp_add(k, "inner 2740: the head", zxw.cyl[0]);
            call_to = 0xF1E0u; call3d13(0x08, 0x1D7F, 0x0102, 0x6900);   /* 3D9A: RESTORE, the head to track 0 */
            fp_add(k, "inner 3D9A: AF", cr[0]);
            fp_add(k, "inner 3D9A: DE", cr[2]);
            fp_add(k, "inner 3D9A: 5D02-5D05", span(0x5D02, 4));
            fp_add(k, "inner 3D9A: the head", zxw.cyl[0]);
            call_to = 0xF110u; call3d13(3, 0x007F, 0, 0);               /* (the data register 3) */
            call_to = 0xF1F0u; call3d13(0x05, 0x1D7F, 0x0207, 0x6700);  /* 2F55: SEEK there, waited for */
            fp_add(k, "inner 2F55: AF", cr[0]);
            fp_add(k, "inner 2F55: BC", cr[1]);
            fp_add(k, "inner 2F55: DE", cr[2]);
            fp_add(k, "inner 2F55: HL", cr[3]);
            fp_add(k, "inner 2F55: the head", zxw.cyl[0]);
            call_to = 0xF1E0u; call3d13(0x08, 0x1D7F, 0x0102, 0x6900);   /* (RESTORE again) */
            call_to = 0xF200u; call3d13(0x3C, 0x0201, 0x0200, 0x6DA8);   /* 2F4D: port FF 3C, track 1 (C), SEEK */
            fp_add(k, "inner 2F4D: AF", cr[0]);
            fp_add(k, "inner 2F4D: BC", cr[1]);
            fp_add(k, "inner 2F4D: port FF", zxw.sys);
            fp_add(k, "inner 2F4D: the head", zxw.cyl[0]);
            call_to = 0xF1E0u; call3d13(0x08, 0x1D7F, 0x0102, 0x6900);
        }
        call_to = 0x3D13u;
    }
    po(0x5D16, 0x9C);                    /* (drive A in the system register's copy: function 18's measured path) */
    fp_add(k, "12: back", (uint32_t)!call3d13(0x55, 0x0012, 0x1234, 0x4321));   /* the variables set for a disk's work */
    fp_add(k, "12: DE", cr[2]);
    fp_add(k, "12: 5CF4-5CF5, 5D02-5D05", pk2(0x5CF4) ^ (pk2(0x5D02) << 3) ^ (pk2(0x5D04) << 7));
    fp_add(k, "12: 5D07, 5D08, 5D16", (uint32_t)zx_peek(0x5D07) | (uint32_t)zx_peek(0x5D08) << 8 | (uint32_t)zx_peek(0x5D16) << 16);
    fp_add(k, "03: back", (uint32_t)!call3d13(0x07, 0x0003, 0x0304, 0x9000));   /* the sector 7; HL and DE kept at 5D02 / 5D04 */
    fp_add(k, "03: 5CFF, 5D02-5D05", (uint32_t)zx_peek(0x5CFF) ^ (pk2(0x5D02) << 8) ^ (pk2(0x5D04) << 16));
    fp_add(k, "04: back", (uint32_t)!call3d13(0x00, 0x0004, 0x0506, 0xA000));   /* the buffer A000 */
    fp_add(k, "04: 5D00-5D05", pk2(0x5D00) ^ (pk2(0x5D02) << 5) ^ (pk2(0x5D04) << 11));
    fp_add(k, "02: back", (uint32_t)!call3d13(0x09, 0x0002, 0x0708, 0xB000));   /* logical track 9: the track register 4 */
    fp_add(k, "02: DE, 5D02-5D05, the track register", cr[2] ^ (pk2(0x5D02) << 5) ^ (pk2(0x5D04) << 11) ^ ((uint32_t)zxw.trk << 24));
    fp_add(k, "01 then 18: back", (uint32_t)!call3d13(0x00, 0x0001, 0, 0) && !call3d13(0xFF, 0x0018, 0x0231, 0x6D5A));
    fp_add(k, "18: DE, 5CF4-5CFF, 5D00-5D05, 5D16", cr[2] ^ (pk2(0x5CF4) << 3) ^ ((uint32_t)zx_peek(0x5CFF) << 7) ^ (pk2(0x5D00) << 9) ^
           (pk2(0x5D02) << 13) ^ (pk2(0x5D04) << 16) ^ ((uint32_t)zx_peek(0x5D16) << 24));
    fp_add(k, "19: back", (uint32_t)!call3d13(0x00, 0x0019, 0x0A0B, 0xC000));
    fp_add(k, "19: DE, 5D02-5D05", cr[2] ^ (pk2(0x5D02) << 5) ^ (pk2(0x5D04) << 11));
    fp_add(k, "0D: back", (uint32_t)!call3d13(0x00, 0x000D, 0x0708, 0xB000));   /* nothing but HL and DE kept */
    fp_add(k, "0D: DE, 5D02-5D05", cr[2] ^ (pk2(0x5D02) << 5) ^ (pk2(0x5D04) << 11));
    trd_prompt_session(k);
}
int main(int argc, char **argv)
{
    char p[1024];
    int n;
    uint32_t i, t, ok;
    if (argc < 5) {
        fprintf(stderr, "beta_host REFS_ROMS_DIR OUT_DIR DISK.trd FILES.trd [TRDOS504.rom [TRDOS503.rom]]\n");
        return 2;
    }
    n = rd(argv[3], disk, sizeof disk);
    z80_tables();
    check(n == 8192 && zx_fdc_is_trd(disk, (uint32_t)n) == 1 && !zx_fdc_insert(disk, (uint32_t)n) && zx_fdc.wd == 1,
          "ZX/FM's TR-DOS disk: an 8 KB .trd, put in drive A (TR-DOS's mark)");
    memset(&zxw, 0, sizeof zxw);
    zxw_reset();
    now = 1000u;
    zxw_out(0xFF, 0x3C, now);            /* (drive A, out of reset, HLT, side 0) */
    cmd(0x08);                           /* RESTORE, h, 6 ms a step: at track 0 already */
    t = until_intrq(100000u);
    check(t < 2000u && (st() & 0x25u) == 0x24u && zxw.hld, "RESTORE at track 0: at once; track 0, the head loaded, not busy");
    zxw_out(0x7F, 5, now);               /* SEEK to 5 at 30 ms a step */
    cmd(0x1B);
    check((st() & 1u) && (sys() & 0x80u) == 0u, "SEEK: busy at first, no INTRQ");
    cmd(0x08);                           /* (written while it runs: ignored) */
    t = until_intrq(4000000u);
    check(t >= 5u * 30u * ZXW_MS && t < 5u * 30u * ZXW_MS + 2000u && zxw.trk == 5u && zxw.cyl[0] == 5u,
          "SEEK 5 at 30 ms a step: 150 ms; the RESTORE written meanwhile ignored; track 5");
    zxw_out(0x3F, 0, now);               /* (the track register told 0 with the head at 5: SEEK 1 steps 1 in) */
    zxw_out(0x7F, 1, now);
    cmd(0x18);
    until_intrq(1000000u);
    check(zxw.cyl[0] == 6u && zxw.trk == 1u, "SEEK moves by the track register's difference (told 0 at 5: SEEK 1 -> head at 6)");
    zxw_out(0xFF, 0x38, now);            /* (reset held: the registers cleared, the head where it was) */
    check(zxw.trk == 0u && zxw.cyl[0] == 6u, "the interface's reset: the controller's registers, not the head");
    zxw_out(0xFF, 0x2C, now);            /* (out of reset; side 1: the disk's file, logical track 1) */
    cmd(0x08);                           /* (RESTORE: back to 0 for the reads) */
    until_intrq(10000000u);
    {                                    /* READ ADDRESS twice: the IDs of the sectors coming, their CRCs as a disk's */
        uint8_t id[2][6];
        uint32_t k, c;
        for (k = 0; k < 2u; k++) {
            cmd(0xC0);
            for (i = 0; i < 6u; i++) {
                while (!(sys() & 0x40u))
                    now += 10u;
                id[k][i] = zxw_in(0x7F, now);
            }
            until_intrq(1000u);
        }
        c = 0xFFFFu;
        for (i = 0; i < 8u; i++) {
            uint32_t b;
            c ^= (uint32_t)(i < 3u ? 0xA1u : i == 3u ? 0xFEu : id[0][i - 4u]) << 8;
            for (b = 0; b < 8u; b++)
                c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) & 0xFFFFu : (c << 1) & 0xFFFFu;
        }
        printf("  READ ADDRESS: %02X %02X %02X %02X, then sector %u\n", id[0][0], id[0][1], id[0][2], id[0][3], id[1][2]);
        check(id[0][0] == 0u && id[0][1] == 0u && id[0][3] == 1u && id[0][4] == (c >> 8) && id[0][5] == (c & 0xFFu) &&
              id[1][2] == zxw_at_slot((zxw_slot(id[0][2]) + 1u) % 16u) && zxw.sec == 0u,
              "READ ADDRESS: the next IDs in TR-DOS's order (track 0, side 0 as TR-DOS writes it, size 1, CRC), the sector register the track");
    }
    {                                    /* READ SECTOR 1 of logical track 1 (cylinder 0, side 1): the disk's file */
        uint8_t got[256];
        uint32_t t0 = 0, tl = 0;
        zxw_out(0x5F, 1, now);
        cmd(0x80);
        for (i = 0; i < 256u; i++) {
            while (!(sys() & 0x40u))
                now += 10u;
            if (!i) t0 = now;
            tl = now;
            got[i] = zxw_in(0x7F, now);
        }
        ok = (st() & 1u) != 0u;          /* (busy still: its CRC passing) */
        until_intrq(10000u);
        check(!memcmp(got, disk + 16u * 256u, 256) && tl - t0 >= 255u * ZXW_BYTE && tl - t0 < 255u * ZXW_BYTE + 3000u &&
              ok && !(st() & 0x1Fu), "READ SECTOR: the image's bytes, 32 us apart, busy till the CRC has passed");
    }
    {                                    /* WRITE SECTOR 2 of logical track 1, then read back */
        uint8_t back[256];
        zxw_out(0x5F, 2, now);
        cmd(0xA0);
        for (i = 0; i < 256u; i++) {
            while (!(sys() & 0x40u))
                now += 10u;
            zxw_out(0x7F, (uint8_t)(i ^ 0x5Au), now);
        }
        until_intrq(10000u);
        cmd(0x80);
        for (i = 0; i < 256u; i++) {
            while (!(sys() & 0x40u))
                now += 10u;
            back[i] = zxw_in(0x7F, now);
        }
        until_intrq(10000u);
        for (i = 0, ok = 1; i < 256u; i++)
            ok &= back[i] == (uint8_t)(i ^ 0x5Au);
        memcpy(copy, disk, sizeof copy);
        check(ok && zx_fdc.dirty && !memcmp(copy, disk, sizeof copy),
              "WRITE SECTOR: read back as written, kept over the image (the image unchanged)");
    }
    zxw_out(0x5F, 17, now);              /* (no sector 17: RECORD NOT FOUND after 5 turns) */
    cmd(0x80);
    t = until_intrq(10u * ZXW_TURN);
    check(t >= 5u * ZXW_TURN && (st() & 0x10u), "READ SECTOR of no such sector: RECORD NOT FOUND, 5 turns on");
    now += 16u * ZXW_TURN;               /* (idle: the head unloads) */
    check((st() & 0x80u) && !zxw.hld, "15 turns idle: the head unloaded, NOT READY");
    zxw_out(0x5F, 1, now);
    cmd(0x80);
    check((sys() & 0x80u) && (st() & 0x81u) == 0x80u, "a READ SECTOR with the head unloaded: ended at once, NOT READY");
    cmd(0xD8);
    check((sys() & 0x80u) && !(st() & 1u) && (st() & 0x04u), "FORCE INTERRUPT (I3): INTRQ at once, a type I's status (track 0)");
    cmd(0x08);                           /* (RESTORE, h: the head loaded) */
    until_intrq(100000u);
    {                                    /* WRITE TRACK, no byte given (TR-DOS writes a keyword's code there at times) */
        uint32_t before = zxf_nram;
        cmd(0xF8);
        ok = (st() & 1u) != 0u;
        t = until_intrq(3u * ZXW_TURN);
        check(ok && t <= ZXW_TURN + 200u && (st() & 0x05u) == 0x04u && zxf_nram == before,
              "WRITE TRACK with no byte given: ended at the index pulse, LOST DATA, nothing written");
    }
    zxw_out(0x5F, 1, now);               /* READ SECTOR, its bytes not read: LOST DATA, ended after the sector */
    cmd(0x80);
    t = until_intrq(3u * ZXW_TURN);
    check(t <= ZXW_TURN + 300u * ZXW_BYTE && (st() & 0x05u) == 0x04u,
          "READ SECTOR whose bytes are not read: LOST DATA, ended when the sector has passed");
    nfiles = rd(argv[4], files, sizeof files);
    check(nfiles > 0 && zx_fdc_is_trd(files, (uint32_t)nfiles) == 1, "the files' disk (game: 1000 B at 32768, data: 3000 B at 40000)");
    if (argc >= 6 && rd(argv[5], tr, sizeof tr) == 16384) {   /* the owner's TR-DOS: the disk booted */
        const uint8_t *roms[4] = {r0, r1, tr, 0};
        snprintf(p, sizeof p, "%s/128-0.rom", argv[1]);
        rd(p, r0, sizeof r0);
        snprintf(p, sizeof p, "%s/128-1.rom", argv[1]);
        rd(p, r1, sizeof r1);
        zx_fdc_insert(disk, (uint32_t)n);
        zxl_reset_roms(ZXK_PENT, roms);
        zx_beta_boot();
        frames(400);
        printf("  TR-DOS booted ZX/FM's disk: border %u, pc %04X\n", zx.border, zx.cpu.pc);
        check(zx.beta_on && zx.border == 2u && !zx.beta_in, "the Pentagon, TR-DOS from its start: the disk's boot run (10 BORDER 2: red)");
        typeline("BORDER 5");
        typeline("RANDOMIZE USR 15616");
        typeline("RUN");
        check(zx.border == 2u && pk(23610) == 0xFFu && pk2(23621) == 10u,
              "TR-DOS 5.04's prompt: RUN typed runs \"boot\" (0 OK, 10:1, the border red)");
    } else
        printf("the Pentagon booting the disk: skipped (no TR-DOS ROM)\n");
    trd_session(0);
    check(fp_get(0, "boot: border") == 2u && fp_get(0, "boot: CHANS") == 0x5D26u && fp_get(0, "boot: CURCHL") == 0x5D26u &&
          fp_get(0, "boot: PROG") == 0x5D3Bu && fp_get(0, "boot: report (ERR_NR)") == 0xFFu && fp_get(0, "boot: PPC") == 10u &&
          fp_get(0, "boot: 5CC2 (C9)") == 0xC9u && fp_get(0, "boot: 5D0E") == 0xFEu && fp_get(0, "boot: 5D17") == 0xAAu,
          "ZX/FM's TR-DOS: the boot (TR-DOS's 112 bytes before the channels: CHANS 5D26, PROG 5D3B; \"boot\" run: 0 OK, 10:1)");
    check(fp_get(0, "LOAD CODE: the bytes at 32768") == 1u && fp_get(0, "LOAD CODE: PPC") == 10u &&
          fp_get(0, "LOAD CODE: SUBPPC") == 1u && fp_get(0, "LOAD CODE: 5CF4-5CF5 the next sector") == 0x0105u &&
          fp_get(0, "LOAD CODE: 5D0F-5D10") == 0xFF00u && fp_get(0, "LOAD CODE: 5D1E") == 1u,
          "ZX/FM's TR-DOS: 10 RANDOMIZE USR 15619: REM : LOAD \"game\" CODE (its bytes; 0 OK, 10:1; the next sector 1/5)");
    check(fp_get(0, "LOAD CODE at: the bytes at 50000") == 1u && fp_get(0, "LOAD CODE at: SUBPPC") == 1u &&
          fp_get(0, "a file not there: report") == 0xFFu && fp_get(0, "a file not there: 5D0F-5D10") == 1u,
          "ZX/FM's TR-DOS: LOAD \"data\" CODE 50000 typed; a file not there: no error, the program going on");
    check(fp_get(0, "05: back") == 1u && fp_get(0, "05: A") == 0xFFu && fp_get(0, "05: BC") == 1u && fp_get(0, "05: DE") == 0x0100u &&
          fp_get(0, "05: 5CF4-5CF5") == 0x0102u && fp_get(0, "0A: back") == 1u && fp_get(0, "0A: 5D1E") == 1u &&
          fp_get(0, "0E A=3: the bytes") == 1u && fp_get(0, "0E A=3: DE") == 0xD064u && fp_get(0, "05: IX") == 0x1234u,
          "ZX/FM's TR-DOS: 0x3D13's 05 (2 sectors; BC the word at 5D0F, left 1), 08, 13, 0A (found: 1), 0E (A 3: 100 bytes at D000)");
    check(fp_get(0, "prompt: LOAD CODE's bytes") == 1u && fp_get(0, "prompt: RETURN's report") == 0xFFu &&
          fp_get(0, "prompt: RETURN's line") == 20u && fp_get(0, "prompt: RETURN at once: SEED (BC 0x10)") == 0x10u &&
          fp_get(0, "prompt: RUN \"boot\": border") == 2u && fp_get(0, "prompt: RUN \"boot\": line") == 10u,
          "ZX/FM's TR-DOS: its prompt (15616): CAT, LIST, LOAD CODE, B>, RETURN back to the program (line 20), RUN \"boot\"");
    if (argc >= 6 && rd(argv[5], tr, sizeof tr) == 16384) {   /* the same session on TR-DOS 5.04: every item the same */
        uint32_t i, same = 1;
        snprintf(p, sizeof p, "%s/128-0.rom", argv[1]);
        rd(p, r0, sizeof r0);
        snprintf(p, sizeof p, "%s/128-1.rom", argv[1]);
        rd(p, r1, sizeof r1);
        trd_session(1);
        for (i = 0; i < fpn[0] && i < fpn[1]; i++)
            if (fp[0][i].v != fp[1][i].v) {
                printf("  differs: %-48s ZX/FM %08X  TR-DOS 5.04 %08X\n", fp[0][i].what, fp[0][i].v, fp[1][i].v);
                same = 0;
            }
        for (i = 0; !same && i < scr_n[0] && i < scr_n[1]; i++)
            if (strcmp(scr_txt[0][i], scr_txt[1][i]))
                printf("  screen %u: ZX/FM %s\n           5.04  %s\n", i, scr_txt[0][i], scr_txt[1][i]);
        check(same && fpn[0] == fpn[1], "ZX/FM's TR-DOS against TR-DOS 5.04: the same session, every item the same");
    } else
        printf("ZX/FM's TR-DOS against TR-DOS 5.04: skipped (no TR-DOS ROM)\n");
    check(trd_stream_check(), "ZX/FM's TR-DOS: OPEN #4,\"f\",W, PRINT #4, CLOSE #4: a file of kind # as 5.03 writes it (16 sectors, 2000, its length; HELLO and ENTER); OPEN ,R and INPUT #4 read it back");
    {                                    /* ZX/FM's SAVE, alone and against 5.03's */
        uint32_t own[4], ref[4];
        uint8_t cat[256];
        trd_save_session(0, own);
        zxw_sector(0, 0, 1, cat);
        {
            uint8_t s9[256];
            zxw_sector(0, 0, 9, s9);
            check(erase_cat[3u * 16u] == 1u && !memcmp(erase_cat + 5u * 16u, "cc      C", 9) && erase_cat[9u * 16u] == 0u &&
                  erase_s9[0xF4] == 1u && erase_s9[0xE4] == 9u && erase_s9[0xE1] == save_cat[9u * 16u + 14u] &&
                  erase_s9[0xE2] == save_cat[9u * 16u + 15u],
                  "ZX/FM's TR-DOS: ERASE (a file in the middle marked deleted; the last one's room back), NEW (a file renamed)");
            check(!memcmp(cat + 3u * 16u, "v       B", 9) && !memcmp(cat + 4u * 16u, "cc      C", 9) && cat[3u * 16u + 14u] == 1u &&
                  cat[3u * 16u + 15u] == 2u && s9[0xF4] == 0u && s9[0xE4] == 9u &&
                  (s9[0xE5] | (uint32_t)s9[0xE6] << 8) == (erase_s9[0xE5] | (uint32_t)erase_s9[0xE6] << 8) + 1u - 3u,
                  "ZX/FM's TR-DOS: MOVE (w's sector back, the files after it moved up; then 0B's 3 sectors)");
        }
        memcpy(cat, save_cat, sizeof cat);
        check(!memcmp(cat + 3u * 16u, "w       B\x13\x00\x0D\x00\x01\x01\x02", 16) && !memcmp(cat + 4u * 16u, "v       B", 9) &&
              !memcmp(cat + 5u * 16u, "c       C\x00\x80\x2C\x01\x02", 14) && !memcmp(cat + 6u * 16u, "s       C\x00\x40\x00\x1B\x1B", 14) &&
              !memcmp(cat + 7u * 16u, "big     C\x00\x60\x10\x27\x28", 14) &&
              !memcmp(cat + 8u * 16u, "p       C\x00\x80\x64\x00\x01", 14) && !memcmp(cat + 9u * 16u, "z       C\x00\x80\x0A\x00\x01", 14) &&
              own[3] == 0x0100u,
              "ZX/FM's TR-DOS: SAVE (LINE, no LINE, CODE, SCREEN$ and 40 sectors over tracks, waiting for the changes' room; a name there refused; at the prompt), 0x3D13's 0B");
        {                                /* FORMAT: track 0 anew (5.03's sector 9, but two sides: 16, 2544 free) */
            static const uint8_t S9[32] = {0, 0, 1, 0x16, 0, 0xF0, 0x09, 0x10, 0, 0, ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', 0, 0,
                                           'n', 'e', 'w', 'd', 'i', 's', 'k', ' ', 0, 0, 0};
            uint8_t s9[256], c1[256], z[256];
            trd_reset(0, files);
            typeline("RANDOMIZE USR 15619: REM : FORMAT \"newdisk\"");
            zxw_sector(0, 0, 9, s9);
            zxw_sector(0, 0, 1, c1);
            memset(z, 0, sizeof z);
            check(!memcmp(s9 + 0xE0, S9, 32) && !memcmp(c1, z, 256), "ZX/FM's TR-DOS: FORMAT \"newdisk\" (the catalogue empty, sector 9 as 5.03's for two sides)");
        }
        if (argc >= 7 && rd(argv[6], tr3, sizeof tr3) == 16384) {
            snprintf(p, sizeof p, "%s/128-0.rom", argv[1]);
            rd(p, r0, sizeof r0);
            snprintf(p, sizeof p, "%s/128-1.rom", argv[1]);
            rd(p, r1, sizeof r1);
            trd_save_session(tr3, ref);
            printf("  SAVE's disk: ZX/FM %08X %08X %08X, 5.03 %08X %08X %08X\n", own[0], own[1], own[2], ref[0], ref[1], ref[2]);
            check(own[0] == ref[0] && own[1] == ref[1] && own[2] == ref[2] && own[3] == ref[3],
                  "ZX/FM's SAVE against TR-DOS 5.03's: the catalogue, sector 9, every file's bytes the same");
        } else
            printf("ZX/FM's SAVE against TR-DOS 5.03's: skipped (no TR-DOS 5.03 ROM)\n");
    }
    if (argc >= 7 && rd(argv[6], tr3, sizeof tr3) == 16384) {   /* TR-DOS 5.03's SAVE: the file in the catalogue */
        const uint8_t *roms[4] = {r0, r1, tr3, 0};
        uint8_t cat[256];
        snprintf(p, sizeof p, "%s/128-0.rom", argv[1]);
        rd(p, r0, sizeof r0);
        snprintf(p, sizeof p, "%s/128-1.rom", argv[1]);
        rd(p, r1, sizeof r1);
        zx_fdc_insert(files, (uint32_t)nfiles);
        zxl_reset_roms(ZXK_PENT, roms);
        zx_beta_boot();
        frames(500);
        typeline("10 PRINT 1");
        typeline("RANDOMIZE USR 15619: REM : SAVE \"v\"");
        check(!zxw_sector(0, 0, 1, cat) && !memcmp(cat + 3u * 16u, "v       B", 9) && pk(23610) == 0xFFu && !zx.beta_in,
              "TR-DOS 5.03: SAVE \"v\" (the file the catalogue's fourth, back to BASIC)");
    } else
        printf("TR-DOS 5.03's SAVE: skipped (no TR-DOS 5.03 ROM)\n");
    if (getenv("ZXFM_CORPUS")) {          /* the corpus's TR-DOS disks booted on ZX/FM's TR-DOS and on 5.04: a report */
        const char *root = getenv("ZXFM_CORPUS");
        static char stk[8][2048];
        uint32_t ns = 1, nd = 0;
        snprintf(stk[0], sizeof stk[0], "%s", root);
        printf("the corpus's TR-DOS disks after 30 s (ZX/FM's TR-DOS | TR-DOS 5.04):\n");
        while (ns && nd < 24u) {
            char dir[2048];
            DIR *dp;
            struct dirent *de;
            snprintf(dir, sizeof dir, "%s", stk[--ns]);
            if (!(dp = opendir(dir)))
                continue;
            while ((de = readdir(dp)) != 0 && nd < 24u) {
                char path[4200];
                size_t l = strlen(de->d_name);
                int k, cn;
                if (de->d_name[0] == '.')
                    continue;
                snprintf(path, sizeof path, "%.2047s/%.255s", dir, de->d_name);
                {
                    DIR *sub = opendir(path);   /* (a folder: walked too) */
                    if (sub) {
                        closedir(sub);
                        if (ns < 8u) snprintf(stk[ns++], sizeof stk[0], "%.2000s", path);
                        continue;
                    }
                }
                if (l < 5 || (strcmp(de->d_name + l - 4, ".trd") && strcmp(de->d_name + l - 4, ".scl")))
                    continue;
                if ((cn = rd(path, cdisk, sizeof cdisk)) <= 0)
                    continue;
                nd++;
                printf("  %-40.40s", de->d_name);
                for (k = 0; k < (argc >= 6 ? 2 : 1); k++) {
                    const uint8_t *roms0[4] = {zxfm48_rom, zxfm48_rom, zxfmtrd_rom, 0}, *roms1[4] = {r0, r1, tr, 0};
                    disk_in(cdisk, (uint32_t)cn);
                    zxl_reset_roms(ZXK_PENT, k ? roms1 : roms0);
                    if (!k) zxos_font(zxfm_rom_font);
                    zx_beta_boot();
                    frames(1500);
                    printf(" %s %-22s", k ? "|" : "", zx.cpu.pc >= 0x4000u ? "running in RAM" : zx.beta_in ? "in TR-DOS (its prompt?)" :
                           pk(23610) != 0xFFu ? "BASIC: a report" : "BASIC");
                }
                printf("\n");
            }
            closedir(dp);
        }
    }
    printf(fails ? "beta (host): %d FAILED\n" : "beta (host): ok\n", fails);
    (void)argv[2];
    return fails ? 1 : 0;
}
