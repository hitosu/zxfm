/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* stmt_host.c: going on with a program, ZX/FM's ROM against the original 48K ROM (a test reference, run, never read):
 * machine code jumping to 0x1B76 (BREAK checked first) or 0x1B7D to go on with the program instead of returning from
 * its USR (from where CH_ADD stands, or to a jump it set in NEWPPC / NSPPC), and how STOP, BREAK (L) and other
 * reports leave the statement counters (SUBPPC, OLDPPC, OSPPC, NEWPPC, NSPPC). Each case typed and run on both ROMs,
 * the machine code poked at 40000; the screen's text and those variables compared.
 *   stmt_host ROMDIR (its 48.rom) */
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

static uint8_t own[16384], ref48[16384];
static void frames(uint32_t f)
{
    int16_t b[ZXB_N];
    uint32_t n = (uint32_t)(((uint64_t)f * (uint32_t)zx.frame_t * ZXL_RATE) / ((uint64_t)zx.cpu_hz * ZXB_N)) + 1u;
    while (n--) zxl_half(b);
}
static void row_text(uint32_t r, const uint8_t *font, char *out)   /* a row read against the ROM's own characters */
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
static void type_wait(const char *s)
{
    zxt_start(s, (uint32_t)strlen(s));
    while (zxt.active) frames(1);
}
static uint8_t pk(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void po(uint32_t a, uint8_t v) { a &= 0xFFFFu; zx.wr[a >> 14][a & 0x3FFFu] = v; }
static uint32_t pk2(uint32_t a) { return pk(a) | (uint32_t)pk(a + 1u) << 8; }

typedef struct { const char *name; const char *prog; uint8_t code[64]; uint32_t ncode; const char *cmd; } case_t;
/* (the LOOK-VARS cases: the code stored the registers after its call at A000: AF, BC (C compared), DE, HL, then CH_ADD and
 * FLAGS; "LOOK-VARS FLAGS" stores FLAGS alone, from a plain USR) */
#define LV(adr) 0x2A, 0x5D, 0x5C, 0xE5, 0x21, 0x6E, 0x9C, 0x22, 0x5D, 0x5C, 0xCD, (adr) & 0xFF, (adr) >> 8, 0xED, 0x43, 0x02, 0xA0, \
    0xED, 0x53, 0x04, 0xA0, 0x22, 0x06, 0xA0, 0xF5, 0xE1, 0x22, 0x00, 0xA0, 0x2A, 0x5D, 0x5C, 0x22, 0x08, 0xA0, 0x3A, 0x3B, 0x5C, \
    0x32, 0x0A, 0xA0, 0xE1, 0x22, 0x5D, 0x5C, 0xC9   /* (CH_ADD kept, at the name at 40046; the call; the registers stored) */
#define LVP "10 LET a=1: LET bc=2: LET s$=\"x\"\n20 DIM d(3): DIM e$(2)\n30 FOR f=1 TO 1: RANDOMIZE USR 40000: NEXT f\n"
/* (SCANNING on an expression right after this code, at 40024: CH_ADD kept, SCANNING, STK-FETCH, PR-STRING, CH_ADD back) */
#define SCAN 0x2A, 0x5D, 0x5C, 0xE5, 0x21, 0x58, 0x9C, 0x22, 0x5D, 0x5C, 0xCD, 0xFB, 0x24, 0xCD, 0xF1, 0x2B, 0xCD, 0x3C, 0x20, \
             0xE1, 0x22, 0x5D, 0x5C, 0xC9
#define LDSP 0xED, 0x7B, 0x3D, 0x5C     /* LD SP,(ERR_SP) */
#define WAIT 0x06, 8, 0x21, 0, 0, 0x2B, 0x7C, 0xB5, 0x20, 0xFB, 0x10, 0xF6   /* (about 4 s: BREAK held meanwhile) */
#define P1 "10 PRINT \"a\";: RANDOMIZE USR 40000: PRINT \"b\"\n20 PRINT \"c\"\n"
/* (USR's entry: the code stores AF BC DE HL at A000, SP at A00C, ERR_SP at A00E and the 12 words from SP up at A010) */
#define UE 0x22, 0x06, 0xA0, 0xED, 0x53, 0x04, 0xA0, 0xED, 0x43, 0x02, 0xA0, 0xF5, 0xE1, 0x22, 0x00, 0xA0, 0xDD, 0x22, 0x08, 0xA0, \
    0xFD, 0x22, 0x0A, 0xA0, 0xED, 0x73, 0x0C, 0xA0, 0x21, 0x00, 0x00, 0x39, 0x11, 0x10, 0xA0, 0x01, 0x18, 0x00, 0xED, 0xB0, 0x2A, \
    0x3D, 0x5C, 0x22, 0x0E, 0xA0, 0xC9
static const case_t C[] = {
    {"SP reset, 1B76", P1, {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"SP reset, 1B7D", P1, {LDSP, 0xC3, 0x7D, 0x1B}, 7, "RUN\n"},
    {"SP as USR left it", P1, {0xC3, 0x76, 0x1B}, 3, "RUN\n"},
    {"a word popped", P1, {0xC1, 0xC3, 0x76, 0x1B}, 4, "RUN\n"},
    {"the line's last", "10 PRINT \"a\";: RANDOMIZE USR 40000\n20 PRINT \"c\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"the program's last", "10 PRINT \"a\";: RANDOMIZE USR 40000\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"mid-expression: C", "10 LET x=USR 40000+5: PRINT \"b\"\n20 PRINT \"c\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"PRINT USR", "10 PRINT USR 40000: PRINT \"b\"\n20 PRINT \"c\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"after THEN", "10 IF 1 THEN RANDOMIZE USR 40000: PRINT \"t\"\n20 PRINT \"c\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"a command", "10 PRINT \"p\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RANDOMIZE USR 40000: PRINT \"z\"\n"},
    {"a command's end", "10 PRINT \"p\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RANDOMIZE USR 40000\n"},
    {"NEWPPC 30 NSPPC 0", P1 "30 PRINT \"d\"\n",   /* (LD HL,30 / LD (NEWPPC),HL / XOR A / LD (NSPPC),A) */
     {LDSP, 0x21, 30, 0, 0x22, 0x42, 0x5C, 0xAF, 0x32, 0x44, 0x5C, 0xC3, 0x76, 0x1B}, 17, "RUN\n"},
    {"NEWPPC 20 NSPPC 2", "10 PRINT \"a\";: RANDOMIZE USR 40000: PRINT \"b\"\n20 PRINT \"c\": PRINT \"e\"\n30 PRINT \"d\"\n",
     {LDSP, 0x21, 20, 0, 0x22, 0x42, 0x5C, 0x3E, 2, 0x32, 0x44, 0x5C, 0xC3, 0x7D, 0x1B}, 18, "RUN\n"},
    {"twice in a line", "10 RANDOMIZE USR 40000: RANDOMIZE USR 40000: PRINT \"b\"\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"in a FOR loop", "10 FOR i=1 TO 3: RANDOMIZE USR 40000: PRINT i;: NEXT i\n", {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"in a GO SUB", "10 GO SUB 100: PRINT \"r\"\n20 STOP\n100 RANDOMIZE USR 40000: PRINT \"s\": RETURN\n",
     {LDSP, 0xC3, 0x76, 0x1B}, 7, "RUN\n"},
    {"BREAK, 1B76: L", P1, {LDSP, WAIT, 0xC3, 0x76, 0x1B}, 19, "RUN\n"},
    {"BREAK, 1B7D: on", P1, {LDSP, WAIT, 0xC3, 0x7D, 0x1B}, 19, "RUN\n"},
    {"STOP after RETURN", "10 GO SUB 100: PRINT \"r\"\n20 STOP\n100 PRINT \"s\": RETURN\n", {0xC9}, 1, "RUN\n"},
    {"STOP mid-line", "10 PRINT 1: STOP : PRINT 2\n", {0xC9}, 1, "RUN\n"},
    {"STOP in a command", "10 PRINT 1\n", {0xC9}, 1, "PRINT 1: STOP : PRINT 2\n"},
    {"report 2", "10 PRINT 1: PRINT q: PRINT 2\n", {0xC9}, 1, "RUN\n"},
    {"report B", "10 PRINT 1: POKE 1,999: PRINT 2\n", {0xC9}, 1, "RUN\n"},
    {"BREAK, NEXT's jump", "10 PRINT 1: FOR i=1 TO 1E9: NEXT i\n", {0xC9}, 1, "RUN\n"},
    {"BREAK, NEXT's line", "10 PRINT 1\n20 FOR i=1 TO 1E9\n30 NEXT i\n", {0xC9}, 1, "RUN\n"},
    {"BREAK at PAUSE", "10 PRINT 1: PAUSE 0: PRINT 2\n", {0xC9}, 1, "RUN\n"},
    {"SCANNING \"a\"+\"bc\"", "10 PRINT \"<\";: RANDOMIZE USR 40000: PRINT \">\"\n",
     {SCAN, '"', 'a', '"', '+', '"', 'b', 'c', '"', 0x0D}, 33, "RUN\n"},
    {"SCANNING STR$ 5", "10 PRINT \"<\";: RANDOMIZE USR 40000: PRINT \">\"\n",
     {SCAN, 0xC1, '5', 0x0E, 0, 0, 5, 0, 0, 0x0D}, 33, "RUN\n"},
    {"SCANNING \"xyz\"(2 TO)", "10 PRINT \"<\";: RANDOMIZE USR 40000: PRINT \">\"\n",
     {SCAN, '"', 'x', 'y', 'z', '"', '(', '2', 0x0E, 0, 0, 2, 0, 0, 0xCC, ')', 0x0D}, 40, "RUN\n"},
    {"LOOK-VARS a", LVP, {LV(0x28B2), 'a', '=', 0x0D}, 49, "RUN\n"},
    {"LOOK-VARS bc", LVP, {LV(0x28B2), 'b', 'c', '=', 0x0D}, 50, "RUN\n"},
    {"LOOK-VARS s$", LVP, {LV(0x28B2), 's', '$', '=', 0x0D}, 50, "RUN\n"},
    {"LOOK-VARS d(", LVP, {LV(0x28B2), 'd', '(', '1', ')', 0x0D}, 51, "RUN\n"},
    {"LOOK-VARS e$(", LVP, {LV(0x28B2), 'e', '$', '(', '1', ')', 0x0D}, 52, "RUN\n"},
    {"LOOK-VARS f (FOR)", LVP, {LV(0x28B2), 'f', 0x0D}, 48, "RUN\n"},
    {"LOOK-VARS z (none)", LVP, {LV(0x28B2), 'z', 0x0D}, 48, "RUN\n"},
    {"LOOK-VARS zz (none)", LVP, {LV(0x28B2), 'z', 'z', 0x0D}, 49, "RUN\n"},
    {"LOOK-VARS q$ (none)", LVP, {LV(0x28B2), 'q', '$', 0x0D}, 49, "RUN\n"},
    {"LOOK-VARS q( (none)", LVP, {LV(0x28B2), 'q', '(', '1', ')', 0x0D}, 51, "RUN\n"},
    {"LOOK-VARS 1: C", LVP, {LV(0x28B2), '1', 0x0D}, 48, "RUN\n"},
    {"LOOK-VARS FLAGS", "10 PRINT \"a\": RANDOMIZE USR 40000\n", {0x3A, 0x3B, 0x5C, 0x32, 0x0A, 0xA0, 0xC9}, 7, "RUN\n"},
    {"running, asked (2530)", "10 PRINT \"<\";: RANDOMIZE USR 40000: PRINT \">\"\n",   /* (FLAGS bit 7: R running, S checking) */
     {0xCD, 0x30, 0x25, 0x3E, 'R', 0x20, 0x02, 0x3E, 'S', 0xD7, 0xC9}, 11, "RUN\n"},
    {"SCANNING a variable", "10 LET q$=\"hello\": PRINT \"<\";: RANDOMIZE USR 40000: PRINT \">\"\n",
     {SCAN, 'q', '$', 0x0D}, 27, "RUN\n"},
    {"VAL near RAMTOP", "10 CLEAR VAL \"24200\": RANDOMIZE USR VAL \"40000\": PRINT \"ok\"\n", {0xC9}, 1, "RUN\n"},
    {"EDITOR called", "10 RANDOMIZE USR 40000\n",   /* (CALL 0x0F2C, E_LINE's first 7 bytes copied to A100: "hello" typed) */
     {0xCD, 0x2C, 0x0F, 0x2A, 0x59, 0x5C, 0x11, 0x00, 0xA1, 0x01, 0x07, 0x00, 0xED, 0xB0, 0xC9}, 15, "RUN\nhello\n"},
    {"USR entry RANDOMIZE", "10 RANDOMIZE USR 40000\n", {UE}, 47, "RUN\n"},
    {"USR entry PRINT", "10 PRINT USR 40000\n", {UE}, 47, "RUN\n"},
    {"USR entry command", "10 PRINT 1\n", {UE}, 47, "RANDOMIZE USR 40000\n"},
    {"USR entry GO SUB", "10 GO SUB 100: STOP\n100 RANDOMIZE USR 40000: RETURN\n", {UE}, 47, "RUN\n"},
    {"GO SUB stack", "10 GO SUB 100: STOP\n100 GO SUB 200: RETURN\n200 RANDOMIZE USR 40000: RETURN\n",   /* (8 bytes from ERR_SP */
     {0x2A, 0x3D, 0x5C, 0x22, 0x08, 0xA0, 0x11, 0x00, 0xA0, 0x01, 0x08, 0x00, 0xED, 0xB0, 0xC9}, 15, "RUN\n"},  /* at A000, it at A008) */
};

static void run(const case_t *c, int ours, char out[24][33], uint32_t *v)
{
    const uint8_t *font = ours ? own + 0x3D00 : ref48 + 0x3D00;
    uint32_t r, i;
    const char *p = c->prog;
    zxl_reset_model(ZXK_48K, ours ? own : ref48, 0);
    frames(100);
    type_wait("CLEAR 39999\n");
    frames(20);
    while (*p) {                        /* (each line typed with its ENTER) */
        const char *e = strchr(p, '\n');
        char l[200];
        memcpy(l, p, (size_t)(e - p + 1)); l[e - p + 1] = 0;
        type_wait(l);
        frames(10);
        p = e + 1;
    }
    for (i = 0; i < c->ncode; i++) po(40000u + i, c->code[i]);
    type_wait(c->cmd);
    if (!strncmp(c->name, "BREAK", 5)) {   /* (BREAK held till a report is raised) */
        frames(20);
        zxk_set(&zxl.keys_in, ZK_CAPS, 1); zxk_set(&zxl.keys_in, ZK_SPACE, 1);
        for (i = 0; i < 400u && pk(0x5C3A) == 0xFFu; i++) frames(1);
        zxk_set(&zxl.keys_in, ZK_CAPS, 0); zxk_set(&zxl.keys_in, ZK_SPACE, 0);
    }
    frames(150);
    for (r = 0; r < 24; r++) row_text(r, font, out[r]);
    v[0] = pk2(0x5C45); v[1] = pk(0x5C47); v[2] = pk(0x5C3A);   /* PPC, SUBPPC, ERR_NR */
    v[3] = pk2(0x5C6E); v[4] = pk(0x5C70);                      /* OLDPPC, OSPPC */
    v[5] = pk2(0x5C42); v[6] = pk(0x5C44);                      /* NEWPPC, NSPPC */
    for (i = 7; i < 13u; i++) v[i] = 0;
    if (!strncmp(c->name, "LOOK-VARS", 9)) {   /* (the registers the code stored: AF, C, DE, HL, CH_ADD, FLAGS but bit 2) */
        v[7] = pk2(0xA000); v[8] = pk(0xA002); v[9] = pk2(0xA004); v[10] = pk2(0xA006); v[11] = pk2(0xA008); v[12] = pk(0xA00A);
    }
    if (!strncmp(c->name, "EDITOR", 6)) {      /* (the line the editor left in E_LINE) */
        v[7] = pk2(0xA100); v[8] = pk2(0xA102); v[9] = pk2(0xA104); v[10] = pk(0xA106);
    }
    if (!strncmp(c->name, "USR entry", 9)) {   /* (AF, BC, DE, HL, ERR_SP - SP, the 12 stacked words summed with their places) */
        v[7] = pk2(0xA000); v[8] = pk2(0xA002); v[9] = pk2(0xA004); v[10] = pk2(0xA006); v[11] = (pk2(0xA00E) - pk2(0xA00C)) & 0xFFFFu;
        for (i = 0; i < 12u; i++) v[12] += pk2(0xA010 + 2u * i) * (i + 1u);
    }
    if (!strncmp(c->name, "GO SUB", 6)) {      /* (the code's copy of the GO SUB stack from ERR_SP up, and ERR_SP itself) */
        v[7] = pk2(0xA000); v[8] = pk2(0xA002); v[9] = pk2(0xA004); v[10] = pk2(0xA006); v[11] = pk2(0xA008);
    }
}

int main(int argc, char **argv)
{
    static const char *const VN[13] = {"PPC", "SUBPPC", "ERR_NR", "OLDPPC", "OSPPC", "NEWPPC", "NSPPC", "the code's AF",
                                       "the code's C", "the code's DE", "the code's HL", "the code's CH_ADD", "the code's FLAGS"};
    char p[1024];
    FILE *f;
    uint32_t k, same = 0, n = (uint32_t)(sizeof C / sizeof C[0]);
    if (argc < 2) { fprintf(stderr, "usage: stmt_host ROMDIR\n"); return 3; }
    snprintf(p, sizeof p, "%s/48.rom", argv[1]); f = fopen(p, "rb"); if (!f || fread(ref48, 1, 16384, f) != 16384) return 3; fclose(f);
    z80_tables();
    zxos_rom_make(own, zxfm_rom_font);
    for (k = 0; k < n; k++) {
        static char o[2][24][33];
        uint32_t v[2][13], r, d = 0;
        run(&C[k], 0, o[0], v[0]);
        run(&C[k], 1, o[1], v[1]);
        for (r = 0; r < 24; r++) if (strcmp(o[0][r], o[1][r])) d++;
        for (r = 0; r < 13; r++) if (v[0][r] != v[1][r]) d++;
        printf("%-20s %s  |%s|\n", C[k].name, d ? "DIFFERS" : "the same", o[0][23]);
        if (!d) { same++; continue; }
        for (r = 0; r < 24; r++)
            if (strcmp(o[0][r], o[1][r])) printf("    row %2u: original |%s|  ZX/FM |%s|\n", r, o[0][r], o[1][r]);
        for (r = 0; r < 13; r++)
            if (v[0][r] != v[1][r]) printf("    %s: original %04X  ZX/FM %04X\n", VN[r], v[0][r], v[1][r]);
        if (getenv("STMT_SCREEN")) {       /* (development: ZX/FM's whole screen) */
            for (r = 0; r < 24; r++) if (*o[1][r]) printf("    ZX/FM row %2u |%s|\n", r, o[1][r]);
            printf("    ZX/FM now: CHARS %04X attr 5800 %02X 4000.. %02X %02X %02X DF_SZ %u pc %04X\n", pk2(0x5C36), pk(0x5800),
                   pk(0x4000), pk(0x4100), pk(0x4200), pk(0x5C6B), zx.cpu.pc);
        }
    }
    printf("going on with a program: %u of %u the same as the original's\n", same, n);
    if (same != n) { printf("FAILED\n"); return 1; }
    return 0;
}
