/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxbasic.h: ZX/FM's own BASIC (specs/rom.md, BASIC), Sinclair BASIC's interface written from its documentation: the
 * keywords and tokens, the program's lines (the number high byte first, the length, the text, ENTER; a number's text
 * followed by 0E and its 5-byte form), the variables' forms, the system variables. Run by zxos.h's hand-overs: the
 * editor at each interrupt (ZT_EDITOR), a statement at a time (ZT_STMT); USR hands the Z80 to the machine code with
 * STACK-BC (0x2D2B) as its return, and the statement is run again from its start when it comes back, each USR before
 * the new one given its result (zb.usr). Included by zxos.h. */

#include "zx/zxdos.h"                   /* (the +2A / +3's disk: +3DOS's formats) */

#define ZB_RUN_LP 0x0074u               /* fw/rom/zxfm48.asm: WAIT_LP (HALT) then RUN_LP (a statement) */
#define ZB_WAIT_LP 0x0073u
#define ZB_SAVE_GAP 52u                 /* SAVE at the tape's own speed: frames between the header and the data */
#define ZB_MAIN ZXA_MAIN
/* a statement under way: its phase (LOAD's steps, PAUSE, BEEP, INPUT, SAVE's, PLAY, a program's channel) */
enum { PH_NONE, PH_LD_HDR, PH_LD_HDR_DONE, PH_LD_DATA_DONE, PH_PAUSE, PH_BEEP, PH_INPUT, PH_SAVE_KEY, PH_SAVE_HDR,
       PH_SAVE_DATA, PH_SAVE_DONE, PH_PLAY, PH_OUTQ, PH_OUTQ_DONE, PH_DSAVE, PH_SCROLLQ, PH_LPRINT, PH_LPWAIT,
       PH_SAVE_GAP };
#define ZB_STRS 8192u                   /* the strings a statement's expressions make (reused at each statement) */

typedef struct { uint32_t str; uint32_t a, n; zxn v; } zb_val;   /* a number (v) or a string (a: its bytes in zb.sp) */
static struct {
    uint32_t run;                       /* a program or a command running (ZT_STMT); 0: the editor */
    uint32_t stmt;                      /* the statement's start (CH_ADD there at its start) */
    uint32_t usr_n, usr_have;           /* USR: this statement's calls so far; the results kept */
    uint16_t usr_res[32];
    uint32_t items;                     /* PRINT: items printed (a replay skips them) */
    uint32_t phase;                     /* a statement under way (LOAD's steps, PAUSE): 0 none */
    uint32_t wait;                      /* PAUSE: frames left */
    uint8_t hdr[17];                    /* LOAD: the header read */
    uint32_t ld_kind, ld_start, ld_len, ld_name;   /* LOAD: what is wanted (0 a program, 3 CODE), where, how long */
    uint32_t ld_how;                    /* 0 LOAD, 1 VERIFY, 2 MERGE */
    uint32_t ld_arr;                    /* LOAD DATA: the array's letter (capital) */
    uint8_t ld_want[10];
    uint32_t err;                       /* a report raised in C (1 + its code), 0 none */
    uint32_t in_usr;                    /* USR's machine code running (STACK-BC its return) */
    uint32_t usr_sp;                    /* SP with STACK-BC pushed (its RET comes back with SP 2 above) */
    uint32_t usr_ppc;                   /* PPC at the USR's call (another at its return: the program moved BASIC on) */
    uint32_t ld_mc, ld_hl, ld_ix;              /* LOAD entered by machine code at 0x075A: back to its caller at the end; HL there,
                                         * where the block goes */
    uint32_t val_ws;                    /* the statement's VAL strings as the original's work space holds them (each
                                         * tokenized with its numbers' hidden forms and ENTER): a USR's DE above STKEND */
    uint32_t datadd0;                   /* DATADD at the statement's start (READ again after USR) */
    uint32_t skip_for;                  /* a FOR past its limit: the statements up to its NEXT passed over (its letter) */
    uint32_t then;                      /* IF was true: the statement after THEN is the next one */
    uint32_t eol;                       /* the statement ends its line (TR-DOS's command after its REM: zxtrd.h) */
    uint32_t cost;                      /* the statement's time so far, in T-states (about the original's) */
    uint32_t burn;                      /* T-states still to spend before the next statement (BURN's loop) */
    uint8_t oq[1536];                   /* characters for a program's own channel: its CURCHL (2 bytes), the character */
    uint32_t oqn, oqi;
    uint32_t shown;                     /* a report or the start line showing (the next key clears it) */
    uint8_t sp[ZB_STRS];                /* the strings' room */
    uint32_t spn;
} zb;

static void zb_report(uint32_t code) { if (!zb.err) zb.err = code + 1u; }   /* (code: 0-27, as ERR_NR + 1; 36 on 128
                                         * BASIC's a-o, 64 on +3DOS's: zo_report) */
#define ZB_R128(l) (36u + (uint32_t)((l) - 'a'))   /* (128 BASIC's own reports, a-o: zo_report's words) */
#define ZB_RDOS(e) (64u + (uint32_t)(e))            /* (+3DOS's errors: their words alone) */
#define ZB_COST(n) (zb.cost += (uint32_t)(n))   /* (the original's time for a piece, measured: specs/rom.md) */
static int zb_128(void) { return zx.model == ZX_128K && !(zx.p7ffd & 0x20u) && !zx.bas48; }   /* (128 BASIC: a 128K, not locked) */
static void zb_list(uint32_t from);     /* (zxos.h: the program listed) */
static void zb_list_to(uint32_t stream, uint32_t from);

/* -------------------------------------------------------------------------------------- the areas of memory --- */
/* CHANS, PROG, VARS (their end marked 0x80), E_LINE (the edit line, ENTER then 0x80), WORKSP, STKBOT, STKEND: n bytes
 * made at a (all above moved up; the pointers into them follow; PROG stays when a is PROG: the bytes are the
 * program's), or taken out */
static const uint16_t ZB_PTRS[] = {SV_CHANS, SV_CURCHL, SV_PROG, SV_VARS, SV_NXTLIN, SV_DATADD, SV_E_LINE, SV_K_CUR,
                                   SV_CH_ADD, SV_X_PTR, SV_WORKSP, SV_STKBOT, SV_STKEND, SV_DEST};
static int zb_make_room(uint32_t a, uint32_t n)
{
    uint32_t end = zo_pk2(SV_STKEND), i;
    if (end + n + 80u > zo_pk2(SV_RAMTOP)) { zb_report(4); return -1; }   /* (4: Out of memory) */
    for (i = end; i-- > a; )
        zo_po(i + n, zo_pk(i));
    for (i = 0; i < sizeof ZB_PTRS / sizeof ZB_PTRS[0]; i++) {
        uint32_t p = zo_pk2(ZB_PTRS[i]);
        if ((p > a || (p == a && ZB_PTRS[i] != SV_PROG)) && p <= end)
            zo_po2(ZB_PTRS[i], p + n);
    }
    if (zb.stmt >= a && zb.stmt <= end) zb.stmt += n;
    if (zb.datadd0 >= a && zb.datadd0 <= end) zb.datadd0 += n;
    return 0;
}
static void zb_reclaim(uint32_t a, uint32_t n)
{
    uint32_t end = zo_pk2(SV_STKEND), i;
    for (i = a; i + n < end; i++)
        zo_po(i, zo_pk(i + n));
    for (i = 0; i < sizeof ZB_PTRS / sizeof ZB_PTRS[0]; i++) {
        uint32_t p = zo_pk2(ZB_PTRS[i]);
        if (p > a && p <= end) zo_po2(ZB_PTRS[i], p >= a + n ? p - n : a);
    }
    if (zb.stmt > a && zb.stmt <= end) zb.stmt = zb.stmt >= a + n ? zb.stmt - n : a;
    if (zb.datadd0 > a && zb.datadd0 <= end) zb.datadd0 = zb.datadd0 >= a + n ? zb.datadd0 - n : a;
}

/* ----------------------------------------------------------------------------------------------- tokens ------ */
static int zb_isalpha(uint32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int zb_isdigit(uint32_t c) { return c >= '0' && c <= '9'; }
static uint32_t zb_up(uint32_t c) { return c >= 'a' && c <= 'z' ? c - 32u : c; }
/* the keyword at s (letters any case, GO TO / GOTO, GO SUB / GOSUB, DEF FN, OPEN # ...): its token, *len its length */
static uint32_t zb_keyword(const uint8_t *s, uint32_t n, uint32_t *len)
{
    uint32_t t, best = 0, bl = 0;
    for (t = 0; t < 91u; t++) {
        const char *k = ZO_TOKEN[t];
        uint32_t i = 0, j = 0;
        while (k[j] && i < n) {
            if (k[j] == ' ') {          /* (a space in it may be typed or not) */
                if (s[i] == ' ') i++;
                j++;
                continue;
            }
            if (zb_up(s[i]) != (uint8_t)k[j]) break;
            i++; j++;
        }
        if (k[j]) continue;
        if (zb_isalpha((uint8_t)k[j - 1]) && i < n && (zb_isalpha(s[i]) || s[i] == '$'))
            continue;                   /* (part of a longer name) */
        if (i > bl) { bl = i; best = 0xA5u + t; }
    }
    *len = bl;
    return best;
}
/* a line typed (plain characters, tokens from SYMBOL SHIFT) as the program keeps it: keywords as tokens, a number's
 * text followed by 0E and its 5-byte form, REM's and strings' text as typed; out gets it, ENTER at its end */
static uint32_t zb_tokenize(const uint8_t *s, uint32_t n, uint8_t *out, uint32_t max)
{
    uint32_t i = 0, k = 0, quote = 0, rem = 0, prev_alnum = 0, def = 0, spelled = 0;
    while (i < n && k + 8u < max) {
        uint32_t c = s[i], len;
        if (def == 2u && !quote && !rem) {   /* DEF FN's parameters: each followed by 0E and room for its value */
            if (c == ' ') { i++; continue; }
            if (c == ',') { out[k++] = (uint8_t)c; i++; continue; }
            if (zb_isalpha(c) && k + 16u < max) {
                uint32_t j;
                out[k++] = (uint8_t)c; i++;
                if (i < n && s[i] == '$') out[k++] = s[i++];
                out[k++] = 0x0E;
                for (j = 0; j < 5u; j++) out[k++] = 0;
                continue;
            }
            def = 0;                    /* (its ')' or anything else: the rest as usual) */
        }
        if (def == 1u && c == '(' && !quote && !rem) { def = 2; out[k++] = (uint8_t)c; i++; continue; }
        if (quote || rem) {
            out[k++] = (uint8_t)c;
            if (c == '"') quote = 0;
            i++;
            continue;
        }
        if (c == '"') { quote = 1; out[k++] = (uint8_t)c; i++; prev_alnum = 0; continue; }
        if (c == ' ' && (k == 0 || (spelled && out[k - 1] >= 0xA5u) ||
                         (i + 1u < n && zb_keyword(s + i + 1u, n - i - 1u, &len) >= 0xA5u))) {
            i++;                        /* (spaces around keywords spelled out: the keywords print their own; a space
                                         * typed beside a keyword's key stays, as the 48K's editor keeps it) */
            continue;
        }
        spelled = 0;
        if (!prev_alnum && zb_isalpha(c) && zb_128()) {   /* (128 BASIC's own: PLAY, SPECTRUM) */
            static const char *const W[2] = {"SPECTRUM", "PLAY"};
            uint32_t w, j;
            for (w = 0; w < 2u; w++) {
                for (j = 0; W[w][j] && i + j < n && zb_up(s[i + j]) == (uint8_t)W[w][j]; j++) {
                }
                if (!W[w][j] && !(i + j < n && (zb_isalpha(s[i + j]) || s[i + j] == '$'))) break;
            }
            if (w < 2u) { out[k++] = (uint8_t)(0xA3u + w); i += j; prev_alnum = 0; spelled = 1; continue; }
        }
        if (!prev_alnum && zb_isalpha(c)) {
            uint32_t t = zb_keyword(s + i, n - i, &len);
            if (t) {
                out[k++] = (uint8_t)t;
                i += len;
                if (t == 0xEAu) rem = 1;   /* (REM: the rest as it is) */
                if (t == 0xCEu) def = 1;   /* (DEF FN: its parameters next) */
                prev_alnum = 0;
                spelled = 1;
                continue;
            }
        }
        if (!prev_alnum && (zb_isdigit(c) || (c == '.' && i + 1u < n && zb_isdigit(s[i + 1u])))) {
            zxn v;
            uint32_t used = 0, j;
            int bin = k && out[k - 1] == 0xC4u;
            if (bin) {                  /* (BIN: zeros and ones, 16 of them at most counted) */
                uint32_t b = 0;
                for (used = 0; i + used < n && (s[i + used] == '0' || s[i + used] == '1'); used++)
                    if (b < 0x10000u) b = b * 2u + (uint32_t)(s[i + used] - '0');
                if (b > 0xFFFFu) b = 0xFFFFu;
                zxn_from_int((int32_t)b, &v);
            } else if (zxn_parse(s + i, n - i, &v, &used))
                used = 1, zxn_from_int(0, &v);
            if (k + used + 8u > max) break;   /* (no room for its text, 0E and its form, and ENTER: the line cut) */
            for (j = 0; j < used; j++) out[k++] = s[i + j];
            out[k++] = 0x0E;
            for (j = 0; j < 5u; j++) out[k++] = v.b[j];
            i += used;
            prev_alnum = 0;
            continue;
        }
        if (c == '<' && i + 1u < n && (s[i + 1u] == '=' || s[i + 1u] == '>')) { out[k++] = s[i + 1u] == '=' ? 0xC7u : 0xC9u; i += 2; continue; }
        if (c == '>' && i + 1u < n && s[i + 1u] == '=') { out[k++] = 0xC8u; i += 2; continue; }
        if (c == 0xCEu) def = 1;
        out[k++] = (uint8_t)c;
        prev_alnum = zb_isalpha(c) || zb_isdigit(c) || c == '$';
        i++;
    }
    out[k++] = 0x0D;
    return k;
}

/* ------------------------------------------------------------------------------------------------- lines ------ */
static uint32_t zb_line_at(uint32_t num, uint32_t *found)   /* the line numbered num, or the first after it */
{
    uint32_t p = zo_pk2(SV_PROG), vars = zo_pk2(SV_VARS);
    while (p < vars) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
        if (ln >= num) { *found = ln == num; return p; }
        p += 4u + zo_pk2(p + 2u);
    }
    *found = 0;
    return vars;
}
static int zb_prog_end(uint32_t p) { return (zo_pk(p) & 0xC0u) != 0u || p >= 0xFFFCu; }   /* (a "line number" whose high
                                         * byte has bit 6 or 7: the variables' first byte, or their end; as the original
                                         * runs a program: it never asks VARS) */
static uint32_t zb_line_run(uint32_t num, uint32_t *found)   /* GO TO's line: the line numbered num, or the first after
                                         * it, walked from PROG as the original walks (0: none) */
{
    uint32_t p = zo_pk2(SV_PROG);
    while (!zb_prog_end(p)) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
        if (ln >= num) { *found = ln == num; return p; }
        p += 4u + zo_pk2(p + 2u);
    }
    *found = 0;
    return 0;
}
static void zb_line_put(uint32_t num, const uint8_t *text, uint32_t n)   /* a line in (n 1: ENTER alone: deleted) */
{
    uint32_t found, p = zb_line_at(num, &found), i;
    if (found)
        zb_reclaim(p, 4u + zo_pk2(p + 2u));
    if (n <= 1u)
        return;
    if (zb_make_room(p, n + 4u))
        return;
    zo_po(p, num >> 8); zo_po(p + 1u, num & 0xFFu); zo_po2(p + 2u, n);
    for (i = 0; i < n; i++)
        zo_po(p + 4u + i, text[i]);
}

/* Renumber (128 BASIC's Options): the lines from 10 in tens (nothing done if the last would pass 9999), and the line
 * numbers written after GO TO, GO SUB, RUN, LIST, LLIST, RESTORE and LINE made the new ones (a number with no line of
 * its own: the next line's; past the last line: left as it is). E_PPC follows its line. */
static uint32_t zb_renum_of(uint32_t old)   /* the new number of line old, or of the first after it; 0: none */
{
    uint32_t p = zo_pk2(SV_PROG), vars = zo_pk2(SV_VARS), k = 10;
    for (; p < vars; p += 4u + zo_pk2(p + 2u), k += 10u)
        if (((uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u)) >= old)
            return k;
    return 0;
}
static void zb_renumber(void)
{
    uint32_t p, cnt = 0, k, ppc;
    for (p = zo_pk2(SV_PROG); p < zo_pk2(SV_VARS); p += 4u + zo_pk2(p + 2u))
        cnt++;
    if (!cnt || cnt * 10u > 9999u)
        return;
    for (p = zo_pk2(SV_PROG); p < zo_pk2(SV_VARS); p += 4u + zo_pk2(p + 2u)) {
        uint32_t q = p + 4u, quote = 0, after = 0;
        while (q < p + 4u + zo_pk2(p + 2u)) {
            uint32_t c = zo_pk(q);
            if (c == 0x0Du || (c == 0xEAu && !quote))   /* (the line's end; REM: the rest is its text) */
                break;
            if (c == '"')
                quote ^= 1u;
            if (quote) { q++; continue; }
            if (c == 0x0Eu) { q += 6u; after = 0; continue; }   /* (a number's hidden form) */
            if (after && c == ' ') { q++; continue; }
            if (after && zb_isdigit(c)) {
                uint32_t s = q, old = 0, nw, nd, od, d, v;
                while (zb_isdigit(zo_pk(q)) && old < 100000u)
                    old = old * 10u + (zo_pk(q++) - '0');
                after = 0;
                if (zo_pk(q) != 0x0Eu)
                    continue;
                od = q - s;
                nw = zb_renum_of(old);
                if (nw && nw != old) {
                    for (nd = 1, d = 10; d <= nw; d *= 10u)
                        nd++;
                    if (nd > od && zb_make_room(s, nd - od))
                        return;
                    if (nd < od)
                        zb_reclaim(s, od - nd);
                    zo_po2(p + 2u, zo_pk2(p + 2u) + nd - od);
                    for (d = nd, v = nw; d--; v /= 10u)
                        zo_po(s + d, '0' + v % 10u);
                    q = s + nd;
                    zo_po(q + 1u, 0); zo_po(q + 2u, 0); zo_po(q + 3u, nw & 0xFFu); zo_po(q + 4u, nw >> 8); zo_po(q + 5u, 0);
                }
                q += 6u;
                continue;
            }
            after = c == 0xECu || c == 0xEDu || c == 0xF7u || c == 0xF0u || c == 0xE1u || c == 0xE5u || c == 0xCAu;
            q++;
        }
    }
    ppc = zb_renum_of(zo_pk2(SV_E_PPC));
    if (ppc)
        zo_po2(SV_E_PPC, ppc);
    for (p = zo_pk2(SV_PROG), k = 10; p < zo_pk2(SV_VARS); p += 4u + zo_pk2(p + 2u), k += 10u) {
        zo_po(p, k >> 8);
        zo_po(p + 1u, k & 0xFFu);
    }
}

/* ------------------------------------------------------------------------------------------------ variables --- */
/* a variable's place in VARS by its name (letters and digits, case aside; a$ a string): the address of its value (a
 * number's 5 bytes; a string's length then text, *slen), 0 none */
static uint32_t zb_var_find(const uint8_t *nm, uint32_t n, int str, uint32_t *hdr)
{
    uint32_t p = zo_pk2(SV_VARS), end = zo_pk2(SV_E_LINE) - 1u, l0 = zb_up(nm[0]) - 'A' + 1u;
    while (p < end) {
        uint32_t c = zo_pk(p), t = c & 0xE0u, letter = c & 0x1Fu;
        if (c == 0x80u) break;
        if (t == 0x60u) {               /* (a number, one letter) */
            if (!str && n == 1u && letter == l0) { *hdr = p; return p + 1u; }
            p += 6u;
        } else if (t == 0xA0u) {        /* (a number, a longer name: the last character's bit 7 set) */
            uint32_t q = p + 1u, i = 1, ok = letter == l0;
            for (;;) {
                uint32_t ch = zo_pk(q);
                if (ok && (i >= n || zb_up(ch & 0x7Fu) != zb_up(nm[i]))) ok = 0;
                i++; q++;
                if (ch & 0x80u) break;
            }
            if (!str && ok && i == n) { *hdr = p; return q; }
            p = q + 5u;
        } else if (t == 0x40u) {        /* (a string) */
            if (str && letter == l0) { *hdr = p; return p + 1u; }
            p += 3u + zo_pk2(p + 1u);
        } else if (t == 0xE0u) {        /* (a FOR's control: the value, the limit, the step, the line, the statement) */
            if (!str && n == 1u && letter == l0) { *hdr = p; return p + 1u; }
            p += 19u;
        } else                          /* (an array: its length after the letter) */
            p += 3u + zo_pk2(p + 1u);
    }
    return 0;
}
static int zb_room_var(uint32_t n)     /* n bytes at the variables' end (before their 0x80): 0, VARS kept */
{
    uint32_t end = zo_pk2(SV_E_LINE) - 1u, vars = zo_pk2(SV_VARS);
    if (zb_make_room(end, n)) return -1;
    if (vars == end) zo_po2(SV_VARS, end);
    return 0;
}
static void zb_var_set_num(const uint8_t *nm, uint32_t n, const zxn *v)
{
    uint32_t hdr, a = zb_var_find(nm, n, 0, &hdr), i, end;
    if (a) { for (i = 0; i < 5u; i++) zo_po(a + i, v->b[i]); return; }
    end = zo_pk2(SV_E_LINE) - 1u;       /* (the 0x80 marking the end: new ones go before it) */
    if (zb_room_var((n == 1u ? 1u : n) + 5u)) return;
    if (n == 1u) zo_po(end, 0x60u | (zb_up(nm[0]) - 'A' + 1u));
    else {
        zo_po(end, 0xA0u | (zb_up(nm[0]) - 'A' + 1u));
        for (i = 1; i < n; i++) zo_po(end + i, (zb_up(nm[i]) >= 'A' && zb_up(nm[i]) <= 'Z' ? nm[i] | 0x20u : nm[i]) | (i + 1u == n ? 0x80u : 0u));
    }
    for (i = 0; i < 5u; i++) zo_po(end + (n == 1u ? 1u : n) + i, v->b[i]);
}
static void zb_var_set_str(uint32_t letter, const uint8_t *s, uint32_t n)
{
    uint8_t nm = (uint8_t)letter;
    uint32_t hdr, a = zb_var_find(&nm, 1, 1, &hdr), end, i;
    if (a) zb_reclaim(hdr, 3u + zo_pk2(hdr + 1u));
    end = zo_pk2(SV_E_LINE) - 1u;
    if (zb_room_var(3u + n)) return;
    zo_po(end, 0x40u | (zb_up(letter) - 'A' + 1u));
    zo_po2(end + 1u, n);
    for (i = 0; i < n; i++) zo_po(end + 3u + i, s[i]);
}

static uint32_t zb_arr_find(uint32_t letter, int str)   /* an array's header (its letter byte), 0 none */
{
    uint32_t p = zo_pk2(SV_VARS), end = zo_pk2(SV_E_LINE) - 1u, want = (str ? 0xC0u : 0x80u) | (zb_up(letter) - 'A' + 1u);
    while (p < end) {
        uint32_t c = zo_pk(p), t = c & 0xE0u;
        if (c == 0x80u) break;
        if (c == want) return p;
        if (t == 0x60u) p += 6u;
        else if (t == 0xA0u) { p++; while (!(zo_pk(p) & 0x80u)) p++; p += 6u; }
        else if (t == 0xE0u) p += 19u;
        else p += 3u + zo_pk2(p + 1u);
    }
    return 0;
}
/* an element's place: the array at h, its n subscripts s (1-based); for a character array with n = dims - 1, the row's
 * start (*len its length); 0 and report 3 when one is out of its range */
static uint32_t zb_arr_at(uint32_t h, const int32_t *s, uint32_t n, uint32_t *len)
{
    uint32_t str = (zo_pk(h) & 0xE0u) == 0xC0u, dims = zo_pk(h + 3u), i, lin = 0, size = str ? 1u : 5u, row = 1;
    if (!(n == dims || (str && n + 1u == dims))) { zb_report(3); return 0; }
    for (i = 0; i < dims; i++) {
        uint32_t dk = zo_pk2(h + 4u + 2u * i);
        int32_t v = i < n ? s[i] : 1;
        if (v < 1 || (uint32_t)v > dk) { zb_report(3); return 0; }
        lin = lin * dk + (uint32_t)(v - 1);
        if (i >= n) row = dk;
    }
    *len = n < dims ? row : size == 1u ? 1u : 5u;
    return h + 4u + 2u * dims + lin * size;
}
static int zb_dim(uint32_t letter, int str, const int32_t *d, uint32_t n)   /* DIM: a new array, the old one gone */
{
    uint32_t h = zb_arr_find(letter, str), total = 1u + 2u * n, elems = 1, i, at;
    uint8_t nm = (uint8_t)letter;
    if (h) zb_reclaim(h, 3u + zo_pk2(h + 1u));
    if (str) { uint32_t hh, p = zb_var_find(&nm, 1, 1, &hh); if (p) zb_reclaim(hh, 3u + zo_pk2(hh + 1u)); }
    for (i = 0; i < n; i++) {
        if (d[i] < 1 || d[i] > 65535) { zb_report(3); return -1; }
        elems *= (uint32_t)d[i];
        if (elems > 65535u) { zb_report(4); return -1; }
    }
    total += elems * (str ? 1u : 5u);
    if (total > 65000u || zb_room_var(3u + total)) { if (!zb.err) zb_report(4); return -1; }
    at = zo_pk2(SV_E_LINE) - 1u - 3u - total;
    zo_po(at, (str ? 0xC0u : 0x80u) | (zb_up(letter) - 'A' + 1u));
    zo_po2(at + 1u, total);
    zo_po(at + 3u, n);
    for (i = 0; i < n; i++) zo_po2(at + 4u + 2u * i, (uint32_t)d[i]);
    for (i = 0; i < elems * (str ? 1u : 5u); i++) zo_po(at + 4u + 2u * n + i, str ? ' ' : 0);
    return 0;
}

/* ----------------------------------------------------------------------------------------------- expressions --- */
static uint32_t zb_ch(void) { return zo_pk(zo_pk2(SV_CH_ADD)); }
static void zb_next(void) { zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u); }
static void zb_skip_sp(void)           /* spaces and colour controls in a line passed over (16-21 and a value, 22 23 and two),
                                         * and any other character below 0x21 but ENTER, one at a time (a stray hidden number's
                                         * 0x0E: as the original's, measured; protected lines hide numbers so) */
{
    for (;;) {
        uint32_t c = zb_ch();
        if (c >= 16u && c <= 21u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 2u);
        else if (c == 22u || c == 23u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 3u);
        else if (c < 0x21u && c != 0x0Du) zb_next();
        else return;
    }
}
static uint32_t zb_peek_ch(void) { zb_skip_sp(); return zb_ch(); }
static int zb_eat(uint32_t c) { if (zb_peek_ch() == c) { zb_next(); return 1; } return 0; }
static void zb_skip_to(uint32_t then)  /* CH_ADD on to the statement's end (':' or ENTER; THEN too: then), past strings, numbers,
                                         * controls */
{
    for (;;) {
        uint32_t c = zb_ch();
        if (c == ':' || c == 0x0Du || (then && c == 0xCBu)) return;
        if (c == '"') { zb_next(); while (zb_ch() != '"' && zb_ch() != 0x0Du) zb_next(); if (zb_ch() == 0x0Du) return; }
        else if (c == 0x0Eu) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 5u);
        else if (c >= 16u && c <= 21u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u);
        else if (c == 22u || c == 23u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 2u);
        zb_next();
    }
}
static void zb_skip_rest(void) { zb_skip_to(0); }
static void zb_skip_expr(void)          /* CH_ADD past an expression: to ':', ENTER, ',', ';', THEN, TO or STEP, or a ')' not
                                         * its own, past strings, numbers, controls */
{
    uint32_t depth = 0;
    for (;;) {
        uint32_t c = zb_ch();
        if (c == ':' || c == 0x0Du || c == 0xCBu || c == 0xCCu || c == 0xCDu || (!depth && (c == ',' || c == ';' || c == ')'))) return;
        if (c == '(') depth++;
        else if (c == ')') depth--;
        else if (c == '"') { zb_next(); while (zb_ch() != '"' && zb_ch() != 0x0Du) zb_next(); if (zb_ch() == 0x0Du) return; }
        else if (c == 0x0Eu) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 5u);
        else if (c >= 16u && c <= 21u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u);
        else if (c == 22u || c == 23u) zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 2u);
        zb_next();
    }
}
static uint32_t zb_str_mem(uint32_t addr, uint32_t n)   /* n bytes of the machine's memory into the strings' room */
{
    uint32_t a = zb.spn, i;
    if (zb.spn + n > ZB_STRS) { zb_report(4); return 0; }
    for (i = 0; i < n; i++) zb.sp[zb.spn++] = zo_pk(addr + i);
    return a;
}
static uint32_t zb_str_new(const uint8_t *s, uint32_t n)
{
    uint32_t a = zb.spn, i;
    if (zb.spn + n > ZB_STRS) { zb_report(4); return 0; }   /* (4: Out of memory) */
    for (i = 0; i < n; i++) zb.sp[zb.spn++] = s[i];
    return a;
}
/* the binary operators and their priorities: OR 2, AND 3, = < > <= >= <> 5, + - 6, * / 8, ^ 10 */
static uint32_t zb_op_prio(uint32_t c)
{
    switch (c) {
    case 0xC5: return 2; case 0xC6: return 3;
    case '=': case '<': case '>': case 0xC7: case 0xC8: case 0xC9: return 5;
    case '+': case '-': return 6; case '*': case '/': return 8; case '^': return 10;
    default: return 0;
    }
}
static int zb_expr(zb_val *v, uint32_t unused);
static int zb_num_expr(zxn *r) { zb_val v; if (zb_expr(&v, 0) || v.str) { if (!zb.err) zb_report(12); return -1; } *r = v.v; return 0; }
static int zb_int_expr(int32_t *r, int32_t lo, int32_t hi)   /* a number rounded, lo..hi (else B: Integer out of range) */
{
    zxn v;
    if (zb_num_expr(&v)) return -1;
    if (zxn_to_int(&v, r) || *r < lo || *r > hi) { zb_report(11); return -1; }
    return 0;
}
static int zb_int_of(const zxn *v, int32_t *r, int32_t lo, int32_t hi)   /* a number already evaluated, rounded, lo..hi
                                         * (else B); a statement's numbers are all evaluated before any is checked, as
                                         * the original's (DRAW USR a, USR b: the second USR runs first) */
{
    if (zxn_to_int(v, r) || *r < lo || *r > hi) { zb_report(11); return -1; }
    return 0;
}
static int zb_usr(uint32_t addr, zb_val *v)   /* USR n: the result kept from before, else the machine code started */
{
    if (zb.usr_n < zb.usr_have) {
        zxn_from_int(zb.usr_res[zb.usr_n++], &v->v);
        v->str = 0;
        return 0;
    }
    if (zb.usr_have >= sizeof zb.usr_res / sizeof zb.usr_res[0]) { zb_report(4); return -1; }   /* (too many USRs in one
                                         * statement: 4) */
    zb.err = 0xFFFFu;                   /* (not a report: the Z80 goes to the code, the statement comes back) */
    zb.ld_start = addr;
    return -1;
}
/* DEF FN: the definition of FN name (its letter in capitals, | 0x100 for a string's): the address after its '(', 0 none */
static uint32_t zb_def_find(uint32_t name)
{
    uint32_t p = zo_pk2(SV_PROG), vars = zo_pk2(SV_VARS), save = zo_pk2(SV_CH_ADD), r = 0;
    while (p < vars && !r) {
        uint32_t e = p + 4u + zo_pk2(p + 2u);
        zo_po2(SV_CH_ADD, p + 4u);
        for (;;) {
            if (zb_peek_ch() == 0xCEu) {
                uint32_t l;
                zb_next();
                l = zb_up(zb_peek_ch());
                zb_next();
                if (zb_ch() == '$') { zb_next(); l |= 0x100u; }
                if (l == name && zb_peek_ch() == '(') { zb_next(); r = zo_pk2(SV_CH_ADD); break; }
            }
            zb_skip_rest();
            if (zb_ch() != ':') break;
            zb_next();
        }
        p = e;
    }
    zo_po2(SV_CH_ADD, save);
    return r;
}
/* a parameter of the DEF FN being evaluated (DEFADD: after its '('): its value's 5 bytes, 0 none */
static uint32_t zb_def_param(uint32_t letter, int str)
{
    uint32_t q = zo_pk2(SV_DEFADD), i;
    if (!q) return 0;
    for (i = 0; i < 26u; i++) {
        uint32_t l, s = 0;
        while (zo_pk(q) == ' ') q++;
        l = zo_pk(q);
        if (!zb_isalpha(l)) return 0;
        q++;
        if (zo_pk(q) == '$') { s = 1; q++; }
        if (zo_pk(q) != 0x0Eu) return 0;
        q++;
        if (zb_up(l) == zb_up(letter) && s == (uint32_t)str) return q;
        q += 5u;
        while (zo_pk(q) == ' ') q++;
        if (zo_pk(q) != ',') return 0;
        q++;
    }
    return 0;
}
static int zb_operand(zb_val *v)        /* a number, a string, a variable, RND INKEY$ PI, BIN n */
{
    uint32_t c = zb_peek_ch(), a, n, i;
    v->str = 0;
    if (c == 0xC4u) {                   /* BIN: its digits, then 0E and its value (no digits: the value at once) */
        zb_next();
        if (zb_ch() == 0x0Eu) {
            uint32_t q = zo_pk2(SV_CH_ADD) + 1u;
            for (i = 0; i < 5u; i++) v->v.b[i] = zo_pk(q + i);
            zo_po2(SV_CH_ADD, q + 5u);
            return 0;
        }
        c = zb_peek_ch();
    }
    if (zb_isdigit(c) || c == '.') {    /* (a number: its text, then 0E and its form; text with no form after it, as a
                                         * TR-DOS command after REM has: the text read, as TR-DOS reads it) */
        uint32_t q = zo_pk2(SV_CH_ADD), e = q, used = 0;
        uint8_t txt[40];
        ZB_COST(1500);
        while (e - q < sizeof txt) {    /* (the number's text: digits, a point, an exponent) */
            uint32_t ch = zo_pk(e);
            if (zb_isdigit(ch) || ch == '.' || ((ch == 'E' || ch == 'e') && e > q) ||
                ((ch == '+' || ch == '-') && e > q && (zo_pk(e - 1u) == 'E' || zo_pk(e - 1u) == 'e'))) { txt[e - q] = (uint8_t)ch; e++; }
            else break;
        }
        if (zo_pk(e) != 0x0Eu && e > q) {   /* (no hidden form after the text: one further on, before the statement's
                                         * end, is the number's (the original scans to it, past letters and a 0D right
                                         * before it: protected lines); none: the text itself) */
            uint32_t s = e, ch;
            while ((ch = zo_pk(s)) != 0x0Eu && (ch != 0x0Du || zo_pk(s + 1u) == 0x0Eu) && ch != ':' && s - e < 4096u) s++;
            if (ch != 0x0Eu) {
                if (zxn_parse(txt, e - q, &v->v, &used) || !used) { zb_report(12); return -1; }
                zo_po2(SV_CH_ADD, q + used);
                return 0;
            }
        }
        while (zb_ch() != 0x0Eu) {
            if (zb_ch() == 0x0Du && zo_pk(zo_pk2(SV_CH_ADD) + 1u) != 0x0Eu) { zb_report(12); return -1; }
            zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u);
        }
        zb_next();
        a = zo_pk2(SV_CH_ADD);
        for (i = 0; i < 5u; i++) v->v.b[i] = zo_pk(a + i);
        zo_po2(SV_CH_ADD, a + 5u);
        return 0;
    }
    if (c == '"') {                     /* a string ("" a quote in it), straight into the strings' room */
        uint32_t start = zb.spn;
        ZB_COST(800);
        zb_next();
        for (;;) {
            uint32_t ch = zb_ch();
            if (ch == 0x0Du) { zb_report(12); return -1; }
            zb_next();
            if (ch == '"') { if (zb_ch() == '"') { zb_next(); } else break; }
            if (zb.spn >= ZB_STRS) { zb_report(4); return -1; }
            zb.sp[zb.spn++] = (uint8_t)ch;
        }
        v->str = 1; v->a = start; v->n = zb.spn - start;
        return 0;
    }
    if (zb_isalpha(c)) {                /* a variable */
        uint8_t nm[32];
        uint32_t hdr, p;
        n = 0;
        ZB_COST(2000);
        while (zb_isalpha(zb_ch()) || (n && zb_isdigit(zb_ch())) || (n && zb_ch() == ' ')) {
            if (zb_ch() != ' ' && n < 31u) nm[n++] = (uint8_t)zb_ch();
            zb_next();
        }
        if (n == 1u && (p = zb_def_param(nm[0], zb_ch() == '$')) != 0) {   /* (a DEF FN's parameter) */
            if (zb_ch() == '$') {
                zb_next();
                v->str = 1; v->a = zo_pk2(p + 1u); v->n = zo_pk2(p + 3u);
                return 0;
            }
            for (i = 0; i < 5u; i++) v->v.b[i] = zo_pk(p + i);
            return 0;
        }
        if (zb_ch() == '$') {
            zb_next();
            p = zb_var_find(nm, 1, 1, &hdr);
            if (!p && (hdr = zb_arr_find(nm[0], 1)) != 0 && zo_pk(hdr + 3u) == 1u) {   /* (a character array of one
                                         * dimension: its row) */
                v->str = 1; v->n = zo_pk2(hdr + 4u); v->a = zb_str_mem(hdr + 6u, v->n);
                return zb.err ? -1 : 0;
            }
            if (!p) { zb_report(2); return -1; }
            v->str = 1; v->n = zo_pk2(p); v->a = zb_str_mem(p + 2u, v->n);
            return zb.err ? -1 : 0;
        }
        p = zb_var_find(nm, n, 0, &hdr);
        if (!p) { zb_report(2); return -1; }
        for (i = 0; i < 5u; i++) v->v.b[i] = zo_pk(p + i);
        return 0;
    }
    zb_next();
    switch (c) {
    case 0xA5: {                        /* RND: SEED = (75 * (SEED + 1)) mod 65537 - 1; the value SEED / 65536 */
        uint32_t s = (75u * (zo_pk2(SV_SEED) + 1u)) % 65537u - 1u;
        zxn d;
        zo_po2(SV_SEED, s);
        zxn_from_int((int32_t)s, &v->v); zxn_from_int(65536, &d); zxn_div(&v->v, &v->v, &d);
        return 0;
    }
    case 0xA6: {                        /* INKEY$: the key down now, as KEY-SCAN and its decoding see it */
        uint32_t cs, sy, k = zo_key_scan(&cs, &sy);
        uint8_t ch = k == 0xFFu ? 0 : (uint8_t)zo_key_decode(k, cs, sy);
        v->str = 1; v->a = zb_str_new(&ch, k == 0xFFu ? 0 : 1); v->n = k == 0xFFu ? 0 : 1;
        return 0;
    }
    case 0xA7: { static const zxn PI = {{0x82, 0x49, 0x0F, 0xDA, 0xA2}}; v->v = PI; return 0; }   /* (pi in the form) */
    default: break;
    }
    zb_report(12);                      /* (C: Nonsense in BASIC) */
    return -1;
}
static int zb_fn(uint32_t c, const zb_val *x, zb_val *v)   /* a function of one argument */
{
    int32_t iv;
    static const uint32_t COST[21] = {   /* (VAL$ .. CHR$, 0xAE-0xC2: the original's time, about) */
        10000, 1500, 10000, 1500, 120000, 120000, 240000, 250000, 250000, 110000, 100000, 100000, 3000, 300000, 700, 700,
        1500, 2000, 2000, 25000, 1500};
    v->str = 0;
    if (c >= 0xAEu && c <= 0xC2u) ZB_COST(COST[c - 0xAEu]);
    switch (c) {
    case 0xAF: if (!x->str) break; zxn_from_int(x->n ? zb.sp[x->a] : 0, &v->v); return 0;   /* CODE */
    case 0xB1: if (!x->str) break; zxn_from_int((int32_t)x->n, &v->v); return 0;            /* LEN */
    case 0xBA: if (x->str) break; if (zxn_int(&v->v, &x->v)) { zb_report(6); return -1; } return 0;   /* INT */
    case 0xBC: case 0xBD: {             /* SGN, ABS */
        zxn_u u;
        if (x->str) break;
        zxn_unpack(&x->v, &u);
        if (c == 0xBCu) zxn_from_int(!u.m ? 0 : u.s ? -1 : 1, &v->v);
        else { v->v = x->v; if (u.s) zxn_neg(&v->v); }
        return 0;
    }
    case 0xBE:                          /* PEEK */
        if (x->str || zxn_to_int(&x->v, &iv) || iv < 0 || iv > 65535) { zb_report(11); return -1; }
        zxn_from_int(zo_pk((uint32_t)iv), &v->v);
        return 0;
    case 0xBF:                          /* IN: the port read as the Z80 would */
        if (x->str || zxn_to_int(&x->v, &iv) || iv < 0 || iv > 65535) { zb_report(11); return -1; }
        zxn_from_int((int32_t)(zx_in_xip(zx.cpu.t, (uint32_t)iv) & 0xFFu), &v->v);
        return 0;
    case 0xC0:                          /* USR: a number, the machine code at it; a string, a graphic's address */
        if (x->str) {
            uint32_t ch = x->n ? zb_up(zb.sp[x->a]) : 0;
            if (ch < 'A' || ch > 'U') { zb_report(10); return -1; }
            zxn_from_int((int32_t)(zo_pk2(SV_UDG) + (ch - 'A') * 8u), &v->v);
            return 0;
        }
        if (zxn_to_int(&x->v, &iv) || iv < 0 || iv > 65535) { zb_report(11); return -1; }
        return zb_usr((uint32_t)iv, v);
    case 0xC1: {                        /* STR$ */
        char b[24];
        uint32_t m;
        if (x->str) break;
        m = zxn_fmt(&x->v, b);
        v->str = 1; v->a = zb_str_new((const uint8_t *)b, m); v->n = m;
        return 0;
    }
    case 0xC2: {                        /* CHR$ */
        uint8_t ch;
        if (x->str || zxn_to_int(&x->v, &iv) || iv < 0 || iv > 255) { zb_report(11); return -1; }
        ch = (uint8_t)iv;
        v->str = 1; v->a = zb_str_new(&ch, 1); v->n = 1;
        return 0;
    }
    case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7: case 0xB8: case 0xB9: case 0xBB: {
        int rc;                         /* SIN COS TAN ASN ACS ATN LN EXP SQR */
        if (x->str) break;
        switch (c) {
        case 0xB2: rc = zxn_sin_cos(&v->v, &x->v, 0); break;
        case 0xB3: rc = zxn_sin_cos(&v->v, &x->v, 1); break;
        case 0xB4: rc = zxn_tan(&v->v, &x->v); break;
        case 0xB5: rc = zxn_asn(&v->v, &x->v); break;
        case 0xB6: rc = zxn_acs(&v->v, &x->v); break;
        case 0xB7: rc = zxn_atn(&v->v, &x->v); break;
        case 0xB8: rc = zxn_ln(&v->v, &x->v); break;
        case 0xB9: rc = zxn_exp(&v->v, &x->v); break;
        default: rc = zxn_sqrt(&v->v, &x->v); break;
        }
        if (rc) { zb_report((uint32_t)rc); return -1; }
        return 0;
    }
    default: break;
    }
    zb_report(12);
    return -1;
}
static int zb_bin(uint32_t c, zb_val *v, const zb_val *w)   /* v = v (c) w */
{
    ZB_COST(c == '*' ? 2500 : c == '/' ? 4500 : c == '^' ? (w->str ? 0 : 250000) : (v->str ? 3000 + 150 * (v->n + w->n) : 900));
    if (v->str || w->str) {
        if (c == '+' && v->str && w->str) {   /* (strings joined, in the strings' room) */
            uint32_t i, a = zb.spn;
            if (zb.spn + v->n + w->n > ZB_STRS) { zb_report(4); return -1; }
            for (i = 0; i < v->n; i++) zb.sp[zb.spn++] = zb.sp[v->a + i];
            for (i = 0; i < w->n; i++) zb.sp[zb.spn++] = zb.sp[w->a + i];
            v->a = a; v->n = zb.spn - a;
            return 0;
        }
        if (zb_op_prio(c) == 5u && v->str && w->str) {   /* (strings compared) */
            uint32_t i = 0, r;
            int d = 0;
            while (!d && i < v->n && i < w->n) { d = (int)zb.sp[v->a + i] - (int)zb.sp[w->a + i]; i++; }
            if (!d) d = (int)v->n - (int)w->n;
            r = c == '=' ? d == 0 : c == '<' ? d < 0 : c == '>' ? d > 0 : c == 0xC7u ? d <= 0 : c == 0xC8u ? d >= 0 : d != 0;
            v->str = 0; zxn_from_int((int32_t)r, &v->v);
            return 0;
        }
        if (c == 0xC6u && v->str && !w->str) {   /* a$ AND n: a$ or "" */
            zxn_u u; zxn_unpack(&w->v, &u); if (!u.m) v->n = 0; return 0;
        }
        zb_report(12);
        return -1;
    }
    {
        zxn r;
        int rc = 0, k;
        zxn_u uw;
        switch (c) {
        case '+': rc = zxn_add(&r, &v->v, &w->v); break;
        case '-': rc = zxn_sub(&r, &v->v, &w->v); break;
        case '*': rc = zxn_mul(&r, &v->v, &w->v); break;
        case '/': rc = zxn_div(&r, &v->v, &w->v); break;
        case '^': rc = zxn_pow(&r, &v->v, &w->v); break;
        case 0xC5: zxn_unpack(&w->v, &uw); if (uw.m) zxn_from_int(1, &r); else r = v->v; break;   /* OR */
        case 0xC6: zxn_unpack(&w->v, &uw); if (uw.m) r = v->v; else zxn_from_int(0, &r); break;   /* AND */
        default:
            k = zxn_cmp(&v->v, &w->v);
            zxn_from_int(c == '=' ? k == 0 : c == '<' ? k < 0 : c == '>' ? k > 0 : c == 0xC7u ? k <= 0 : c == 0xC8u ? k >= 0 : k != 0, &r);
            break;
        }
        if (rc) { zb_report((uint32_t)rc); return -1; }
        v->v = r;
    }
    return 0;
}
/* an expression, by priority with two stacks (no recursion: the device's stacks are checked): the binary operators
 * OR 2, AND 3, = < > <= >= <> 5, + - 6, * / 8, ^ 10; prefix NOT 4, minus 9, the functions 16 (as Sinclair BASIC: PEEK
 * 23755 AND 1 is (PEEK 23755) AND 1, -2^2 is -4, NOT a=b is NOT (a=b)); a string's slice a$(n TO m); VAL and VAL$
 * go on in their string (tokenized above STKEND) as in brackets */
enum { ZK_PAREN = 1, ZK_SLICE, ZK_VAL, ZK_INDEX, ZK_ARGS, ZK_FNEND, ZK_NEG, ZK_NOT, ZK_FN, ZK_BIN };
#define ZB_DEPTH 24u
typedef struct { uint8_t kind, prio, code, to; uint32_t save, addr, mark; } zb_op_t;   /* (addr: an array's;
                                         * mark: the values when its last subscript began) */
static zb_op_t zb_mk(uint32_t kind, uint32_t prio, uint32_t code)
{
    zb_op_t o;
    memset(&o, 0, sizeof o);
    o.kind = (uint8_t)kind; o.prio = (uint8_t)prio; o.code = (uint8_t)code;
    return o;
}
static int zb_expr(zb_val *out, uint32_t unused)
{
    zb_val vs[ZB_DEPTH];
    zb_op_t os[ZB_DEPTH];
    uint32_t nv = 0, no = 0, want = 1, vals = 0;
    (void)unused;
    for (;;) {
        uint32_t c = zb_peek_ch(), p;
        if (nv >= ZB_DEPTH - 1u || no >= ZB_DEPTH - 1u) { zb_report(4); return -1; }
        if (want) {
            zb_op_t o = zb_mk(0, 0, 0);
            if (c == 0xCCu && no && os[no - 1u].kind == ZK_INDEX && os[no - 1u].code && os[no - 1u].mark == nv) {
                zxn_from_int(1, &vs[nv].v); vs[nv++].str = 0;   /* (a$(i, TO m): from the first) */
                want = 0;
                continue;
            }
            if (c == ')' && no && os[no - 1u].kind == ZK_INDEX && os[no - 1u].to && os[no - 1u].mark == nv) {
                zxn_from_int(65535, &vs[nv].v); vs[nv++].str = 0;   /* (a$(i, n TO ): to the last) */
                want = 0;
                continue;
            }
            if (c == 0xA8u || (c >= 0xA9u && c <= 0xABu)) {   /* FN f(...), POINT (x,y), SCREEN$ (y,x), ATTR (y,x) */
                zb_op_t q = zb_mk(ZK_ARGS, 0, c);
                zb_next();
                if (c == 0xA8u) {
                    uint32_t l = zb_peek_ch();
                    if (!zb_isalpha(l)) { zb_report(12); return -1; }
                    zb_next();
                    q.addr = zb_up(l);
                    if (zb_ch() == '$') { zb_next(); q.addr |= 0x100u; }
                }
                if (!zb_eat('(')) { zb_report(12); return -1; }
                q.save = nv; q.mark = nv;
                os[no++] = q;
                continue;
            }
            if (c == ')' && no && os[no - 1u].kind == ZK_ARGS && os[no - 1u].save == nv) { want = 0; continue; }   /* (FN f()) */
            if (zb_isalpha(c)) {        /* an array's element: a(1,2), a$(3), a$(2,1 TO 3) */
                uint32_t save = zo_pk2(SV_CH_ADD), letter = c, n = 0, str = 0, h;
                while (zb_isalpha(zb_ch()) || (n && zb_isdigit(zb_ch()))) { zb_next(); n++; }
                if (zb_ch() == '$') { zb_next(); str = 1; }
                if (n == 1u && zb_peek_ch() == '(' && (h = zb_arr_find(letter, (int)str)) != 0) {
                    zb_op_t q = zb_mk(ZK_INDEX, 0, str);
                    zb_next();
                    q.save = nv; q.addr = h; q.mark = nv;
                    os[no++] = q;
                    continue;
                }
                if (n == 1u && !str && zb_peek_ch() == '(') { zb_report(2); return -1; }   /* (no such array) */
                zo_po2(SV_CH_ADD, save);
            }
            if (c == 0xCCu && no && os[no - 1u].kind == ZK_SLICE && os[no - 1u].save == nv) {
                zxn_from_int(1, &vs[nv].v); vs[nv++].str = 0;   /* (a$( TO m): from the first) */
                want = 0;
                continue;
            }
            if (c == ')' && no && os[no - 1u].kind == ZK_SLICE && os[no - 1u].to && os[no - 1u].save + 1u == nv) {
                zxn_from_int(65535, &vs[nv].v); vs[nv++].str = 0;   /* (a$(n TO ): to the last) */
                want = 0;
                continue;
            }
            if (c == '(') o.kind = ZK_PAREN;
            else if (c == '-') { o.kind = ZK_NEG; o.prio = 9; }
            else if (c == 0xC3u) { o.kind = ZK_NOT; o.prio = 4; }
            else if (c == '+') { zb_next(); continue; }
            else if ((c >= 0xAEu && c <= 0xC2u) && c != 0xC4u) { o.kind = ZK_FN; o.prio = 16; o.code = (uint8_t)c; }
            if (o.kind) {
                zb_next();
                os[no++] = o;
                continue;
            }
            if (zb_operand(&vs[nv])) return -1;
            nv++;
            vals++;
            want = 0;
            continue;
        }
        /* an operator, a bracket's end, or the expression's end */
        if (c == '(' && nv && vs[nv - 1u].str) {   /* (a string's slice) */
            zb_op_t o = zb_mk(ZK_SLICE, 0, 0);
            o.save = nv;
            zb_next();
            os[no++] = o;
            want = 1;
            continue;
        }
        p = zb_op_prio(c);
        if (no && os[no - 1u].kind >= ZK_NEG && (p ? os[no - 1u].prio >= p : 1)) {   /* the operator on top, applied */
            zb_op_t o = os[--no];
            if (o.kind == ZK_BIN) {
                if (nv < 2u) { zb_report(12); return -1; }
                nv--;
                if (zb_bin(o.code, &vs[nv - 1u], &vs[nv])) return -1;
            } else if (o.kind == ZK_FN && (o.code == 0xB0u || o.code == 0xAEu)) {   /* VAL, VAL$: on in the string */
                uint8_t tok[200];
                uint32_t m, w, j;
                zb_val s = vs[--nv];
                if (!s.str) { zb_report(12); return -1; }
                m = zb_tokenize(zb.sp + s.a, s.n, tok, sizeof tok);
                w = zo_pk2(SV_STKEND) + 16u + 200u * (no & 3u);   /* (free memory, a place a depth) */
                {                               /* (room as the original's: the string's copy, 80 bytes over, under its
                                                 * machine stack, about 20 bytes below ERR_SP; else report 4; a depth's
                                                 * place that does not fit falls back to the first) */
                    uint32_t top = zo_pk2(SV_ERR_SP) - 20u;
                    if (zo_pk2(SV_STKEND) + m + 1u + 80u > top) { zb_report(4); return -1; }
                    if (w + m + 40u > top) w = zo_pk2(SV_STKEND) + 16u;
                }
                for (j = 0; j < m; j++) zo_po(w + j, tok[j]);
                zb.val_ws += m;
                {
                    zb_op_t q = zb_mk(ZK_VAL, 0, o.code);
                    q.save = zo_pk2(SV_CH_ADD);
                    os[no++] = q;
                }
                zo_po2(SV_CH_ADD, w);
                want = 1;
            } else {
                zb_val x;
                if (!nv) { zb_report(12); return -1; }
                x = vs[nv - 1u];
                if (o.kind == ZK_NEG) {
                    if (x.str) { zb_report(12); return -1; }
                    zxn_neg(&vs[nv - 1u].v);
                } else if (o.kind == ZK_NOT) {
                    zxn_u u;
                    if (x.str) { zb_report(12); return -1; }
                    zxn_unpack(&x.v, &u);
                    zxn_from_int(!u.m, &vs[nv - 1u].v);
                } else if (zb_fn(o.code, &x, &vs[nv - 1u]))
                    return -1;
            }
            continue;
        }
        if (p) {                        /* a binary operator: pushed */
            zb_op_t o = zb_mk(ZK_BIN, 0, 0);
            o.prio = (uint8_t)p; o.code = (uint8_t)c;
            zb_next();
            os[no++] = o;
            want = 1;
            continue;
        }
        if (c == ')' && no && os[no - 1u].kind == ZK_ARGS) {   /* FN's call; POINT, SCREEN$, ATTR's value */
            zb_op_t o = os[--no];
            uint32_t cnt = nv - o.save, i;
            zb_next();
            if (o.code != 0xA8u) {
                int32_t p1, p2;
                if (cnt != 2u || vs[o.save].str || vs[o.save + 1u].str || zxn_to_int(&vs[o.save].v, &p1) ||
                    zxn_to_int(&vs[o.save + 1u].v, &p2)) { zb_report(12); return -1; }
                nv = o.save;
                vs[nv].str = 0;
                if (o.code == 0xA9u) {  /* POINT (x,y): the pixel's ink */
                    uint32_t y;
                    if (p1 < 0 || p1 > 255 || p2 < 0 || p2 > 175) { zb_report(11); return -1; }
                    y = 175u - (uint32_t)p2;
                    zxn_from_int((zo_pk(0x4000u | ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) |
                                        ((uint32_t)p1 >> 3)) >> (7u - ((uint32_t)p1 & 7u))) & 1u, &vs[nv].v);
                } else if (p1 < 0 || p1 > 23 || p2 < 0 || p2 > 31) {
                    zb_report(11); return -1;
                } else if (o.code == 0xABu)   /* ATTR (y,x) */
                    zxn_from_int(zo_pk(0x5800u + (uint32_t)p1 * 32u + (uint32_t)p2), &vs[nv].v);
                else {                  /* SCREEN$ (y,x): the character drawn there (CHARS', plain or inverse), else "" */
                    uint32_t ch, r, chars = zo_pk2(SV_CHARS);
                    uint8_t found = 0;
                    for (ch = 32; ch < 128u && !found; ch++) {
                        uint32_t inv;
                        for (inv = 0; inv < 2u && !found; inv++) {
                            for (r = 0; r < 8u; r++)
                                if ((zo_pk(zo_cell((uint32_t)p1, (uint32_t)p2, r)) ^ (inv ? 0xFFu : 0u)) != zo_pk(chars + ch * 8u + r)) break;
                            if (r == 8u) found = (uint8_t)ch;
                        }
                    }
                    vs[nv].str = 1; vs[nv].a = zb_str_new(&found, found ? 1u : 0u); vs[nv].n = found ? 1u : 0u;
                }
                nv++;
                continue;
            }
            {                           /* FN: the args into its DEF FN's room, then on in its expression */
                uint32_t q = zb_def_find(o.addr);
                zb_op_t e;
                if (!q) { zb_report(25); return -1; }   /* (P: FN without DEF) */
                for (i = 0; ; i++) {
                    uint32_t s = 0;
                    while (zo_pk(q) == ' ') q++;
                    if (zo_pk(q) == ')') break;
                    if (!zb_isalpha(zo_pk(q))) { zb_report(26); return -1; }
                    q++;
                    if (zo_pk(q) == '$') { s = 1; q++; }
                    if (zo_pk(q) != 0x0Eu || i >= cnt || vs[o.save + i].str != s) { zb_report(26); return -1; }   /* (Q) */
                    q++;
                    if (s) { zo_po(q, 0xFF); zo_po2(q + 1u, vs[o.save + i].a); zo_po2(q + 3u, vs[o.save + i].n); }
                    else { uint32_t j; for (j = 0; j < 5u; j++) zo_po(q + j, vs[o.save + i].v.b[j]); }
                    q += 5u;
                    while (zo_pk(q) == ' ') q++;
                    if (zo_pk(q) == ',') q++;
                }
                if (i != cnt) { zb_report(26); return -1; }
                q++;
                while (zo_pk(q) == ' ') q++;
                if (zo_pk(q) != '=') { zb_report(12); return -1; }
                nv = o.save;
                e = zb_mk(ZK_FNEND, 0, (o.addr >> 8) & 1u);
                e.save = zo_pk2(SV_CH_ADD);
                e.addr = zo_pk2(SV_DEFADD);
                os[no++] = e;
                zo_po2(SV_DEFADD, zb_def_find(o.addr));
                zo_po2(SV_CH_ADD, q + 1u);
                want = 1;
                continue;
            }
        }
        if ((c == ':' || c == 0x0Du) && no && os[no - 1u].kind == ZK_FNEND) {   /* the DEF FN's expression at its end */
            zb_op_t o = os[--no];
            zo_po2(SV_CH_ADD, o.save);
            zo_po2(SV_DEFADD, o.addr);
            if (!nv || vs[nv - 1u].str != o.code) { zb_report(12); return -1; }
            continue;
        }
        if (c == ',' && no && os[no - 1u].kind == ZK_ARGS) {   /* the next argument */
            zb_next();
            os[no - 1u].mark = nv;
            want = 1;
            continue;
        }
        if (c == ',' && no && os[no - 1u].kind == ZK_INDEX) {   /* the next subscript */
            zb_next();
            os[no - 1u].mark = nv;
            want = 1;
            continue;
        }
        if (c == 0xCCu && no && os[no - 1u].kind == ZK_INDEX && os[no - 1u].code && !os[no - 1u].to) {
            os[no - 1u].to = 1;         /* (a$(i, n TO m): the row's slice) */
            os[no - 1u].mark = nv;
            zb_next();
            want = 1;
            continue;
        }
        if (c == ')' && no && os[no - 1u].kind == ZK_INDEX) {   /* the element */
            zb_op_t o = os[--no];
            int32_t s[10], f = 1, t = 0;
            uint32_t cnt = nv - o.save, i, len = 0, at;
            zb_next();
            if (o.to) {
                if (cnt < 2u || zxn_to_int(&vs[nv - 2u].v, &f) || zxn_to_int(&vs[nv - 1u].v, &t)) { zb_report(12); return -1; }
                cnt -= 2u;
            }
            if (cnt > 10u) { zb_report(3); return -1; }
            for (i = 0; i < cnt; i++)
                if (vs[o.save + i].str || zxn_to_int(&vs[o.save + i].v, &s[i])) { zb_report(12); return -1; }
            at = zb_arr_at(o.addr, s, cnt, &len);
            if (!at) return -1;
            nv = o.save;
            if (!o.code) {
                for (i = 0; i < 5u; i++) vs[nv].v.b[i] = zo_pk(at + i);
                vs[nv++].str = 0;
            } else {
                uint8_t tmp[256];
                uint32_t k = len < 256u ? len : 256u;
                for (i = 0; i < k; i++) tmp[i] = zo_pk(at + i);
                vs[nv].str = 1; vs[nv].a = zb_str_new(tmp, k); vs[nv].n = k;
                if (o.to) {
                    if (t == 65535 && (uint32_t)t > k) t = (int32_t)k;
                    if (t < f) vs[nv].n = 0;
                    else if (f < 1 || (uint32_t)t > k) { zb_report(3); return -1; }
                    else { vs[nv].a += (uint32_t)f - 1u; vs[nv].n = (uint32_t)(t - f + 1); }
                }
                nv++;
            }
            continue;
        }
        if (c == 0xCCu && no && os[no - 1u].kind == ZK_SLICE && !os[no - 1u].to) {   /* a$(n TO ...) */
            os[no - 1u].to = 1;
            zb_next();
            want = 1;
            continue;
        }
        if (c == ')' && no && (os[no - 1u].kind == ZK_PAREN || os[no - 1u].kind == ZK_SLICE)) {
            zb_op_t o = os[--no];
            zb_next();
            if (o.kind == ZK_SLICE) {   /* the slice: the string, from (and to) */
                int32_t f, t;
                zb_val *s = &vs[o.save - 1u];
                if (nv != o.save + 1u + o.to || zxn_to_int(&vs[o.save].v, &f) ||
                    (o.to && zxn_to_int(&vs[o.save + 1u].v, &t)) || vs[o.save].str) { zb_report(12); return -1; }
                if (!o.to) t = f;
                if (t > (int32_t)s->n && t == 65535) t = (int32_t)s->n;
                nv = o.save;
                if (t < f) s->n = 0;
                else if (f < 1 || t > (int32_t)s->n) { zb_report(3); return -1; }   /* (3: Subscript wrong) */
                else { s->a += (uint32_t)f - 1u; s->n = (uint32_t)(t - f + 1); }
            }
            continue;
        }
        if (c == 0x0Du && no && os[no - 1u].kind == ZK_VAL) {   /* VAL's string at its end */
            zb_op_t o = os[--no];
            zo_po2(SV_CH_ADD, o.save);
            if (!nv || (o.code == 0xB0u && vs[nv - 1u].str)) { zb_report(12); return -1; }
            continue;
        }
        if (no || nv != 1u) { zb_report(12); return -1; }   /* (a bracket left open) */
        *out = vs[0];
        (void)vals;
        return 0;
    }
}


/* ------------------------------------------------------------------------------------------------ statements --- */
static int zb_stmt_end(void) { uint32_t c = zb_peek_ch(); return c == ':' || c == 0x0Du; }
/* a variable to set (LET, INPUT, READ): a number, a string, an array's element, a character array's row or slice, a
 * string's slice (these last by Procrustes: the place's length kept, padded with spaces or cut) */
typedef struct { uint8_t nm[32]; uint32_t n, str, kind, at, len; int32_t f, t; } zb_lv;
enum { LV_NUM, LV_STR, LV_ELEM, LV_CHARS, LV_SLICE };
static int zb_lvalue(zb_lv *lv)
{
    uint32_t h;
    memset(lv, 0, sizeof *lv);
    zb_skip_sp();
    while (zb_isalpha(zb_ch()) || (lv->n && zb_isdigit(zb_ch())) || (lv->n && zb_ch() == ' ')) {
        if (zb_ch() != ' ' && lv->n < 31u) lv->nm[lv->n++] = (uint8_t)zb_ch();
        zb_next();
    }
    if (!lv->n) { zb_report(12); return -1; }
    if (zb_ch() == '$') { zb_next(); lv->str = 1; }
    lv->kind = lv->str ? LV_STR : LV_NUM;
    if (zb_peek_ch() != '(') {
        uint8_t nm1 = lv->nm[0];
        uint32_t hh;
        if (lv->str && !zb_var_find(&nm1, 1, 1, &hh) && (h = zb_arr_find(lv->nm[0], 1)) != 0 && zo_pk(h + 3u) == 1u) {
            lv->kind = LV_CHARS;        /* (a character array of one dimension: all of it) */
            lv->at = h + 6u;
            lv->len = zo_pk2(h + 4u);
        }
        return 0;
    }
    zb_next();
    if (lv->n == 1u && (h = zb_arr_find(lv->nm[0], (int)lv->str)) != 0) {   /* (an array's element or row) */
        int32_t s[10];
        uint32_t cnt = 0, to = 0;
        lv->f = 1; lv->t = 65535;
        for (;;) {
            if (lv->str && zb_peek_ch() == 0xCCu) to = 1;
            else {
                int32_t v;
                if (zb_int_expr(&v, -65535, 65535)) return -1;
                if (cnt < 10u) s[cnt++] = v;
                if (lv->str && zb_peek_ch() == 0xCCu) { to = 1; lv->f = s[--cnt]; }
            }
            if (to) {
                zb_next();
                if (zb_peek_ch() != ')' && zb_int_expr(&lv->t, -65535, 65535)) return -1;
            }
            if (zb_eat(')')) break;
            if (to || !zb_eat(',')) { zb_report(12); return -1; }
        }
        lv->at = zb_arr_at(h, s, cnt, &lv->len);
        if (!lv->at) return -1;
        lv->kind = lv->str ? LV_CHARS : LV_ELEM;
        if (lv->str && to) {
            if (lv->t == 65535) lv->t = (int32_t)lv->len;
            if (lv->t < lv->f) lv->len = 0;
            else if (lv->f < 1 || (uint32_t)lv->t > lv->len) { zb_report(3); return -1; }
            else { lv->at += (uint32_t)lv->f - 1u; lv->len = (uint32_t)(lv->t - lv->f + 1); }
        }
        return 0;
    }
    if (!lv->str) { zb_report(2); return -1; }
    lv->f = 1; lv->t = 65535;           /* (a string's slice: a$(n), a$(n TO m)) */
    if (zb_peek_ch() != 0xCCu) { if (zb_int_expr(&lv->f, -65535, 65535)) return -1; lv->t = lv->f; }
    if (zb_eat(0xCCu)) { lv->t = 65535; if (zb_peek_ch() != ')' && zb_int_expr(&lv->t, -65535, 65535)) return -1; }
    if (!zb_eat(')')) { zb_report(12); return -1; }
    lv->kind = LV_SLICE;
    return 0;
}
static int zb_assign(const zb_lv *lv, const zb_val *v)
{
    uint32_t i;
    if ((lv->str != 0) != (v->str != 0)) { zb_report(12); return -1; }
    switch (lv->kind) {
    case LV_NUM: zb_var_set_num(lv->nm, lv->n, &v->v); break;
    case LV_STR: zb_var_set_str(lv->nm[0], zb.sp + v->a, v->n); break;
    case LV_ELEM: for (i = 0; i < 5u; i++) zo_po(lv->at + i, v->v.b[i]); break;
    case LV_CHARS: for (i = 0; i < lv->len; i++) zo_po(lv->at + i, i < v->n ? zb.sp[v->a + i] : ' '); break;
    default: {                          /* (a simple string's slice, in place) */
        uint8_t nm = lv->nm[0];
        uint32_t hdr, p = zb_var_find(&nm, 1, 1, &hdr), n;
        int32_t t = lv->t;
        if (!p) { zb_report(2); return -1; }
        n = zo_pk2(p);
        if (t == 65535) t = (int32_t)n;
        if (t < lv->f) break;
        if (lv->f < 1 || (uint32_t)t > n) { zb_report(3); return -1; }
        for (i = 0; i < (uint32_t)(t - lv->f + 1); i++)
            zo_po(p + 2u + (uint32_t)lv->f - 1u + i, i < v->n ? zb.sp[v->a + i] : ' ');
        break;
    }
    }
    return zb.err ? -1 : 0;
}
static int zb_colour(uint32_t which)    /* INK PAPER FLASH BRIGHT INVERSE OVER n: the permanent ones (ATTR_P ...) */
{
    int32_t n;
    uint32_t a = zo_pk(SV_ATTR_P), m = zo_pk(SV_MASK_P), pf = zo_pk(SV_P_FLAG);
    if (zb_int_expr(&n, 0, 255)) return -1;
    switch (which) {
    case 0xD9: if (n > 9) goto bad; if (n < 8) { a = (a & 0xF8u) | (uint32_t)n; m &= 0xF8u; } else m |= 7u; break;
    case 0xDA: if (n > 9) goto bad; if (n < 8) { a = (a & 0xC7u) | (uint32_t)n << 3; m &= 0xC7u; } else m |= 0x38u; break;
    case 0xDB: if (n > 1 && n != 8) goto bad; a = (a & 0x7Fu) | (uint32_t)(n & 1) << 7; m = n == 8 ? m | 0x80u : m & 0x7Fu; break;
    case 0xDC: if (n > 1 && n != 8) goto bad; a = (a & 0xBFu) | (uint32_t)(n & 1) << 6; m = n == 8 ? m | 0x40u : m & 0xBFu; break;
    case 0xDD: if (n > 1) goto bad; pf = (pf & ~(4u | 8u)) | (uint32_t)n << 2 | (uint32_t)n << 3; break;
    case 0xDE: if (n > 1) goto bad; pf = (pf & ~(1u | 2u)) | (uint32_t)n | (uint32_t)n << 1; break;
    default: break;
    }
    zo_po(SV_ATTR_P, a); zo_po(SV_MASK_P, m); zo_po(SV_P_FLAG, pf);
    zo_po(SV_ATTR_T, a); zo_po(SV_MASK_T, m);
    return 0;
bad:
    zb_report(20);                      /* (K: Invalid colour) */
    return -1;
}
static int zb_ours(uint32_t out)         /* (a channel's output address ZX/FM's printing serves: PRINT-OUT, it waiting for a
                                         * control code's numbers, the R channel's) */
{
    return out == ZA_PRINT_OUT || out == ZA_PO_TV_1 || out == ZA_PO_TV_2 || out == ZXA_ADD_CHAR;
}
static void zb_out(uint32_t c)          /* BASIC's printing: to ZX/FM's screen, or queued for a program's own channel routine */
{
    uint32_t chl = zo_pk2(SV_CURCHL), out = zo_pk2(chl);
    if (zb_ours(out)) { zo_print_char(c); return; }
    if (zb.oqn + 3u > sizeof zb.oq) return;
    zb.oq[zb.oqn++] = (uint8_t)chl; zb.oq[zb.oqn++] = (uint8_t)(chl >> 8); zb.oq[zb.oqn++] = (uint8_t)c;
}
static uint32_t zb_oq_next(z80_t *z)    /* the queue's next character to its channel's routine (A it, OUT_RET its return) */
{
    if (zb.oqi + 3u <= zb.oqn) {
        uint32_t chl = zb.oq[zb.oqi] | (uint32_t)zb.oq[zb.oqi + 1u] << 8;
        z->af.b.h = zb.oq[zb.oqi + 2u];
        zb.oqi += 3u;
        zo_po2(SV_CURCHL, chl);
        zo_push(z, ZXA_OUT_RET);
        return zo_pk2(chl);
    }
    zb.oqn = zb.oqi = 0;
    zb.phase = PH_OUTQ_DONE;
    return ZXA_RUN_LP;
}
static int zb_print(uint32_t stream)    /* PRINT's (LPRINT's) items: ; , ' AT y,x TAB n, colours, expressions */
{
    uint32_t item = 0;
    zo_chan_open(stream);
    for (;;) {
        uint32_t c = zb_peek_ch(), skip = item < zb.items;
        if (c == 0x0Du || c == ':') break;
        if (c == ';') { zb_next(); continue; }
        if (c == '#') {                 /* #n: the stream printed to */
            int32_t s;
            zb_next();
            if (zb_int_expr(&s, 0, 15)) return -1;
            if (!zo_pk2(SV_STRMS + ((uint32_t)s + 3u) * 2u)) { zb_report(24); return -1; }
            zo_chan_open((uint32_t)s);
            continue;
        }
        if (c == ',') { zb_next(); if (!skip) zb_out(6); item++; zb.items += !skip; continue; }
        if (c == '\'') { zb_next(); if (!skip) zb_out(13); item++; zb.items += !skip; continue; }
        if (c == 0xACu || c == 0xADu) {   /* AT y,x; TAB n */
            int32_t y, x = 0;
            zb_next();
            if (zb_int_expr(&y, 0, 255)) return -1;
            if (c == 0xACu) { if (!zb_eat(',') || zb_int_expr(&x, 0, 255)) { zb_report(12); return -1; } }
            if (!skip) {
                if (c == 0xACu && (y > 21 || x > 31) && zb_ours(zo_pk2(zo_pk2(SV_CURCHL))) && zo_channel() != 'P') {
                    zb_report(5);               /* (5: Out of screen; a program's own channel takes its own AT) */
                    return -1;
                }
                zb_out(c == 0xACu ? 22 : 23); zb_out((uint32_t)y); zb_out((uint32_t)x);
                ZB_COST(3000);
            }
            item++; zb.items += !skip;
            continue;
        }
        if (c >= 0xD9u && c <= 0xDEu) {   /* a colour for this PRINT (16-21 and its value) */
            int32_t n;
            zb_next();
            if (zb_int_expr(&n, 0, 9)) return -1;
            if (!skip) { zb_out(16u + (c - 0xD9u)); zb_out((uint32_t)n); }
            item++; zb.items += !skip;
            continue;
        }
        {
            zb_val v;
            if (zb_expr(&v, 0)) return -1;
            if (!skip) {
                if (v.str) { uint32_t i; ZB_COST(1700u * v.n); for (i = 0; i < v.n; i++) zb_out(zb.sp[v.a + i]); }
                else { char b[24]; uint32_t i, m = zxn_fmt(&v.v, b); ZB_COST(25000u + 1900u * m); for (i = 0; i < m; i++) zb_out((uint8_t)b[i]); }
            }
            item++; zb.items += !skip;
        }
    }
    {
        uint32_t back = zo_pk2(SV_CH_ADD);
        while (back > zb.stmt && zo_pk(back - 1u) == ' ') back--;
        if (!(back > zb.stmt && (zo_pk(back - 1u) == ';' || zo_pk(back - 1u) == ',')))
            zb_out(13);          /* (a PRINT ending without ; or , ends its line) */
    }
    return 0;
}
static void zb_temps(void)              /* a statement's start: the temporary colours from the permanent ones (the lower
                                         * screen's: BORDCR's) */
{
    uint32_t pf = zo_pk(SV_P_FLAG);
    zo_po(SV_ATTR_T, zo_pk(zo_lower() ? SV_BORDCR : SV_ATTR_P));
    zo_po(SV_MASK_T, zo_lower() ? 0u : zo_pk(SV_MASK_P));
    zo_po(SV_P_FLAG, (pf & 0xAAu) | ((pf & 0xAAu) >> 1));
}
static int zb_temp_colours(void)        /* PLOT / DRAW / CIRCLE's colour items (INK 2; ...): the temporary ones */
{
    for (;;) {
        uint32_t c = zb_peek_ch(), a, m, pf;
        int32_t n;
        if (c < 0xD9u || c > 0xDEu) return 0;
        zb_next();
        if (zb_int_expr(&n, 0, 9)) return -1;
        if (!zb_eat(';') && !zb_eat(',')) { zb_report(12); return -1; }
        a = zo_pk(SV_ATTR_T); m = zo_pk(SV_MASK_T); pf = zo_pk(SV_P_FLAG);
        switch (c) {
        case 0xD9: if (n < 8) { a = (a & 0xF8u) | (uint32_t)n; m &= 0xF8u; } else m |= 7u; break;
        case 0xDA: if (n < 8) { a = (a & 0xC7u) | (uint32_t)n << 3; m &= 0xC7u; } else m |= 0x38u; break;
        case 0xDB: a = (a & 0x7Fu) | (uint32_t)(n & 1) << 7; m = n == 8 ? m | 0x80u : m & 0x7Fu; break;
        case 0xDC: a = (a & 0xBFu) | (uint32_t)(n & 1) << 6; m = n == 8 ? m | 0x40u : m & 0xBFu; break;
        case 0xDD: pf = (pf & ~4u) | (uint32_t)(n & 1) << 2; break;
        default: pf = (pf & ~1u) | (uint32_t)(n & 1); break;
        }
        zo_po(SV_ATTR_T, a); zo_po(SV_MASK_T, m); zo_po(SV_P_FLAG, pf);
    }
}
static void zb_plot(uint32_t x, uint32_t yb)   /* a pixel (y from the bottom, 0-175), OVER / INVERSE, its attribute */
{
    z80_t s;                            /* (PLOT-SUB's work, its registers not kept here) */
    uint32_t t, n;
    zo_plot_px(&s, x, yb, &t, &n);
    zo_po(SV_COORDS, x); zo_po(SV_COORDS + 1u, yb);
}
static int zb_draw_to(int32_t x1, int32_t y1)   /* a line from COORDS to x1, y1 (its first point not plotted again),
                                         * stepped as DRAW-LINE 0x24BA (zxos.h): a point past the screen ends it with B,
                                         * the points before it drawn (y past it: COORDS has that y) */
{
    int32_t x = zo_pk(SV_COORDS), y = zo_pk(SV_COORDS + 1u), dx = x1 - x, dy = y1 - y, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, xm = ax >= ay, n = xm ? ax : ay, m = xm ? ay : ax, acc = n >> 1, i;
    if (ax > 255 || ay > 255) { zb_report(11); return -1; }
    for (i = 0; i < n; i++) {
        int32_t d;
        acc += m;
        d = acc >= n;
        if (d) acc -= n;
        if (d || xm) x += sx;
        if (d || !xm) y += sy;
        if (x < 0 || x > 255) { zb_report(11); return -1; }
        if (y < 0 || y > 175) { zo_po(SV_COORDS, (uint32_t)x); zo_po(SV_COORDS + 1u, (uint32_t)y & 0xFFu); zb_report(11); return -1; }
        zb_plot((uint32_t)x, (uint32_t)y);
        ZB_COST(550);
    }
    return 0;
}
static int zb_draw_arc(int32_t dx, int32_t dy, const zxn *ang)   /* DRAW dx,dy,a: an arc turning through a (anticlockwise
                                         * for a positive), from COORDS to COORDS + (dx,dy), as short lines */
{
    zxn two, half, t, one, k, q, s, c, nn;
    zxn_u u;
    int32_t x0 = zo_pk(SV_COORDS), y0 = zo_pk(SV_COORDS + 1u), x1 = x0 + dx, y1 = y0 + dy, kq, sq, cq, n, i, r;
    int64_t cx, cy, vx, vy;
    if (x1 < 0 || x1 > 255 || y1 < 0 || y1 > 175) { zb_report(11); return -1; }
    zxn_from_int(2, &two); zxn_from_int(1, &one);
    zxn_div(&half, ang, &two);
    if (zxn_tan(&t, &half)) return zb_draw_to(x1, y1);   /* (a half turn's odd multiple: a line) */
    zxn_unpack(&t, &u);
    if (!u.m || u.e < -12) return zb_draw_to(x1, y1);    /* (no turn to speak of: a line) */
    zxn_mul(&t, &t, &two);
    zxn_div(&k, &one, &t);              /* (the centre: the chord's middle + (-dy, dx) / (2 tan (a/2))) */
    zxn_from_int(65536, &q);
    zxn_mul(&k, &k, &q);
    if (zxn_to_int(&k, &kq) || kq > 0x3FFFFFFF || kq < -0x3FFFFFFF) return zb_draw_to(x1, y1);
    cx = ((int64_t)(x0 + x1) << 15) - (int64_t)dy * kq;
    cy = ((int64_t)(y0 + y1) << 15) + (int64_t)dx * kq;
    vx = ((int64_t)x0 << 16) - cx;
    vy = ((int64_t)y0 << 16) - cy;
    r = (int32_t)((vx < 0 ? -vx : vx) > (vy < 0 ? -vy : vy) ? (vx < 0 ? -vx : vx) >> 16 : (vy < 0 ? -vy : vy) >> 16);
    zxn_unpack(ang, &u);
    {                                   /* (segments of about 4 pixels: |a| r / 4, 4 to 252) */
        zxn ar, rr;
        int32_t av;
        zxn_from_int(r, &rr);
        zxn_mul(&ar, ang, &rr);
        if (zxn_to_int(&ar, &av)) av = 1000;
        if (av < 0) av = -av;
        n = av / 4;
        if (n < 4) n = 4;
        if (n > 252) n = 252;
    }
    zxn_from_int(n, &nn);
    zxn_div(&s, ang, &nn);
    zxn_sin_cos(&c, &s, 1);
    zxn_sin_cos(&s, &s, 0);
    zxn_mul(&c, &c, &q); zxn_mul(&s, &s, &q);
    if (zxn_to_int(&c, &cq) || zxn_to_int(&s, &sq)) return zb_draw_to(x1, y1);
    for (i = 1; i <= n; i++) {          /* (the radius turned a step at a time) */
        int64_t nx = (vx * cq - vy * sq) >> 16, ny = (vx * sq + vy * cq) >> 16;
        int32_t px, py;
        vx = nx; vy = ny;
        px = i == n ? x1 : (int32_t)((cx + vx + 32768) >> 16);
        py = i == n ? y1 : (int32_t)((cy + vy + 32768) >> 16);
        if (px < 0 || px > 255 || py < 0 || py > 175) { zb_report(11); return -1; }
        if (zb_draw_to(px, py)) return -1;
    }
    return 0;
}
static void zb_goto(uint32_t line, uint32_t st)   /* the next statement: line's statement st */
{
    zo_po2(SV_NEWPPC, line);
    zo_po(SV_NSPPC, st);
}
static void zb_clear_vars(void)         /* the variables gone (VARS left with its 0x80 alone) */
{
    uint32_t v = zo_pk2(SV_VARS), e = zo_pk2(SV_E_LINE);
    if (e - 1u > v) zb_reclaim(v, e - 1u - v);
}
static void zb_clear(z80_t *z, uint32_t ramtop)   /* CLEAR: the variables, the machine stack at RAMTOP, the screen kept */
{
    zb_clear_vars();
    if (ramtop) zo_po2(SV_RAMTOP, ramtop);
    ramtop = zo_pk2(SV_RAMTOP);
    zo_po(ramtop, 0x3E);                /* (the GO SUB stack's end marker, 3E 00, as the original keeps it) */
    zo_po(ramtop - 1u, 0);
    z->sp.w = (uint16_t)(ramtop - 1u);
    zo_push(z, ZXA_MAIN_4);             /* (the report's address: ERR_SP points at it) */
    zo_po2(SV_ERR_SP, z->sp.w);
    zo_po2(SV_DATADD, zo_pk2(SV_PROG) - 1u);
}

static uint32_t zi_start(void);         /* (zxos.h: INPUT) */
static void zb_hdr_char(uint32_t c)     /* a character of LOAD's messages through channel S, as the original prints them:
                                         * to ZX/FM's screen; to a routine of the program's own (in RAM), queued; to any
                                         * other ROM address, nothing (a program's way to keep its loading picture clean:
                                         * POKE 23739,111) */
{
    uint32_t out = zo_pk2(zo_pk2(SV_CURCHL));
    if (zb_ours(out))
        zo_print_char(c);
    else if (out >= 0x4000u)
        zb_out(c);
}
static void zb_hdr_say(void)            /* "Program: name" / "Bytes: name", as headers are found: a new line first (the
                                         * block loaded gets one after it too: PH_LD_HDR_DONE) */
{
    static const char *const K[4] = {"Program: ", "Number array: ", "Character array: ", "Bytes: "};
    const char *s = K[zb.hdr[0] & 3u];
    uint32_t i;
    zo_chan_open(2);                    /* (channel S) */
    zb_hdr_char(13);
    while (*s)
        zb_hdr_char((uint8_t)*s++);
    for (i = 0; i < 10u; i++) zb_hdr_char(zb.hdr[1u + i] >= 32u && zb.hdr[1u + i] < 128u ? zb.hdr[1u + i] : '?');
}
static uint32_t zb_ld_issue(z80_t *z, uint32_t ix, uint32_t len, uint32_t flag, uint32_t next, uint32_t verify)
{                                       /* LD-BYTES (or SA-BYTES: next a PH_SAVE_*) called, RUN_LP its return */
    z->ix.w = (uint16_t)ix;
    z->de.w = (uint16_t)len;
    z->af.b.h = (uint8_t)flag;
    if (verify) z->af.b.l &= (uint8_t)~1u; else z->af.b.l |= 1u;   /* (carry: LOAD; clear: VERIFY) */
    zo_push(z, ZXA_RUN_LP);
    zb.phase = next;
    return next >= PH_SAVE_KEY ? ZXA_SA_BYTES : ZXA_LD_BYTES;
}
static uint32_t zb_var_size(uint32_t a)   /* a variable's whole length in VARS' form (0: no variable there) */
{
    uint32_t c = zo_pk(a), t = c & 0xE0u, n;
    if (c == 0x80u) return 0;
    switch (t) {
    case 0x60: return 6;
    case 0xA0: for (n = 1; n < 64u && !(zo_pk(a + n) & 0x80u); n++) { } return n + 6u;
    case 0xE0: return 19;
    case 0x40: case 0x80: case 0xC0: return 3u + zo_pk2(a + 1u);
    default: return 0;
    }
}
static uint32_t zb_var_twin(uint32_t a)  /* the variable in VARS named as the one at a (its kind too), 0 none */
{
    uint32_t p = zo_pk2(SV_VARS), end = zo_pk2(SV_E_LINE) - 1u, n;
    while (p < end && (n = zb_var_size(p)) != 0) {
        if (zo_pk(p) == zo_pk(a)) {
            uint32_t i = 1, same = 1;
            if ((zo_pk(a) & 0xE0u) == 0xA0u)
                for (i = 1; same && i < 64u; i++) { if (zo_pk(p + i) != zo_pk(a + i)) same = 0; if (zo_pk(a + i) & 0x80u) break; }
            if (same) return p;
        }
        p += n;
    }
    return 0;
}
static uint32_t zb_ld_dest(uint32_t *len)   /* where a block found (zb.hdr) goes, its room made; *len its length */
{
    uint32_t dest;
    if (zb.ld_how == 2u) {              /* (MERGE: into free memory's top, merged after) */
        if (zo_pk2(SV_STKEND) + 2u * *len + 200u > zo_pk2(SV_RAMTOP)) { zb_report(4); return 0; }
        dest = zo_pk2(SV_RAMTOP) - *len - 64u;
        zb.ld_start = dest;
        return dest;
    }
    if (zb.ld_kind == 0u) {             /* (a program and its variables, where the old ones were) */
        uint32_t prog = zo_pk2(SV_PROG), old = zo_pk2(SV_E_LINE) - 1u - prog;
        if (zb.ld_how == 1u) return prog;
        zb_reclaim(prog, old);
        if (zb_make_room(prog, *len)) return 0;
        zo_po2(SV_VARS, prog + (zb.hdr[15] | (uint32_t)zb.hdr[16] << 8));
        return prog;
    }
    if (zb.ld_kind == 3u) {             /* (CODE: where asked, else where it was saved from) */
        dest = zb.ld_start ? zb.ld_start : (zb.hdr[13] | (uint32_t)zb.hdr[14] << 8);
        if (zb.ld_len) *len = zb.ld_len;
        return dest;
    }
    if (zb.ld_kind == 2u && (zb.hdr[14] & 0xE0u) == 0x40u && zb.ld_how != 1u) {   /* (a string saved by SAVE ! DATA:
                                         * made anew as the string of the name given) */
        uint8_t nm = (uint8_t)zb.ld_arr;
        uint32_t h, at;
        if (zb_var_find(&nm, 1, 1, &h)) zb_reclaim(h, 3u + zo_pk2(h + 1u));
        if (zb_room_var(3u + *len)) return 0;
        at = zo_pk2(SV_E_LINE) - 1u - 3u - *len;
        zo_po(at, 0x40u | (zb.ld_arr - 'A' + 1u));
        zo_po2(at + 1u, *len);
        return at + 3u;
    }
    {                                   /* (DATA: the array of the name given, made anew) */
        uint32_t h = zb_arr_find(zb.ld_arr, zb.ld_kind == 2u), at;
        if (zb.ld_how == 1u) { if (!h) { zb_report(2); return 0; } return h + 3u; }
        if (h) zb_reclaim(h, 3u + zo_pk2(h + 1u));
        if (zb_room_var(3u + *len)) return 0;
        at = zo_pk2(SV_E_LINE) - 1u - 3u - *len;
        zo_po(at, (zb.ld_kind == 2u ? 0xC0u : 0x80u) | (zb.ld_arr - 'A' + 1u));
        zo_po2(at + 1u, *len);
        return at + 3u;
    }
}
static void zb_ld_done(void)            /* a block loaded: MERGE's lines put in; a program's LINE started (none: 0 OK) */
{
    if (zb.ld_how == 2u) {
        uint32_t p = zb.ld_start, end = p + (zb.hdr[15] | (uint32_t)zb.hdr[16] << 8);
        uint8_t text[300];
        while (p + 4u <= end) {
            uint32_t num = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u), len = zo_pk2(p + 2u), j;
            if (len > sizeof text || p + 4u + len > end) break;
            for (j = 0; j < len; j++) text[j] = zo_pk(p + 4u + j);
            p += 4u + len;
            zb_line_put(num, text, len);
        }
        p = end;                        /* (then its variables: each one replacing its namesake) */
        end = zb.ld_start + (zb.hdr[11] | (uint32_t)zb.hdr[12] << 8);
        while (p < end) {
            uint32_t n = zb_var_size(p), twin, at, j;
            if (!n || p + n > end) break;
            twin = zb_var_twin(p);
            if (twin) zb_reclaim(twin, zb_var_size(twin));
            if (zb_room_var(n)) break;
            at = zo_pk2(SV_E_LINE) - 1u - n;
            for (j = 0; j < n; j++) zo_po(at + j, zo_pk(p + j));
            p += n;
        }
        return;
    }
    if (zb.ld_kind == 0u && zb.ld_how == 0u) {
        uint32_t line = zb.hdr[13] | (uint32_t)zb.hdr[14] << 8;
        if (line < 32768u) { zo_po2(SV_DATADD, zo_pk2(SV_PROG) - 1u); zb_goto(line, 1); }
        else zb_report(0);              /* (no LINE: 0 OK) */
    }
}
static uint32_t zb_load_step(z80_t *z)   /* LOAD's, VERIFY's, MERGE's and SAVE's steps on the tape; the new pc */
{
    uint32_t scratch = zo_pk2(SV_STKEND) + 16u, i, ok = z->af.b.l & 1u;
    switch (zb.phase) {
    case PH_LD_HDR:
        return zb_ld_issue(z, scratch, 17, 0x00, PH_LD_HDR_DONE, 0);
    case PH_LD_HDR_DONE:
        if (!ok) {                      /* (no header yet: BREAK ends it, else again after a frame) */
            if (!(zx.keys[0] & 1u) && !(zx.keys[7] & 1u)) { zb.phase = 0; zb_report(13); return 0; }
            zb.phase = PH_LD_HDR;
            return ZXA_WAIT_LP;
        }
        for (i = 0; i < 17u; i++) zb.hdr[i] = zo_pk(scratch + i);
        if (zb.ld_mc)                   /* (each header read put at IX + 17, as the original's; nothing printed) */
            for (i = 0; i < 17u; i++) zo_po((zb.ld_ix + 17u + i) & 0xFFFFu, zb.hdr[i]);
        else
            zb_hdr_say();
        {
            uint32_t match = zb.hdr[0] == zb.ld_kind;
            for (i = 0; zb.ld_name && i < 10u; i++) if (zb.hdr[1u + i] != zb.ld_want[i]) match = 0;
            if (!match) { zb.phase = PH_LD_HDR; return ZXA_RUN_LP; }
            if (zb.ld_mc) {             /* (the block to HL, the found header's length; CODE longer than the wanted header's
                                         * length (not 0): R, measured) */
                uint32_t fl = zb.hdr[11] | (uint32_t)zb.hdr[12] << 8, wl = zo_pk2((zb.ld_ix + 11u) & 0xFFFFu);
                if (zb.ld_kind == 3u && wl && fl > wl) { zb.ld_mc = 0; zb.phase = 0; zb_report(27); return 0; }
                return zb_ld_issue(z, zb.ld_hl, fl, 0xFF, PH_LD_DATA_DONE, 0);
            }
            zb_hdr_char(13);
        }
        {
            uint32_t len = zb.hdr[11] | (uint32_t)zb.hdr[12] << 8, dest = zb_ld_dest(&len);
            if (zb.err) { zb.phase = 0; return 0; }
            return zb_ld_issue(z, dest, len, 0xFF, PH_LD_DATA_DONE, zb.ld_how == 1u);
        }
    case PH_LD_DATA_DONE:
        zb.phase = 0;
        if (!ok) { zb.ld_mc = 0; zb_report(27); return 0; }   /* (R: Tape loading error) */
        if (zb.ld_mc) {                 /* (entered at 0x075A: the block in, back to the program that jumped there; IX
                                         * past it, DE 0, carry set, as LD-BYTES leaves them) */
            zb.ld_mc = 0;
            return zo_pop(z);
        }
        zb_ld_done();
        return 0;
    case PH_SAVE_KEY:                   /* SAVE: a key (BREAK: D), then the header */
        if (!(zx.keys[0] & 1u) && !(zx.keys[7] & 1u)) { zb.phase = 0; zb_report(13); return 0; }
        if (!(zo_pk(SV_FLAGS) & 0x20u)) return ZXA_WAIT_LP;
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        zo_cls_lower();
        for (i = 0; i < 17u; i++) zo_po(scratch + i, zb.hdr[i]);
        return zb_ld_issue(z, scratch, 17, 0x00, PH_SAVE_HDR, 0);
    case PH_SAVE_HDR:
        if (!ok) { zb.phase = 0; zb_report(13); return 0; }   /* (SA_REAL stopped by SPACE: D, no data after it) */
        if (zx.tape_real) {              /* (at the tape's own speed: the gap between the blocks as the original's, about a
                                         * second) */
            zb.wait = ZB_SAVE_GAP;
            zb.phase = PH_SAVE_GAP;
            return ZXA_WAIT_LP;
        }
        return zb_ld_issue(z, zb.ld_start, zb.ld_len, 0xFF, PH_SAVE_DATA, 0);
    case PH_SAVE_DATA:
        zb.phase = 0;
        if (!ok) zb_report(13);          /* (SA_REAL stopped by SPACE: D) */
        return 0;
    case PH_OUTQ_DONE:
        zb.phase = 0;
        return 0;
    default:
        return 0;
    }
}
/* ------------------------------------------------------------------------------------------- the RAM disk --- */
/* 128 BASIC's SAVE ! LOAD ! CAT ! ERASE !: files in RAM pages 1 3 4 6 (zx_mem[4..7], 64 KB as one run), each a tape
 * header's 17 bytes (kind, name, length, its two numbers) then its bytes, one after another, 0xFF after the last */
#define ZR_SIZE (4u * 16384u)
#define ZR_P3 (58u * 1024u)             /* (the +3's M: holds 58K, as the original's says empty) */
static uint8_t zr_pk(uint32_t o) { return zx_mem[4u + (o >> 14)][o & 0x3FFFu]; }
static void zr_po(uint32_t o, uint32_t v) { zx_mem[4u + (o >> 14)][o & 0x3FFFu] = (uint8_t)v; }
static uint32_t zr_len(uint32_t o) { return zr_pk(o + 11u) | (uint32_t)zr_pk(o + 12u) << 8; }
static uint32_t zr_end(void)            /* the first free byte (the 0xFF after the last file) */
{
    uint32_t o = 0;                     /* (a file running past the disk's end: taken as its end, overwritten next) */
    while (o + 17u < ZR_SIZE && zr_pk(o) <= 3u && o + 17u + zr_len(o) < ZR_SIZE) o += 17u + zr_len(o);
    return o;
}
static uint32_t zr_find(const uint8_t *nm)   /* the file named nm (10 bytes, space-padded): its offset, else ZR_SIZE */
{
    uint32_t o = 0, i;
    while (o + 17u < ZR_SIZE && zr_pk(o) <= 3u && o + 17u + zr_len(o) < ZR_SIZE) {
        for (i = 0; i < 10u && zr_pk(o + 1u + i) == nm[i]; i++) {
        }
        if (i == 10u) return o;
        o += 17u + zr_len(o);
    }
    return ZR_SIZE;
}
static void zr_erase(uint32_t o)        /* the file at o out, the ones after it moved down */
{
    uint32_t n = 17u + zr_len(o), e = zr_end(), i;
    for (i = o; i + n < e; i++) zr_po(i, zr_pk(i + n));
    zr_po(e - n, 0xFF);
}
static void zr_format(void)             /* (an empty disk: at a 128K's start) */
{
    if (zx.model == ZX_128K) zr_po(0, 0xFF);
}

/* ------------------------------------------------------------------------------------------------ PLAY --- */
/* 128 BASIC's PLAY (its strings' language as the 128's manual gives it): up to 8 strings, the first three the AY's
 * channels A B C (the others MIDI's: read, not sounded): a-g A-G notes (capitals an octave up, # sharp, $ flat), 1-12
 * lengths (1 semiquaver ... 9 semibreve, 10-12 triplets), & rest, _ tie, O octave (5: c middle C), T tempo (crotchets
 * a minute, 60-240), V volume 0-15, U the envelope, W its shape 0-7, X its period, M the mixer (tones 1 2 4, noises 8
 * 16 32), N a separator, ( ) repeated (a ')' alone: from the start, for ever), H stop, ! comment !, Y Z MIDI's. The
 * statement goes on a frame at a time (the interrupt, the screen, BREAK: D) till every string has played */
static const uint16_t ZP_BASE[12] = {13557, 12796, 12078, 11400, 10760, 10156, 9586, 9048, 8540, 8061, 7608, 7181};
static const uint16_t ZP_LEN[13] = {0, 24, 36, 48, 72, 96, 144, 192, 288, 384, 16, 32, 64};   /* (in 96ths of a crotchet) */
static const uint8_t ZP_SHAPE[8] = {0, 4, 11, 13, 8, 12, 14, 10};
static struct {
    uint32_t n, tempo, mixer, xenv;
    uint32_t a[8], len[8], pos[8], oct[8], nlen[8], vol[8], env[8], tie[8], done[8], rep_n[8];
    uint32_t rep_at[8][4], rep_left[8][4];
    int32_t left[8];                    /* the note's time left, in 96ths of a crotchet x 256 */
} zp;
static void zp_ay(z80_t *z, uint32_t r, uint32_t v)
{
    z->t = zx_out_xip(z->t, 0xFFFDu, (uint8_t)r);
    z->t = zx_out_xip(z->t, 0xBFFDu, (uint8_t)v);
}
static int32_t zp_num(uint32_t c, uint32_t *pos, int32_t def)   /* a number at *pos in string c's text, else def */
{
    uint32_t p = *pos, v = 0, any = 0;
    while (p < zp.len[c] && zb.sp[zp.a[c] + p] >= '0' && zb.sp[zp.a[c] + p] <= '9') { v = v * 10u + (zb.sp[zp.a[c] + p] - '0'); p++; any = 1; if (v > 65535u) v = 65535u; }
    *pos = p;
    return any ? (int32_t)v : def;
}
/* string c on to its next note or rest (the settings before it done): its time, 0 at its end */
static uint32_t zp_next(z80_t *z, uint32_t c)
{
    uint32_t guard;
    for (guard = 0; guard < 4096u; guard++) {
        uint32_t ch, semi, up = 0, acc = 0;
        if (zp.pos[c] >= zp.len[c]) {   /* (its end: a ')' alone repeats from the start) */
            return 0;
        }
        ch = zb.sp[zp.a[c] + zp.pos[c]++];
        if (ch == '!') {                /* (a comment, to its closing !) */
            while (zp.pos[c] < zp.len[c] && zb.sp[zp.a[c] + zp.pos[c]++] != '!') {
            }
            continue;
        }
        if (ch == ' ' || ch == 'N' || ch == 'n') continue;
        if (ch >= '1' && ch <= '9') {   /* a length */
            int32_t v;
            zp.pos[c]--;
            v = zp_num(c, &zp.pos[c], 5);
            if (v < 1 || v > 12) { zb_report(ZB_R128('n')); return 0; }   /* (n Out of range) */
            zp.nlen[c] = (uint32_t)v;
            continue;
        }
        switch (ch) {
        case 'O': { int32_t v = zp_num(c, &zp.pos[c], 5); if (v > 8) { zb_report(ZB_R128('n')); return 0; } zp.oct[c] = (uint32_t)v; continue; }
        case 'T': { int32_t v = zp_num(c, &zp.pos[c], 120); if (v < 60 || v > 240) { zb_report(ZB_R128('n')); return 0; } if (!c) zp.tempo = (uint32_t)v; continue; }
        case 'V': { int32_t v = zp_num(c, &zp.pos[c], 15); if (v > 15) { zb_report(ZB_R128('n')); return 0; } zp.vol[c] = (uint32_t)v; zp.env[c] = 0; continue; }
        case 'U': zp.env[c] = 1; continue;
        case 'W': { int32_t v = zp_num(c, &zp.pos[c], 0); if (v > 7) { zb_report(ZB_R128('n')); return 0; } if (c < 3u) zp_ay(z, 13, ZP_SHAPE[v]); continue; }
        case 'X': { int32_t v = zp_num(c, &zp.pos[c], 0); zp.xenv = (uint32_t)v; if (c < 3u) { zp_ay(z, 11, (uint32_t)v & 0xFFu); zp_ay(z, 12, (uint32_t)v >> 8); } continue; }
        case 'M': { int32_t v = zp_num(c, &zp.pos[c], 7); if (v > 63) { zb_report(ZB_R128('n')); return 0; } zp.mixer = (uint32_t)v; zp_ay(z, 7, 0xC0u | (~(uint32_t)v & 0x3Fu)); continue; }
        case 'Y': case 'Z': zp_num(c, &zp.pos[c], 0); continue;
        case 'H': return 0xFFFFFFFFu;   /* (stop: every string) */
        case '(':
            if (zp.rep_n[c] >= 4u) { zb_report(ZB_R128('d')); return 0; }   /* (d Too many brackets: 4 at most) */
            if (zp.rep_n[c] < 4u) { zp.rep_at[c][zp.rep_n[c]] = zp.pos[c]; zp.rep_left[c][zp.rep_n[c]] = 1; zp.rep_n[c]++; }
            continue;
        case ')':
            if (!zp.rep_n[c]) { zp.pos[c] = 0; continue; }   /* (from the start, for ever) */
            if (zp.rep_left[c][zp.rep_n[c] - 1u]) { zp.rep_left[c][zp.rep_n[c] - 1u] = 0; zp.pos[c] = zp.rep_at[c][zp.rep_n[c] - 1u]; }
            else zp.rep_n[c]--;
            continue;
        case '_': zp.tie[c] = 1; continue;
        case '#': acc = 1; break;
        case '$': acc = 2; break;
        case '&': {                     /* a rest */
            uint32_t t = ZP_LEN[zp.nlen[c]];
            if (c < 3u) zp_ay(z, 8u + c, 0);
            zp.tie[c] = 0;
            return t;
        }
        default: break;
        }
        if (acc) {                      /* (# or $ before its note) */
            if (zp.pos[c] >= zp.len[c]) return 0;
            ch = zb.sp[zp.a[c] + zp.pos[c]++];
        }
        if (ch >= 'A' && ch <= 'G') { up = 1; ch += 32u; }
        if (ch < 'a' || ch > 'g') { zb_report(ZB_R128('k')); return 0; }   /* (k Invalid note name) */
        {
            static const uint8_t S[7] = {9, 11, 0, 2, 4, 5, 7};   /* (a b c d e f g) */
            uint32_t n = 12u * zp.oct[c] + S[ch - 'a'] + (up ? 12u : 0u), per, t;
            if (acc == 1u) n++;
            if (acc == 2u && n) n--;
            semi = n % 12u;
            per = ((uint32_t)ZP_BASE[semi] + ((n / 12u) ? (1u << (n / 12u - 1u)) : 0u)) >> (n / 12u);
            if (per > 4095u) per = 4095u;
            if (!per) per = 1;
            t = ZP_LEN[zp.nlen[c]];
            if (c < 3u) {
                zp_ay(z, 2u * c, per & 0xFFu);
                zp_ay(z, 2u * c + 1u, per >> 8);
                if (!zp.tie[c]) {
                    zp_ay(z, 8u + c, zp.env[c] ? 0x10u : zp.vol[c]);
                    if (zp.env[c]) zp_ay(z, 13, zx.ay_reg[13]);   /* (the envelope again from its start) */
                }
            }
            zp.tie[c] = 0;
            return t;
        }
    }
    return 0;
}
static void zp_silence(z80_t *z)
{
    zp_ay(z, 8, 0); zp_ay(z, 9, 0); zp_ay(z, 10, 0);
}
static uint32_t zp_frame(z80_t *z)      /* a frame of PLAY: 1 on, 0 done */
{
    uint32_t c, on = 0, step = 96u * zp.tempo * 256u / 3000u;   /* (96ths of a crotchet a frame, x 256) */
    if (!(zx.keys[0] & 1u) && !(zx.keys[7] & 1u)) { zp_silence(z); zb_report(13); return 0; }   /* (BREAK: D) */
    for (c = 0; c < zp.n; c++) {
        if (zp.done[c]) continue;
        zp.left[c] -= (int32_t)step;
        while (zp.left[c] <= 0 && !zp.done[c]) {
            uint32_t t = zp_next(z, c);
            if (zb.err) { zp_silence(z); return 0; }
            if (t == 0xFFFFFFFFu) { zp_silence(z); return 0; }
            if (!t) { zp.done[c] = 1; if (c < 3u) zp_ay(z, 8u + c, 0); break; }
            zp.left[c] += (int32_t)(t * 256u);
        }
        if (!zp.done[c]) on = 1;
    }
    if (!on) zp_silence(z);
    return on;
}
static uint32_t zp_start(z80_t *z)      /* PLAY a$, b$ ...: the strings taken, the first notes; ZXA_WAIT_LP or 0 */
{
    zb_val v;
    uint32_t c;
    memset(&zp, 0, sizeof zp);
    zp.tempo = 120;
    do {
        if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
        if (zp.n < 8u) {
            zp.a[zp.n] = v.a; zp.len[zp.n] = v.n;
            zp.oct[zp.n] = 5; zp.nlen[zp.n] = 5; zp.vol[zp.n] = 15;
            zp.n++;
        }
    } while (zb_eat(','));
    zp_ay(z, 7, 0xF8);                  /* (the tones on, the noises off) */
    for (c = 0; c < zp.n; c++) zp.left[c] = 0;
    zb.phase = PH_PLAY;
    return zp_frame(z) ? ZXA_WAIT_LP : 0;
}


/* ---------------------------------------------------------------------------------- the +2A / +3's drives --- */
/* +3 BASIC's drives (specs/rom.md, the +2A / +3): a name may begin with its drive, "a:" the disk (zxdos.h), "m:" the
 * RAM disk (the 128's; "!" is not the +3's), "t:" the tape; none: the default, A at the start with a disk in, else T;
 * a name that is a drive alone (LOAD "t:") makes it the default. CAT, ERASE, MOVE, COPY and FORMAT on drive A as the
 * original prints and answers them (measured on the reference ROMs), +3DOS's errors in their words. */
static int zb_p3(void) { return zx.kind == ZXK_PLUS3 && zb_128(); }
static uint32_t zb_p3_drive(const uint8_t *s, uint32_t n) { return n >= 2u && s[1] == ':' ? zb_up(s[0]) : zd.def; }
static int zb_p3_ready(void)            /* drive A there, its disk read (0), else reported */
{
    int e = !zx_fdc.present ? ZD_NODRIVE : zd_mount();
    if (e) zb_report(ZB_RDOS(e));
    return e;
}
static int zb_p3_name(const uint8_t *s, uint32_t n, uint8_t *nm, int wild)   /* a disk file's name: 0, else F */
{
    uint32_t drv, i;
    int e = zd_name(s, n, nm, &drv);
    for (i = 0; !e && !wild && i < 11u; i++)
        if (nm[i] == '?') e = ZD_BADNAME;
    if (!e && nm[0] == ' ') e = ZD_BADNAME;   /* (an empty name: F, as LOAD "" on drive A) */
    if (e) zb_report(15);               /* (F: Invalid file name, as the original's LOAD "" on drive A) */
    return e;
}
static void zb_p3_text(const uint8_t *s, uint32_t n, uint32_t w)   /* a name as typed, padded to w */
{
    uint32_t i;
    for (i = 0; i < n || i < w; i++) zo_print_char(i < n ? s[i] : ' ');
}
static void zb_p3_num(uint32_t v, uint32_t w)   /* v right-aligned in w columns */
{
    char d[10];
    uint32_t n = 0;
    do { d[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < sizeof d);
    while (w-- > n) zo_print_char(' ');
    while (n) zo_print_char((uint8_t)d[--n]);
}
static void zb_p3_load(const uint8_t *s, uint32_t n)   /* LOAD / VERIFY / MERGE from drive A */
{
    uint8_t nm[11], h[128];
    uint32_t i, k, flen, len, dest, off = 128;
    zd_file_t f;
    int e;
    if (zb_p3_name(s, n, nm, 1) || zb_p3_ready()) return;
    for (i = 0; i <= zd.f.drm; i++)     /* (a name with '?' or '*': the first that fits) */
        if (zd_match(zd.dir + i * 32u, nm)) {
            for (k = 0; k < 11u; k++) nm[k] = zd.dir[i * 32u + 1u + k] & 0x7Fu;
            break;
        }
    if ((e = zd_open(nm, &f)) != 0) { zb_report(ZB_RDOS(e)); return; }
    memset(zb.hdr, 0, sizeof zb.hdr);
    if (zd_hdr(&f, h)) {                /* (no header: bytes, the whole file) */
        zb.hdr[0] = 3;
        zb.hdr[11] = (uint8_t)f.len; zb.hdr[12] = (uint8_t)(f.len >> 8);
        off = 0;
    } else {
        zb.hdr[0] = h[15];
        for (i = 0; i < 6u; i++) zb.hdr[11u + i] = h[16u + i];
    }
    if (zb.hdr[0] != zb.ld_kind) { zb_report(ZB_R128('b')); return; }   /* (b Wrong file type) */
    flen = zb.hdr[11] | (uint32_t)zb.hdr[12] << 8;
    len = flen;
    dest = zb_ld_dest(&len);
    if (zb.err) return;
    if (len > flen) len = flen;
    if (zb.ld_how == 1u) {              /* (VERIFY: the same bytes, else R) */
        for (i = 0; i < len; i++) {
            const uint8_t *p = zd_frec(&f, (off + i) / 128u);
            if (!p || p[(off + i) % 128u] != zo_pk(dest + i)) { zb_report(27); return; }
        }
        return;
    }
    if ((e = zd_get(&f, off, len, dest)) != 0) { zb_report(ZB_RDOS(e)); return; }
    zb_ld_done();
}
static uint32_t zb_p3_step(void)        /* a disk write's next sectors (PH_DSAVE): WAIT_LP till they are out */
{
    int r = zd_put_step();
    if (r == 1 && ++zd.w.waits < 1000u)
        return ZXA_WAIT_LP;
    zb.phase = 0;
    zd.w.on = 0;
    if (r) { zb_report(ZB_RDOS(r < 0 ? -r : ZD_UNKNOWN)); return 0; }
    if (zd.w.copied) {                  /* (COPY's line) */
        zo_chan_open(2);
        zo_print_char(13);
        zo_print_str("  1 file copied.");
        zo_print_char(13);
    }
    return 0;
}
static uint32_t zb_p3_save(const uint8_t *s, uint32_t n, uint32_t start, uint32_t len)   /* SAVE to drive A */
{
    uint8_t nm[11], h7[7];
    uint32_t i;
    int e;
    if (zb_p3_name(s, n, nm, 0) || zb_p3_ready()) return 0;
    h7[0] = zb.hdr[0];
    for (i = 0; i < 6u; i++) h7[1u + i] = zb.hdr[11u + i];
    if ((e = zd_put_begin(nm, h7, len, start, 0)) != 0) { zb_report(ZB_RDOS(e)); return 0; }
    zb.phase = PH_DSAVE;
    return zb_p3_step();
}
static void zb_p3_cat(const uint8_t *s, uint32_t n)   /* CAT ["d:"][name]: the files sorted, their KB, the room */
{
    uint8_t pat[11], names[ZD_DIRS][11];
    uint32_t drv = 'A', cnt = 0, i, j, k, kb[ZD_DIRS];
    if (n >= 2u && s[1] == ':') { drv = zb_up(s[0]); s += 2; n -= 2u; }
    else if (zd.def == 'M') drv = 'M';
    if (!n) memset(pat, '?', 11);
    else if (zb_p3_name(s, n, pat, 1)) return;
    if (drv == 'M') {                   /* (the RAM disk: its names as saved) */
        uint32_t o = 0;
        zo_chan_open(2);
        while (o + 17u < ZR_SIZE && zr_pk(o) <= 3u && o + 17u + zr_len(o) < ZR_SIZE) {
            uint32_t d = 0, c;
            for (i = 0; i < 10u && zr_pk(o + 1u + i) != ' '; i++)
                if (zr_pk(o + 1u + i) == '.') d = i;
            for (i = 0; i < 8u; i++) { c = i < (d ? d : 10u) && i < 10u ? zr_pk(o + 1u + i) : ' '; zo_print_char(c >= 'a' && c <= 'z' ? c - 32u : c); }
            zo_print_char('.');
            for (i = 0; i < 3u; i++) { c = d && d + 1u + i < 10u ? zr_pk(o + 2u + d + i) : ' '; zo_print_char(c >= 'a' && c <= 'z' ? c - 32u : c); }
            zb_p3_num((17u + zr_len(o) + 1023u) / 1024u, 4);
            zo_print_char('K');
            zo_print_char(13);
            cnt++;
            o += 17u + zr_len(o);
        }
        if (!cnt) { zo_print_str("No files found"); zo_print_char(13); }
        zo_print_char(13);
        zb_p3_num((ZR_P3 - zr_end()) / 1024u, 3);
        zo_print_str("K free");
        zo_print_char(13);
        zo_print_char(13);
        return;
    }
    if (drv != 'A') { zb_report(ZB_RDOS(ZD_NODRIVE)); return; }
    if (zb_p3_ready()) return;
    for (i = 0; i <= zd.f.drm; i++) {
        const uint8_t *e = zd.dir + i * 32u;
        uint32_t blocks = 0;
        if (!zd_match(e, pat)) continue;
        for (k = 0; k < 16u; k++) if (e[16u + k]) blocks++;
        for (j = 0; j < cnt; j++) {
            for (k = 0; k < 11u && names[j][k] == (e[1u + k] & 0x7Fu); k++) {
            }
            if (k == 11u) break;
        }
        if (j == cnt) {
            for (k = 0; k < 11u; k++) names[cnt][k] = e[1u + k] & 0x7Fu;
            kb[cnt++] = 0;
        }
        kb[j] += blocks;
    }
    for (i = 1; i < cnt; i++)           /* (by name) */
        for (j = i; j > 0 && memcmp(names[j - 1u], names[j], 11) > 0; j--) {
            uint8_t t[11];
            uint32_t tk = kb[j];
            memcpy(t, names[j], 11); memcpy(names[j], names[j - 1u], 11); memcpy(names[j - 1u], t, 11);
            kb[j] = kb[j - 1u]; kb[j - 1u] = tk;
        }
    zo_chan_open(2);
    if (!cnt) { zo_print_str("No files found"); zo_print_char(13); }
    for (i = 0; i < cnt; i++) {
        for (k = 0; k < 8u; k++) zo_print_char(names[i][k]);
        zo_print_char('.');
        for (k = 8; k < 11u; k++) zo_print_char(names[i][k]);
        zb_p3_num(kb[i] * zd.f.bls / 1024u, 4);
        zo_print_char('K');
        zo_print_char(13);
    }
    zo_print_char(13);
    zb_p3_num(zd_free_k(), 3);
    zo_print_str("K free");
    zo_print_char(13);
    zo_print_char(13);                  /* (a line after, as the original's) */
}
static void zb_p3_erase(const uint8_t *s, uint32_t n)
{
    uint8_t nm[11];
    int e;
    if (zb_p3_drive(s, n) == 'M') {
        uint8_t rn[10];
        uint32_t i, o, k = n >= 2u && s[1] == ':' ? 2u : 0u;
        for (i = 0; i < 10u; i++) rn[i] = k + i < n ? s[k + i] : ' ';
        o = zr_find(rn);
        if (o >= ZR_SIZE) { zb_report(ZB_RDOS(ZD_NOFILE)); return; }
        zr_erase(o);
        return;
    }
    if (zb_p3_name(s, n, nm, 1) || zb_p3_ready()) return;
    if ((e = zd_erase(nm)) != 0) zb_report(ZB_RDOS(e));
}
static void zb_p3_move(const uint8_t *s, uint32_t n, const uint8_t *t, uint32_t tn)   /* MOVE "a" TO "b": renamed */
{
    uint8_t a[11], b[11];
    int e;
    if (zb_p3_drive(s, n) != zb_p3_drive(t, tn)) { zb_report(ZB_RDOS(ZD_RENAME)); return; }
    if (zb_p3_drive(s, n) != 'A') { zb_report(ZB_RDOS(ZD_BADPARAM)); return; }
    if (zb_p3_name(s, n, a, 0) || zb_p3_name(t, tn, b, 0) || zb_p3_ready()) return;
    if ((e = zd_rename(a, b)) != 0) zb_report(ZB_RDOS(e));
}
static uint32_t zb_p3_copy(const uint8_t *s, uint32_t n, const uint8_t *t, uint32_t tn)   /* COPY "a" TO "b" */
{
    uint8_t a[11], b[11];
    uint32_t td = zb_p3_drive(t, tn), alone = tn == 2u && t[1] == ':';
    zd_file_t f;
    int e;
    if (zb_p3_drive(s, n) != 'A') { zb_report(ZB_RDOS(ZD_BADPARAM)); return 0; }
    if (zb_p3_name(s, n, a, 0) || zb_p3_ready()) return 0;
    if ((e = zd_open(a, &f)) != 0) { zb_report(ZB_RDOS(e)); return 0; }
    zo_chan_open(2);
    zb_p3_text(s, n, 16);
    if (alone) {                        /* (to a drive: the same name there) */
        zo_print_char(td >= 'a' ? td - 32u : td);
        zo_print_char(':');
        zb_p3_text(n >= 2u && s[1] == ':' ? s + 2 : s, n >= 2u && s[1] == ':' ? n - 2u : n, 0);
    } else
        zb_p3_text(t, tn, 0);
    zo_print_char(13);
    if (td == 'M') {                    /* (onto the RAM disk: its header from +3DOS's, its bytes) */
        uint8_t h[128], rn[10];
        uint32_t i, o, len, k = n >= 2u && s[1] == ':' ? 2u : 0u, from = 128;
        if (zd_hdr(&f, h)) { memset(h, 0, sizeof h); h[15] = 3; h[16] = (uint8_t)f.len; h[17] = (uint8_t)(f.len >> 8); from = 0; }
        if (alone) for (i = 0; i < 10u; i++) rn[i] = k + i < n ? s[k + i] : ' ';
        else for (i = 0; i < 10u; i++) rn[i] = 2u + i < tn ? t[2u + i] : ' ';
        len = h[16] | (uint32_t)h[17] << 8;
        o = zr_find(rn);
        if (o < ZR_SIZE) zr_erase(o);
        o = zr_end();
        if (o + 17u + len + 1u > ZR_P3) { zb_report(ZB_RDOS(ZD_FULL)); return 0; }
        zr_po(o, h[15]);
        for (i = 0; i < 10u; i++) zr_po(o + 1u + i, rn[i]);
        for (i = 0; i < 6u; i++) zr_po(o + 11u + i, h[16u + i]);
        for (i = 0; i < len; i++) { const uint8_t *p = zd_frec(&f, (from + i) / 128u); zr_po(o + 17u + i, p ? p[(from + i) % 128u] : 0u); }
        zr_po(o + 17u + len, 0xFF);
        zo_print_char(13);
        zo_print_str("  1 file copied.");
        zo_print_char(13);
        return 0;
    }
    if (td != 'A' || alone) { zb_report(ZB_RDOS(ZD_BADPARAM)); return 0; }
    if (zb_p3_name(t, tn, b, 0)) return 0;
    if (!memcmp(a, b, 11)) { zb_report(ZB_RDOS(ZD_EXISTS)); return 0; }
    if ((e = zd_put_begin(b, 0, 0, 0, &f)) != 0) { zb_report(ZB_RDOS(e)); return 0; }
    zd.w.copied = 1;
    zb.phase = PH_DSAVE;
    return zb_p3_step();
}
static void zb_p3_format(const uint8_t *s, uint32_t n)   /* FORMAT "a:": the +3's spec and an empty directory */
{
    static const uint8_t SPEC[10] = {0, 0, 40, 9, 2, 1, 3, 2, 0x2A, 0x52};
    uint32_t i;
    const uint8_t *p;
    if (zb_p3_drive(s, n) != 'A' || !(n == 2u && s[1] == ':')) { zb_report(ZB_RDOS(ZD_BADPARAM)); return; }
    if (!zx_fdc.present || !(p = zd_sector(0, 1))) { zb_report(ZB_RDOS(ZD_NOTREADY)); return; }
    if (zxf_nram + 6u > ZXF_CHG) { zb_report(ZB_RDOS(ZD_INUSE)); return; }
    memset(zd.sec, 0, 512);
    memcpy(zd.sec, SPEC, 10);
    if (zxf_store(0, 1, 2, zd.sec)) { zb_report(ZB_RDOS(ZD_UNKNOWN)); return; }
    if (zb_p3_ready()) return;
    memset(zd.dir, 0xE5, sizeof zd.dir);
    for (i = 0; i <= zd.f.drm; i++) zd.dir[i * 32u] = 0xE5u;
    if (zd_dir_store()) zb_report(ZB_RDOS(ZD_UNKNOWN));
}

#define ZB_BEEP_CALC 60763u              /* BEEP's calculation before BEEPER (measured: 60,485-60,927 T-states, by the numbers) */
/* BEEP's numbers (d seconds, p semitones from middle C) to BEEPER's: HL = 437500 / f - 30.125, DE = f * d rounded, - 1; 1 for report
 * B (out of range), 2 for nothing to play (DE 0) */
static int zb_beep_hd(zxn dur, zxn pit, uint32_t *hlp, uint32_t *dep)
{
    static const uint32_t SEMI[13] = {65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193, 104032, 110218,
                                      116772, 123715, 131072};   /* (2^(k/12) in Q16) */
    zxn k1000, k256;
    int32_t dms, pq, oct;
    uint32_t s, fr, ratio, fq8, hl, de;
    zxn_from_int(1000, &k1000); zxn_from_int(256, &k256);
    zxn_mul(&dur, &dur, &k1000); zxn_mul(&pit, &pit, &k256);
    if (zxn_to_int(&dur, &dms) || dms < 0 || dms > 10000 || zxn_to_int(&pit, &pq) || pq < -60 * 256 || pq > 69 * 256)
        return 1;
    oct = (pq + 60 * 256) / 3072 - 5;   /* (octaves from middle C, the rest within one) */
    s = (uint32_t)(pq - oct * 3072);
    fr = s & 255u; s >>= 8;
    ratio = SEMI[s] + (((SEMI[s + 1u] - SEMI[s]) * fr) >> 8);
    fq8 = (uint32_t)(((uint64_t)66976u * ratio) >> 16);   /* (261.63 Hz, middle C, in Q8) */
    fq8 = oct >= 0 ? fq8 << oct : fq8 >> -oct;
    if (!fq8) fq8 = 1;
    hl = 112000000u / fq8;              /* (437500 * 256 / f in Q8) */
    hl = hl > 30u ? hl - 30u : 0u;
    de = (uint32_t)((((uint64_t)fq8 * (uint32_t)dms) / 1000u + 128u) >> 8);
    if (hl > 65535u || de > 65535u) return 1;   /* (f * d rounded past 65535: report B, as FIND-INT2) */
    if (!de) { *hlp = hl; *dep = 0; return 2; }   /* (no cycle: the calculation's time all the same, DE 0) */
    de--;                               /* (BEEPER plays DE + 1 cycles: f * d rounded, as measured) */
    *hlp = hl; *dep = de;
    return 0;
}
static uint32_t zb_statement(z80_t *z)   /* the statement at CH_ADD: 0 done, else a pc (the Z80 goes elsewhere first) */
{
    uint32_t c = zb_peek_ch();
    int32_t a, b;
    zb_val v;
    zxn n;
    while (c < 0x21u && c != 0x0Du) {   /* (any other character below 0x21 before the keyword passed over, one at a time, as
                                         * the original does: measured with a hidden number's 0x0E and its bytes) */
        zb_next();
        c = zb_peek_ch();
    }
    zb_next();
    switch (c) {                        /* (their own time beyond a statement's: the original's, about) */
    case 0xF3: ZB_COST(7000); break;    /* NEXT */
    case 0xEB: ZB_COST(8000); break;    /* FOR */
    case 0xED: case 0xFE: ZB_COST(1000); break;   /* GO SUB, RETURN */
    case 0xEC: ZB_COST(2000); break;    /* GO TO */
    case 0xF1: case 0xF5: ZB_COST(1500); break;   /* LET, PRINT */
    case 0xFA: ZB_COST(1000); break;    /* IF */
    case 0xF6: ZB_COST(6000); break;    /* PLOT */
    case 0xFB: ZB_COST(60000); break;   /* CLS */
    case 0xF4: case 0xE7: ZB_COST(2000); break;   /* POKE, BORDER */
    default: break;
    }
    switch (c) {
    case 0xEA:                          /* REM: the rest of the line, as it is */
        while (zb_ch() != 0x0Du) zb_next();
        return 0;
    case 0x0D: case ':':                /* (an empty statement) */
        zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) - 1u);
        return 0;
    case 0xF5: return zb_print(2) ? 0 : 0;   /* PRINT */
    case 0xE0: return zb_print(3) ? 0 : 0;   /* LPRINT: the printer's channel (none: nothing, unless a program's own) */
    case 0xFB: zo_cls(); return 0;      /* CLS */
    case 0xF6: {                        /* PLOT [colours;] x,y */
        zxn px, py;
        if (zb_temp_colours() || zb_num_expr(&px) || !zb_eat(',') || zb_num_expr(&py) || zb_int_of(&px, &a, 0, 255) ||
            zb_int_of(&py, &b, 0, 175)) return 0;
        zb_plot((uint32_t)a, (uint32_t)b);
        return 0;
    }
    case 0xFC: {                        /* DRAW [colours;] dx,dy[,a] */
        int32_t dx, dy;
        zxn nx, ny, ang;
        int arc;
        if (zb_temp_colours() || zb_num_expr(&nx) || !zb_eat(',') || zb_num_expr(&ny)) return 0;
        arc = zb_eat(',');
        if ((arc && zb_num_expr(&ang)) || zb_int_of(&nx, &dx, -255, 255) || zb_int_of(&ny, &dy, -175, 175)) return 0;
        if (arc) {                      /* (an arc: its angle) */
            zb_draw_arc(dx, dy, &ang);
            return 0;
        }
        zb_draw_to(zo_pk(SV_COORDS) + dx, zo_pk(SV_COORDS + 1u) + dy);
        return 0;
    }
    case 0xD8: {                        /* CIRCLE [colours;] x,y,r: its points by the midpoint way */
        int32_t cx, cy, r, x, y, d;
        zxn nx, ny, nr;
        if (zb_temp_colours() || zb_num_expr(&nx) || !zb_eat(',') || zb_num_expr(&ny) || !zb_eat(',') || zb_num_expr(&nr) ||
            zb_int_of(&nx, &cx, 0, 255) || zb_int_of(&ny, &cy, 0, 175) || zb_int_of(&nr, &r, 0, 255)) return 0;
        if (cx - r < 0 || cx + r > 255 || cy - r < 0 || cy + r > 175) { zb_report(11); return 0; }
        x = r; y = 0; d = 1 - r;
        while (x >= y) {
            zb_plot((uint32_t)(cx + x), (uint32_t)(cy + y)); zb_plot((uint32_t)(cx + y), (uint32_t)(cy + x));
            zb_plot((uint32_t)(cx - y), (uint32_t)(cy + x)); zb_plot((uint32_t)(cx - x), (uint32_t)(cy + y));
            zb_plot((uint32_t)(cx - x), (uint32_t)(cy - y)); zb_plot((uint32_t)(cx - y), (uint32_t)(cy - x));
            zb_plot((uint32_t)(cx + y), (uint32_t)(cy - x)); zb_plot((uint32_t)(cx + x), (uint32_t)(cy - y));
            y++;
            ZB_COST(4800);
            if (d < 0) d += 2 * y + 1; else { x--; d += 2 * (y - x) + 1; }
        }
        zo_po(SV_COORDS, (uint32_t)(cx + r)); zo_po(SV_COORDS + 1u, (uint32_t)cy);
        return 0;
    }
    case 0xF0:                          /* LIST [n] */
        a = 0;
        if (!zb_stmt_end() && zb_int_expr(&a, 0, 9999)) return 0;
        if (c == 0xF0u) {               /* (48 BASIC's lists from the print position, as the original's (measured); 128
                                         * BASIC's on a cleared screen) */
            if (zb_128()) zo_cls();
            zo_po2(SV_E_PPC, (uint32_t)a);
            zb_list((uint32_t)a);
        }
        return 0;
    case 0xE7:                          /* BORDER */
        if (zb_int_expr(&a, 0, 7)) return 0;
        z->t = zx_out_xip(z->t, 0xFEu, (uint8_t)a);
        zo_po(SV_BORDCR, (uint32_t)a << 3 | (a < 4 ? 7u : 0u));
        return 0;
    case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: zb_colour(c); return 0;
    case 0xF4:                          /* POKE a,v */
        if (zb_int_expr(&a, 0, 65535) || !zb_eat(',') || zb_int_expr(&b, -255, 255)) return 0;
        zo_po((uint32_t)a, (uint32_t)b & 0xFFu);
        return 0;
    case 0xDF:                          /* OUT p,v */
        if (zb_int_expr(&a, 0, 65535) || !zb_eat(',') || zb_int_expr(&b, 0, 255)) return 0;
        z->t = zx_out_xip(z->t, (uint32_t)a, (uint8_t)b);
        return 0;
    case 0xF9:                          /* RANDOMIZE [n]: SEED (0: the frames) */
        a = 0;
        if (!zb_stmt_end() && zb_int_expr(&a, 0, 65535)) return 0;
        zo_po2(SV_SEED, a ? (uint32_t)a : zo_pk2(SV_FRAMES));
        return 0;
    case 0xFD:                          /* CLEAR [n] */
        a = 0;
        if (!zb_stmt_end() && zb_int_expr(&a, 0, 65535)) return 0;
        if (a && ((uint32_t)a < zo_pk2(SV_STKEND) + 100u || (uint32_t)a > zo_pk2(SV_P_RAMT))) { zb_report(22); return 0; }
        zb_clear(z, (uint32_t)a);   /* (and RESTORE, CLS, the PLOT position at the bottom left) */
        zo_cls();
        zo_po2(SV_COORDS, 0);
        return 0;
    case 0xEC: case 0xED:               /* GO TO, GO SUB */
        if (zb_int_expr(&a, 0, 65535)) return 0;
        if (c == 0xEDu) {               /* GO SUB: on the machine stack as the original keeps it (measured): PPC and SUBPPC
                                         * + 1 under ERR_SP's word, the word and the stack below it 3 bytes down, ERR_SP at
                                         * it; room as TEST-ROOM's for 20 bytes at the original's SP then, else report 4 */
            uint32_t e = zo_pk2(SV_ERR_SP), sp = z->sp.w, i;
            if (sp > e || zo_pk2(SV_STKEND) + 100u >= e - 7u) { zb_report(4); return 0; }
            for (i = sp; i <= e + 1u; i++) zo_po(i - 3u, zo_pk(i));
            zo_po2(e - 1u, zo_pk2(SV_PPC));
            zo_po(e + 1u, (zo_pk(SV_SUBPPC) + 1u) & 0xFFu);
            zo_po2(SV_ERR_SP, e - 3u);
            z->sp.w = (uint16_t)(sp - 3u);
        }
        zb_goto((uint32_t)a, 0);        /* (NSPPC 0, the line's first: measured) */
        return 0;
    case 0xFE:                          /* RETURN */
    {                                   /* (the entry above ERR_SP's word; the stack's end marker, 3E, there: report 7;
                                         * the word and the stack below it 3 bytes up) */
        uint32_t e = zo_pk2(SV_ERR_SP), sp = z->sp.w, i, line, st;
        if (sp > e || zo_pk(e + 3u) == 0x3Eu) { zb_report(7); return 0; }
        line = zo_pk2(e + 2u);
        st = zo_pk(e + 4u);
        for (i = e + 2u; i-- > sp; ) zo_po(i + 3u, zo_pk(i));
        zo_po2(SV_ERR_SP, e + 3u);
        z->sp.w = (uint16_t)(sp + 3u);
        zb_goto(line, st);
        return 0;
    }
    case 0xE2: zb_report(9); return 0;  /* STOP */
    case 0xF7:                          /* RUN [n] */
        a = 0;
        if (!zb_stmt_end() && zb_int_expr(&a, 0, 65535)) return 0;
        zb_clear(z, 0);
        zo_cls();
        zb_goto((uint32_t)a, 0);
        return 0;
    case 0xE6:                          /* NEW: the system started again, RAMTOP, UDG, P_RAMT kept (START by a RET: a pc
                                         * of 0 would read as "done") */
        zxos.pending = 1;
        zo_push(z, ZXA_START);
        return ZXA_INT_RET;
    case 0xF1: {                        /* LET place = expr */
        zb_lv lv;
        if (zb_lvalue(&lv)) return 0;
        if (!zb_eat('=') || zb_expr(&v, 0)) { if (!zb.err) zb_report(12); return 0; }
        zb_assign(&lv, &v);
        return 0;
    }
    case 0xE9: {                        /* DIM a(n, ...), DIM a$(n, ...) */
        uint32_t letter, str = 0, n = 0;
        int32_t d[10];
        zb_skip_sp();
        letter = zb_ch();
        if (!zb_isalpha(letter)) { zb_report(12); return 0; }
        zb_next();
        if (zb_ch() == '$') { zb_next(); str = 1; }
        if (!zb_eat('(')) { zb_report(12); return 0; }
        do {
            if (zb_int_expr(&d[n < 10u ? n : 9u], 0, 65535)) return 0;
            n++;
        } while (zb_eat(','));
        if (!zb_eat(')') || n > 10u) { zb_report(12); return 0; }
        zb_dim(letter, (int)str, d, n);
        return 0;
    }
    case 0xFA:                          /* IF cond THEN ...: false, the rest of the line skipped */
        if (zb_num_expr(&n)) return 0;
        if (!zb_eat(0xCBu)) { zb_report(12); return 0; }
        {
            zxn_u u;
            zxn_unpack(&n, &u);
            if (!u.m) { for (;;) { zb_skip_rest(); if (zb_ch() == 0x0Du) break; zb_next(); } }
            else zb.then = 1;
        }
        return 0;
    case 0xEB: {                        /* FOR v = a TO b [STEP s] */
        uint8_t nm;
        zxn lim, stp, val;
        uint32_t hdr, p, i;
        zb_skip_sp();
        nm = (uint8_t)zb_ch();
        if (!zb_isalpha(nm)) { zb_report(12); return 0; }
        zb_next();
        if (!zb_eat('=') || zb_num_expr(&val) || !zb_eat(0xCCu) || zb_num_expr(&lim)) { if (!zb.err) zb_report(12); return 0; }
        zxn_from_int(1, &stp);
        if (zb_eat(0xCDu) && zb_num_expr(&stp)) return 0;
        p = zb_var_find(&nm, 1, 0, &hdr);
        if (p) zb_reclaim(hdr, (zo_pk(hdr) & 0xE0u) == 0xE0u ? 19u : 6u);
        p = zo_pk2(SV_E_LINE) - 1u;
        if (zb_room_var(19)) return 0;
        zo_po(p, 0xE0u | (zb_up(nm) - 'A' + 1u));
        for (i = 0; i < 5u; i++) { zo_po(p + 1u + i, val.b[i]); zo_po(p + 6u + i, lim.b[i]); zo_po(p + 11u + i, stp.b[i]); }
        zo_po2(p + 16u, zo_pk2(SV_PPC));
        zo_po(p + 18u, (zo_pk(SV_SUBPPC) + 1u) & 0xFFu);
        {                               /* (already past its limit: its body passed over, to its NEXT) */
            zxn_u su;
            int k;
            zxn_unpack(&stp, &su);
            k = zxn_cmp(&val, &lim);
            if (su.s ? k < 0 : k > 0) zb.skip_for = zb_up(nm);
        }
        return 0;
    }
    case 0xF3: {                        /* NEXT v: the step added; past the limit, on; else back after the FOR */
        uint8_t nm;
        uint32_t hdr, p, i;
        zxn val, lim, stp;
        zxn_u su;
        int k;
        zb_skip_sp();
        nm = (uint8_t)zb_ch();
        zb_next();
        p = zb_var_find(&nm, 1, 0, &hdr);
        if (!p || (zo_pk(hdr) & 0xE0u) != 0xE0u) { zb_report(1); return 0; }
        for (i = 0; i < 5u; i++) { val.b[i] = zo_pk(p + i); lim.b[i] = zo_pk(p + 5u + i); stp.b[i] = zo_pk(p + 10u + i); }
        zxn_add(&val, &val, &stp);
        for (i = 0; i < 5u; i++) zo_po(p + i, val.b[i]);
        zxn_unpack(&stp, &su);
        k = zxn_cmp(&val, &lim);
        if (su.s ? k >= 0 : k <= 0)
            zb_goto(zo_pk2(p + 15u), zo_pk(p + 17u));
        return 0;
    }
    case 0xF2:                          /* PAUSE n (0: till a key) */
        if (zb_int_expr(&a, 0, 65535)) return 0;
        zb.wait = a ? (uint32_t)a : 0xFFFFFFFFu;
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        zb.phase = PH_PAUSE;
        return ZXA_WAIT_LP;
    case 0xD7: {                        /* BEEP d,p: BEEPER (0x03B5) with HL = 437500 / f - 30.125, DE = f * d */
        zxn dur, pit;
        uint32_t hl = 0, de = 0;
        int r;
        if (zb_num_expr(&dur) || !zb_eat(',') || zb_num_expr(&pit)) return 0;
        r = zb_beep_hd(dur, pit, &hl, &de);
        if (r == 1) { zb_report(11); return 0; }
        if (r) { zo_cost(z, ZB_BEEP_CALC, 0); return 0; }
        z->hl.w = (uint16_t)hl;
        z->de.w = (uint16_t)de;
        zo_push(z, ZXA_RUN_LP);
        zb.phase = PH_BEEP;
        zo_cost(z, ZB_BEEP_CALC, 0);    /* (the original's calculation before the sound: a tune's notes as far apart) */
        return ZXA_BEEPER;
    }
    case 0xEF: case 0xD6: case 0xD5: {  /* LOAD / VERIFY / MERGE [!] "name" [CODE [a[,b]] | SCREEN$ | DATA a()] */
        uint32_t i, disk = zb_eat('!');
        if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
        zb.ld_name = v.n != 0;
        for (i = 0; i < 10u; i++) zb.ld_want[i] = i < v.n ? zb.sp[v.a + i] : ' ';
        zb.ld_kind = 0; zb.ld_start = 0; zb.ld_len = 0; zb.ld_arr = 0;
        zb.ld_how = c == 0xD6u ? 1u : c == 0xD5u ? 2u : 0u;   /* (0 LOAD, 1 VERIFY, 2 MERGE) */
        if (zb_eat(0xAFu)) {            /* CODE */
            zb.ld_kind = 3;
            if (!zb_stmt_end()) {
                if (zb_int_expr(&a, 0, 65535)) return 0;
                zb.ld_start = (uint32_t)a;
                if (zb_eat(',')) { if (zb_int_expr(&b, 0, 65535)) return 0; zb.ld_len = (uint32_t)b; }
            }
        } else if (zb_eat(0xAAu)) {     /* SCREEN$: CODE 16384,6912 */
            zb.ld_kind = 3; zb.ld_start = 16384; zb.ld_len = 6912;
        } else if (zb_eat(0xE4u)) {     /* DATA a() / a$(): an array, its name as given here */
            uint32_t l = zb_peek_ch();
            if (!zb_isalpha(l)) { zb_report(12); return 0; }
            zb_next();
            zb.ld_kind = 1;
            if (zb_eat('$')) zb.ld_kind = 2;
            if (!zb_eat('(') || !zb_eat(')')) { zb_report(12); return 0; }
            zb.ld_arr = zb_up(l);
        }
        if (zb.ld_how == 2u && zb.ld_kind) { zb_report(12); return 0; }
        if (zb_p3()) {                  /* (the +2A / +3: the drive by the name; "!" not its) */
            const uint8_t *s = zb.sp + v.a;
            uint32_t drv = zb_p3_drive(s, v.n);
            if (disk) { zb_report(12); return 0; }
            if (v.n == 2u && s[1] == ':') {   /* (a drive alone: LOAD's and SAVE's default from now) */
                if ((drv != 'A' && drv != 'M' && drv != 'T') || (drv == 'A' && !zx_fdc.present)) {
                    zb_report(ZB_RDOS(ZD_NODRIVE));
                    return 0;
                }
                zd.def = (uint8_t)drv;
                return 0;
            }
            if (v.n >= 2u && s[1] == ':')   /* (the name after its drive) */
                for (i = 0; i < 10u; i++) zb.ld_want[i] = i + 2u < v.n ? s[i + 2u] : ' ';
            if (drv == 'A') { zb_p3_load(s, v.n); return 0; }
            if (drv == 'M') disk = 1;
            else if (drv != 'T') { zb_report(ZB_RDOS(ZD_NODRIVE)); return 0; }
        }
        if (disk) {                     /* (the RAM disk: at once) */
            uint32_t o;
            if (!zb_128() || zb.ld_how) { zb_report(12); return 0; }
            o = zr_find(zb.ld_want);
            if (o >= ZR_SIZE) { zb_report(zb_p3() ? ZB_RDOS(ZD_NOFILE) : ZB_R128('h')); return 0; }   /* (h File does
                                         * not exist, as the 128's) */
            for (i = 0; i < 17u; i++) zb.hdr[i] = zr_pk(o + i);
            if (zb.hdr[0] != zb.ld_kind) { zb_report(ZB_R128('b')); return 0; }   /* (b Wrong file type) */
            {
                uint32_t flen = zb.hdr[11] | (uint32_t)zb.hdr[12] << 8, len = flen, dest = zb_ld_dest(&len);
                if (zb.err) return 0;
                if (len > flen) len = flen;     /* (CODE a,n longer than the file: the file's bytes only) */
                for (i = 0; i < len; i++) zo_po(dest + i, zr_pk(o + 17u + i));
                zb_ld_done();
            }
            return 0;
        }
        zb.phase = PH_LD_HDR;
        return zb_load_step(z);
    }
    case 0xF8: {                        /* SAVE [!] "name" [LINE n | CODE a,b | SCREEN$ | DATA a()]: the header, the block */
        uint32_t i, len, p1, p2, start, disk = zb_eat('!');
        if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
        if (!v.n || v.n > (zb_p3() ? 14u : 10u)) { zb_report(15); return 0; }   /* (F: Invalid file name) */
        memset(zb.hdr, 0, sizeof zb.hdr);
        for (i = 0; i < 10u; i++) zb.hdr[1u + i] = i < v.n ? zb.sp[v.a + i] : ' ';
        if (zb_eat(0xAFu)) {            /* CODE start,length */
            if (zb_int_expr(&a, 0, 65535) || !zb_eat(',') || zb_int_expr(&b, 1, 65535)) { if (!zb.err) zb_report(12); return 0; }
            zb.hdr[0] = 3; start = (uint32_t)a; len = (uint32_t)b; p1 = start; p2 = 32768;
        } else if (zb_eat(0xAAu)) {
            zb.hdr[0] = 3; start = 16384; len = 6912; p1 = 16384; p2 = 32768;
        } else if (zb_eat(0xE4u)) {     /* DATA a() / a$(): the array after its name and length */
            uint32_t l = zb_peek_ch(), str = 0, h;
            if (!zb_isalpha(l)) { zb_report(12); return 0; }
            zb_next();
            if (zb_eat('$')) str = 1;
            if (!zb_eat('(') || !zb_eat(')')) { zb_report(12); return 0; }
            h = zb_arr_find(l, (int)str);
            if (!h && str && disk) {    /* (SAVE ! DATA a$() with a$ a string, not an array: the string saved, its name
                                         * byte (a string's) in the header, as the 128's RAM disk does) */
                uint8_t nm = (uint8_t)l;
                if (!zb_var_find(&nm, 1, 1, &h))
                    h = 0;
            }
            if (!h) { zb_report(2); return 0; }
            zb.hdr[0] = (uint8_t)(str ? 2 : 1);
            start = h + 3u; len = zo_pk2(h + 1u); p1 = (uint32_t)zo_pk(h) << 8; p2 = 32768;
        } else {                        /* (the program and its variables) */
            p1 = 32768;
            if (zb_eat(0xCAu)) { if (zb_int_expr(&a, 0, 9999)) return 0; p1 = (uint32_t)a; }
            start = zo_pk2(SV_PROG);
            len = zo_pk2(SV_E_LINE) - 1u - start;
            p2 = zo_pk2(SV_VARS) - start;
            zb.hdr[0] = 0;
        }
        zb.hdr[11] = (uint8_t)len; zb.hdr[12] = (uint8_t)(len >> 8);
        zb.hdr[13] = (uint8_t)p1; zb.hdr[14] = (uint8_t)(p1 >> 8);
        zb.hdr[15] = (uint8_t)p2; zb.hdr[16] = (uint8_t)(p2 >> 8);
        if (zb_p3()) {                  /* (the +2A / +3: the drive by the name) */
            const uint8_t *s = zb.sp + v.a;
            uint32_t drv = zb_p3_drive(s, v.n);
            if (disk) { zb_report(12); return 0; }
            if (v.n == 2u && s[1] == ':') {
                if ((drv != 'A' && drv != 'M' && drv != 'T') || (drv == 'A' && !zx_fdc.present)) {
                    zb_report(ZB_RDOS(ZD_NODRIVE));
                    return 0;
                }
                zd.def = (uint8_t)drv;
                return 0;
            }
            if (drv == 'A') return zb_p3_save(s, v.n, start, len);
            if (v.n >= 2u && s[1] == ':') {
                if (v.n > 12u) { zb_report(15); return 0; }
                for (i = 0; i < 10u; i++) zb.hdr[1u + i] = i + 2u < v.n ? s[i + 2u] : ' ';
            } else if (v.n > 10u) { zb_report(15); return 0; }
            if (drv == 'M') disk = 1;
            else if (drv != 'T') { zb_report(ZB_RDOS(ZD_NODRIVE)); return 0; }
        }
        if (disk) {                     /* (the RAM disk: the same name's file there: e File already exists, as the
                                         * 128's; the +3's M: replaces it) */
            uint32_t o, e;
            if (!zb_128()) { zb_report(12); return 0; }
            o = zr_find(zb.hdr + 1);
            if (o < ZR_SIZE && !zb_p3()) { zb_report(ZB_R128('e')); return 0; }
            if (o < ZR_SIZE) zr_erase(o);
            e = zr_end();
            if (e + 17u + len + 1u > (zb_p3() ? ZR_P3 : ZR_SIZE)) { zb_report(zb_p3() ? ZB_RDOS(ZD_FULL) : 4u); return 0; }
            for (i = 0; i < 17u; i++) zr_po(e + i, zb.hdr[i]);
            for (i = 0; i < len; i++) zr_po(e + 17u + i, zo_pk(start + i));
            zr_po(e + 17u + len, 0xFF);
            return 0;
        }
        zb.ld_start = start; zb.ld_len = len;
        zo_chan_open(0);
        zo_cls_lower_rows(1);
        zo_print_str("Start tape, then press any key.");
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        zb.phase = PH_SAVE_KEY;
        return ZXA_WAIT_LP;
    }
    case 0xCF: case 0xD2:               /* CAT !, ERASE !"name": the RAM disk's (the Microdrives' without !: O); the +3's
                                         * CAT ["d:name"], ERASE "d:name" */
        if (zb_p3()) {
            if (c == 0xCFu && zb_stmt_end()) { zb_p3_cat(0, 0); return 0; }
            if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
            if (c == 0xCFu) zb_p3_cat(zb.sp + v.a, v.n);
            else zb_p3_erase(zb.sp + v.a, v.n);
            return 0;
        }
        if (!zb_eat('!') || !zb_128()) { zb_report(24); return 0; }
        if (c == 0xCFu) {
            uint32_t o = 0, i;
            zo_chan_open(2);
            while (o + 17u < ZR_SIZE && zr_pk(o) <= 3u && o + 17u + zr_len(o) < ZR_SIZE) {
                for (i = 0; i < 10u; i++) zo_print_char(zr_pk(o + 1u + i));
                zo_print_char(13);
                o += 17u + zr_len(o);
            }
            {
                char nb[12];
                zxn fr;
                uint32_t m;
                zxn_from_int((int32_t)((ZR_SIZE - zr_end()) / 1024u), &fr);
                m = zxn_fmt(&fr, nb);
                for (i = 0; i < m; i++) zo_print_char((uint8_t)nb[i]);
                zo_print_str("K free");
                zo_print_char(13);
            }
        } else {
            uint8_t nm[10];
            uint32_t i, o;
            if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
            for (i = 0; i < 10u; i++) nm[i] = i < v.n ? zb.sp[v.a + i] : ' ';
            o = zr_find(nm);
            if (o >= ZR_SIZE) { zb_report(ZB_R128('h')); return 0; }   /* (h File does not exist) */
            zr_erase(o);
        }
        return 0;
    case 0xE8:                          /* CONTINUE: where the last report left */
        zb_goto(zo_pk2(SV_OLDPPC), zo_pk(SV_OSPPC));
        return 0;
    case 0xD3: case 0xD4: {             /* OPEN #s,"K" / "S" / "P"; CLOSE #s */
        int32_t s;
        zb_eat('#');
        if (zb_int_expr(&s, 0, 15)) return 0;
        if (c == 0xD3u) {
            uint32_t off;
            if (!zb_eat(',') || zb_expr(&v, 0) || !v.str || v.n != 1u) { if (!zb.err) zb_report(12); return 0; }
            off = zb_up(zb.sp[v.a]) == 'K' ? 1u : zb_up(zb.sp[v.a]) == 'S' ? 6u : zb_up(zb.sp[v.a]) == 'P' ? 16u : 0u;
            if (!off) { zb_report(15); return 0; }   /* (F: Invalid file name: no such channel) */
            zo_po2(SV_STRMS + ((uint32_t)s + 3u) * 2u, off);
        } else
            zo_po2(SV_STRMS + ((uint32_t)s + 3u) * 2u, s == 0 || s == 1 ? 1u : s == 2 ? 6u : s == 3 ? 16u : 0u);
        return 0;
    }
    case 0xFF: case 0xE1:               /* COPY, LLIST: the ZX Printer (zxos.h's zo_lp); the +3's COPY "a" TO "b" */
        if (c == 0xFFu && zb_p3() && !zb_stmt_end()) {
            zb_val w;
            if (zb_expr(&v, 0) || !v.str || !zb_eat(0xCCu) || zb_expr(&w, 0) || !w.str) { if (!zb.err) zb_report(12); return 0; }
            return zb_p3_copy(zb.sp + v.a, v.n, zb.sp + w.a, w.n);
        }
        if (c == 0xE1u) {               /* LLIST [n]: the program to stream 3, E_PPC n as LIST's ('>' at it) */
            a = 0;
            if (!zb_stmt_end() && zb_int_expr(&a, 0, 9999)) return 0;
            zo_po2(SV_E_PPC, (uint32_t)a);
            zb_list_to(3, (uint32_t)a);
            return 0;
        }
        zb_skip_rest();
        if (zo_lp_128())                /* (COPY: 128 BASIC's printer not there, waiting; else the screen's 176 rows) */
            zo_sq_halt(ZQ_RS232);
        else if (zxp.on)
            zo_lp.copy = 1;
        return 0;
    case 0xD0: case 0xD1:               /* FORMAT MOVE: the Microdrives' (none); the +3's FORMAT "a:", MOVE "a" TO "b" */
        if (zb_p3()) {
            zb_val w;
            if (zb_expr(&v, 0) || !v.str) { if (!zb.err) zb_report(12); return 0; }
            if (c == 0xD0u) { zb_p3_format(zb.sp + v.a, v.n); return 0; }
            if (!zb_eat(0xCCu) || zb_expr(&w, 0) || !w.str) { if (!zb.err) zb_report(12); return 0; }
            zb_p3_move(zb.sp + v.a, v.n, zb.sp + w.a, w.n);
            return 0;
        }
        zb_report(24);                  /* (O: Invalid stream) */
        return 0;
    case 0xE3: {                        /* READ place, ...: the next DATA item (DATADD's) evaluated */
        for (;;) {
            zb_lv lv;
            uint32_t back, p;
            if (zb_lvalue(&lv)) return 0;
            back = zo_pk2(SV_CH_ADD);
            p = zo_pk2(SV_DATADD);
            if (zo_pk(p) == ',' && p >= zo_pk2(SV_PROG))
                zo_po2(SV_CH_ADD, p + 1u);
            else {                      /* (the next DATA statement: from DATADD on, a statement at a time) */
                uint32_t found = 0, vars = zo_pk2(SV_VARS), prog = zo_pk2(SV_PROG), s;
                for (;;) {
                    if (p < prog) s = prog + 4u;
                    else if (zo_pk(p) == 0x0Du) { if (p + 1u >= vars) break; s = p + 5u; }
                    else s = p + 1u;
                    zo_po2(SV_CH_ADD, s);
                    if (zb_peek_ch() == 0xE4u) { zb_next(); found = 1; break; }
                    zb_skip_rest();
                    p = zo_pk2(SV_CH_ADD);
                    if (p >= vars) break;
                }
                if (!found) { zo_po2(SV_CH_ADD, back); zb_report(14); return 0; }   /* (E: Out of DATA) */
            }
            if (zb_expr(&v, 0)) return 0;
            zo_po2(SV_DATADD, zo_pk2(SV_CH_ADD));   /* (the item's end: its comma, ':' or ENTER) */
            zo_po2(SV_CH_ADD, back);
            if (zb_assign(&lv, &v)) return 0;
            if (!zb_eat(',')) return 0;
        }
    }
    case 0xE5:                          /* RESTORE [n]: DATA read from line n on */
        a = 0;
        if (!zb_stmt_end() && zb_int_expr(&a, 0, 65535)) return 0;
        {
            uint32_t found, p = zb_line_at((uint32_t)a, &found);
            zo_po2(SV_DATADD, p - 1u);
        }
        return 0;
    case 0xEE:                          /* INPUT */
        return zi_start();
    case 0xA4:                          /* PLAY (128 BASIC's) */
        if (!zb_128()) { zb_report(12); return 0; }
        return zp_start(z);
    case 0xA3:                          /* SPECTRUM (128 BASIC's): to 48 BASIC, the paging locked */
        if (!zb_128()) { zb_report(12); return 0; }
        z->t = zx_out_xip(z->t, 0x7FFDu, 0x30);
        return 0;
    case 0xCE:                          /* DEF FN: passed over when run (FN finds it) */
        zb_skip_rest();
        return 0;
    case 0xE4:                          /* DATA: passed over when run */
        zb_skip_rest();
        return 0;
    default:
        zb_report(12);                  /* (C: the rest is stage 2) */
        return 0;
    }
}
