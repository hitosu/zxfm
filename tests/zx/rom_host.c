/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* rom_host.c: ZX/FM's own 48K ROM (fw/rom/zxfm48.asm, fw/core/zx/zxos.h) as the FM-1 runs it (zxlive.h), on the PC:
 *   - the start: the start line at the bottom, the editor in K mode;
 *   - TYPE: lines typed (keywords in K mode, symbols with SYMBOL SHIFT), listed, RUN: PRINT, BORDER, FOR / NEXT, IF,
 *     GO SUB, a string, BEEP's tone through the ROM's BEEPER (its frequency counted in the sound);
 *   - the reports: their codes and wording, the line and statement;
 *   - LOAD "" of ZX/FM's demo tape (a BASIC loader, LOAD "" CODE, RANDOMIZE USR, the machine code printing through
 *     RST 16 and CHAN-OPEN, SPACE back to BASIC: 0 OK) and of each tape given, INSTANT;
 *   - the 16K: the same ROM, RAMTOP 7F57;
 *   - a tape's BASIC using 128 BASIC's words found (THIS TAPE NEEDS A 128K), each tape given said so or not.
 *   rom_host OUT_DIR [TAPE ...] */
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
#define CHECK(c) do { if (!(c)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#include "png.h"

static uint8_t own[16384];
static const char *out_dir;
#define WAV_MAX (44145u * 60u)
static int16_t wav[WAV_MAX];
static uint32_t wav_n;

static void halves(uint32_t n)
{
    int16_t b[ZXB_N];
    while (n--) {
        zxl_half(b);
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
static void row_text(uint32_t r, char *out)   /* the picture's character row r, read against the ROM's glyphs */
{
    const uint8_t *scr = zx_mem[1], *font = own + 0x3D00;
    uint32_t c, ch, k;
    for (c = 0; c < 32; c++) {
        out[c] = '.';
        for (ch = 32; ch < 128; ch++) {
            for (k = 0; k < 8; k++) {
                uint32_t y = r * 8 + k, a = ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2) | c;
                if (scr[a] != font[(ch - 32) * 8 + k] && scr[a] != (uint8_t)~font[(ch - 32) * 8 + k]) break;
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
static void type_and_wait(const char *s, uint32_t after)
{
    if (*s)
        zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active)
        frames(1);
    frames(after);
}
static uint32_t crossings(uint32_t from, uint32_t to)   /* the sound's rising zero crossings */
{
    uint32_t i, n = 0;
    for (i = from + 1u; i < to && i < wav_n; i++)
        if (wav[i - 1u] < 0 && wav[i] >= 0) n++;
    return n;
}

static void boot(uint32_t m)
{
    zxl_reset_model(m, own, 0);
    frames(100);
}

static void start(void)
{
    char line[40];
    boot(ZXK_48K);
    row_text(23, line);
    printf("ZX/FM ROM, 48K: after 100 frames |%s|, ERR_SP %04X RAMTOP %04X PROG %04X, the mode %c\n", line,
           zo_pk2(SV_ERR_SP), zo_pk2(SV_RAMTOP), zo_pk2(SV_PROG), (char)zxt_mode());
    CHECK(strstr(line, "@ ZX/FM v1.0") != NULL);
    CHECK(zxt_mode() == 'K');
    CHECK(zo_pk2(SV_PROG) == 23755u && zo_pk2(SV_RAMTOP) == 0xFF57u && zo_pk2(SV_UDG) == 0xFF58u &&
          zo_pk2(SV_ERR_SP) == 0xFF54u && zo_pk2(SV_CHARS) == 0x3C00u);
    shot("rom-boot.png");
    {                                   /* the character set: ZX/FM's font but 0x5E (up arrow) and 0x60 (pound) */
        uint32_t c, differ = 0;
        for (c = 0; c < 96u; c++)
            if (memcmp(zxfm_rom_font + c * 8u, zxfm_font + c * 8u, 8))
                differ += c + 32u == 0x5Eu || c + 32u == 0x60u ? 1u : 100u;
        CHECK(differ == 2u);
        CHECK(memcmp(own + 0x3D00, zxfm_rom_font, 768) == 0 && memcmp(zx.rd[0] + 0x3D00, zxfm_rom_font, 768) == 0);
        type_and_wait("PRINT CHR$ 94;CHR$ 96\n", 10);
        CHECK(screen_has("^`"));
        printf("the character set: ZX/FM's font, its own up arrow and pound sign at 0x5E and 0x60: %s\n",
               differ == 2u && screen_has("^`") ? "yes" : "NO");
    }
}

static void program(void)
{
    static const char *const prog =
        "10 BORDER 1: PRINT \"HELLO ZX/FM\"\n"
        "20 LET s=0: FOR i=1 TO 10: LET s=s+i: NEXT i\n"
        "30 PRINT \"SUM \";s;\" HALF \";s/4\n"
        "40 IF s=55 THEN PRINT \"IF OK\"\n"
        "50 GO SUB 100: LET a$=\"ABCDEF\": PRINT a$(2 TO 4);LEN a$\n"
        "60 BEEP .5,9: STOP\n"
        "100 PRINT \"SUB \";PEEK 23755: RETURN\n"
        "RUN\n";
    uint32_t t0, t1, n;
    boot(ZXK_48K);
    zxt_start(prog, (uint32_t)strlen(prog));
    while (zxt.active && !(zxt.pos >= zxt.n - 4u))
        frames(1);
    shot("rom-listing.png");
    wav_n = 0;
    type_and_wait("", 0);
    t0 = wav_n;
    frames(60);
    t1 = wav_n;
    screen_print();
    CHECK(screen_has("HELLO ZX/FM"));
    CHECK(screen_has("SUM 55 HALF 13.75"));
    CHECK(screen_has("IF OK"));
    CHECK(screen_has("SUB 0"));
    CHECK(screen_has("BCD6"));
    CHECK(screen_has("9 STOP statement, 60:2"));
    {
        int32_t f = zxl_take();
        CHECK(f >= 0 && zxl.fr[f].top[0] == 1);   /* (BORDER 1: blue) */
        zxl_done();
    }
    n = crossings(0, t1);               /* BEEP .5,9: A above middle C, 440 Hz, for half a second */
    printf("RUN: the report |9 STOP statement, 60:2| %s; BEEP .5,9: %u crossings in the sound (220 for 440 Hz)\n",
           screen_has("9 STOP statement, 60:2") ? "shown" : "MISSING", n);
    CHECK(n >= 214u && n <= 226u);
    (void)t0;
    shot("rom-run.png");
}

static void reports(void)
{
    uint32_t e[5];
    boot(ZXK_48K);
    e[0] = zo_pk(SV_ERR_NR);             /* (ERR_NR kept while the editor waits, as the original's: measured) */
    type_and_wait("PRINT 1/0\n", 10);
    CHECK(screen_has("6 Number too big, 0:1"));
    e[1] = zo_pk(SV_ERR_NR);
    type_and_wait("GO TO 9000\n", 10);
    CHECK(screen_has("0 OK, 0:1"));
    e[2] = zo_pk(SV_ERR_NR);
    type_and_wait("PRINT x\n", 10);
    CHECK(screen_has("2 Variable not found, 0:1"));
    e[3] = zo_pk(SV_ERR_NR);
    type_and_wait("RETURN\n", 10);
    CHECK(screen_has("7 RETURN without GO SUB, 0:1"));
    e[4] = zo_pk(SV_ERR_NR);
    printf("reports: 6, 0, 2, 7 as the original words them: %s; ERR_NR at the start and after each: %u %u %u %u %u\n",
           fails ? "SOME WRONG" : "yes", e[0], e[1], e[2], e[3], e[4]);
    CHECK(e[0] == 0u && e[1] == 5u && e[2] == 255u && e[3] == 1u && e[4] == 6u);
    zxl_reset_model(ZXK_128K, own, own);
    frames(100);
    CHECK(zo_pk(SV_ERR_NR) == 255u);     /* (the 128's menu) */
}

static void tape(const char *path, int demo)
{
    static uint8_t t[200000];
    const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    FILE *f = fopen(path, "rb");
    uint32_t n, n0, k;
    char name[256];
    if (!f) { printf("tape %s: not there (skipped)\n", path); if (demo) fails++; return; }
    n = n0 = (uint32_t)fread(t, 1, sizeof t, f);
    fclose(f);
    boot(ZXK_48K);
    CHECK(zx_tape_insert(t, n) == 0);
    if (demo)
        CHECK(!zx_tape_basic128(t, n));
    type_and_wait("LOAD \"\"\n", 0);
    for (k = 0; k < 4u; k++) {
        frames(demo ? 50 : 250);
        if (!demo && k == 1)
            type_and_wait("x", 0);
        snprintf(name, sizeof name, "rom-%.*s-%u.png", (int)(strchr(base, '.') ? strchr(base, '.') - base : (long)strlen(base)),
                 base, k + 1);
        for (n = 0; name[n]; n++) if (name[n] >= 'A' && name[n] <= 'Z') name[n] = (char)(name[n] + 32);
        shot(name);
    }
    {
        char line[40];
        row_text(23, line);
        printf("tape %s: %u of %u blocks loaded, pc %04X; the bottom line |%s|%s\n", base, zx_tape.loaded, zx_tape.blocks,
               zx.cpu.pc, line, zx_tape_basic128(t, n0) ? " (128 BASIC's words: THIS TAPE NEEDS A 128K)" : "");
    }
    if (demo) {
        CHECK(zx_tape.loaded == 4);
        CHECK(screen_has("Z X / F M") && screen_has("written from scratch"));
        zxk_set(&zxl.keys_in, ZK_SPACE, 1);
        frames(3);
        zxk_clear(&zxl.keys_in);
        frames(20);
        screen_print();
        CHECK(screen_has("0 OK"));
        printf("  ZX/FM's demo on ZX/FM's ROM: its text %s, SPACE: %s\n",
               screen_has("written from scratch") ? "shown" : "MISSING", screen_has("0 OK") ? "back to BASIC" : "STILL RUNNING");
    } else
        CHECK(zx_tape.loaded >= 2);
}


/* a tape's BASIC using 128 BASIC's words (zx_tape_basic128: the toast THIS TAPE NEEDS A 128K on the 16K / 48K):
 * PLAY / SPECTRUM in a line, not in a string, a REM, a number's five bytes, the variables or a CODE block; a .tzx */
static uint32_t tap_block(uint8_t *t, uint32_t at, const uint8_t *b, uint32_t n)   /* a .tap block: length, b, xor */
{
    uint32_t i;
    uint8_t x = 0;
    t[at] = (uint8_t)((n + 1u) & 0xFFu);
    t[at + 1u] = (uint8_t)((n + 1u) >> 8);
    for (i = 0; i < n; i++) { t[at + 2u + i] = b[i]; x ^= b[i]; }
    t[at + 2u + n] = x;
    return at + 3u + n;
}
static uint32_t tap_two(uint8_t *t, uint32_t type, const uint8_t *lines, uint32_t n, uint32_t prog)   /* a header, its data */
{
    uint8_t h[18] = {0, 0, 'T', 'E', 'S', 'T', ' ', ' ', ' ', ' ', ' ', ' '}, d[300];
    h[1] = (uint8_t)type;
    h[12] = (uint8_t)n; h[13] = (uint8_t)(n >> 8); h[14] = 0; h[15] = 0x80; h[16] = (uint8_t)prog; h[17] = (uint8_t)(prog >> 8);
    d[0] = 0xFF;
    memcpy(d + 1, lines, n);
    return tap_block(t, tap_block(t, 0, h, 18), d, n + 1u);
}
static void basic128_cases(void)
{
    static const uint8_t PLAY[] = {0, 10, 5, 0, 0xA4, '"', 'a', '"', 0x0D},
        SPEC[] = {0, 20, 2, 0, 0xA3, 0x0D},
        QUOTED[] = {0, 10, 5, 0, 0xF5, '"', 0xA4, '"', 0x0D},
        REM[] = {0, 10, 3, 0, 0xEA, 0xA4, 0x0D},
        NUM[] = {0, 10, 9, 0, 0xF5, '1', 0x0E, 0, 0, 0xA4, 0, 0, 0x0D},
        VARS[] = {0, 10, 3, 0, 0xF5, '1', 0x0D, 0xA4, 0xA4};   /* (the program 7 bytes, then its variables) */
    uint8_t t[256], z[300];
    uint32_t n, i;
    int r[8];
    n = tap_two(t, 0, PLAY, sizeof PLAY, sizeof PLAY);   r[0] = zx_tape_basic128(t, n);
    n = tap_two(t, 0, SPEC, sizeof SPEC, sizeof SPEC);   r[1] = zx_tape_basic128(t, n);
    n = tap_two(t, 0, QUOTED, sizeof QUOTED, sizeof QUOTED); r[2] = zx_tape_basic128(t, n);
    n = tap_two(t, 0, REM, sizeof REM, sizeof REM);      r[3] = zx_tape_basic128(t, n);
    n = tap_two(t, 0, NUM, sizeof NUM, sizeof NUM);      r[4] = zx_tape_basic128(t, n);
    n = tap_two(t, 0, VARS, sizeof VARS, 7);             r[5] = zx_tape_basic128(t, n);
    n = tap_two(t, 3, PLAY, sizeof PLAY, sizeof PLAY);   r[6] = zx_tape_basic128(t, n);   /* (Bytes: no lines) */
    n = tap_two(t, 0, PLAY, sizeof PLAY, sizeof PLAY);   /* (the same as a .tzx: its blocks 10) */
    memcpy(z, "ZXTape!\x1A\x01\x14", 10);
    {
        uint32_t at = 0, o = 10, len;
        while (at < n) {
            len = (uint32_t)t[at] | (uint32_t)t[at + 1u] << 8;
            z[o++] = 0x10; z[o++] = 0xE8; z[o++] = 0x03;
            for (i = 0; i < len + 2u; i++) z[o++] = t[at + i];
            at += len + 2u;
        }
        r[7] = zx_tape_basic128(z, o);
    }
    printf("128 BASIC's words on a tape: PLAY %d, SPECTRUM %d; in a string %d, a REM %d, a number %d, the variables %d, a "
           "CODE block %d; a .tzx %d\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
    CHECK(r[0] == 1 && r[1] == 1 && r[7] == 1);
    CHECK(r[2] == 0 && r[3] == 0 && r[4] == 0 && r[5] == 0 && r[6] == 0);
}

static void tape_real_end(void)          /* REAL+SOUND, a program alone loaded, back in the editor: the signal stops within
                                         * frames of the tape's end, as the original's key scan makes AUTO PLAY stop it
                                         * (not round to the first block, heard, till ZXT_IDLE) */
{
    uint8_t L[206], t[300];             /* (10 REM and 200 x: long enough to see how far it is) */
    uint32_t n, fr, end = 0, stop = 0, here = 0, pct = 0, mid = 0, mpct = 0;
    L[0] = 0; L[1] = 10; L[2] = 202; L[3] = 0; L[4] = 0xEA;
    memset(L + 5, 'x', 200);
    L[205] = 0x0D;
    n = tap_two(t, 0, L, sizeof L, sizeof L);
    boot(ZXK_48K);
    CHECK(zx_tape_insert(t, n) == 0);
    zx.tape_real = 1;
    zx.tape_heard = 1;
    zx.tape_on = 0;
    type_and_wait("LOAD \"\"\n", 0);
    for (fr = 0; fr < 1500u && !stop; fr++) {
        frames(1);
        if (!mid && zx_tape.block == 2u && zx_tape.phase == ZTP_DATA && zx_tape.bi * 2u >= zx_tape.bn) {
            mid = 1u + zx_tape_here(&mpct);   /* (the data block half played: it, about 50%) */
        }
        if (!end && zx_tape.block == 2u && zx_tape.phase == ZTP_NEXT) {
            end = fr;
            here = zx_tape_here(&pct);   /* (between blocks: the next, no percentage) */
        }
        if (end && !zx.tape_play)
            stop = fr;
    }
    printf("tape REAL+SOUND, a program alone: its end at frame %u, the signal stopped %u frames after, at block %u; where it "
           "stood half way through its data: block %u at %u%%, at its end: block %u (%u)\n", end, stop - end, zx_tape.block,
           mid - 1u, mpct, here, pct);
    CHECK(mid == 2u && mpct >= 40u && mpct <= 60u && here == 2u && pct == 255u);
    zx.tape_real = 0;
    zx.tape_heard = 0;
    CHECK(end && stop && stop - end <= 10u && zx_tape.block == 2u);
}

static void stage2(void)                /* 48 BASIC's rest: arrays, READ / DATA, DEF FN, INPUT, the maths, the numbers */
{
    static const char *const prog =
        "10 DIM a(3,4): LET a(2,3)=7: DIM t$(2,5): LET t$(2)=\"HELLOWORLD\": PRINT a(2,3)*2;t$(2);t$(2,2 TO 3)\n"
        "20 READ x,y$: PRINT x;y$: RESTORE 20: READ z: PRINT z: DATA 6*7,\"OK\"\n"
        "30 DEF FN f(p,q)=p*q+1: PRINT FN f(3,4);FN f(FN f(1,2),2)\n"
        "40 PRINT SQR 2;\" \";INT (SIN (PI/6)*1000+.5);\" \";LN EXP 2;\" \";1/3;\" \";2^30\n"
        "50 INPUT \"N? \";n;\" S? \";s$: PRINT n*2;s$\n"
        "60 IF 1 THEN GO SUB 90: PRINT \"BACK\": STOP\n"
        "90 PRINT \"IN\";: RETURN\n"
        "RUN\n";
    boot(ZXK_48K);
    zxt_start(prog, (uint32_t)strlen(prog));
    while (zxt.active) frames(1);
    frames(150);
    type_and_wait("20+1\n", 20);
    type_and_wait("abc\n", 50);
    screen_print();
    CHECK(screen_has("14HELLOEL"));
    CHECK(screen_has("42OK"));
    CHECK(screen_has("137"));
    CHECK(screen_has("1.4142136 500 2 0.33333333 1.073") && screen_has("7418E+9"));   /* (the line wraps) */
    CHECK(screen_has("42abc"));
    CHECK(screen_has("INBACK"));       /* (GO SUB after THEN: RETURN to the statement after it, THEN counted) */
    CHECK(screen_has("9 STOP statement, 60:4"));
    printf("stage 2: arrays, READ / DATA / RESTORE, DEF FN, the maths and their print, INPUT, GO SUB in THEN: %s\n",
           screen_has("9 STOP statement, 60:4") && screen_has("42abc") && screen_has("INBACK") ? "as the original's" : "WRONG");
    shot("rom-stage2.png");
}

static int32_t rms(uint32_t from, uint32_t to)
{
    double s = 0;
    uint32_t i;
    if (to <= from) return 0;
    for (i = from; i < to && i < wav_n; i++) s += (double)wav[i] * wav[i];
    return (int32_t)__builtin_sqrt(s / (double)(to - from));
}


static void press(uint32_t k, int caps)  /* a key held 4 frames (with CAPS SHIFT), then 12 frames without */
{
    zxk_set(&zxl.keys_in, k, 1);
    if (caps) zxk_set(&zxl.keys_in, ZK_CAPS, 1);
    frames(4);
    zxk_set(&zxl.keys_in, k, 0);
    zxk_set(&zxl.keys_in, ZK_CAPS, 0);
    frames(12);
}
static uint32_t attr_at(uint32_t y, uint32_t x) { return zx.rd[1][0x1800u + y * 32u + x]; }
static uint32_t prog_line(uint32_t i)    /* the program's line i's number (0xFFFF: none) */
{
    uint32_t p = zo_pk2(SV_PROG);
    while (p < zo_pk2(SV_VARS) && i--) p += 4u + zo_pk2(p + 2u);
    return p < zo_pk2(SV_VARS) ? (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u) : 0xFFFFu;
}
static void menu128(const char *tape_path)   /* the 128K-class machines' menu on ZX/FM's ROM, as the originals' */
{
    static uint8_t t[200000];
    const uint8_t *r4[4] = {own, own, own, own};
    uint32_t n = 0, col0, colp, f;
    zxl_reset_model(ZXK_128K, own, own);
    frames(100);
    screen_print();
    CHECK(screen_has("128") && screen_has("Tape Loader") && screen_has("128 BASIC") && screen_has("Calculator") &&
          screen_has("48 BASIC") && screen_has("Tape Tester") && screen_has("@ ZX/FM v1.0"));
    CHECK(attr_at(7, 7) == 0x47u && attr_at(7, 15) == 0x42u && attr_at(7, 19) == 0x68u && attr_at(7, 20) == 0x40u &&
          attr_at(8, 7) == 0x68u && attr_at(9, 7) == 0x78u && attr_at(13, 7) == 0x78u && attr_at(14, 7) == 0x38u);
    shot("rom-128-menu.png");
    press(ZK_6, 1);
    CHECK(attr_at(8, 10) == 0x78u && attr_at(9, 10) == 0x68u);
    press(ZK_7, 1);
    press(ZK_7, 1);
    CHECK(attr_at(12, 10) == 0x68u && attr_at(8, 10) == 0x78u);   /* (round from the top: Tape Tester) */
    press(ZK_6, 0);                     /* (6 alone: nothing) */
    CHECK(attr_at(12, 10) == 0x68u);
    printf("the 128's menu: its items, the cursor keys round from either end: %s\n", fails ? "SOME WRONG" : "yes");
    /* the Tape Tester: the marker at the left with no signal, at the middle mark with the ROM's pilot tone; a key back */
    press(ZK_ENTER, 0);
    frames(10);
    CHECK(screen_has("Tape Tester") && zx.cpu.pc >= ZXA_TESTER && zx.cpu.pc < ZXA_TESTER + 0x20u);
    col0 = zm.mark;
    colp = col0;
    if (tape_path) {
        FILE *fp = fopen(tape_path, "rb");
        if (fp) { n = (uint32_t)fread(t, 1, sizeof t, fp); fclose(fp); }
        if (n && !zx_tape_insert(t, n)) {
            zx.tape_real = 1;
            zx_tape_play(1);
            frames(40);
            colp = zm.mark;
            shot("rom-128-tester.png");
            zx_tape_stop();
            zx.tape_real = 0;
        }
    }
    printf("the Tape Tester: the marker at column %u with no signal, %u with the pilot tone\n", col0, colp);
    CHECK(col0 == 1u && (!n || (colp >= 16u && colp <= 19u)));
    press(ZK_SPACE, 0);
    frames(5);
    printf("  (after SPACE: the menu %u, pc %04X)\n", zm.on, zx.cpu.pc);
    CHECK(zm.on == ZM_MAIN && zx.cpu.pc >= ZXA_MAIN && zx.cpu.pc < ZXA_MAIN + 8u);
    /* 128 BASIC: Renumber, Exit (the program kept), NEW back to the menu */
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    CHECK(zm.on == ZM_OFF && !zm.calc && zxt_mode() == 'T');
    type_and_wait("5 GO TO 7\n7 PRINT 2: GO SUB 5\n12 RESTORE 999\n", 10);
    press(ZK_1, 1);                     /* (EDIT: Options) */
    CHECK(zm.on == ZM_OPT && screen_has("Options") && screen_has("Renumber") && screen_has("Exit"));
    shot("rom-128-options.png");
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    screen_print();
    CHECK(prog_line(0) == 10u && prog_line(1) == 20u && prog_line(2) == 30u && prog_line(3) == 0xFFFFu);
    CHECK(screen_has("10 GO TO 20") && screen_has("20 PRINT 2: GO SUB 10") && screen_has("30 RESTORE 999"));
    printf("Options' Renumber: 10, 20, 30, GO TO and GO SUB after them: %s\n", screen_has("10 GO TO 20") ? "yes" : "NO");
    press(ZK_1, 1);
    press(ZK_7, 1);                     /* (round: Exit) */
    press(ZK_ENTER, 0);
    CHECK(zm.on == ZM_MAIN && screen_has("Tape Loader") && prog_line(0) == 10u);
    /* the Calculator: 2+3 gives 5, the next line starts from it */
    press(ZK_6, 1);
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    CHECK(zm.calc == 1u);
    type_and_wait("2+3\n", 20);
    screen_print();
    CHECK(screen_has("2+3") && screen_has("5") && screen_has("0 OK") && ze.en == 1u && ze.eb[0] == '5');
    type_and_wait("*4\n", 20);
    CHECK(screen_has("5*4") && screen_has("20") && ze.en == 2u);
    printf("the Calculator: 2+3 gives 5, then 5*4 gives 20: %s\n", screen_has("20") ? "yes" : "NO");
    shot("rom-128-calc.png");
    press(ZK_1, 1);                     /* (Options: Calculator, Exit) */
    CHECK(zm.on == ZM_OPT && zm.n == 2u && screen_has("Exit"));
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    CHECK(zm.on == ZM_MAIN && !zm.calc);
    /* NEW in 128 BASIC: the menu */
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    type_and_wait("NEW\n", 20);
    screen_print();
    printf("  (after NEW: the menu %u, pc %04X, p7ffd %02X)\n", zm.on, zx.cpu.pc, zx.p7ffd);
    CHECK(zm.on == ZM_MAIN && screen_has("Tape Loader") && prog_line(0) == 0xFFFFu);
    /* 48 BASIC: the paging locked, the start line, K mode */
    for (f = 0; f < 3u; f++) press(ZK_6, 1);
    press(ZK_ENTER, 0);
    frames(20);
    CHECK((zx.p7ffd & 0x20u) && zxt_mode() == 'K' && screen_has("@ ZX/FM v1.0") && zm.on == ZM_OFF);
    printf("48 BASIC from the menu: the paging locked, the 48K's start: %s\n", zx.p7ffd & 0x20u ? "yes" : "NO");
    /* Tape Loader: the demo tape loads */
    if (n) {
        zxl_reset_model(ZXK_128K, own, own);
        frames(100);
        zx_tape_insert(t, n);
        press(ZK_ENTER, 0);
        frames(600);
        screen_print();
        printf("Tape Loader: %u of %u blocks (pc %04X, tape on %u real %u)\n", zx_tape.loaded, zx_tape.blocks, zx.cpu.pc,
               zx.tape_on, zx.tape_real);
        CHECK(zx_tape.loaded >= 2u);
        press(ZK_SPACE, 0);             /* (the demo back to BASIC: its report; the next key, as the original's: the menu) */
        frames(30);
        CHECK(zm.on == ZM_OFF && zb.shown);
        press(ZK_X, 0);
        CHECK(zm.on == ZM_MAIN && screen_has("Tape Loader") && !screen_has("@ ZX/FM v1.0"));
        printf("a program from Tape Loader stopped: the next key, the menu: %s\n", zm.on == ZM_MAIN ? "yes" : "NO");
    }
    /* the +2: no Tape Tester; the +2A (no disk): its own names */
    zxl_reset_model(ZXK_PLUS2, own, own);
    frames(100);
    CHECK(screen_has("Tape Loader") && !screen_has("Tape Tester") && attr_at(12, 7) == 0x78u && attr_at(13, 7) == 0x38u);
    zx_fdc.present = 0;
    zxl_reset_roms(ZXK_PLUS3, r4);
    zxos_font(zxfm_rom_font);
    frames(100);
    screen_print();
    CHECK(screen_has("128 +2A") && screen_has("Loader") && screen_has("+3 BASIC") && !screen_has("Tape Loader"));
    printf("the +2 and the +2A: their menus: %s\n", screen_has("+3 BASIC") ? "yes" : "NO");
}


static void fullscreen128(void)         /* 128 BASIC's full screen on ZX/FM's ROM, as the original's (measured) */
{
    char r0[40], r1[40], r2[40], r21[40];
    zxl_reset_model(ZXK_128K, own, own);
    frames(100);
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    type_and_wait("10 print 1\n20 print 2\n", 20);
    row_text(0, r0); row_text(1, r1); row_text(21, r21);
    CHECK(!strncmp(r0, "  10 PRINT 1", 12) && !strncmp(r1, "  20 PRINT 2", 12) && !strncmp(r21, "128 BASIC", 9) &&
          attr_at(2, 0) == 0xCFu);
    press(ZK_7, 1);
    press(ZK_7, 1);
    CHECK(attr_at(0, 10) == 0xCFu);    /* (the column kept: the line typed's end) */
    press(ZK_5, 1);
    type_and_wait("x", 5);
    row_text(0, r0);
    CHECK(!strncmp(r0, "  10 PRINxT 1", 13) && attr_at(0, 10) == 0xCFu);
    press(ZK_6, 1);                     /* (the line left: stored as typed) */
    press(ZK_6, 1);
    CHECK(attr_at(2, 0) == 0xCFu);
    type_and_wait("print 5\n", 20);
    row_text(2, r2);
    CHECK(!strncmp(r2, "print 5", 7) && screen_has("0 OK, 0:1") && attr_at(2, 7) != 0xCFu);
    row_text(3, r2);
    CHECK(r2[0] == '5');
    type_and_wait("y", 5);              /* (the first key after the report: the area again, the key on a fresh line) */
    row_text(2, r2); row_text(3, r1); row_text(21, r21);
    CHECK(r2[0] == 'y' && r1[0] != '5' && !strncmp(r21, "128 BASIC", 9) && attr_at(2, 1) == 0xCFu);
    screen_print();
    printf("128 BASIC's full screen: lines listed in place, the cursor through them, a command and its output: %s\n",
           fails ? "SOME WRONG" : "as the original's");
    press(ZK_1, 1);                     /* (Options' Screen: the foot's two rows, then the full screen again) */
    CHECK(screen_has("Screen") && zm.n == 4u);
    press(ZK_6, 1); press(ZK_6, 1);
    press(ZK_ENTER, 0);
    row_text(21, r21);
    CHECK(!zf.on && strncmp(r21, "128 BASIC", 9) && screen_has("20 PRINT 2"));
    press(ZK_1, 1);
    press(ZK_6, 1); press(ZK_6, 1);
    press(ZK_ENTER, 0);
    row_text(21, r21);
    CHECK(zf.on && !strncmp(r21, "128 BASIC", 9));
}

static void play128(void)               /* a 128K on ZX/FM's ROM: 128 BASIC's typing (words), PLAY on the AY, SPECTRUM */
{
    uint32_t t0, f;
    int32_t r;
    zxl_reset_model(ZXK_128K, own, own);
    frames(100);
    press(ZK_6, 1);                     /* (the menu: 128 BASIC) */
    press(ZK_ENTER, 0);
    printf("128K on ZX/FM's ROM: the mode %c (TYPE's)\n", (char)zxt_mode());
    CHECK(zxt_mode() == 'T');
    wav_n = 0;
    type_and_wait("PLAY \"T200O4cdefgabC\",\"O3V10c&c&\"\n", 0);
    t0 = wav_n;
    for (f = 0; f < 200u && zx.cpu.pc != ZXA_MAIN; f++) frames(1);
    r = rms(t0, wav_n);
    screen_print();
    printf("PLAY: %u frames, the AY's A at its end %u %u, the sound rms %d\n", f, zx.ay_reg[0], zx.ay_reg[1], r);
    CHECK(screen_has("0 OK, 0:1") && r > 300 && f > 10u && f < 150u);   /* (8 crotchets at 200: 120 frames from ENTER,
                                         * TYPE's own wait inside them) */
    type_and_wait("CLS: POKE 30000,77: SAVE !\"x\" CODE 30000,10: POKE 30000,0: LOAD !\"x\" CODE 40000: DIM a(3): LET a(2)=5: SAVE !\"arr\" DATA a(): CLEAR: LOAD !\"arr\" DATA b(): PRINT PEEK 40000;\" \";b(2): CAT !\n", 40);
    screen_print();
    CHECK(screen_has("77 5") && screen_has("arr") && screen_has("K free"));
    printf("the RAM disk: SAVE ! CODE, LOAD ! CODE elsewhere, DATA a() saved, b() loaded, CAT !: %s\n", screen_has("77 5") ? "yes" : "NO");
    type_and_wait("SPECTRUM\n", 20);
    CHECK(zxt_mode() == 'K' && (zx.p7ffd & 0x20u));
    printf("SPECTRUM: 48 BASIC, the paging locked: %s\n", zxt_mode() == 'K' ? "yes" : "NO");
}


static void review_cases(void)          /* the defects a review found, each as it showed */
{
    char big[400];
    uint32_t i;
    boot(ZXK_48K);
    type_and_wait("100 RETURN\n110 PRINT \"LEAK\"\n", 10);
    type_and_wait("GO SUB 100: PRINT \"B\"\n", 20);
    CHECK(screen_has("B") && !screen_has("LEAK") && screen_has("0 OK, 0:2"));   /* (a RETURN into the command line) */
    type_and_wait("CLS: FOR i=1 TO 0: PRINT \"BODY\": NEXT i: PRINT \"AFTER\"\n", 20);
    CHECK(!screen_has("BODY") && screen_has("AFTER"));   /* (a FOR past its limit: its body passed over) */
    type_and_wait("CLS: PRINT 1E-35;\" \";0E999999;\" \";1E-31\n", 20);
    CHECK(screen_has("1E-35 0 1E-31"));
    type_and_wait("POKE 40000,1: POKE 40001,5: POKE 40002,0: POKE 40003,205: POKE 40004,43: POKE 40005,45: POKE 40006,1: POKE 40007,7: POKE 40008,0: POKE 40009,201\n", 20);
    type_and_wait("CLS: PRINT USR 40000\n", 20);   /* (LD BC,5: CALL STACK-BC: LD BC,7: RET) */
    CHECK(screen_has("7") && !screen_has("5"));
    type_and_wait("POKE 40010,1: POKE 40011,9: POKE 40012,0: POKE 40013,201\n", 10);
    type_and_wait("CLS: RESTORE 120: READ a,b: PRINT a;\" \";b\n", 10);
    type_and_wait("120 DATA 1, USR 40010\n", 10);
    type_and_wait("RESTORE 120: CLS: READ a,b: PRINT a;\" \";b\n", 20);
    CHECK(screen_has("1 9"));                  /* (READ after USR: from where the statement began) */
    strcpy(big, "CLS: PRINT VAL \"");     /* (a number longer than the tokenizer's room: cut, no overrun) */
    for (i = 0; i < 220u; i++) strcat(big, "0");
    strcat(big, "1\"\n");
    type_and_wait(big, 40);
    type_and_wait("POKE 23659,24: PRINT \"X\": POKE 23659,2\n", 20);   /* (DF_SZ poked past the screen: no hang) */
    printf("the review's cases: RETURN into a command, FOR past its limit, tiny numbers, CALL STACK-BC in USR, READ\n"
           "  with USR, a long number, DF_SZ 24: %s\n", fails ? "SOME WRONG" : "as the original's");
}


static void corpus_cases(void)          /* what the TR-DOS disks' corpus found (2026-11-27), each as the original does it */
{
    uint32_t p, i;
    static const uint8_t L[15] = {0x0E, 0, 0, 7, 0, 0, 0xF5, '1', 0x0E, 0, 0, 1, 0, 0, 0x0D};
    boot(ZXK_48K);                      /* a statement's leading characters below 0x21 (a hidden number) passed over */
    type_and_wait("10 PRINT 1234567\n", 10);
    p = zo_pk2(SV_PROG);
    for (i = 0; i < 15u; i++) zo_po(p + 4u + i, L[i]);
    type_and_wait("RUN\n", 20);
    CHECK(screen_has("0 OK, 10:1") && zo_pk(SV_ERR_NR) == 0xFFu);
    printf("a statement after a hidden number: %s\n", screen_has("0 OK, 10:1") ? "run" : "NOT RUN");
    {                                   /* a stray 0x0E before a number's digits passed over, the digits then to the hidden
                                         * number further on (past letters); BIN with no digits: its hidden value */
        static const uint8_t A[15] = {0xF5, 0x0E, '2', 'D', 'O', 'X', 0x0E, 0, 0, 7, 0, 0, ' ', ' ', ' '};
        static const uint8_t B[12] = {0xF5, ' ', ' ', ' ', 0xC4, 0x0E, 0, 0, 5, 0, 0, 0x0D};
        boot(ZXK_48K);
        type_and_wait("10 PRINT 12345678: PRINT \"\"\n", 10);   /* (its first 15 bytes replaced by A's) */
        p = zo_pk2(SV_PROG);
        for (i = 0; i < 15u; i++) zo_po(p + 4u + i, A[i]);
        type_and_wait("RUN\n", 20);
        CHECK(screen_has("7") && screen_has("0 OK, 10:2"));
        boot(ZXK_48K);
        type_and_wait("10 PRINT 1234\n", 10);
        p = zo_pk2(SV_PROG);
        for (i = 0; i < 12u; i++) zo_po(p + 4u + i, B[i]);
        type_and_wait("RUN\n", 20);
        CHECK(screen_has("5") && screen_has("0 OK, 10:1"));
        printf("a stray 0x0E before a number, BIN with no digits: %s\n", screen_has("5") ? "as the original's" : "WRONG");
    }
    boot(ZXK_48K);                      /* DRAW's numbers all evaluated before either's range is checked */
    type_and_wait("POKE 40000,1: POKE 40001,44: POKE 40002,1: POKE 40003,201\n", 10);   /* (LD BC,300: RET) */
    type_and_wait("POKE 40010,62: POKE 40011,1: POKE 40012,50: POKE 40013,164: POKE 40014,156: POKE 40015,1: POKE 40016,0: POKE 40017,0: POKE 40018,201\n", 10);
    type_and_wait("POKE 40100,0: DRAW USR 40000,USR 40010\n", 20);   /* (the second: LD A,1: LD (40100),A: LD BC,0: RET) */
    CHECK(zo_pk(40100) == 1u && screen_has("B Integer out of range"));
    printf("DRAW USR a,USR b: the second USR run before report B: %s\n", zo_pk(40100) == 1u ? "yes" : "NO");
    boot(ZXK_48K);                      /* RST 28's comparisons from machine code, directly and through fp-calc-2 (BREG) */
    {
        static const uint8_t C1[] = {0x3E, 5, 0xCD, 0x28, 0x2D, 0x3E, 7, 0xCD, 0x28, 0x2D, 0x06, 0x0D, 0xEF, 0x0E, 0x38, 0xCD, 0xA2, 0x2D,
                                     0xC9};   /* (B 0D: <, whatever the literal, 0E here) */
        static const uint8_t C2[] = {0x3E, 5, 0xCD, 0x28, 0x2D, 0x3E, 7, 0xCD, 0x28, 0x2D, 0x06, 0x0C, 0xEF, 0x3B, 0x38, 0xCD, 0xA2, 0x2D, 0xC9};
        for (i = 0; i < sizeof C1; i++) zo_po(40000u + i, C1[i]);
        for (i = 0; i < sizeof C2; i++) zo_po(40030u + i, C2[i]);
    }
    type_and_wait("CLS: PRINT USR 40000;\" \";USR 40030\n", 20);   /* (5 < 7 by B: 1; through fp-calc-2, 5 > 7: 0) */
    CHECK(screen_has("1 0"));
    printf("RST 28's comparisons by B (the literal's own number not counted), and through fp-calc-2: %s\n", screen_has("1 0") ? "1 0" : "WRONG");
}

static void compat_cases(const char *tape_path)   /* what the measure against the originals found (2026-11-26) */
{
    static uint8_t t[200000];
    uint32_t n = 0;
    FILE *fp = tape_path ? fopen(tape_path, "rb") : NULL;
    if (fp) { n = (uint32_t)fread(t, 1, sizeof t, fp); fclose(fp); }
    boot(ZXK_48K);                      /* USR: BC its address on entry */
    type_and_wait("POKE 40000,237: POKE 40001,67: POKE 40002,164: POKE 40003,156: POKE 40004,201\n", 10);
    type_and_wait("RANDOMIZE USR 40000: PRINT PEEK 40100+256*PEEK 40101\n", 20);
    CHECK(screen_has("40000"));
    printf("USR: BC its address in the machine code: %s\n", screen_has("40000") ? "yes" : "NO");
    boot(ZXK_48K);                      /* the lower screen past its last line: scrolled at the next character, a line more */
    type_and_wait("10 PRINT #0; AT 1,0;\"X\": PRINT #0;\"Y\": PAUSE 0\nRUN\n", 20);
    {
        char a[40], b[40];
        row_text(22, a);
        row_text(23, b);
        CHECK(zo_pk(SV_DF_SZ) == 3u && a[0] == 'X' && b[0] == 'Y' && zo_pk(SV_SPOSNL + 1u) == 21u);
        printf("PRINT #0 past the lower screen's last line: DF_SZ %u, |%.4s| |%.4s|\n", zo_pk(SV_DF_SZ), a, b);
    }
    boot(ZXK_48K);                      /* the upper screen's last line: no scroll till a character comes */
    type_and_wait("10 FOR i=0 TO 21: PRINT AT i,0;\"L\";i: NEXT i: PAUSE 0\nRUN\n", 30);
    {
        char a[40], b[40];
        row_text(0, a);
        row_text(21, b);
        CHECK(a[0] == 'L' && a[1] == '0' && b[0] == 'L' && b[1] == '2' && b[2] == '1' && zo_pk(SV_S_POSN + 1u) == 2u);
        printf("the upper screen's last line printed: no scroll (|%.3s| |%.3s|)\n", a, b);
    }
    if (n) {                            /* LOAD's messages: a new line before each, one after the block loaded; POKE 23739,111
                                         * (channel S to a ROM address that prints nothing): none */
        boot(ZXK_48K);
        zx_tape_insert(t, n);
        type_and_wait("CLS: PRINT AT 3,0;: LOAD \"\" CODE: PRINT \"*\"\n", 200);
        {
            char a[40], b[40], c[40];
            row_text(4, a);
            row_text(5, b);
            row_text(6, c);
            CHECK(!strncmp(a, "Program: ", 9) && !strncmp(b, "Bytes: ", 7) && c[0] == '*');
            printf("LOAD's messages: |%.18s| |%.16s| |%.1s|\n", a, b, c);
        }
        boot(ZXK_48K);
        zx_tape_insert(t, n);
        type_and_wait("CLS: POKE 23739,111: LOAD \"\" CODE: POKE 23739,244: PRINT \"*\"\n", 200);
        CHECK(!screen_has("Program") && !screen_has("Bytes") && screen_has("*"));
        printf("POKE 23739,111: LOAD's messages kept off the screen: %s\n", !screen_has("Bytes") ? "yes" : "NO");
    }
    boot(ZXK_48K);                      /* NEW: the system started again, the program gone */
    type_and_wait("10 PRINT 1\nNEW\n", 20);
    CHECK(zo_pk2(SV_PROG) == zo_pk2(SV_VARS) && screen_has("@ ZX/FM v1.0"));
    printf("NEW: the program gone, the start line: %s\n", zo_pk2(SV_PROG) == zo_pk2(SV_VARS) ? "yes" : "NO");
}


static uint8_t dsk[0x100u + 40u * 0x1300u];
static void dsk_flush(void)             /* (the sectors written into the image: the app's job on the FM-1) */
{
    uint32_t i;
    for (i = 0; i < zxf_nram; i++) {
        uint32_t pl = zxf_place(dsk, sizeof dsk, zxf_ram[i].t, zxf_ram[i].r);
        if (pl) memcpy(dsk + pl, zxf_ram[i].d, 512);
    }
    zxf_nram = 0;
    zx_fdc.dirty = 0;
}
static void dsk_blank(void)             /* a blank +3 disk: 40 tracks of 9 sectors of 512, the +3's spec in track 0's first */
{
    uint32_t t, s;
    memset(dsk, 0, sizeof dsk);
    memcpy(dsk, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34);
    dsk[0x30] = 40; dsk[0x31] = 1; dsk[0x33] = 0x13;
    for (t = 0; t < 40u; t++) {
        uint8_t *tr = dsk + 0x100u + t * 0x1300u;
        memcpy(tr, "Track-Info\r\n", 12);
        tr[0x10] = (uint8_t)t; tr[0x14] = 2; tr[0x15] = 9; tr[0x16] = 0x52; tr[0x17] = 0xE5;
        for (s = 0; s < 9u; s++) { tr[0x18u + 8u * s] = (uint8_t)t; tr[0x1Au + 8u * s] = (uint8_t)(s + 1u); tr[0x1Bu + 8u * s] = 2; }
        memset(tr + 0x100, 0xE5, 9u * 512u);
    }
    memset(dsk + 0x200, 0, 512);
    dsk[0x202] = 40; dsk[0x203] = 9; dsk[0x204] = 2; dsk[0x205] = 1; dsk[0x206] = 3; dsk[0x207] = 2; dsk[0x208] = 0x2A; dsk[0x209] = 0x52;
}
static void p3_boot(void)               /* the +3 on ZX/FM's ROM, the disk in drive A, at its menu */
{
    const uint8_t *r4[4] = {own, own, own, own};
    zx_fdc_insert(dsk, sizeof dsk);
    zxl_reset_roms(ZXK_PLUS3, r4);
    zxos_font(zxfm_rom_font);           /* (ROM 2: +3DOS's jump table) */
    zx_fdc_reset();
    frames(100);
}
static void p3_type(const char *s, uint32_t after)   /* typed, the disk's sectors flushed meanwhile */
{
    zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active) { frames(1); dsk_flush(); }
    while (after--) { frames(1); dsk_flush(); }
}
static void p3dos(void)                 /* the +3's disk on ZX/FM's ROM (zxdos.h), as the original answers (measured) */
{
    dsk_blank();
    p3_boot();
    screen_print();
    CHECK(screen_has("128 +3") && screen_has("Loader") && screen_has("+3 BASIC") && screen_has("Drives A: and M: available."));
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    p3_type("CAT\n", 20);
    CHECK(screen_has("No files found") && screen_has("173K free"));
    p3_type("CLS: POKE 30000,77: SAVE \"hello\" CODE 30000,10: SAVE \"hello\" CODE 30000,20: SAVE \"big\" CODE 16384,9000: CAT\n", 60);
    screen_print();
    CHECK(screen_has("BIG     .      9K") && screen_has("HELLO   .      1K") && screen_has("HELLO   .BAK   1K") && screen_has("162K free"));
    p3_type("CLS: LOAD \"hello\" CODE 40000: PRINT PEEK 40000: LOAD \"big\" CODE 50000: PRINT PEEK 58999=PEEK 25383\n", 60);
    CHECK(screen_has("77") && screen_has("1"));
    p3_type("CLS: LOAD \"nofile\"\n", 20);
    CHECK(screen_has("File not found, 0:2"));
    p3_type("CLS: LOAD \"hello\"\n", 20);
    CHECK(screen_has("b Wrong file type, 0:2"));
    p3_type("CLS: MOVE \"hello\" TO \"big\"\n", 20);
    CHECK(screen_has("File already exists, 0:2"));
    p3_type("CLS: MOVE \"hello\" TO \"bye\": ERASE \"big\": COPY \"bye\" TO \"m:\": COPY \"bye\" TO \"two.bin\": CAT\n", 60);
    screen_print();
    CHECK(screen_has("bye             M:bye") && screen_has("bye             two.bin") && screen_has("  1 file copied.") &&
          screen_has("BYE     .      1K") && screen_has("TWO     .BIN   1K") && !screen_has("BIG") && screen_has("170K free"));
    p3_type("CLS: CAT \"m:\": LOAD \"m:bye\" CODE 41000: PRINT PEEK 41000\n", 30);
    CHECK(screen_has("BYE     .      1K") && screen_has("77"));
    p3_type("CLS: SAVE !\"x\" CODE 30000,1\n", 10);
    CHECK(screen_has("C Nonsense in BASIC"));   /* (the 128's ! is not the +3's) */
    p3_type("10 BORDER 4: PRINT \"FROM THE DISK\"\n", 10);
    p3_type("SAVE \"disk\" LINE 10\n", 30);
    printf("the +3's disk on ZX/FM's ROM: CAT, SAVE (.BAK), LOAD, MOVE, ERASE, COPY (to M: too), the reports: %s\n",
           fails ? "SOME WRONG" : "as the original's");
    p3_boot();                          /* (the menu's Loader: the disk's DISK) */
    press(ZK_ENTER, 0);
    frames(60);
    CHECK(screen_has("FROM THE DISK") && zx.border == 4u);
    printf("the +3's Loader: DISK from drive A: %s\n", screen_has("FROM THE DISK") ? "run" : "NOT RUN");
    {                                   /* (the original's disk read as ZX/FM writes it: the same structure, a file checked) */
        uint32_t d = zxf_place(dsk, sizeof dsk, 1, 1);
        CHECK(d && dsk[d] == 0 && dsk[d + 32u] != 0xE5u);
    }
    {                                   /* (a bootable disk: its first sector run at FE10 in RAM 4 7 6 3) */
        static const uint8_t code[10] = {0x3E, 0x02, 0xD3, 0xFE, 0xED, 0x73, 0x00, 0xFD, 0x18, 0xFE};
        uint8_t *bs = dsk + 0x200u;
        uint32_t i, s = 0;
        memcpy(bs + 0x10, code, sizeof code);
        bs[0x1FF] = 0;
        for (i = 0; i < 512u; i++) s += bs[i];
        bs[0x1FF] = (uint8_t)(3u - s);
        p3_boot();
        press(ZK_ENTER, 0);
        frames(10);
        printf("a bootable disk: pc %04X SP %04X border %u 1FFD %02X 7FFD %02X\n", zx.cpu.pc, zx.cpu.sp.w, zx.border, zx.p1ffd, zx.p7ffd);
        CHECK(zx.border == 2u && zx.cpu.pc >= 0xFE18u && zx.cpu.pc <= 0xFE19u && zx.cpu.sp.w == 0xFE00u && zx.p1ffd == 7u &&
              zx.p7ffd == 3u && !zx.cpu.iff1);
    }
}


static void p3dos_calls(void)           /* +3DOS's calls from machine code (ROM 2's jump table on ZX/FM's ROM), as the +3
                                         * manual documents them: BANKM and BANK678 kept, ROM 2 by 1FFD bit 2, page 7 at
                                         * C000h, the stack below it (the same program gives the same on the original) */
{
    static const uint8_t PROG[216] = {0xF3, 0xED, 0x73, 0x02, 0x8F, 0x31, 0x00, 0x8F, 0x3A, 0x5C, 0x5B, 0x32, 
        0x06, 0x8F, 0x3A, 0x67, 0x5B, 0x32, 0x07, 0x8F, 0x3A, 0x06, 0x8F, 0xE6, 0xE8, 0xF6, 0x07, 0x32, 0x5C, 0x5B, 0x01, 
        0xFD, 0x7F, 0xED, 0x79, 0x3A, 0x07, 0x8F, 0xF6, 0x04, 0x32, 0x67, 0x5B, 0x01, 0xFD, 0x1F, 0xED, 0x79, 0xFB, 0xAF, 
        0x32, 0x00, 0x8F, 0x32, 0x01, 0x8F, 0x06, 0x00, 0x0E, 0x01, 0x16, 0x00, 0x1E, 0x01, 0x21, 0x00, 0x81, 0xCD, 0x06, 
        0x01, 0xD2, 0xD3, 0x80, 0x06, 0x00, 0x0E, 0x07, 0x11, 0x0A, 0x00, 0x21, 0x00, 0x90, 0xCD, 0x12, 0x01, 0xD2, 0xD3, 
        0x80, 0x06, 0x00, 0xCD, 0x09, 0x01, 0xD2, 0xD3, 0x80, 0x06, 0x01, 0x0E, 0x03, 0x16, 0x01, 0x1E, 0x04, 0x21, 0x10, 
        0x81, 0xCD, 0x06, 0x01, 0xD2, 0xD3, 0x80, 0x06, 0x01, 0xCD, 0x0F, 0x01, 0xD2, 0xD3, 0x80, 0xDD, 0x36, 0x00, 0x03, 
        0xDD, 0x36, 0x01, 0x05, 0xDD, 0x36, 0x02, 0x00, 0xDD, 0x36, 0x03, 0x00, 0xDD, 0x36, 0x04, 0x90, 0x06, 0x01, 0x0E, 
        0x07, 0x11, 0x05, 0x00, 0x21, 0x00, 0x90, 0xCD, 0x15, 0x01, 0xD2, 0xD3, 0x80, 0x06, 0x01, 0xCD, 0x09, 0x01, 0xD2, 
        0xD3, 0x80, 0x3E, 0x41, 0xCD, 0x21, 0x01, 0xD2, 0xD3, 0x80, 0x22, 0x04, 0x8F, 0x3E, 0xFF, 0x32, 0x00, 0x8F, 0xF3, 
        0x3A, 0x07, 0x8F, 0x32, 0x67, 0x5B, 0x01, 0xFD, 0x1F, 0xED, 0x79, 0x3A, 0x06, 0x8F, 0x32, 0x5C, 0x5B, 0x01, 0xFD, 
        0x7F, 0xED, 0x79, 0xED, 0x7B, 0x02, 0x8F, 0xFB, 0xC9, 0x32, 0x01, 0x8F, 0x18, 0xDE};
    static const uint8_t NM1[6] = {0x43, 0x4F, 0x44, 0x45, 0x31, 0xFF};
    static const uint8_t NM2[8] = {0x4F, 0x55, 0x54, 0x2E, 0x42, 0x49, 0x4E, 0xFF};
    uint32_t i;
    dsk_blank();
    p3_boot();
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    p3_type("POKE 30000,77: POKE 30004,66: SAVE \"code1\" CODE 30000,10\n", 30);
    for (i = 0; i < sizeof PROG; i++) zo_po(0x8000u + i, PROG[i]);
    for (i = 0; i < sizeof NM1; i++) zo_po(0x8100u + i, NM1[i]);
    for (i = 0; i < sizeof NM2; i++) zo_po(0x8110u + i, NM2[i]);
    p3_type("CLS: RANDOMIZE USR 32768\n", 30);
    printf("+3DOS's calls from machine code: done %02X, error %u, read %u %u, free %uK\n", zo_pk(0x8F00), zo_pk(0x8F01),
           zo_pk(0x9000), zo_pk(0x9004), zo_pk2(0x8F04));
    CHECK(zo_pk(0x8F00) == 0xFFu && zo_pk(0x9000) == 77u && zo_pk(0x9004) == 66u && zo_pk2(0x8F04) == 171u);
    p3_type("CLS: CAT: LOAD \"out.bin\" CODE 41000: PRINT PEEK 41000;\" \";PEEK 41004\n", 30);
    screen_print();
    CHECK(screen_has("OUT     .BIN   1K") && screen_has("77 66"));
    printf("+3DOS's OPEN / READ / CLOSE, OPEN (made) / REF HEAD / WRITE / CLOSE, FREE SPACE; the file BASIC's: %s\n",
           screen_has("77 66") ? "yes" : "NO");
}


static void scroll_q(void)              /* scroll? as the original's (measured): asked at the first scroll after CLS and a
                                         * screenful after each answer; N stops (D), another key goes on; SCR_CT 255 none */
{
    uint32_t f0, fr, f;
    char l23[40];
    boot(ZXK_48K);
    type_and_wait("10 CLS: FOR i=1 TO 50: PRINT i: NEXT i\nRUN\n", 0);
    for (f = 0; f < 200u && !screen_has("scroll?"); f++) frames(1);
    row_text(23, l23);
    CHECK(!strncmp(l23, "scroll?", 7) && zo_pk(SV_SCR_CT) == 22u);
    {
        char r0[40], r21[40];
        row_text(0, r0); row_text(21, r21);
        CHECK(r0[0] == '1' && r21[0] == '2' && r21[1] == '2');   /* (1-22 on the screen, 23 waiting) */
    }
    press(ZK_Y, 0);
    for (f = 0; f < 200u && !screen_has("scroll?"); f++) frames(1);
    {
        char r0[40], r21[40];
        row_text(0, r0); row_text(21, r21);
        CHECK(screen_has("scroll?") && r0[0] == '2' && r0[1] == '3' && r21[0] == '4' && r21[1] == '4');   /* (a
                                         * screenful more: 23-44, the 23 whose first digit waited for the answer whole) */
    }
    press(ZK_N, 0);
    frames(10);
    CHECK(screen_has("D BREAK - CONT repeats, 10:3"));   /* (the PRINT's statement, as the original's) */
    type_and_wait("CONTINUE\n", 10);   /* (CONTINUE: the PRINT again, then on) */
    for (f = 0; f < 200u && !screen_has("0 OK"); f++) frames(1);
    CHECK(screen_has("0 OK, 10:4") && screen_has("50"));
    boot(ZXK_48K);
    type_and_wait("10 CLS: POKE 23692,255: FOR i=1 TO 60: PRINT i: NEXT i\nRUN\n", 0);
    for (f = 0; f < 400u && !screen_has("0 OK"); f++) frames(1);
    CHECK(screen_has("0 OK, 10:5") && !screen_has("scroll?"));
    printf("scroll?: after 22 lines, again after 22 more, N: D, CONTINUE on; POKE 23692,255: none: %s\n",
           fails ? "SOME WRONG" : "as the original's");
    boot(ZXK_48K);                      /* (the interrupt never jumped over while BASIC spends its time: FRAMES keeps up) */
    type_and_wait("10 FOR i=1 TO 3000: NEXT i\nRUN\n", 0);
    f0 = zo_pk2(SV_FRAMES);
    fr = zx.frames;
    for (f = 0; f < 1000u && !screen_has("0 OK"); f++) frames(1);
    printf("FRAMES during a FOR loop: %u counted in %u frames\n", zo_pk2(SV_FRAMES) - f0, zx.frames - fr);
    CHECK(zo_pk2(SV_FRAMES) - f0 + 2u >= zx.frames - fr);
}


static uint8_t paper[1024][32];
static uint32_t paper_n;
static void paper_take(void)            /* (the printer's rows onto the test's paper) */
{
    while (zxp_rows() && paper_n < 1024u) { memcpy(paper[paper_n++], zxp_row(0), 32u); zxp_take(1); }
}
static void paper_run(uint32_t most)    /* frames till the report, the paper taken all along */
{
    uint32_t f;
    for (f = 0; f < most && !screen_has("0 OK") && !screen_has("BREAK"); f++) { frames(1); paper_take(); }
    frames(2);
    paper_take();
}
static void paper_line(uint32_t l, char *out)   /* the paper's character line l read against the ROM's glyphs (an
                                         * inverted one in lower case); '.' none */
{
    const uint8_t *font = own + 0x3D00;
    uint32_t c, ch, k, inv;
    for (c = 0; c < 32u; c++) {
        out[c] = '.';
        for (ch = 32; ch < 128u && out[c] == '.'; ch++)
            for (inv = 0; inv < 2u; inv++) {
                for (k = 0; k < 8u && l * 8u + k < paper_n; k++)
                    if (paper[l * 8u + k][c] != (uint8_t)(font[(ch - 32u) * 8u + k] ^ (inv ? 0xFFu : 0u))) break;
                if (k == 8u) { out[c] = (char)(inv && ch >= 'A' && ch <= 'Z' ? ch + 32u : ch); break; }
            }
    }
    out[32] = 0;
}
static void printer(void)               /* the ZX Printer (zxprint.h) driven by ZX/FM's ROM as by the original (measured:
                                         * the original's on the same printer, its paper read back) */
{
    char l[40];
    uint32_t y, c, bad = 0, f0, ok;
    boot(ZXK_48K);
    zxp_take(zxp_rows());
    paper_n = 0;
    CHECK(zxp.on);                      /* (attached on the 48K at its start) */
    type_and_wait("10 FOR i=0 TO 175: PLOT i,i: NEXT i: PRINT AT 0,0;\"COPY TEST\": COPY\nRUN\n", 0);
    f0 = zx.frames;
    paper_run(1500);
    for (y = 0; y < 176u && y < paper_n; y++)
        for (c = 0; c < 32u; c++)
            if (paper[y][c] != zx_mem[1][((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | c]) bad++;
    printf("COPY: %u rows, %u bytes unlike the screen, %u frames (the original's: 733)\n", paper_n, bad, zx.frames - f0);
    CHECK(paper_n == 176u && !bad && zx.frames - f0 > 700u && zx.frames - f0 < 780u);
    boot(ZXK_48K);
    paper_n = 0;
    type_and_wait("10 LPRINT \"HELLO\": LPRINT \"AB\";: LPRINT \"CD\": LPRINT INVERSE 1;\"X\";INVERSE 0;\"Y\",\"Z\"\n"
                  "20 LPRINT \"AB\";CHR$ 8;OVER 1;\"_\"\nRUN\n", 0);
    paper_run(600);
    paper_line(0, l); ok = !strncmp(l, "HELLO", 5);
    paper_line(1, l); ok = ok && !strncmp(l, "ABCD", 4);
    paper_line(2, l); ok = ok && l[0] == 'x' && l[1] == 'Y' && l[16] == 'Z';
    {                                   /* (OVER: B and _ together) */
        const uint8_t *font = own + 0x3D00;
        for (y = 0; y < 8u; y++)
            if (paper[24u + y][1] != (uint8_t)(font[('B' - 32) * 8 + y] ^ font[('_' - 32) * 8 + y])) ok = 0;
    }
    printf("LPRINT: lines, ; , INVERSE (E mode's M), OVER (N): %s, %u rows\n", ok ? "as the original's" : "SOME WRONG", paper_n);
    CHECK(ok && paper_n == 32u);
    boot(ZXK_48K);                      /* (ten lines in one statement: the rows waiting full, the statement run again) */
    paper_n = 0;
    type_and_wait("10 LPRINT \"1\"'\"2\"'\"3\"'\"4\"'\"5\"'\"6\"'\"7\"'\"8\"'\"9\"'\"10\"\nRUN\n", 0);
    paper_run(900);
    for (y = 0, ok = paper_n == 80u; y < 10u; y++) {
        char want[4];
        paper_line(y, l);
        sprintf(want, "%u ", y + 1u);
        if (strncmp(l, want, strlen(want))) ok = 0;
    }
    printf("ten lines in one statement: %u rows, %s\n", paper_n, ok ? "in order" : "WRONG");
    CHECK(ok);
    boot(ZXK_48K);                      /* (LLIST n: '>' at n, as LIST n) */
    paper_n = 0;
    type_and_wait("10 REM a\n20 REM b\n30 REM c\nLLIST 20\n", 0);
    paper_run(600);
    paper_line(0, l);
    printf("LLIST 20: %u rows, |%.12s|\n", paper_n, l);
    CHECK(paper_n == 16u && !strncmp(l, "  20>REM b", 10));
    boot(ZXK_48K);                      /* (BREAK at a row: D; the report kept while BREAK is still held) */
    paper_n = 0;
    type_and_wait("10 COPY: GO TO 10\nRUN\n", 0);
    for (y = 0; y < 400u && paper_n < 20u; y++) { frames(1); paper_take(); }
    zxk_set(&zxl.keys_in, ZK_CAPS, 1);
    zxk_set(&zxl.keys_in, ZK_SPACE, 1);
    frames(5);
    ok = screen_has("D BREAK - CONT repeats, 10:1");
    frames(20);
    ok = ok && screen_has("D BREAK - CONT repeats, 10:1");
    zxk_set(&zxl.keys_in, ZK_CAPS, 0);
    zxk_set(&zxl.keys_in, ZK_SPACE, 0);
    paper_take();
    printf("BREAK in COPY: %u rows, the report %s\n", paper_n, ok ? "D, kept while held" : "WRONG");
    CHECK(ok && paper_n < 176u);
    zxl_reset_model(ZXK_128K, own, own);   /* (128 BASIC: its printer is the RS232's, nothing there: waiting, BREAK: L) */
    frames(100);
    press(ZK_6, 1);
    press(ZK_ENTER, 0);
    zxp_take(zxp_rows());
    paper_n = 0;
    type_and_wait("LPRINT \"HELLO\"\n", 50);
    paper_take();
    ok = paper_n == 0u && !screen_has("0 OK");
    zxk_set(&zxl.keys_in, ZK_CAPS, 1);
    zxk_set(&zxl.keys_in, ZK_SPACE, 1);
    frames(5);
    zxk_set(&zxl.keys_in, ZK_CAPS, 0);
    zxk_set(&zxl.keys_in, ZK_SPACE, 0);
    frames(5);
    printf("128 BASIC's LPRINT: waiting, BREAK: %s\n", screen_has("L BREAK into program, 0:1") ? "L" : "WRONG");
    CHECK(ok && screen_has("L BREAK into program, 0:1"));
}


static void tape_real(const char *path)   /* TAPE LOADS REAL on ZX/FM's ROM: its LD-BYTES (zxload.h) reads the signal,
                                         * as the original's does (measured: the same tape 1,198 frames on the original's,
                                         * the pilot left a second unread first, the border's stripes); FAST FORWARD; BREAK */
{
    static uint8_t t[4096];
    FILE *f = fopen(path, "rb");
    uint32_t n, fr, f0, cols = 0, mode;
    if (!f) { printf("tape REAL: no %s\n", path); fails++; return; }
    n = (uint32_t)fread(t, 1, sizeof t, f);
    fclose(f);
    for (mode = 0; mode < 4; mode++) {   /* (0 whole, 1 FAST FORWARD at 300, 2 BREAK at 300, 3 the 128K's Tape Loader) */
        if (mode == 3) {
            zxl_reset_model(ZXK_128K, own, own);
            frames(100);
        } else
            boot(ZXK_48K);
        zxp.on = 0;
        CHECK(zx_tape_insert(t, n) == 0);
        zx.tape_real = 1;
        zx.tape_on = 0;
        if (mode == 3) press(ZK_ENTER, 0);   /* (the menu's Tape Loader) */
        else type_and_wait("LOAD \"\"\n", 0);
        f0 = zx.frames;
        cols = 0;
        for (fr = 0; fr < 2000u; fr++) {
            frames(1);
            cols |= 1u << (zx.border & 7u);
            if (zx.frames - f0 == 300u && mode == 1u) {
                zx.tape_real = 0; zx.tape_on = 1;
                CHECK(zo_ld_ff());
            }
            if (zx.frames - f0 == 300u && mode == 2u) { zxk_set(&zxl.keys_in, ZK_CAPS, 1); zxk_set(&zxl.keys_in, ZK_SPACE, 1); }
            if (zx.frames - f0 == 310u && mode == 2u) { zxk_set(&zxl.keys_in, ZK_CAPS, 0); zxk_set(&zxl.keys_in, ZK_SPACE, 0); }
            if (zx.cpu.pc >= 0x8000u || (mode == 2u && fr > 330u)) break;
        }
        if (mode == 2u) {
            printf("tape REAL, BREAK in the second block: %s\n", screen_has("D BREAK - CONT repeats, 0:1") ? "D" : "WRONG");
            CHECK(screen_has("D BREAK - CONT repeats, 0:1"));
            continue;
        }
        printf("tape REAL%s: %u frames, its code running %s, the border's colours %02X\n", mode == 1u ? ", FAST FORWARD at 300" : mode == 3u ? ", the 128K's Tape Loader" : "",
               zx.frames - f0, zx.cpu.pc >= 0x8000u ? "yes" : "NO", cols);
        CHECK(zx.cpu.pc >= 0x8000u && (cols & 0x66u) == 0x66u);   /* (red, cyan, blue, yellow) */
        if (mode == 0u) CHECK(zx.frames - f0 > 1000u && zx.frames - f0 < 1250u);
        if (mode == 1u) CHECK(zx.frames - f0 < 330u);
    }
    zx.tape_real = 0;
}


static void calc_exact(void)            /* the calculator's four operations and the typed numbers, bit for bit as the
                                         * original's (its results measured: RST 28 on random operands and probes, the
                                         * numbers typed into a program; the expected bytes below are those results) */
{
    static const struct { uint8_t op, a[5], b[5], r[5]; } OPS[] = {
        {0x0F, {0x81, 0x3A, 0x89, 0xB8, 0xFB}, {0x7C, 0x4D, 0xE4, 0x12, 0xA1}, {0x81, 0x40, 0xF8, 0xD9, 0x90}},
        {0x0F, {0x00, 0x00, 0xB4, 0x01, 0x00}, {0x00, 0x00, 0xA8, 0x01, 0x00}, {0x00, 0x00, 0x5C, 0x03, 0x00}},
        {0x0F, {0x7D, 0x30, 0x98, 0x9E, 0xAD}, {0x7C, 0xBC, 0xE8, 0xFB, 0x34}, {0x7C, 0x24, 0x48, 0x42, 0x26}},
        {0x0F, {0x00, 0x00, 0x2F, 0x00, 0x00}, {0x7D, 0xAF, 0xF2, 0xD1, 0xE2}, {0x86, 0x3B, 0xA8, 0x06, 0x97}},
        {0x0F, {0x7D, 0xFF, 0xAE, 0x65, 0xA2}, {0x00, 0xFF, 0xD4, 0xFC, 0x00}, {0x8A, 0xCB, 0x07, 0xFD, 0x73}},
        {0x0F, {0x7D, 0x0B, 0xE3, 0xC7, 0xB7}, {0x87, 0x9C, 0x75, 0x5C, 0xC3}, {0x87, 0x9C, 0x52, 0x63, 0xD1}},
        {0x0F, {0x80, 0xF9, 0xC3, 0x5D, 0xB5}, {0x61, 0xB3, 0x04, 0x74, 0xBE}, {0x80, 0xF9, 0xC3, 0x5D, 0xB6}},
        {0x0F, {0x87, 0xCE, 0xFC, 0x2F, 0xFE}, {0x79, 0xD5, 0xC9, 0xB3, 0x87}, {0x87, 0xCE, 0xFF, 0x87, 0x25}},
        {0x03, {0x79, 0xF5, 0xDB, 0xF9, 0x8E}, {0x7B, 0x07, 0x53, 0xEE, 0x05}, {0x7B, 0xC4, 0xCA, 0xEC, 0x68}},
        {0x03, {0x00, 0xFF, 0xB7, 0xFC, 0x00}, {0x00, 0xFF, 0xB8, 0xFE, 0x00}, {0x00, 0xFF, 0xFF, 0xFD, 0x00}},
        {0x03, {0x7D, 0xFF, 0xEC, 0x9B, 0xA1}, {0x78, 0xE3, 0x5C, 0x4E, 0xFA}, {0x7D, 0xF8, 0xD1, 0xB9, 0x29}},
        {0x03, {0x00, 0x00, 0x11, 0x01, 0x00}, {0x7B, 0xEE, 0x92, 0xC5, 0x07}, {0x89, 0x08, 0x83, 0xBA, 0x4B}},
        {0x03, {0x7D, 0xE2, 0xAF, 0x90, 0x83}, {0x00, 0xFF, 0x22, 0xFF, 0x00}, {0x88, 0x5D, 0xE3, 0xAA, 0x0E}},
        {0x03, {0x94, 0xAC, 0xEB, 0x51, 0xF7}, {0x85, 0x34, 0xDC, 0x90, 0x71}, {0x94, 0xAC, 0xEC, 0xBB, 0xB0}},
        {0x03, {0x82, 0xC6, 0xD0, 0x66, 0x8A}, {0x86, 0x54, 0xF0, 0x31, 0x38}, {0x86, 0xE1, 0x5D, 0x37, 0xA1}},
        {0x03, {0x81, 0xFB, 0xFE, 0x2F, 0x2D}, {0x7B, 0xC6, 0x4E, 0x2B, 0xC7}, {0x81, 0xF8, 0xE4, 0xF6, 0x7E}},
        {0x04, {0x7E, 0x90, 0x43, 0xDA, 0x0B}, {0x7F, 0xE9, 0x1D, 0x55, 0xA4}, {0x7D, 0x03, 0x5E, 0x49, 0x67}},
        {0x04, {0x00, 0x00, 0x81, 0x01, 0x00}, {0x00, 0xFF, 0x18, 0xFF, 0x00}, {0x91, 0xAE, 0x74, 0x00, 0x00}},
        {0x04, {0x7B, 0xFB, 0x1B, 0x61, 0x73}, {0x7E, 0x3B, 0x55, 0xF0, 0x40}, {0x79, 0xB7, 0xC1, 0x4B, 0xEF}},
        {0x04, {0x00, 0x00, 0xD3, 0x00, 0x00}, {0x84, 0xD8, 0x55, 0xFB, 0xC4}, {0x8C, 0xB2, 0x4E, 0xDE, 0x83}},
        {0x04, {0x7D, 0x75, 0xA9, 0x64, 0xD7}, {0x00, 0xFF, 0x5F, 0xFE, 0x00}, {0x86, 0xC8, 0x14, 0x76, 0xA1}},
        {0x04, {0x71, 0xCD, 0xF4, 0x10, 0x4A}, {0x7C, 0xB6, 0xBB, 0xDA, 0x48}, {0x6D, 0x13, 0x02, 0xA4, 0x78}},
        {0x04, {0x7A, 0x33, 0xC0, 0xA3, 0xF6}, {0x69, 0x81, 0xC7, 0x24, 0xC9}, {0x62, 0xB6, 0x3F, 0xCE, 0x65}},
        {0x04, {0x83, 0x11, 0x5E, 0x8F, 0x99}, {0x85, 0xFF, 0xD1, 0xB9, 0x48}, {0x88, 0x91, 0x44, 0x48, 0x73}},
        {0x05, {0x7C, 0xC1, 0xB6, 0xE5, 0xC0}, {0x83, 0xBD, 0xA0, 0x71, 0xD4}, {0x7A, 0x02, 0xC2, 0x5D, 0xCE}},
        {0x05, {0x00, 0x00, 0xA5, 0x01, 0x00}, {0x00, 0x00, 0xE5, 0x01, 0x00}, {0x80, 0x5E, 0x37, 0xF3, 0x54}},
        {0x05, {0x7B, 0x80, 0xFC, 0xD9, 0x9B}, {0x7D, 0xD3, 0x07, 0xC2, 0xFB}, {0x7E, 0x1C, 0x79, 0x74, 0x9A}},
        {0x05, {0x00, 0xFF, 0x95, 0xFF, 0x00}, {0x7B, 0x34, 0xE6, 0xD5, 0x4E}, {0x8D, 0x97, 0x6B, 0x54, 0x7D}},
        {0x05, {0x87, 0x14, 0x2D, 0xC6, 0x1E}, {0x00, 0xFF, 0x19, 0xFF, 0x00}, {0x7F, 0xA4, 0x37, 0x29, 0x22}},
        {0x05, {0x92, 0x57, 0xC9, 0xAA, 0x32}, {0x79, 0xA4, 0x88, 0x15, 0xC0}, {0x9A, 0xA7, 0xE0, 0x25, 0x16}},
        {0x05, {0x81, 0x76, 0xD1, 0x1D, 0xFF}, {0x76, 0x5F, 0x6A, 0x2E, 0xD8}, {0x8C, 0x0D, 0x68, 0x5B, 0xBD}},
        {0x05, {0x87, 0x47, 0xBB, 0x43, 0x50}, {0x79, 0x20, 0xB1, 0x67, 0x3C}, {0x8F, 0x1F, 0x18, 0x9B, 0xFA}},
        {0x04, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x00, 0x00, 0x04, 0x00, 0x00}, {0x00, 0x00, 0x0C, 0x00, 0x00}},
        {0x04, {0x82, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x83, 0x40, 0x00, 0x00, 0x00}},
        {0x04, {0x00, 0xFF, 0xFD, 0xFF, 0x00}, {0x00, 0x00, 0x04, 0x00, 0x00}, {0x00, 0xFF, 0xF4, 0xFF, 0x00}},
        {0x04, {0x00, 0x00, 0x2C, 0x01, 0x00}, {0x00, 0x00, 0x2C, 0x01, 0x00}, {0x91, 0x2F, 0xC8, 0x00, 0x00}},
        {0x04, {0x81, 0x40, 0x00, 0x00, 0x00}, {0x82, 0x00, 0x00, 0x00, 0x00}, {0x82, 0x40, 0x00, 0x00, 0x00}},
        {0x04, {0x00, 0x00, 0xFF, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x01, 0x00}, {0x00, 0x00, 0xFF, 0xFF, 0x00}},
        {0x05, {0x00, 0x00, 0x06, 0x00, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x82, 0x00, 0x00, 0x00, 0x00}},
        {0x05, {0x00, 0x00, 0x07, 0x00, 0x00}, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x82, 0x60, 0x00, 0x00, 0x00}},
        {0x05, {0x00, 0x00, 0x01, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x00, 0x00}, {0x81, 0x00, 0x00, 0x00, 0x00}},
        {0x05, {0x83, 0x40, 0x00, 0x00, 0x00}, {0x82, 0x40, 0x00, 0x00, 0x00}, {0x82, 0x00, 0x00, 0x00, 0x00}},
        {0x05, {0x00, 0xFF, 0xFA, 0xFF, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x82, 0x80, 0x00, 0x00, 0x00}},
        {0x05, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x05, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x00, 0x00, 0x05, 0x00, 0x00}},
        {0x0F, {0x82, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x83, 0x20, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x40, 0x00, 0x00, 0x00}, {0x81, 0x40, 0x00, 0x00, 0x00}, {0x82, 0x40, 0x00, 0x00, 0x00}},
        {0x0F, {0x00, 0x00, 0x60, 0xEA, 0x00}, {0x00, 0x00, 0x10, 0x27, 0x00}, {0x91, 0x08, 0xB8, 0x00, 0x00}},
        {0x0F, {0x00, 0xFF, 0xA0, 0x15, 0x00}, {0x00, 0xFF, 0xF0, 0xD8, 0x00}, {0x91, 0x88, 0xB8, 0x00, 0x00}},
        {0x0F, {0x00, 0xFF, 0xFB, 0xFF, 0x00}, {0x00, 0x00, 0x05, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x83, 0x20, 0x00, 0x00, 0x00}, {0x83, 0xA0, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x03, {0x00, 0x00, 0x05, 0x00, 0x00}, {0x00, 0x00, 0x05, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x03, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x07, 0x00, 0x00}, {0x00, 0xFF, 0xFB, 0xFF, 0x00}},
        {0x03, {0x82, 0x20, 0x00, 0x00, 0x00}, {0x80, 0x00, 0x00, 0x00, 0x00}, {0x82, 0x00, 0x00, 0x00, 0x00}},
        {0x03, {0x00, 0xFF, 0x01, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x00, 0x00}, {0x00, 0xFF, 0x00, 0x00, 0x00}},
        {0x03, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x81, 0x80, 0x00, 0x01, 0x80}, {0x82, 0x80, 0x00, 0x00, 0xC0}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x7D, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x88, 0x00, 0x00, 0x18}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x79, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x80, 0x00, 0x01}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x75, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x08, 0x00, 0x00}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x71, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x80, 0x00}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x6D, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x08, 0x00}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x69, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x00, 0x80}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x65, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x00, 0x08}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x61, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x00, 0x01}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x5D, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x80, 0x00, 0x00, 0x00}, {0x59, 0x80, 0x00, 0x01, 0x80}, {0x81, 0x80, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x80, 0xFF, 0xFF, 0xFF, 0xFF}, {0x62, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x80, 0x80, 0x00, 0x00, 0x01}, {0x80, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x80, 0x80, 0x00, 0x00, 0xFF}, {0x7F, 0x7F, 0xFF, 0xFE, 0x04}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x7F, 0xFF, 0xFF, 0xFF, 0xFF}, {0x80, 0x00, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x79, 0x80, 0x00, 0x00, 0x80}, {0x80, 0x7F, 0x00, 0x00, 0x00}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x61, 0x80, 0x00, 0x00, 0x01}, {0x80, 0x7F, 0xFF, 0xFF, 0xFE}},
        {0x0F, {0x81, 0x00, 0x00, 0x00, 0x00}, {0x60, 0xFF, 0xFF, 0xFF, 0xFF}, {0x81, 0x00, 0x00, 0x00, 0x00}},
    };
    static const struct { const char *s; uint8_t r[5]; } LITS[] = {
        {"28.0", {0x00, 0x00, 0x1C, 0x00, 0x00}},
        {"28.0864286", {0x85, 0x60, 0xB1, 0x01, 0x7A}},
        {"0.604002", {0x80, 0x1A, 0x9F, 0xE0, 0x04}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.84", {0x80, 0x57, 0x0A, 0x3D, 0x70}},
        {"31.980", {0x85, 0x7F, 0xD7, 0x0A, 0x3D}},
        {"0.82014", {0x80, 0x51, 0xF4, 0xB1, 0xEE}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.868776", {0x80, 0x5E, 0x68, 0x1A, 0x9B}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.2828", {0x7F, 0x10, 0xCB, 0x29, 0x5F}},
        {"0.64", {0x80, 0x23, 0xD7, 0x0A, 0x3D}},
        {"66.23982", {0x87, 0x04, 0x7A, 0xC9, 0xB0}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.8150", {0x80, 0x50, 0xA3, 0xD7, 0x09}},
        {"0.0020", {0x78, 0x03, 0x12, 0x6E, 0x97}},
        {"0.862142", {0x80, 0x5C, 0xB5, 0x56, 0x8F}},
        {"0.4", {0x7F, 0x4C, 0xCC, 0xCC, 0xCC}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.8242", {0x80, 0x52, 0xFE, 0xC5, 0x6C}},
        {"0.6042892", {0x80, 0x1A, 0xB2, 0xB2, 0x6E}},
        {"0.6280", {0x80, 0x20, 0xC4, 0x9B, 0xA5}},
        {"0.82666", {0x80, 0x53, 0x9F, 0xFD, 0x60}},
        {"0.6", {0x80, 0x19, 0x99, 0x99, 0x99}},
        {"0.87", {0x80, 0x5E, 0xB8, 0x51, 0xEB}},
        {"7.3", {0x83, 0x69, 0x99, 0x99, 0x9A}},
        {"1E3", {0x00, 0x00, 0xE8, 0x03, 0x00}},
        {"1.5E-3", {0x77, 0x44, 0x9B, 0xA5, 0xE3}},
        {"3.14159265", {0x82, 0x49, 0x0F, 0xDA, 0x9E}},
        {".5", {0x7F, 0x7F, 0xFF, 0xFF, 0xFF}},
        {"123456789", {0x9B, 0x6B, 0x79, 0xA2, 0xA0}},
        {"65535.5", {0x90, 0x7F, 0xFF, 0x80, 0x00}},
    };
    uint32_t i, bad = 0;
    for (i = 0; i < sizeof OPS / sizeof OPS[0]; i++) {
        zxn a, b, r;
        memcpy(a.b, OPS[i].a, 5); memcpy(b.b, OPS[i].b, 5);
        if (OPS[i].op == 0x0F) zxn_add(&r, &a, &b);
        else if (OPS[i].op == 0x03) zxn_sub(&r, &a, &b);
        else if (OPS[i].op == 0x04) zxn_mul(&r, &a, &b);
        else zxn_div(&r, &a, &b);
        if (memcmp(r.b, OPS[i].r, 5)) { bad++; printf("  op %02X %02X%02X%02X%02X%02X %02X%02X%02X%02X%02X: %02X%02X%02X%02X%02X, the original's %02X%02X%02X%02X%02X\n", OPS[i].op, a.b[0], a.b[1], a.b[2], a.b[3], a.b[4], b.b[0], b.b[1], b.b[2], b.b[3], b.b[4], r.b[0], r.b[1], r.b[2], r.b[3], r.b[4], OPS[i].r[0], OPS[i].r[1], OPS[i].r[2], OPS[i].r[3], OPS[i].r[4]); }
    }
    for (i = 0; i < sizeof LITS / sizeof LITS[0]; i++) {
        zxn r;
        uint32_t used;
        zxn_parse((const uint8_t *)LITS[i].s, (uint32_t)strlen(LITS[i].s), &r, &used);
        if (memcmp(r.b, LITS[i].r, 5)) { bad++; printf("  %s: %02X%02X%02X%02X%02X, the original's %02X%02X%02X%02X%02X\n", LITS[i].s, r.b[0], r.b[1], r.b[2], r.b[3], r.b[4], LITS[i].r[0], LITS[i].r[1], LITS[i].r[2], LITS[i].r[3], LITS[i].r[4]); }
    }
    {   /* x ^ y's edges as the original's (measured, BASIC's reports too): 0 ^ 0 the integer 1, x ^ 0 a float 1, a negative
         * base A Invalid argument whatever the power, 0 to a negative power 6, whole powers in the float form */
        static const struct { uint8_t a[5], b[5], r[5]; int rc; } POW[] = {
            {{0x00, 0xFF, 0xFE, 0xFF, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, {0}, 10},
            {{0x00, 0xFF, 0xFE, 0xFF, 0x00}, {0x00, 0x00, 0x02, 0x00, 0x00}, {0}, 10},
            {{0x00, 0x00, 0x00, 0x00, 0x00}, {0x80, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, 0},
            {{0x00, 0x00, 0x00, 0x00, 0x00}, {0x80, 0x80, 0x00, 0x00, 0x00}, {0}, 6},
            {{0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x00, 0x00}, 0},
            {{0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x81, 0x00, 0x00, 0x00, 0x00}, 0},
            {{0x81, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00}, {0x81, 0x00, 0x00, 0x00, 0x00}, 0},
            {{0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x01, 0x00, 0x00}, {0x82, 0x00, 0x00, 0x00, 0x00}, 0},
            {{0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0xFF, 0xFF, 0xFF, 0x00}, {0x80, 0x00, 0x00, 0x00, 0x00}, 0},
            {{0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x84, 0x00, 0x00, 0x00, 0x00}, 0},
        };
        for (i = 0; i < sizeof POW / sizeof POW[0]; i++) {
            zxn a, b, r;
            int rc;
            memcpy(a.b, POW[i].a, 5); memcpy(b.b, POW[i].b, 5);
            memset(r.b, 0, 5);
            rc = zxn_pow(&r, &a, &b);
            if (rc != POW[i].rc || (!rc && memcmp(r.b, POW[i].r, 5))) {
                bad++;
                printf("  ^ %02X%02X%02X%02X%02X %02X%02X%02X%02X%02X: report %d %02X%02X%02X%02X%02X, the original's %d\n", a.b[0], a.b[1],
                       a.b[2], a.b[3], a.b[4], b.b[0], b.b[1], b.b[2], b.b[3], b.b[4], rc, r.b[0], r.b[1], r.b[2], r.b[3], r.b[4], POW[i].rc);
            }
        }
    }
    {   /* EXP, LN, SIN, COS, TAN, SQR, powers and ATN as the original's: its results on these operands (black box), matched
         * bit for bit by ZX/FM's EXP, LN, SIN / COS and ATN series, SQR as x ^ 0.5 and x ^ y as EXP (y * LN x) (SQR 25 is
         * 5.0000000012 there; 10 ^ 2 100.00000003; ATN beyond 1 as pi/2 - ATN (1 / x); LN next to 1 to its last bit, from
         * both sides; SIN next to pi; past 2^32 turns SIN 0, COS 1; COS 0 the float 1) */
        static const struct { uint8_t op, a[5], b[5], r[5]; } FN[] = {
            {0x26, {0x85, 0xC9, 0xB8, 0x51, 0xEC}, {0}, {0x5C, 0x45, 0x0D, 0xBA, 0xEA}},
            {0x26, {0x85, 0xA3, 0x51, 0xEB, 0x85}, {0}, {0x63, 0x3B, 0x10, 0x23, 0x89}},
            {0x26, {0x84, 0xF9, 0xD7, 0x0A, 0x3D}, {0}, {0x6A, 0x31, 0x94, 0x37, 0x7F}},
            {0x26, {0x84, 0xAD, 0x0A, 0x3D, 0x71}, {0}, {0x71, 0x28, 0x93, 0x63, 0xCC}},
            {0x26, {0x83, 0xC0, 0x7A, 0xE1, 0x48}, {0}, {0x78, 0x20, 0x07, 0x6A, 0xE3}},
            {0x26, {0x81, 0x9B, 0x85, 0x1E, 0xB8}, {0}, {0x7F, 0x17, 0xEA, 0x60, 0x01}},
            {0x26, {0x82, 0x65, 0x70, 0xA3, 0xD7}, {0}, {0x86, 0x10, 0x36, 0xA3, 0x67}},
            {0x26, {0x84, 0x06, 0x28, 0xF5, 0xC3}, {0}, {0x8D, 0x08, 0xE6, 0xDE, 0x54}},
            {0x28, {0x00, 0x00, 0x19, 0x00, 0x00}, {0}, {0x83, 0x20, 0x00, 0x00, 0x01}},
            {0x28, {0x00, 0x00, 0x64, 0x00, 0x00}, {0}, {0x84, 0x20, 0x00, 0x00, 0x01}},
            {0x28, {0x00, 0x00, 0x02, 0x00, 0x00}, {0}, {0x81, 0x35, 0x04, 0xF3, 0x35}},
            {0x06, {0x00, 0x00, 0x0A, 0x00, 0x00}, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x87, 0x48, 0x00, 0x00, 0x01}},
            {0x06, {0x00, 0x00, 0x03, 0x00, 0x00}, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x84, 0x10, 0x00, 0x00, 0x01}},
            {0x06, {0x00, 0x00, 0x02, 0x00, 0x00}, {0x00, 0x00, 0x0A, 0x00, 0x00}, {0x8B, 0x00, 0x00, 0x00, 0x00}},
            {0x24, {0x80, 0xFF, 0x87, 0xD9, 0xC5}, {0}, {0x80, 0xC8, 0xD3, 0xB9, 0x6A}},
            {0x24, {0x80, 0xC0, 0xFB, 0x38, 0xA9}, {0}, {0x80, 0xA5, 0x5C, 0xF9, 0x86}},
            {0x24, {0x80, 0x83, 0xB6, 0x45, 0xA2}, {0}, {0x7F, 0xF3, 0x4A, 0xD1, 0xE6}},
            {0x24, {0x7F, 0x85, 0xB7, 0xA3, 0x28}, {0}, {0x7F, 0x82, 0xCB, 0xB9, 0x5E}},
            {0x24, {0x7E, 0x0C, 0x1E, 0x09, 0x8F}, {0}, {0x7E, 0x0B, 0x40, 0xA6, 0x61}},
            {0x24, {0x7F, 0x5A, 0x06, 0xD3, 0xA0}, {0}, {0x7F, 0x4E, 0x1E, 0x7A, 0x4C}},
            {0x24, {0x00, 0x00, 0x01, 0x00, 0x00}, {0}, {0x80, 0x49, 0x0F, 0xDA, 0xA2}},
            {0x24, {0x00, 0xFF, 0xFF, 0xFF, 0x00}, {0}, {0x80, 0xC9, 0x0F, 0xDA, 0xA2}},
            {0x24, {0x84, 0x1E, 0x00, 0x00, 0x00}, {0}, {0x81, 0x3C, 0x24, 0xD9, 0x58}},
            {0x24, {0x84, 0xF0, 0x00, 0x00, 0x00}, {0}, {0x81, 0xC0, 0x8A, 0x8C, 0x67}},
            {0x25, {0x80, 0x7F, 0xFF, 0xFF, 0xFF}, {0}, {0x61, 0x80, 0x00, 0x00, 0x00}},
            {0x25, {0x81, 0x00, 0x00, 0x00, 0x02}, {0}, {0x62, 0x7F, 0xFF, 0xFF, 0xFC}},
            {0x25, {0x80, 0x7F, 0xFF, 0xF0, 0x01}, {0}, {0x6C, 0xFF, 0xF0, 0x07, 0xFE}},
            {0x25, {0x81, 0x00, 0x00, 0x01, 0x01}, {0}, {0x6A, 0x00, 0x7F, 0xFF, 0x7E}},
            {0x25, {0x81, 0x70, 0x20, 0xB4, 0xE1}, {0}, {0x80, 0x21, 0x0F, 0x5F, 0xF4}},
            {0x25, {0x89, 0x0A, 0x90, 0x17, 0xB0}, {0}, {0x83, 0x33, 0xFB, 0xAB, 0x30}},
            {0x25, {0x42, 0x6B, 0x2B, 0x28, 0x60}, {0}, {0x86, 0xAC, 0x3D, 0x70, 0xA4}},
            {0x25, {0x82, 0x50, 0x47, 0xAA, 0xBD}, {0}, {0x81, 0x17, 0x0A, 0x3D, 0x71}},
            {0x1F, {0x82, 0x49, 0x23, 0x33, 0x29}, {0}, {0x77, 0x9A, 0xC4, 0x2F, 0xC1}},
            {0x1F, {0x84, 0x16, 0xD1, 0x24, 0xA7}, {0}, {0x77, 0xA8, 0x15, 0x98, 0xEE}},
            {0x1F, {0x86, 0x16, 0xCD, 0xC5, 0x8F}, {0}, {0x77, 0x70, 0xCA, 0x55, 0x37}},
            {0x1F, {0x83, 0xC9, 0x17, 0xE4, 0xF7}, {0}, {0x77, 0x80, 0xA5, 0x4F, 0x7D}},
            {0x1F, {0x82, 0x49, 0x0D, 0x99, 0xE1}, {0}, {0x74, 0x10, 0x30, 0x56, 0xD1}},
            {0x1F, {0xE0, 0xB0, 0x00, 0x00, 0x00}, {0}, {0x00, 0x00, 0x00, 0x00, 0x00}},
            {0x20, {0x84, 0x8E, 0x25, 0x8E, 0x6C}, {0}, {0x80, 0xDB, 0x7E, 0x44, 0x9C}},
            {0x20, {0x81, 0x49, 0xC9, 0x3C, 0x3E}, {0}, {0x79, 0xB9, 0x61, 0x5B, 0x75}},
            {0x20, {0x81, 0xF2, 0x80, 0x4E, 0x6B}, {0}, {0x7F, 0xA2, 0xE0, 0x6E, 0xFE}},
            {0x20, {0xE0, 0xB0, 0x00, 0x00, 0x00}, {0}, {0x81, 0x00, 0x00, 0x00, 0x00}},
            {0x20, {0x00, 0x00, 0x00, 0x00, 0x00}, {0}, {0x81, 0x00, 0x00, 0x00, 0x00}},
            {0x21, {0x81, 0xBD, 0xFB, 0xE7, 0x6D}, {0}, {0x84, 0xB8, 0x69, 0x07, 0xD9}},
            {0x21, {0x7F, 0xD1, 0x47, 0xAE, 0x14}, {0}, {0x7F, 0xDD, 0xC5, 0x4B, 0xFD}},
            {0x21, {0x80, 0x2A, 0x4D, 0xD2, 0xF2}, {0}, {0x80, 0x48, 0xD8, 0x61, 0x1A}},
            /* (the series' last three constants as fitted: each of these was a bit or two off before) */
            {0x1F, {0x83, 0x80, 0x00, 0x73, 0xC6}, {0}, {0x80, 0x41, 0xC0, 0x2C, 0x4D}},
            {0x1F, {0x82, 0x7A, 0x53, 0x78, 0xD8}, {0}, {0x80, 0xB2, 0x2A, 0x40, 0xC6}},
            {0x1F, {0x82, 0xE9, 0x86, 0x11, 0x63}, {0}, {0x7F, 0x78, 0xB3, 0x8F, 0x96}},
            {0x20, {0x82, 0xEA, 0xF8, 0xB9, 0x3B}, {0}, {0x80, 0xDC, 0xE6, 0x48, 0x77}},
            {0x20, {0x82, 0x57, 0x0B, 0x32, 0x2D}, {0}, {0x80, 0xF9, 0xEA, 0x48, 0x8C}},
            {0x20, {0x81, 0x4C, 0x3A, 0x13, 0xF2}, {0}, {0x7B, 0xCA, 0x89, 0x0B, 0x43}},
            {0x21, {0x7E, 0x25, 0xCB, 0xB3, 0x45}, {0}, {0x7E, 0x27, 0x42, 0x83, 0xF7}},
            {0x21, {0x81, 0xB9, 0xBD, 0x96, 0xAE}, {0}, {0x84, 0x85, 0x07, 0xDB, 0x34}},
            {0x21, {0x80, 0x7C, 0xD3, 0x91, 0x8C}, {0}, {0x81, 0x42, 0x03, 0xEC, 0xB0}},
        };
        for (i = 0; i < sizeof FN / sizeof FN[0]; i++) {
            zxn a, b, r;
            memcpy(a.b, FN[i].a, 5); memcpy(b.b, FN[i].b, 5);
            memset(r.b, 0, 5);
            if (FN[i].op == 0x26) zxn_exp(&r, &a);
            else if (FN[i].op == 0x28) zxn_sqrt(&r, &a);
            else if (FN[i].op == 0x24) zxn_atn(&r, &a);
            else if (FN[i].op == 0x25) zxn_ln(&r, &a);
            else if (FN[i].op == 0x1F || FN[i].op == 0x20) zxn_sin_cos(&r, &a, FN[i].op == 0x20);
            else if (FN[i].op == 0x21) zxn_tan(&r, &a);
            else zxn_pow(&r, &a, &b);
            if (memcmp(r.b, FN[i].r, 5)) {
                bad++;
                printf("  fn %02X %02X%02X%02X%02X%02X: %02X%02X%02X%02X%02X, the original's %02X%02X%02X%02X%02X\n", FN[i].op, a.b[0], a.b[1],
                       a.b[2], a.b[3], a.b[4], r.b[0], r.b[1], r.b[2], r.b[3], r.b[4], FN[i].r[0], FN[i].r[1], FN[i].r[2], FN[i].r[3], FN[i].r[4]);
            }
        }
    }
    printf("the calculator: %u operations, %u typed numbers, 10 powers' edges and the functions' results, %u unlike the original's\n", (unsigned)(sizeof OPS / sizeof OPS[0]), (unsigned)(sizeof LITS / sizeof LITS[0]), bad);
    CHECK(!bad);
}

static void k16(void)
{
    boot(ZXK_16K);
    printf("the 16K: RAMTOP %04X, the start line %s\n", zo_pk2(SV_RAMTOP), screen_has("@ ZX/FM v1.0") ? "shown" : "MISSING");
    CHECK(zo_pk2(SV_RAMTOP) == 0x7F57u && screen_has("@ ZX/FM v1.0"));
    type_and_wait("PRINT PEEK 23733\n", 10);
    CHECK(screen_has("127"));
}

int main(int argc, char **argv)
{
    int a;
    if (argc < 2) { fprintf(stderr, "usage: rom_host OUT_DIR [TAPE ...]\n"); return 3; }
    out_dir = argv[1];
    z80_tables();
    zxos_rom_make(own, zxfm_rom_font);
    start();
    program();
    reports();
    stage2();
    review_cases();
    play128();
    menu128(argc > 2 ? argv[2] : NULL);
    fullscreen128();
    compat_cases(argc > 2 ? argv[2] : NULL);
    corpus_cases();
    p3dos();
    p3dos_calls();
    scroll_q();
    printer();
    if (argc > 2) tape_real(argv[2]);
    calc_exact();
    basic128_cases();
    tape_real_end();
    for (a = 2; a < argc; a++)
        tape(argv[a], strstr(argv[a], "zxfm-demo") != NULL);
    k16();
    printf(fails ? "ZX/FM ROM: %d FAILED\n" : "ZX/FM ROM: all passed\n", fails);
    return fails ? 1 : 0;
}
