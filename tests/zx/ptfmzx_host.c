/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* ptfmzx_host.c: PT/FM/ZX's player (programs/ptfmzx/player.asm, assembled at 8000 by tests/zx/run.sh into
 * ptfmzx_run.h) on the Z80 core, a flat 64 KB, against tools/ptfmzx.py's reference player: the song at C000, INIT,
 * then PLAY a frame at a time; the AY's registers it writes (FFFD selects, BFFD writes) frame by frame the same as the
 * reference's lines (R0-R12 each frame, R13 only when set). Also the most T-states a PLAY took.
 * With a third argument the song as the AY plays it (zxay.h, the 128K's frames and clock), a mono WAV at 44,100 Hz.
 *   ptfmzx_host SONG.pfz REGS.txt [OUT.wav]     (REGS.txt: ptfmzx.py SONG.txt --regs REGS.txt)
 * --pack: the editor's song (programs/ptfmzx/song.asm, ptfmzx_pack.h): the .pfz unpacked from 4000 into the song, then
 * packed at 5B00: the same bytes again.
 *   ptfmzx_host --pack SONG.pfz */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static uint8_t mem[65536];
static uint8_t ay_sel[2], ay[2][16], ay_set[2][16], ay_chip;   /* (TurboSound: FFFD 0xFF the first chip, 0xFE the second) */

#define Z80_CONT_M1(a)    (t += 4)
#define Z80_CONT_RD(a, n) (t += (n))
#define Z80_CONT_WR(a, n) (t += (n))
#define Z80_CONT_NR(a, n) (t += (n))
#define Z80_CONT_NW(a, n) (t += (n))
#define Z80_RD(a)         (mem[(a)])
#define Z80_WR(a, v)      (mem[(a)] = (uint8_t)(v))
#define Z80_IN(p)         (t += 4, 0xFF)
#define Z80_OUT(p, v)     (t += 4, ay_out((p), (uint8_t)(v)))
#define Z80_HOOK_M1()     do { if (pc == 0u) t_end = t; } while (0)
static void ay_out(uint32_t p, uint8_t v)
{
    if ((p & 0xC002u) == 0xC000u) { if (v >= 0xFEu) ay_chip = (uint8_t)(0xFFu - v); else ay_sel[ay_chip] = v; }
    else if ((p & 0xC002u) == 0x8000u && ay_sel[ay_chip] < 16u) { ay[ay_chip][ay_sel[ay_chip]] = v; ay_set[ay_chip][ay_sel[ay_chip]] = 1; }
}
#include "z80/z80_core.h"
#include "ptfmzx_run.h"
#include "ptfmzx_pack.h"
#include "zx/zxay.h"

/* the WAV: the 128K's frame 70,908 T at 3,546,900 Hz; the registers written at each frame's start */
#define W_FRAME 70908u
#define W_HZ 3546900u
#define W_RATE 44100u
static zx_ay_t way[2];
static zxay_ev_t wev[2][16];
static uint32_t wev_n[2], w_chips = 1;
static uint64_t w_half_at;               /* the next half's start, Q8 T-states */
static uint32_t w_frames;
static FILE *wf;
static uint32_t w_samples;
static int32_t w_peak;
static void w_half(void)
{
    int32_t out[ZXAY_N], side[ZXAY_N], out2[ZXAY_N], side2[ZXAY_N];
    int16_t s[ZXAY_N];
    uint32_t i;
    zxay_half(&way[0], wev[0], wev_n[0], out, side);
    wev_n[0] = 0;
    if (w_chips > 1u) {
        zxay_half(&way[1], wev[1], wev_n[1], out2, side2);
        wev_n[1] = 0;
        for (i = 0; i < ZXAY_N; i++) out[i] += out2[i];
    }
    for (i = 0; i < ZXAY_N; i++) {
        int32_t v = out[i];
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        if (v > w_peak) w_peak = v;
        s[i] = (int16_t)v;
    }
    fwrite(s, 2, ZXAY_N, wf);
    w_samples += ZXAY_N;
}
static void w_frame(void)                /* this frame's registers into the WAV */
{
    uint64_t p_sample = ((uint64_t)W_HZ * 256u + W_RATE / 2u) / W_RATE, half = p_sample * ZXAY_N;
    uint64_t at = (uint64_t)w_frames * W_FRAME * 256u;
    uint32_t k, c;
    while (w_half_at + half <= at) { w_half(); w_half_at += half; }
    for (c = 0; c < w_chips; c++)
        for (k = 0; k < 14u; k++)
            if (ay_set[c][k]) {
                wev[c][wev_n[c]].uq8 = (uint32_t)(at - w_half_at); wev[c][wev_n[c]].reg = (uint8_t)k;
                wev[c][wev_n[c]].val = ay[c][k]; wev_n[c]++;
            }
    w_frames++;
}

static z80_t z;
static int32_t call(uint16_t at, uint16_t hl)      /* at with HL, back to 0000 (DI): its T-states */
{
    z.pc = at;
    z.hl.w = hl;
    z.sp.w = 0xFFF0;
    mem[0xFFF0] = 0; mem[0xFFF1] = 0;
    z.iff1 = z.iff2 = 0;
    z.halted = 0;
    z.t = 0;
    z80_exec(&z, 20000000);
    return z.pc == 1u ? z.t : -1;
}

static int pack_test(const char *path)
{
    static uint8_t want[0x2500];
    FILE *f = fopen(path, "rb");
    size_t n;
    uint32_t end, i;
    if (!f) { printf("FAILED: no %s\n", path); return 1; }
    n = fread(want, 1, sizeof want, f);
    fclose(f);
    memset(mem, 0, sizeof mem);
    memcpy(mem, ptfmzx_pack, sizeof ptfmzx_pack);
    mem[0] = 0xF3;
    memcpy(mem + 0x4000, want, n);
    z80_tables();
    z80_reset(&z);
    z.type = Z80_NMOS; z.bus = 0xFF; z.int_len = 0;
    if (call(PP_SM_UNPACK, 0x4000) < 0) { printf("FAILED: SM_UNPACK did not come back\n"); return 1; }
    memset(mem + 0x4000, 0, n);
    if (call(PP_SM_PACK, 0) < 0) { printf("FAILED: SM_PACK did not come back\n"); return 1; }
    end = z.hl.w;
    for (i = 0; i < n && i < end - 0x5B00u && mem[0x5B00u + i] == want[i]; i++) ;
    printf("PT/FM/ZX's song in memory, %s: unpacked and packed again: %u bytes, %s%s\n",
           strrchr(path, '/') ? strrchr(path, '/') + 1 : path, end - 0x5B00u,
           (i == n && end - 0x5B00u == n) ? "the same" : "UNLIKE", (i == n && end - 0x5B00u == n) ? "" : "  FAILED");
    if (i != n || end - 0x5B00u != n) {
        printf("  first difference at %u: %02X, the original %02X\n", i, mem[0x5B00u + i], i < n ? want[i] : 0);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--pack")) return pack_test(argv[2]);
    static char line[256];
    FILE *f;
    size_t n;
    unsigned frame = 0, bad = 0, i;
    int32_t most = 0, tt;
    if (argc < 3) { fprintf(stderr, "ptfmzx_host SONG.pfz REGS.txt\n"); return 2; }
    memcpy(mem, ptfmzx_run, sizeof ptfmzx_run);
    mem[0] = 0xF3;                       /* (DI, where the calls return) */
    if (!(f = fopen(argv[1], "rb"))) { printf("FAILED: no %s\n", argv[1]); return 1; }
    n = fread(mem + 0xC000, 1, 0x3F00, f);
    fclose(f);
    z80_tables();
    z80_reset(&z);
    z.type = Z80_NMOS; z.bus = 0xFF; z.int_len = 0;
    if (call(PR_PFZ_INIT, 0xC000) < 0) { printf("FAILED: INIT did not come back\n"); return 1; }
    for (i = 0; i < 32u; i++) if (ay_set[i >> 4][i & 15u]) { printf("FAILED: INIT wrote the AY\n"); return 1; }
    w_chips = mem[0xC004] == 6u ? 2u : 1u;
    if (!(f = fopen(argv[2], "r"))) { printf("FAILED: no %s\n", argv[2]); return 1; }
    if (argc > 3) {
        static const uint8_t h0[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x44\xAC\0\0\x88\x58\x01\0\x02\0\x10\0data\0\0\0\0";
        if (!(wf = fopen(argv[3], "wb"))) { printf("FAILED: no %s\n", argv[3]); return 1; }
        fwrite(h0, 1, 44, wf);
        zxay_init(&way[0], 32u * 256u, (uint32_t)(((uint64_t)W_HZ * 256u + W_RATE / 2u) / W_RATE));
        zxay_init(&way[1], 32u * 256u, (uint32_t)(((uint64_t)W_HZ * 256u + W_RATE / 2u) / W_RATE));
    }
    while (fgets(line, sizeof line, f)) {
        unsigned want[2][14], k = 14, c, ok = 1;
        char r13[2][4], *s = line;
        int used;
        for (c = 0; c < w_chips; c++, s += used) {
            used = 0;
            if (sscanf(s, "%x %x %x %x %x %x %x %x %x %x %x %x %x %3s%n", &want[c][0], &want[c][1], &want[c][2],
                       &want[c][3], &want[c][4], &want[c][5], &want[c][6], &want[c][7], &want[c][8], &want[c][9],
                       &want[c][10], &want[c][11], &want[c][12], r13[c], &used) != 14) ok = 0;
        }
        if (!ok) break;
        memset(ay_set, 0, sizeof ay_set);
        tt = call(PR_PFZ_PLAY, 0);
        if (tt < 0) { printf("FAILED: PLAY did not come back at frame %u\n", frame); return 1; }
        if (tt > most) most = tt;
        if (wf) w_frame();
        if (ay_chip) { printf("FAILED: PLAY left the second chip picked at frame %u\n", frame); return 1; }
        for (c = 0; c < w_chips && k == 14u; c++) {
            for (k = 0; k < 13u; k++)
                if (!ay_set[c][k] || ay[c][k] != want[c][k]) break;
            if (k == 13u) {
                if (r13[c][0] == '-' ? ay_set[c][13] : (!ay_set[c][13] || ay[c][13] != (unsigned)strtol(r13[c], 0, 16))) k = 13;
                else k = 14;
            }
        }
        for (c = w_chips; c < 2u; c++)
            for (i = 0; i < 14u; i++) if (ay_set[c][i]) k = 15;
        if (k != 14u) {
            if (bad++ < 5) {
                printf("  frame %u: chip %u R%u", frame, c, k);
                printf("  player:");
                for (c = 0; c < 2u; c++) for (i = 0; i < 14u; i++) printf(" %s%02X", ay_set[c][i] ? "" : "_", ay[c][i]);
                printf("  reference: %s", line);
            }
        }
        frame++;
    }
    fclose(f);
    if (wf) {
        uint8_t b[4];
        uint32_t bytes = w_samples * 2u, k;
        fseek(wf, 4, SEEK_SET);
        for (k = 0; k < 4u; k++) b[k] = (uint8_t)((36u + bytes) >> (8 * k));
        fwrite(b, 1, 4, wf);
        fseek(wf, 40, SEEK_SET);
        for (k = 0; k < 4u; k++) b[k] = (uint8_t)(bytes >> (8 * k));
        fwrite(b, 1, 4, wf);
        fclose(wf);
        printf("  %s: %.1f s, peak %d\n", argv[3], w_samples / (double)W_RATE, w_peak);
    }
    printf("PT/FM/ZX's player, %s (%u bytes): %u frames, %u unlike the reference's; PLAY at most %d T-states%s\n",
           strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1], (unsigned)n, frame, bad, most,
           bad || !frame ? "  FAILED" : "");
    return bad || !frame;
}
