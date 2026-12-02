/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* census.c: which parts of the original ROMs programs use (specs/rom.md, the census): each tape or snapshot given run on
 * the reference ROMs (ZXFM_REFS, test references only), every ROM address entered from code in RAM (a call, a jump, a
 * return, the interrupt) and every ROM byte read by code in RAM logged; the list ordered by how many programs use each:
 * the entry points ZX/FM's own ROMs must serve first, and the programs that read the ROM's own bytes.
 *   census ROMDIR OUT.txt FILE...      (.tap .tzx: LOAD "" on the 48K and the 128K's Tape Loader; .sna .z80: loaded) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint32_t census_pc, census_prev = 0xFFFFu, census_on;
#define CENSUS_RAM(pc) ((pc) >= 0x4000u && !((pc) >= 0x5B00u && (pc) < 0x5C00u))   /* (code in RAM: not the 128's own
                                         * paging routines, which it keeps at 0x5B00) */
static void census_m1(uint32_t pc);
static void census_rd(uint32_t a);
#define ZX_TRACE_M1(z, pc_, t_) census_m1(pc_)
#define ZX_TRACE_RD(a) census_rd(a)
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
static uint32_t fast_n;
#define ZXL_FAST(k) ((k) < fast_n)
#include "zx/zxlive.h"

enum { ROM_48, ROM_128_0, ROM_128_1, ROM_OTHER, ROMS };
static const char *const ROM_NAME[ROMS] = {"48K", "128K ROM 0", "128K ROM 1 (48 BASIC)", "other"};
static uint8_t rom48[16384], rom0[16384], rom1[16384];
static uint8_t used_e[ROMS][16384], used_d[ROMS][16384];   /* (this program's) */
static uint32_t progs_e[ROMS][16384], progs_d[ROMS][16384], hits_e[ROMS][16384];
static const char *first_e[ROMS][16384], *first_d[ROMS][16384];
static uint32_t nprog;

static uint32_t rom_now(void)
{
    if (zx.rd[0] == zx_mem[0])
        return zx.model == ZX_48K ? ROM_48 : ROM_128_0;
    if (zx.rd[0] == zx_mem[ZX_ROM1])
        return ROM_128_1;
    return ROM_OTHER;
}
static void census_m1(uint32_t pc)
{
    if (census_on && pc < 0x4000u && CENSUS_RAM(census_prev)) {
        uint32_t r = rom_now();
        used_e[r][pc] = 1;
        hits_e[r][pc]++;
    }
    census_prev = pc;
    census_pc = pc;
}
static void census_rd(uint32_t a)
{
    a &= 0xFFFFu;
    if (census_on && a < 0x4000u && CENSUS_RAM(census_pc))
        used_d[rom_now()][a] = 1;
}

static void halves(uint32_t n) { int16_t b[ZXB_N]; while (n--) zxl_half(b); }
static void frames(uint32_t f)
{
    halves((uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u);
}
static void type_and_wait(const char *s)
{
    zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active)
        frames(1);
}
static void key(uint32_t k, uint32_t f) { zxk_set(&zxl.keys_in, k, 1); frames(f); zxk_clear(&zxl.keys_in); frames(5); }

static void run_on(void)                 /* the program running: a minute, keys now and then (a title waiting for one) */
{
    static const uint32_t KEYS[] = {ZK_SPACE, ZK_ENTER, ZK_1, ZK_0, ZK_SPACE, ZK_5, ZK_8, ZK_SPACE};
    uint32_t k;
    for (k = 0; k < 12u; k++) {
        frames(250);
        key(KEYS[k % 8u], 3);
    }
}
static void one(const char *path, int m128)
{
    static uint8_t d[300000];
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path, *dot = strrchr(base, '.');
    FILE *f = fopen(path, "rb");
    uint32_t n, r, a, tapeish = dot && (!strcmp(dot, ".tap") || !strcmp(dot, ".TAP") || !strcmp(dot, ".tzx") || !strcmp(dot, ".TZX"));
    static char names[64][96];
    if (!f) { printf("%s: not there\n", path); return; }
    n = (uint32_t)fread(d, 1, sizeof d, f);
    fclose(f);
    memset(used_e, 0, sizeof used_e);
    memset(used_d, 0, sizeof used_d);
    census_on = 0;
    if (tapeish) {
        if (m128) {
            zxl_reset_model(ZX_128K, rom0, rom1);
            frames(150);
        } else {
            zxl_reset(rom48);
            frames(150);
        }
        if (zx_tape_insert(d, n)) { printf("%s: not a tape\n", base); return; }
        census_on = 1;
        if (m128)
            key(ZK_ENTER, 3);            /* (the menu's first item: Tape Loader) */
        else
            type_and_wait("LOAD \"\"\n");
    } else {
        int mm = zx_snap_model(d, n);
        if (mm < 0) { printf("%s: not a snapshot\n", base); return; }
        if (mm == ZXK_48K || mm == ZXK_16K) zxl_reset(rom48); else zxl_reset_model(ZX_128K, rom0, rom1);
        frames(20);
        if (zx_snap_load(d, n)) { printf("%s: not loaded\n", base); return; }
        census_on = 1;
    }
    run_on();
    census_on = 0;
    snprintf(names[nprog % 64u], sizeof names[0], "%s%s", base, tapeish ? (m128 ? " (128K)" : " (48K)") : "");
    for (r = 0; r < ROMS; r++)
        for (a = 0; a < 16384u; a++) {
            if (used_e[r][a]) { if (!progs_e[r][a]) first_e[r][a] = names[nprog % 64u]; progs_e[r][a]++; }
            if (used_d[r][a]) { if (!progs_d[r][a]) first_d[r][a] = names[nprog % 64u]; progs_d[r][a]++; }
        }
    nprog++;
    printf("%s%s: run (pc %04x, tape %u of %u blocks)\n", base, tapeish ? (m128 ? " on the 128K" : " on the 48K") : "",
           zx.cpu.pc, zx_tape.loaded, zx_tape.blocks);
}

int main(int argc, char **argv)
{
    char p[1024];
    FILE *f, *o;
    int i;
    uint32_t r, a;
    if (argc < 4) { fprintf(stderr, "usage: census ROMDIR OUT.txt FILE...\n"); return 3; }
    snprintf(p, sizeof p, "%s/48.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(rom48, 1, 16384, f) != 16384) return 3; fclose(f);
    snprintf(p, sizeof p, "%s/128-0.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(rom0, 1, 16384, f) != 16384) return 3; fclose(f);
    snprintf(p, sizeof p, "%s/128-1.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(rom1, 1, 16384, f) != 16384) return 3; fclose(f);
    z80_tables();
    for (i = 3; i < argc; i++) {
        const char *dot = strrchr(argv[i], '.');
        int tapeish = dot && (dot[1] == 't' || dot[1] == 'T');
        one(argv[i], 0);
        if (tapeish)
            one(argv[i], 1);
    }
    o = fopen(argv[2], "w");
    if (!o) return 3;
    fprintf(o, "# the census: %u runs; ROM addresses entered from RAM (programs, hits, the first program), then ROM bytes\n"
               "# read by code in RAM (ranges: programs)\n", nprog);
    for (r = 0; r < ROMS; r++) {
        uint32_t cnt = 0;
        for (a = 0; a < 16384u; a++) cnt += progs_e[r][a] != 0;
        if (!cnt) continue;
        fprintf(o, "\n## %s: entries (%u addresses)\n", ROM_NAME[r], cnt);
        for (;;) {                       /* (by programs, then hits) */
            uint32_t best = 0x10000u;
            for (a = 0; a < 16384u; a++)
                if (progs_e[r][a] && (best == 0x10000u || progs_e[r][a] > progs_e[r][best] ||
                                      (progs_e[r][a] == progs_e[r][best] && hits_e[r][a] > hits_e[r][best])))
                    best = a;
            if (best == 0x10000u) break;
            fprintf(o, "%04X  programs %u  hits %u  first %s\n", best, progs_e[r][best], hits_e[r][best], first_e[r][best]);
            progs_e[r][best] = 0;
        }
        fprintf(o, "\n## %s: data read by code in RAM\n", ROM_NAME[r]);
        for (a = 0; a < 16384u; ) {
            uint32_t b = a, pr;
            if (!progs_d[r][a]) { a++; continue; }
            pr = progs_d[r][a];
            while (b < 16384u && progs_d[r][b] == pr) b++;
            fprintf(o, "%04X-%04X  programs %u  first %s\n", a, b - 1u, pr, first_d[r][a]);
            a = b;
        }
    }
    fclose(o);
    printf("census: %u runs -> %s\n", nprog, argv[2]);
    return 0;
}
