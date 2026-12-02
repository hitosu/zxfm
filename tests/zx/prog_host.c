/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* prog_host.c: ZX/FM's own programs on ZX/FM's own 128K (its ROM: no owner's ROM needed), loaded from their tapes
 * through the 128's Tape Loader, as live_host.c runs the machine (included here, its main renamed):
 *   - the demo (programs/demo): its six blocks, the logo drawn, the plasma's colours, the AY playing;
 *   - PT/FM/ZX (programs/ptfmzx): its blocks, SPACE plays the song it starts with and stops it, Q enters C-5 with the
 *     instrument, SYMBOL SHIFT + L loads a song from a tape (its name then in the song); the clipboard (SYMBOL SHIFT +
 *     G copies the track, U pastes it), the step (+ F: 2 rows an entry), a row inserted and taken out (+ Q, + A);
 *     six tracks on TurboSound (a six-track song loaded, a note on D heard on the second chip, the song playing
 *     there; + R to three tracks and back, the cells kept);
 *   prog_host OUT_DIR DEMO.tap PTFMZX.tap SONG.tap SONG6.tap */
#define main live_host_main
#include "live_host.c"
#undef main
#include "zxfm_font.h"

#define SM_BASE 0xA800u                 /* (programs/ptfmzx/build.py, song.asm) */
#define SM_PAT (SM_BASE + 19u + 128u + 16u + 31u * 130u)
#define SM_TRK (SM_PAT + 16u * 960u)

static uint8_t tape_buf[2][100000];
static uint32_t boot_tape(const char *path, int k)
{
    static uint8_t own[16384];
    FILE *f = fopen(path, "rb");
    uint32_t n, i;
    if (!f) { printf("FAILED: no %s\n", path); fails++; return 0; }
    n = (uint32_t)fread(tape_buf[k], 1, sizeof tape_buf[k], f);
    fclose(f);
    zxos_rom_make(own, zxfm_rom_font);
    zxl_reset_model(ZX_128K, own, own);
    frames(150);
    zx_tape_insert(tape_buf[k], n);
    hold_key(ZK_ENTER, NO_SHIFT, 3);
    for (i = 0; i < 40u && zx_tape.loaded < zx_tape.blocks; i++) frames(25);
    frames(10);
    return zx_tape.loaded == zx_tape.blocks ? zx_tape.blocks : 0;
}
static uint32_t pixels(uint32_t row0, uint32_t rows)     /* the pixels set in character rows row0.. */
{
    uint32_t n = 0, r, l, c, v;
    for (r = row0; r < row0 + rows; r++)
        for (l = 0; l < 8u; l++)
            for (c = 0; c < 32u; c++)
                for (v = zx_peek((uint16_t)(0x4000u | ((r & 0x18u) << 8) | (l << 8) | ((r & 7u) << 5) | c)); v; v &= v - 1u) n++;
    return n;
}
static uint32_t vols(void) { return (uint32_t)zxl.ay.reg[8] + zxl.ay.reg[9] + zxl.ay.reg[10]; }

int main(int argc, char **argv)
{
    uint32_t b;
    if (argc < 6) { fprintf(stderr, "prog_host OUT_DIR DEMO.tap PTFMZX.tap SONG.tap SONG6.tap\n"); return 3; }
    out_dir = argv[1];
    z80_tables();
    {   /* the demo (its loading screen read by its own loader at the tape's pace: the demo running, not the blocks
         * the ROM loaded, is what counts) */
        uint32_t logo, att[256] = {0}, distinct = 0, i, loud = 0, f;
        boot_tape(argv[2], 0);
        for (f = 0; f < 4000u && !(zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u); f += 10u) frames(10);
        b = zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u ? zx_tape.blocks : 0;
        printf("the demo: running %u frames after its tape's last ROM block\n", f);
        wav_n = 0;
        frames(200);
        logo = pixels(3, 4);
        for (i = 0; i < 300u; i++) { frames(1); if (vols()) loud++; }
        frames(600);                    /* (the plasma: the song's fourth position, frames 960-1280; the logo and
                                         * the scroller saying what ZX/FM is come first) */
        for (i = 0; i < 768u; i++) att[zx_peek((uint16_t)(0x5800u + i))]++;
        for (i = 0; i < 256u; i++) distinct += att[i] != 0;
        shot("prog-demo.png");
        frames(3530);                   /* (the features' page with the border's bars above and below, the song's
                                         * positions 14-15 (6-7 are the key maps'): the card's picture, img/card.png,
                                         * The Firmware Hub's (fmhub.json)) */
        shot("prog-card.png");
        printf("the demo: %u blocks loaded, the logo %u pixels, the AY sounding %u of 300 frames, the plasma %u colours, "
               "the sound rms %d\n", b, logo, loud, distinct, rms(0, wav_n));
        CHECK(b == 6 && logo > 500u && loud > 250u && distinct >= 8u && rms(0, wav_n) > 500);
    }
    {   /* PT/FM/ZX */
        uint32_t top, loud = 0, i, quiet, n0, n1;
        char name[17];
        b = boot_tape(argv[3], 0);
        frames(60);                     /* (its start: the song unpacked, the screen drawn) */
        top = pixels(0, 1);
        hold_key(ZK_Q, NO_SHIFT, 3);    /* (Q at the first row; the cursor follows the song as it plays) */
        frames(20);
        n0 = zx_peek((uint16_t)SM_PAT);
        n1 = zx_peek((uint16_t)(SM_PAT + 1u));
        hold_key(ZK_SPACE, NO_SHIFT, 3);
        for (i = 0; i < 200u; i++) { frames(1); if (vols()) loud++; }
        hold_key(ZK_SPACE, NO_SHIFT, 3);
        frames(20);
        quiet = vols();
        shot("prog-ptfmzx.png");
        printf("PT/FM/ZX: %u blocks loaded, its top line %u pixels; SPACE: the AY sounding %u of 200 frames, SPACE again: "
               "volumes %u; Q: the first cell %u %u (C-5 with instrument 1: 49 1)\n", b, top, loud, quiet, n0, n1);
        CHECK(b == 4 && top > 100u && loud > 150u && quiet == 0 && n0 == 49 && n1 == 1);
        {
            FILE *f = fopen(argv[4], "rb");
            uint32_t n = f ? (uint32_t)fread(tape_buf[1], 1, sizeof tape_buf[1], f) : 0;
            if (f) fclose(f);
            zx_tape_insert(tape_buf[1], n);
        }
        hold_key(ZK_L, ZK_SYM, 3);
        frames(100);
        for (i = 0; i < 16u; i++) name[i] = (char)zx_peek((uint16_t)(SM_BASE + i));
        name[16] = 0;
        printf("PT/FM/ZX: SYMBOL SHIFT + L with a song's tape: the song now |%s|\n", name);
        CHECK(!strcmp(name, "TEST SONG       "));
    }
    {   /* PT/FM/ZX's editing: track A copied into B; the step; a row inserted in B, then taken out */
        uint8_t a0[5], b0[5], trk[64 * 5], trk2[64 * 5];
        uint32_t i, same = 1, back = 1, n0, n2, n1;
        boot_tape(argv[3], 0);
        frames(60);
        hold_key(ZK_G, ZK_SYM, 3);
        for (i = 0; i < 7u; i++) hold_key(ZK_8, ZK_CAPS, 3);
        hold_key(ZK_U, ZK_SYM, 3);
        frames(10);
        for (i = 0; i < 64u * 5u; i++)  /* (A's rows against B's) */
            if (zx_peek((uint16_t)(SM_PAT + i / 5u * 15u + i % 5u)) != zx_peek((uint16_t)(SM_PAT + i / 5u * 15u + 5u + i % 5u)))
                same = 0;
        for (i = 0; i < 5u; i++) { a0[i] = zx_peek((uint16_t)(SM_PAT + i)); b0[i] = zx_peek((uint16_t)(SM_PAT + 5u + i)); }
        hold_key(ZK_F, ZK_SYM, 3);      /* (step 2: Q at row 0, then row 2) */
        hold_key(ZK_Q, NO_SHIFT, 3);
        hold_key(ZK_Q, NO_SHIFT, 3);
        frames(10);
        n0 = zx_peek((uint16_t)(SM_PAT + 5u));
        n2 = zx_peek((uint16_t)(SM_PAT + 30u + 5u));
        for (i = 0; i < 64u * 5u; i++) trk[i] = zx_peek((uint16_t)(SM_PAT + i / 5u * 15u + 5u + i % 5u));
        hold_key(ZK_Q, ZK_SYM, 3);      /* (the cursor at row 4: a row there, then out again) */
        frames(10);
        n1 = zx_peek((uint16_t)(SM_PAT + 5u * 15u + 5u)) == trk[4u * 5u] && !zx_peek((uint16_t)(SM_PAT + 4u * 15u + 5u));
                                        /* (row 4 blank after the insert, its note now row 5's) */
        hold_key(ZK_A, ZK_SYM, 3);
        frames(10);
        for (i = 0; i < 64u * 5u; i++) trk2[i] = zx_peek((uint16_t)(SM_PAT + i / 5u * 15u + 5u + i % 5u));
        for (i = 0; i < 63u * 5u; i++) if (trk[i] != trk2[i]) back = 0;   /* (the last row: blank after the round trip) */
        printf("PT/FM/ZX: track A pasted into B %s (row 0 %02x %02x / %02x %02x); step 2: Q at rows 0 / 2: %u %u; "
               "a row in at row 4 %s, out again: %s\n", same ? "the same" : "DIFFERENT", a0[0], a0[1], b0[0], b0[1], n0, n2,
               n1 ? "(row 4 blank, its note on row 5)" : "WRONG",
               back ? "as before" : "CHANGED");
        CHECK(same && a0[0] == b0[0] && a0[1] == b0[1] && n0 == 49 && n1 && n2 == 49 && back);
    }
    {   /* PT/FM/ZX's mark and undo: track A's rows 2-4 copied (SYMBOL SHIFT + B at row 2, + G at row 4), pasted at B's row
         * 10 (+ U); + 1 undoes the paste, + 1 again does it again */
        uint8_t a[15], b0[15], b1[15], b2[15], b3[15];
        uint32_t i, k;
#define PCELL(r, t, j) zx_peek((uint16_t)(SM_PAT + (r) * 15u + (t) * 5u + (j)))
        boot_tape(argv[3], 0);
        frames(60);
        for (i = 0; i < 15u; i++) { a[i] = PCELL(2u + i / 5u, 0u, i % 5u); b0[i] = PCELL(10u + i / 5u, 1u, i % 5u); }
        for (k = 0; k < 2u; k++) hold_key(ZK_6, ZK_CAPS, 3);
        hold_key(ZK_B, ZK_SYM, 3);
        for (k = 0; k < 2u; k++) hold_key(ZK_6, ZK_CAPS, 3);
        hold_key(ZK_G, ZK_SYM, 3);
        for (k = 0; k < 7u; k++) hold_key(ZK_8, ZK_CAPS, 3);
        for (k = 0; k < 6u; k++) hold_key(ZK_6, ZK_CAPS, 3);
        hold_key(ZK_U, ZK_SYM, 3);
        frames(5);
        for (i = 0; i < 15u; i++) b1[i] = PCELL(10u + i / 5u, 1u, i % 5u);
        hold_key(ZK_1, ZK_SYM, 3);
        frames(5);
        for (i = 0; i < 15u; i++) b2[i] = PCELL(10u + i / 5u, 1u, i % 5u);
        hold_key(ZK_1, ZK_SYM, 3);
        frames(5);
        for (i = 0; i < 15u; i++) b3[i] = PCELL(10u + i / 5u, 1u, i % 5u);
#undef PCELL
        printf("PT/FM/ZX: A's rows 2-4 marked, copied, pasted at B's row 10: %s; undone: %s; again: %s\n",
               !memcmp(a, b1, 15) ? "the same" : "DIFFERENT", !memcmp(b0, b2, 15) ? "as before" : "NOT AS BEFORE",
               !memcmp(a, b3, 15) ? "pasted again" : "NOT AGAIN");
        CHECK(!memcmp(a, b1, 15) && !memcmp(b0, b2, 15) && !memcmp(a, b3, 15) && memcmp(a, b0, 15));
    }
    {   /* PT/FM/ZX's six tracks: the second AY (TurboSound on) */
        uint32_t t6, pv, d0, loud2 = 0, i, t3, r8, back, d1;
        boot_tape(argv[3], 0);
        zx.ts_on = 1;
        frames(60);
        {
            FILE *f = fopen(argv[5], "rb");
            uint32_t n = f ? (uint32_t)fread(tape_buf[1], 1, sizeof tape_buf[1], f) : 0;
            if (f) fclose(f);
            zx_tape_insert(tape_buf[1], n);
        }
        hold_key(ZK_L, ZK_SYM, 3);
        frames(100);
        t6 = zx_peek((uint16_t)SM_TRK);
        d0 = zx_peek((uint16_t)(SM_PAT + 8u * 960u));            /* (D's first note: where pattern 8's A would be) */
        for (i = 0; i < 21u; i++) hold_key(ZK_8, ZK_CAPS, 3);    /* (7 fields a track: D's note) */
        hold_key(ZK_Q, NO_SHIFT, 2);
        frames(1);
        pv = zxl.ay2.reg[8];                                      /* (the note heard on the second chip's A) */
        frames(20);
        hold_key(ZK_SPACE, NO_SHIFT, 3);
        for (i = 0; i < 100u; i++) { frames(1); if (zxl.ay2.reg[8] | zxl.ay2.reg[9] | zxl.ay2.reg[10]) loud2++; }
        hold_key(ZK_SPACE, NO_SHIFT, 3);
        frames(10);
        shot("prog-ptfmzx6.png");
        d1 = zx_peek((uint16_t)(SM_PAT + 8u * 960u));
        hold_key(ZK_R, ZK_SYM, 3);                                /* (three tracks: D-F pattern 8's, its rows 0's) */
        frames(10);
        t3 = zx_peek((uint16_t)SM_TRK);
        r8 = zx_peek((uint16_t)(SM_BASE + 19u + 128u + 8u));
        hold_key(ZK_R, ZK_SYM, 3);
        frames(10);
        back = zx_peek((uint16_t)SM_TRK) == 6u && zx_peek((uint16_t)(SM_PAT + 8u * 960u)) == d1 &&
               !zx_peek((uint16_t)(SM_BASE + 19u + 128u + 8u));
        printf("PT/FM/ZX six tracks: loaded %u tracks (D's first note %u); Q on D: %u (C-5), the second chip's A at %u; "
               "playing: the second chip sounding %u of 100 frames; SYMBOL SHIFT + R: %u tracks, pattern 8 %u rows; again: %s\n",
               t6, d0, d1, pv, loud2, t3, r8, back ? "six, D-F kept" : "WRONG");
        CHECK(t6 == 6u && d0 == 13u && d1 == 49u && pv > 0u && loud2 > 50u && t3 == 3u && r8 == 8u && back);
        zx.ts_on = 0;
    }
    {   /* the demo through ZX/FM's ROM's own loader at the tape's speed, heard (REAL+SOUND), at SPEED 125 %: a read that
         * fell just before a frame's end, taken after it, came back 2^24 T-states late and the loader waited for good
         * (zxload.h's zl_in); measured on the FM-1 as R Tape loading error at the 20 KB block's 7,870th byte */
        static uint8_t own[16384];
        uint32_t f, run, nd;
        FILE *fd = fopen(argv[2], "rb");
        nd = fd ? (uint32_t)fread(tape_buf[0], 1, sizeof tape_buf[0], fd) : 0;
        if (fd) fclose(fd);
        zxos_rom_make(own, zxfm_rom_font);
        zxl_reset_model(ZX_128K, own, own);
        zxl_speed = 125u; zxl_speed_apply();
        frames(150);
        zx.tape_real = 1;
        zx.tape_heard = 1;
        zx_tape_insert(tape_buf[0], nd);
        hold_key(ZK_ENTER, NO_SHIFT, 3);
        for (f = 0; f < 9000u && !(zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u && zx_tape.block >= zx_tape.blocks); f += 50u)
            frames(50);
        run = zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u;
        printf("the demo at SPEED 125 %%, REAL+SOUND, ZX/FM's ROM: %s after %u frames\n", run ? "running" : "NOT RUNNING", f);
        CHECK(run);
        zx.tape_real = 0;
        zx.tape_heard = 0;
        zx.tape_snd = 0;
        zxl_speed = 100u; zxl_speed_apply();
    }
    {   /* GLO > SOUND > CHIP NONE: no sound chip; the demo then writes to no AY, its ports as on a Spectrum without one */
        uint32_t f, loud = 0, i;
        zxl_ay_none = 1;
        boot_tape(argv[2], 0);
        for (f = 0; f < 4000u && !(zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u); f += 10u) frames(10);
        for (i = 0; i < 200u; i++) { frames(1); if (vols()) loud++; }
        printf("CHIP NONE: the AY there %u, the demo running %s, the AY sounding %u of 200 frames\n", zx.ay_on,
               zx.cpu.pc >= 0x6000u && zx.cpu.pc < 0xB000u ? "yes" : "NO", loud);
        CHECK(!zx.ay_on && loud == 0);
        zxl_ay_none = 0;
    }
    {   /* GLO > MACHINE > SPEED: the machine's frames over the same halves at 100 %, 200 % and 50 % */
        uint32_t f100, f200, f50;
        zxl_speed = 100u; zxl_speed_apply();
        f100 = zx.frames; halves(400); f100 = zx.frames - f100;
        zxl_speed = 200u; zxl_speed_apply();
        f200 = zx.frames; halves(400); f200 = zx.frames - f200;
        zxl_speed = 50u; zxl_speed_apply();
        f50 = zx.frames; halves(400); f50 = zx.frames - f50;
        zxl_speed = 100u; zxl_speed_apply();
        printf("SPEED: frames over 400 halves: 100%% %u, 200%% %u, 50%% %u\n", f100, f200, f50);
        CHECK(f200 >= 2u * f100 - 1u && f200 <= 2u * f100 + 1u && f50 + 1u >= f100 / 2u && f50 <= f100 / 2u + 1u);
    }
    printf(fails ? "programs: %d FAILED\n" : "programs: all passed\n", fails);
    return fails != 0;
}
