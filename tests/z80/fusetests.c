/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* fusetests.c: the Z80 core against a reference's per-instruction test data (a tests.in and its tests.expected): each
 * test's registers and memory set up, run for its T-states, and what it did written out in the data's own format: the
 * bus events (MC / MR / MW a memory contention, read, write; PC / PR / PW the same for a port), with their T-states,
 * then the registers and the memory that changed. Compared with the expected text, test by test.
 *
 * The bus is a Spectrum 48K's as far as the events go (no delays: each contention point is only noted): memory
 * contention noted at every access; a port's contention by its high byte (0x40-0x7F) and its low bit (0: the ULA).
 *
 *   fusetests TESTS.IN TESTS.EXPECTED [DIFF-FILE]     exit 1 if a test differs */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

static unsigned char mem[65536], mem0[65536];
static char out[1 << 20];
static size_t outn;

static void emit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    outn += (size_t)vsnprintf(out + outn, sizeof out - outn, fmt, ap);
    va_end(ap);
    if (outn >= sizeof out) { fprintf(stderr, "fusetests: output too long\n"); exit(3); }
}

static void cont(int *t, unsigned a, int n) { emit("%5d MC %04x\n", *t, a & 0xFFFF); *t += n; }
static void cont1(int *t, unsigned a, int n) { while (n--) { emit("%5d MC %04x\n", *t, a & 0xFFFF); *t += 1; } }
static unsigned char rd(int t, unsigned a) { emit("%5d MR %04x %02x\n", t, a, mem[a]); return mem[a]; }
static void wr(int t, unsigned a, unsigned v) { emit("%5d MW %04x %02x\n", t, a, v & 0xFF); mem[a] = (unsigned char)v; }
static int high_contended(unsigned p) { return (p & 0xC000) == 0x4000; }
static void port_early(int *t, unsigned p) { if (high_contended(p)) emit("%5d PC %04x\n", *t, p); *t += 1; }
static void port_late(int *t, unsigned p)
{
    if (!(p & 1)) { emit("%5d PC %04x\n", *t, p); *t += 3; }
    else if (high_contended(p)) { int i; for (i = 0; i < 3; i++) { emit("%5d PC %04x\n", *t, p); *t += 1; } }
    else *t += 3;
}
static unsigned char pin(int *t, unsigned p)
{
    unsigned char v = (unsigned char)(p >> 8);   /* the data's own convention: a port reads as its high byte */
    port_early(t, p); emit("%5d PR %04x %02x\n", *t, p, v); port_late(t, p);
    return v;
}
static void pout(int *t, unsigned p, unsigned v) { port_early(t, p); emit("%5d PW %04x %02x\n", *t, p, v & 0xFF); port_late(t, p); }

#define Z80_CONT_M1(a)    cont(&t, (a), 4)
#define Z80_CONT_RD(a, n) cont(&t, (a), (n))
#define Z80_CONT_WR(a, n) cont(&t, (a), (n))
#define Z80_CONT_NR(a, n) cont1(&t, (a), (n))
#define Z80_CONT_NW(a, n) cont1(&t, (a), (n))
#define Z80_RD(a)         rd(t, (a))
#define Z80_WR(a, v)      wr(t, (a), (v))
#define Z80_IN(p)         pin(&t, (p))
#define Z80_OUT(p, v)     pout(&t, (p), (v))
#include "z80/z80_core.h"

/* the expected file, split into its tests (a name line, then lines up to a blank one) */
typedef struct { char *name, *text; } block_t;
static block_t *blocks;
static int nblocks;

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *s;
    if (!f) { fprintf(stderr, "fusetests: can't open %s\n", path); exit(3); }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    s = malloc((size_t)n + 1);
    if (!s || fread(s, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "fusetests: can't read %s\n", path); exit(3); }
    s[n] = 0; fclose(f);
    return s;
}

/* a copy with each line's trailing blanks trimmed and the blank lines dropped: the texts compared */
static char *norm(const char *s)
{
    char *d = malloc(strlen(s) + 2), *w = d;
    if (!d) exit(3);
    while (*s) {
        const char *e = strchr(s, '\n'), *t;
        size_t n = e ? (size_t)(e - s) : strlen(s);
        t = s + n;
        while (t > s && (t[-1] == ' ' || t[-1] == '\t' || t[-1] == '\r')) t--;
        if (t > s) { memcpy(w, s, (size_t)(t - s)); w += t - s; *w++ = '\n'; }
        s = e ? e + 1 : s + n;
    }
    *w = 0;
    return d;
}

static void split_expected(char *s)
{
    char *p = s;
    blocks = calloc(4096, sizeof *blocks);
    while (*p) {
        char *e;
        while (*p == '\n' || *p == '\r') p++;
        if (!*p) break;
        e = strstr(p, "\n\n");
        if (e) *e = 0;
        blocks[nblocks].text = p;
        blocks[nblocks].name = p;
        nblocks++;
        p = e ? e + 2 : p + strlen(p);
    }
}

static const char *expected_for(const char *name)
{
    int i;
    size_t n = strlen(name);
    for (i = 0; i < nblocks; i++)
        if (!strncmp(blocks[i].name, name, n) && (blocks[i].name[n] == '\n' || !blocks[i].name[n])) return blocks[i].text;
    return NULL;
}

int main(int argc, char **argv)
{
    FILE *in, *diff = NULL;
    char line[4096], name[256];
    int tests = 0, bad = 0;
    if (argc < 3) { fprintf(stderr, "usage: fusetests TESTS.IN TESTS.EXPECTED [DIFF-FILE]\n"); return 3; }
    split_expected(slurp(argv[2]));
    if (!(in = fopen(argv[1], "r"))) { fprintf(stderr, "fusetests: can't open %s\n", argv[1]); return 3; }
    if (argc > 3 && !(diff = fopen(argv[3], "w"))) { fprintf(stderr, "fusetests: can't write %s\n", argv[3]); return 3; }
    z80_tables();
    for (;;) {
        unsigned r[13], i_, r_, iff1, iff2, im, halted, a, b;
        int ts, i;
        z80_t z;
        const char *exp;
        char *got, *want;
        do { if (!fgets(line, sizeof line, in)) goto done; } while (line[0] == '\n' || line[0] == '\r');
        if (sscanf(line, "%255s", name) != 1) break;
        if (!fgets(line, sizeof line, in) || sscanf(line, "%x %x %x %x %x %x %x %x %x %x %x %x %x", &r[0], &r[1], &r[2], &r[3],
            &r[4], &r[5], &r[6], &r[7], &r[8], &r[9], &r[10], &r[11], &r[12]) != 13) { fprintf(stderr, "%s: registers\n", name); return 3; }
        if (!fgets(line, sizeof line, in) || sscanf(line, "%x %x %u %u %u %u %d", &i_, &r_, &iff1, &iff2, &im, &halted, &ts) != 7) {
            fprintf(stderr, "%s: second line\n", name); return 3; }
        for (i = 0; i < 65536; i += 4) { mem[i] = 0xDE; mem[i + 1] = 0xAD; mem[i + 2] = 0xBE; mem[i + 3] = 0xEF; }
        for (;;) {
            char *p = line, *q;
            if (!fgets(line, sizeof line, in)) { fprintf(stderr, "%s: memory\n", name); return 3; }
            a = (unsigned)strtol(p, &q, 16);
            if (q == p || (int)a < 0 || !strncmp(p, "-1", 2)) break;
            p = q;
            for (;;) {
                long v = strtol(p, &q, 16);
                if (q == p || v < 0) break;
                mem[a++ & 0xFFFF] = (unsigned char)v; p = q;
            }
        }
        memcpy(mem0, mem, sizeof mem);
        z80_reset(&z);
        z.af.w = (uint16_t)r[0]; z.bc.w = (uint16_t)r[1]; z.de.w = (uint16_t)r[2]; z.hl.w = (uint16_t)r[3];
        z.af2.w = (uint16_t)r[4]; z.bc2.w = (uint16_t)r[5]; z.de2.w = (uint16_t)r[6]; z.hl2.w = (uint16_t)r[7];
        z.ix.w = (uint16_t)r[8]; z.iy.w = (uint16_t)r[9]; z.sp.w = (uint16_t)r[10]; z.pc = (uint16_t)r[11]; z.wz.w = (uint16_t)r[12];
        z.i = (uint8_t)i_; z.r = (uint8_t)r_; z.r7 = (uint8_t)(r_ & 0x80);
        z.iff1 = (uint8_t)iff1; z.iff2 = (uint8_t)iff2; z.im = (uint8_t)im; z.halted = (uint8_t)halted;
        z.t = 0; z.int_len = 0; z.type = Z80_NMOS; z.bus = 0xFF; z.q = 0;

        outn = 0;
        emit("%s\n", name);
        z80_exec(&z, ts);
        emit("%04x %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x\n", z.af.w, z.bc.w, z.de.w, z.hl.w,
             z.af2.w, z.bc2.w, z.de2.w, z.hl2.w, z.ix.w, z.iy.w, z.sp.w, z.pc, z.wz.w);
        emit("%02x %02x %d %d %d %d %d\n", z.i, (z.r7 & 0x80) | (z.r & 0x7F), z.iff1, z.iff2, z.im, z.halted, z.t);
        for (b = 0; b < 65536; b++) {
            if (mem[b] == mem0[b]) continue;
            emit("%04x ", b);
            while (b < 65536 && mem[b] != mem0[b]) emit("%02x ", mem[b++]);
            emit("-1\n");
        }
        tests++;
        exp = expected_for(name);
        got = norm(out);
        want = norm(exp ? exp : "(no expected block)\n");
        if (strcmp(got, want)) {
            bad++;
            if (diff) fprintf(diff, "=== %s\n--- expected\n%s--- got\n%s\n", name, want, got);
        }
        free(got); free(want);
    }
done:
    fclose(in);
    if (diff) fclose(diff);
    printf("fuse tests: %d of %d as expected\n", tests - bad, tests);
    return bad != 0;
}
