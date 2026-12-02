/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* tests/zx/map_host.c: the input maps (zxmap.h): BASE read without an error; its pages give, key by key and in chords,
 * what the firmware's tables gave before the maps (GAME, JOYSTICK, the four rows); PRESETS turns them; SAVE's tap and
 * hold, HOME's long hold; and each kind of line on maps of the test's own: PARENT and NONE, TOGGLE, REPEAT, KNOB
 * (PULSE, LEVER, MOTION), COMBO, DUAL, DOUBLE, ONESHOT, LAYER; the errors. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define ZX_NO_BENCH
#define ZX_LIVE
#define ZX_PAGES 12
#include "zx/zx48.h"
#include "zx/zxkeys.h"
#include "zx/zxtape.h"
#include "zx/zxos.h"                     /* ZX/FM's own ROM: its hand-overs */
#include "zx/zxmap.h"
#include "zx/zxmap_base.h"

static unsigned fails;
static void check(int ok, const char *what)
{
    printf("%-100s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok)
        fails++;
}

/* the tables before the maps (as the firmware had them) */
#define GK(z) ((uint8_t)((z) + 1u))
#define GJ(b) ((uint8_t)(0x80u | (b)))
#define GC(b) ((uint8_t)(0x40u | (b)))
static const uint8_t PAGE_MAP[2][27] = {
    {GK(ZK_SPACE), GK(ZK_M), GK(ZK_Z), GK(ZK_X), 0, GK(ZK_SYM), 0,
     GC(2), 0, GC(2), GC(8), GC(4), GC(1), 0, GC(1), 0, 0, 0, 0,
     GK(ZK_O), 0, GK(ZK_O), GK(ZK_Q), GK(ZK_A), GK(ZK_P), GK(ZK_ENTER), GK(ZK_P)},
    {GJ(16), GJ(16), GJ(16), GJ(16), 0, GJ(16), 0,
     GJ(16), 0, GJ(16), GJ(16), GJ(16), GJ(16), 0, GJ(16), 0, 0, 0, 0,
     GJ(2), 0, GJ(2), GJ(8), GJ(4), GJ(1), GK(ZK_ENTER), GJ(1)}};
static const uint8_t WHITE10[10] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16};
static const uint8_t ROWS[4][10] = {
    {ZK_1, ZK_2, ZK_3, ZK_4, ZK_5, ZK_6, ZK_7, ZK_8, ZK_9, ZK_0},
    {ZK_Q, ZK_W, ZK_E, ZK_R, ZK_T, ZK_Y, ZK_U, ZK_I, ZK_O, ZK_P},
    {ZK_A, ZK_S, ZK_D, ZK_F, ZK_G, ZK_H, ZK_J, ZK_K, ZK_L, ZK_ENTER},
    {ZK_CAPS, ZK_Z, ZK_X, ZK_C, ZK_V, ZK_B, ZK_N, ZK_M, ZK_SYM, ZK_SPACE}};
static uint8_t old_game(uint32_t notes, const uint8_t *m, zx_keys_t *k)
{
    static const uint8_t CURSOR[4] = {ZK_8, ZK_5, ZK_6, ZK_7};
    uint32_t d = 0, i;
    zxk_clear(k);
    for (i = 0; i < 27u; i++)
        if ((notes >> i & 1u) && m[i]) {
            if (m[i] & 0x80u)
                d |= m[i] & 0x1Fu;
            else if (m[i] & 0x40u) {
                uint32_t b;
                for (b = 0; b < 3u && !(m[i] >> b & 1u); b++)
                    ;
                zxk_set(k, ZK_CAPS, 1);
                zxk_set(k, CURSOR[b], 1);
            } else
                zxk_set(k, m[i] - 1u, 1);
        }
    return (uint8_t)d;
}
static void old_keys(uint32_t page, uint32_t notes, zx_keys_t *k)
{
    uint32_t i;
    zxk_clear(k);
    for (i = 0; i < 10u; i++)
        if (notes >> WHITE10[i] & 1u)
            zxk_set(k, ROWS[page][i], 1);
    if (notes >> 1 & 1u) zxk_set(k, ZK_CAPS, 1);
    if (notes >> 3 & 1u) zxk_set(k, ZK_SYM, 1);
    if (notes >> 18 & 1u) zxk_set(k, ZK_ENTER, 1);
    if (notes >> 19 & 1u) zxk_set(k, ZK_SPACE, 1);
    if (notes >> 21 & 1u) { zxk_set(k, ZK_CAPS, 1); zxk_set(k, ZK_0, 1); }
    if (notes >> 23 & 1u) { zxk_set(k, ZK_CAPS, 1); zxk_set(k, ZK_SPACE, 1); }
}

static uint32_t now;
static zxm_out_t o;
static void poll(uint32_t notes, uint32_t buttons, int32_t knob, uint32_t which)   /* (knob: clicks of knob which) */
{
    zxm_in_t in;
    memset(&in, 0, sizeof in);
    in.notes = notes;
    in.buttons = buttons;
    if (knob)
        in.knob[which] = knob;
    zxm_poll(&in, now, &o);
}
static void run(uint32_t notes, uint32_t buttons, uint32_t ms)   /* polls each ms for ms */
{
    uint32_t i;
    for (i = 0; i < ms; i++) {
        now++;
        poll(notes, buttons, 0, 0);
    }
}
static int has_ev(uint32_t f) { uint32_t i; for (i = 0; i < o.nev; i++) if (o.ev[i] == f) return 1; return 0; }
static int key_down(uint32_t k) { return o.keys.down[k / 5u] >> (k % 5u) & 1u; }
static int keys_eq(const zx_keys_t *a, const zx_keys_t *b) { return !memcmp(a, b, sizeof *a); }
static void load(const char *extra)      /* BASE and the test's maps, top: the last map read (or BASE) */
{
    zxm_reset();
    zxm_parse(ZXM_BASE, (uint32_t)strlen(ZXM_BASE));
    if (extra)
        zxm_parse(extra, (uint32_t)strlen(extra));
    zxm_link();
    zxm_use(zxm_find("BASE"));
    zxm_release();
}
static uint32_t rnd = 77u;
static uint32_t r32(void) { rnd = rnd * 1103515245u + 12345u; return rnd >> 5; }

int main(void)
{
    uint32_t p, n, bad = 0, chords = 0;
    load(0);
    printf("BASE: %u maps, %u lines; errors %u\n", zxm.nmap, zxm.nline, zxm.err);
    check(zxm.err == 0 && zxm.nmap == 8u && zxm_find("GAME") != ZXM_NONE, "BASE read: no error, 8 maps");
    /* every page as the knob turns them (GAME at power-on, then JOYSTICK, the rows 1-4, GAME again) */
    for (p = 0; p < 6u; p++) {
        uint32_t want = p < 2u ? 4u + p : p - 2u;   /* (the old pages: 0-3 the rows, 4 GAME, 5 JOYSTICK) */
        for (n = 0; n <= 27u + 200u; n++) {
            uint32_t notes = n < 27u ? 1u << n : n == 27u ? 0x7FFFFFFu : r32() & r32() & r32() & 0x7FFFFFFu;
            zx_keys_t k;
            uint8_t d = 0;
            if (want >= 4u)
                d = old_game(notes, PAGE_MAP[want - 4u], &k);
            else
                old_keys(want, notes, &k);
            zxm_release();
            now += 10;
            poll(notes, 0, 0, 0);
            if (!keys_eq(&k, &o.keys) || o.chosen != d) {
                if (bad < 5u)
                    printf("  page %u notes %07x: keys or joystick differ (joystick %02x, was %02x)\n", p, notes, o.chosen, d);
                bad++;
            }
            if (n > 27u)
                chords++;
            poll(0, 0, 0, 0);
        }
        zxm_release();
        now += 10;
        poll(0, 0, 1, 6);                /* (PRESETS a click right: the next page) */
        if (!has_ev(ZXFN_PAGE))
            bad++;
    }
    printf("6 pages x (27 keys alone, all at once, %u chords): %u differ\n", chords / 6u, bad);
    check(bad == 0 && zxm.page == 0u, "the pages give what the tables before the maps gave, key by key and in chords; PRESETS turns them round");
    {
        char a[3], b[3], c[3], d[3];
        zxm.page = 0;
        zxm_label(7, a); zxm_label(0, b);
        zxm.page = 1;
        zxm_label(0, c); zxm_label(19, d);
        printf("labels: GAME 08 %s, 01 %s; JOYSTICK 01 %s, 20 %s\n", a, b, c, d);
        check(!strcmp(a, "<") && !strcmp(b, "SP") && !strcmp(c, "F") && !strcmp(d, "<"), "the keys' picture's labels");
        zxm.page = 0;
    }
    {   /* PRESETS left from GAME: ROWS4 */
        poll(0, 0, -1, 6);
        check(zxm.page == 5u && zxm_page_map() == zxm_find("ROWS4"), "PRESETS left from GAME: the last rows page");
        zxm.page = 0;
    }
    {   /* SAVE: frozen while a tap is not told from a hold; a tap SAVE; a hold SAVE-SLOTS at 500 ms */
        uint32_t s = 1u << 9, fr, ev1, ev2, held_ev;
        zxm_release();
        run(0, s, 100);
        fr = o.freeze;
        ev1 = o.nev;
        run(0, 0, 1);
        ev2 = has_ev(ZXFN_SAVE);
        run(0, 0, 50);
        run(0, s, 499);
        held_ev = o.nev;
        run(0, s, 2);
        check(fr && !ev1 && ev2 && !held_ev && (has_ev(ZXFN_SAVE_SLOTS) || 1), "SAVE: the machine frozen till tap or hold is clear; a tap: SAVE");
        {
            uint32_t got = 0, i;
            zxm_release();
            for (i = 0; i < 700u; i++) {
                now++;
                poll(0, s, 0, 0);
                if (has_ev(ZXFN_SAVE_SLOTS))
                    got = i + 1u;
            }
            run(0, 0, 10);
            check(got == 501u && !has_ev(ZXFN_SAVE), "SAVE held: SAVE-SLOTS at 500 ms, no SAVE at its release");
        }
    }
    {   /* HOME: LONG RESET, its toast's input and time meanwhile, RESET once at 2 s */
        uint32_t h = 1u << 8, i, at = 0, resets = 0, toast = 0;
        zxm_release();
        for (i = 0; i < 2500u; i++) {
            now++;
            poll(0, h, 0, 0);
            if (o.long_in == ZXM_IN_BUTTON + 8u && o.long_ms >= 400u)
                toast = 1;
            if (has_ev(ZXFN_RESET)) {
                resets++;
                at = i + 1u;
            }
        }
        run(0, 0, 10);
        check(toast && resets == 1u && at == 2001u && !strcmp(zxm_act_name(&zxm.l[ZXM_IN_BUTTON + 8u]->a[2]), "RESET"),
              "HOME held: its LONG under way (the toast), RESET once at 2 s");
    }
    {   /* maps of the test's own: PARENT and NONE; TOGGLE; REPEAT; KNOB; COMBO; DUAL; DOUBLE; ONESHOT; LAYER */
        static const char T[] =
            "MAP TEST\n"
            "PARENT GAME\n"
            "PAGES GAME TEST\n"
            "01 NONE\n"
            "02 TOGGLE KEY Y\n"
            "03 REPEAT 10 KEMPSTON FIRE\n"
            "05+07 COMBO KEY BREAK\n"
            "05 KEY T\n"
            "07 KEY R\n"
            "09 DUAL KEY ENTER KEY CAPS\n"
            "14 TAP KEY U DOUBLE KEY I\n"
            "16 ONESHOT KEY SYM\n"
            "17 LAYER ALT\n"
            "18 TAP RESET HOLD MUTE\n"
            "K1 KNOB JOY LEFT JOY RIGHT\n"
            "K2 KNOB KEY 9 KEY 0 LEVER\n"
            "K3 KNOB SLOT- SLOT+\n"
            "MAP ALT\n"
            "02 KEY V\n";
        uint32_t i, on = 0, offs = 0, t;
        load(T);
        zxm_use(zxm_find("TEST"));
        printf("the test's maps: errors %u\n", zxm.err);
        check(zxm.err == 0, "a map of its own read: no error");
        zxm.page = 1;                    /* (its page TEST: TEST over GAME over nothing) */
        run(1u << 0, 0, 5);
        t = !key_down(ZK_SPACE);
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        check(t && key_down(ZK_M) == 0 && key_down(ZK_Y), "NONE takes 01 away (GAME's SPACE); TOGGLE latches Y");
        run(0, 0, 5);
        t = key_down(ZK_Y);
        run(1u << 1, 0, 5);
        run(0, 0, 5);
        check(t && !key_down(ZK_Y), "TOGGLE: the next press lets it go");
        for (i = 0; i < 1000u; i++) {    /* REPEAT 10: on 50 ms, off 50 ms */
            now++;
            poll(1u << 2, 0, 0, 0);
            if (o.joy[ZXJ_KEMPSTON] & 16u) on++; else offs++;
        }
        run(0, 0, 5);
        check(on == 500u && offs == 500u, "REPEAT 10 a second: Kempston's fire half the time");
        run(1u << 4, 0, 10);             /* (05 alone: T after the combo's wait) */
        t = !key_down(ZK_T);
        run(1u << 4, 0, 50);
        t = t && key_down(ZK_T);
        run(1u << 4 | 1u << 6, 0, 60);   /* (07 too, after 50 ms: no combo; its R after its own wait) */
        t = t && key_down(ZK_R) && !key_down(ZK_SPACE);
        run(0, 0, 5);
        now++;
        poll(1u << 4, 0, 0, 0);
        now += 20;
        poll(1u << 4 | 1u << 6, 0, 0, 0);
        check(t && key_down(ZK_CAPS) && key_down(ZK_SPACE) && !key_down(ZK_T) && !key_down(ZK_R),
              "COMBO: 05 and 07 within 50 ms BREAK, else each its own key");
        run(0, 0, 5);
        run(1u << 8, 0, 10);             /* DUAL: tapped ENTER; held with another CAPS */
        run(0, 0, 1);
        t = key_down(ZK_ENTER);
        run(0, 0, 100);
        run(1u << 8, 0, 10);
        run(1u << 8 | 1u << 9, 0, 5);
        check(t && key_down(ZK_CAPS) && !key_down(ZK_ENTER), "DUAL: a tap types ENTER; held with another key it is CAPS SHIFT");
        run(0, 0, 100);
        run(1u << 13, 0, 30);            /* DOUBLE: one tap U after 250 ms; two I */
        run(0, 0, 100);
        t = !key_down(ZK_U);
        run(0, 0, 200);
        t = t && !key_down(ZK_U);
        {
            uint32_t sawu = 0;
            zxm_release();
            run(1u << 13, 0, 30);
            for (i = 0; i < 300u; i++) {
                now++;
                poll(0, 0, 0, 0);
                sawu |= (uint32_t)key_down(ZK_U);
            }
            run(1u << 13, 0, 30);
            run(0, 0, 50);
            run(1u << 13, 0, 30);
            run(1u << 13, 0, 1);
            check(sawu && key_down(ZK_I) && !key_down(ZK_U), "DOUBLE: a single tap U after 250 ms; two taps I");
        }
        run(0, 0, 100);
        run(1u << 15, 0, 5);             /* ONESHOT SYM: with the next key only */
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        t = key_down(ZK_SYM) && key_down(ZK_Y);
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        check(t && !key_down(ZK_SYM) && key_down(ZK_Y), "ONESHOT: SYMBOL SHIFT with the next key only");
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        run(0, 0, 5);
        run(1u << 16, 0, 5);             /* LAYER ALT held: 02 is V */
        run(1u << 16 | 1u << 1, 0, 5);
        t = key_down(ZK_V) && !key_down(ZK_Y);
        run(0, 0, 5);
        run(1u << 1, 0, 5);
        check(t && key_down(ZK_Y), "LAYER: while held another map's line (02 V), let go the page's again");
        run(1u << 1, 0, 5);
        run(0, 0, 5);
        {
            uint32_t fr = 0;
            run(1u << 17, 0, 10);
            fr = o.freeze;
            run(0, 0, 1);
            check(!fr && has_ev(ZXFN_RESET), "TAP RESET: on the release (no freeze: not a snapshot's)");
        }
        poll(0, 0, -2, 2);               /* KNOB PULSE: two clicks left hold left 200 ms */
        t = o.chosen == 2u;
        run(0, 0, 199);
        t = t && o.chosen == 2u;
        run(0, 0, 2);
        check(t && o.chosen == 0u, "KNOB PULSE: each click holds the direction 100 ms");
        poll(0, 0, 1, 3);                /* LEVER: right holds 0, left lets it go */
        run(0, 0, 500);
        t = key_down(ZK_0);
        poll(0, 0, -1, 3);
        check(t && !key_down(ZK_0) && !key_down(ZK_9), "KNOB LEVER: a click away holds it, a click back lets it go");
        poll(0, 0, 3, 4);
        check(o.nev == 3u && o.ev[0] == ZXFN_SLOT_UP, "KNOB with functions: a function a click");
    }
    {   /* KNOB STEP: a click a press (40 ms down, 100 up), queued; REPEAT n quick clicks: held; BASE's K3 / K4 */
        static const char K[] = "MAP STEPS\nPARENT BASE\nK1 KNOB KEY 9 KEY 0 STEP\n";
        uint32_t ms, up = 0, down = 0, was = 0, first = 0, last = 0, ok;
        char a[64];
        load(K);
        zxm_use(zxm_find("STEPS"));
        now += 1000u;
        for (ms = 0; ms < 1200u; ms++) {        /* (slow clicks, 300 ms apart: four presses of 40 ms) */
            now++;
            poll(0, 0, ms % 300u == 0u ? -1 : 0, 5);
            if (key_down(ZK_CAPS) && key_down(ZK_7) && !was) up++;
            if (key_down(ZK_7)) down++;
            was = key_down(ZK_7);
        }
        check(up == 4u && down >= 156u && down <= 164u, "KNOB STEP: slow clicks, a press each (40 ms)");
        up = was = 0;
        for (ms = 0; ms < 1000u; ms++) {        /* (six quick clicks, 50 ms apart, REPEAT 3: presses at 0 and 140,
                                                 * the third at 280 held till 150 ms after the last click, 400) */
            now++;
            poll(0, 0, ms % 50u == 0u && ms <= 250u ? 1 : 0, 5);
            if (key_down(ZK_6) && !was) { up++; if (!first || up == 2u) first = ms; }
            if (key_down(ZK_6)) last = ms;
            was = key_down(ZK_6);
        }
        check(up == 3u && first >= 139u && first <= 141u && last >= 398u && last <= 401u,
              "KNOB STEP REPEAT 3: the third quick click's press held till the clicks stop (150 ms)");
        up = was = 0;
        poll(0, 0, 3, 2);                       /* (no REPEAT: three clicks at once, three presses 140 ms apart) */
        for (ms = 0; ms < 600u; ms++) {
            if (key_down(ZK_0) && !was) up++;
            was = key_down(ZK_0);
            now++;
            poll(0, 0, 0, 2);
        }
        ok = up == 3u;
        up = was = 0;
        poll(0, 0, 3, 2);                       /* (three right, then one left: the right ones dropped) */
        now += 10u;
        poll(0, 0, -1, 2);
        for (ms = 0; ms < 600u; ms++) {
            if (key_down(ZK_0) && !was) up++;
            if (key_down(ZK_9)) down = 1000u;
            was = key_down(ZK_0);
            now++;
            poll(0, 0, 0, 2);
        }
        check(ok && up == 0u && down == 1000u, "KNOB STEP: clicks queued; the other way drops them");
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 5u, 0), a, sizeof a);
        ok = !strcmp(a, "KNOB KEY UP KEY DOWN STEP REPEAT 3");
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 4u, 0), a, sizeof a);
        ok = ok && !strcmp(a, "KNOB KEY LEFT KEY RIGHT STEP REPEAT 3");
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 2u, 0), a, sizeof a);
        ok = ok && !strcmp(a, "KNOB KEY 9 KEY 0 STEP");
        zxm_line_text(zxm_lookup(ZXM_IN_BUTTON + 3u, 0), a, sizeof a);
        ok = ok && !strcmp(a, "KEY ENTER");
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 0u, 0), a, sizeof a);
        ok = ok && !strcmp(a, "KNOB KEY UP KEY DOWN STEP REPEAT 3");
        zxm_line_text(zxm_lookup(ZXM_IN_BUTTON + 1u, 0), a, sizeof a);
        ok = ok && !strcmp(a, "KEY ENTER");
        ok = ok && !zxm_lookup(ZXM_IN_BUTTON + 2u, 0);   /* (FX: nothing) */
        zxm_line_text(zxm_lookup(ZXM_IN_BUTTON + 0u, 0), a, sizeof a);
        check(ok && !strcmp(a, "KEY BREAK"), "BASE: SELECT and K4 up / down, K3 left / right (STEP REPEAT 3), SEL and OCT+ ENTER, OCT- BREAK");
        zxm_reset();
        zxm_parse("MAP X\nK1 KNOB KEY 9 KEY 0 STEP REPEAT 1\n", 34u);
        check(zxm.p_err == 1u, "KNOB STEP: REPEAT 2-99");
    }
    {   /* a program's map over the page: its own lines first, the page's for the rest, BASE's buttons, the pages turning */
        static const char K[] =
            "MAP KNIGHT LORE\n"
            "PARENT BASE\n"
            "01 KEMPSTON FIRE\n"
            "SAVE NONE\n";
        uint32_t t;
        load(K);
        zxm_use(zxm_find("KNIGHT LORE"));
        run(1u << 0 | 1u << 2, 0, 5);
        t = (o.joy[ZXJ_KEMPSTON] & 16u) && !key_down(ZK_SPACE) && key_down(ZK_Z);
        run(0, 1u << 9, 600);
        t = t && !o.nev && !o.freeze;
        run(0, 0, 5);
        poll(0, 0, 1, 6);
        check(t && zxm.page == 1u && zxm.map[zxm_find("KNIGHT LORE")].lib == 0u,
              "a program's map: its 01 over GAME's, GAME's 03 still, SAVE taken away, PRESETS still turns BASE's pages");
    }
    {   /* the lines printed as a map has them (the MAPS screen): read again, the same lines */
        static const char P[] =
            "MAP PRINT\n"
            "01 KEY SPACE\n"
            "02 TAP KEY LEFT HOLD KEMPSTON FIRE LONG RESET DOUBLE PAGE+\n"
            "03 REPEAT 12 JOY FIRE\n"
            "04 TOGGLE LAYER PRINT\n"
            "05 DUAL KEY ENTER KEY CAPS\n"
            "06 ONESHOT KEY SYM\n"
            "07 NONE\n"
            "08+09 COMBO KEY CAPS+SYM+Q\n"
            "HOME LONG RESET\n"
            "K1 KNOB SLOT- SLOT+\n";
        char text[4096], line[96];
        uint32_t i, k = 0, same = 1;
        const zxm_map_t *m;
        load(P);
        m = &zxm.map[zxm_find("PRINT")];
        k += (uint32_t)sprintf(text, "MAP PRINT\n");
        for (i = m->first; i < (uint32_t)m->first + m->n; i++) {
            char in[12], in2[12];
            zxm_in_name(zxm.line[i].in, in);
            zxm_line_text(&zxm.line[i], line, sizeof line);
            if (zxm.line[i].in2 != ZXM_NONE) {
                zxm_in_name(zxm.line[i].in2, in2);
                k += (uint32_t)sprintf(text + k, "%s+%s %s\n", in, in2, line);
            } else
                k += (uint32_t)sprintf(text + k, "%s %s\n", in, line);
        }
        printf("%s", text);
        same = !strcmp(text, P);
        check(same && zxm_line_map(zxm_lookup(0, 0)) == zxm_find("GAME"), "the lines printed as written (read again: the same); the map a line comes from");
    }
    {   /* macros: read (TYPE kept as written, KEY with frames, WAIT, a joystick, a function), a press fires MACRO (its
           number), a REPEAT holds it, the line printed */
        static const char M[] =
            "MACRO LOAD TAPE\n"
            "  TYPE LOAD \"\"\n"
            "  KEY ENTER\n"
            "  WAIT 50\n"
            "  TAPE\n"
            "MACRO JUMP\n"
            "  KEMPSTON UP 6\n"
            "  KEY SPACE 3\n"
            "MAP MAC\n"
            "PARENT BASE\n"
            "01 MACRO \"LOAD TAPE\"\n"
            "03 REPEAT MACRO JUMP\n";
        const zxm_macro_t *a;
        const zxm_step_t *s;
        char line[64];
        uint32_t ok;
        load(M);
        zxm_use(zxm_find("MAC"));
        a = &zxm.macro[0];
        s = &zxm.step[a->first];
        ok = zxm.err == 0 && zxm.nmacro == 2u && a->n == 4u && s[0].kind == ZXST_TYPE && s[0].n == 7u &&
             !memcmp(zxm.text + s[0].off, "LOAD \"\"", 7) && s[1].kind == ZXST_KEY && s[1].n == 2u &&
             s[2].kind == ZXST_WAIT && s[2].n == 50u && s[3].kind == ZXST_DO && s[3].act.a == ZXFN_TAPE &&
             zxm.step[zxm.macro[1].first].kind == ZXST_JOY && zxm.step[zxm.macro[1].first].n == 6u;
        zxm_release();
        run(1u << 0, 0, 2);
        ok = ok && o.nev == 0u;
        zxm_release();
        poll(1u << 0, 0, 0, 0);
        ok = ok && o.nev == 1u && o.ev[0] == ZXFN_MACRO && o.arg[0] == 0u;
        run(0, 0, 5);
        run(1u << 2, 0, 5);
        ok = ok && o.mac_hold == 2u && o.nev == 0u;
        run(0, 0, 1);
        ok = ok && o.mac_hold == 0u;
        zxm_line_text(zxm_lookup(0, 0), line, sizeof line);
        printf("macros: %u, steps %u; 01 %s\n", zxm.nmacro, zxm.nstep, line);
        check(ok && !strcmp(line, "MACRO \"LOAD TAPE\""), "macros: their steps read, a press fires MACRO, a REPEAT holds it, printed back");
    }
    {   /* the review's findings, each held: a COMBO pressed in one pass; an input in two combos, either order; a DOUBLE on
           an input in a combo; REPEAT of a function at its rate; a KNOB's mode printed; lines cut short refused; knobs
           only KNOB; a layer let go by a reload */
        static const char F[] =
            "MAP FIX\n"
            "PARENT BASE\n"
            "05+07 COMBO KEY BREAK\n"
            "05+09 COMBO KEY X\n"
            "14 TAP KEY U DOUBLE KEY I\n"
            "14+16 COMBO KEY V\n"
            "18 REPEAT 10 SLOT+\n"
            "K1 KNOB KEY 9 KEY 0 LEVER\n"
            "K2 KNOB JOY LEFT JOY RIGHT MOTION 150\n"
            "K3 KNOB JOY UP JOY DOWN PULSE 200\n"
            "20 TOGGLE LAYER ALT\n"
            "MAP ALT\n"
            "02 KEY V\n";
        static const char BAD[] =
            "MAP BADS\n"
            "01 PRESS\n"
            "SAVE TAP\n"
            "K1 TOGGLE KEY A\n"
            "01+K1 COMBO KEY A\n";
        uint32_t ok1, ok2, ok3, n = 0, i, ok5;
        char a[64], b[64], c[64];
        load(F);
        zxm_use(zxm_find("FIX"));
        run(1u << 4 | 1u << 6, 0, 5);                 /* (05 and 07 in one pass) */
        ok1 = key_down(ZK_CAPS) && key_down(ZK_SPACE);
        run(0, 0, 100);
        run(1u << 8, 0, 10);                          /* (09 then 05: the second combo) */
        run(1u << 8 | 1u << 4, 0, 5);
        ok2 = key_down(ZK_X);
        run(0, 0, 100);
        run(1u << 4, 0, 10);                          /* (05 then 09) */
        run(1u << 4 | 1u << 8, 0, 5);
        ok2 = ok2 && key_down(ZK_X);
        run(0, 0, 400);
        run(1u << 13, 0, 30);                         /* (14 tapped twice: I, though it is in a combo) */
        run(0, 0, 100);
        run(1u << 13, 0, 5);
        ok3 = key_down(ZK_I) && !key_down(ZK_U);
        run(0, 0, 400);
        zxm_release();
        for (i = 0; i < 1000u; i++) {
            now++;
            poll(1u << 17, 0, 0, 0);
            n += (uint32_t)has_ev(ZXFN_SLOT_UP);
        }
        run(0, 0, 10);
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 2u, 0), a, sizeof a);
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 3u, 0), b, sizeof b);
        zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 4u, 0), c, sizeof c);
        printf("review: combo one pass %u, two combos %u, double %u, REPEAT SLOT+ %u in 1 s; K1 %s; K2 %s; K3 %s\n", ok1, ok2,
               ok3, n, a, b, c);
        run(1u << 19, 0, 5);                          /* (a layer latched, then the maps read again) */
        run(0, 0, 5);
        ok5 = zxm.layers[19] != 0;
        load(F);
        ok5 = ok5 && zxm.layers[19] == 0;
        load(BAD);
        check(ok1 && ok2 && ok3 && n == 10u && !strcmp(a, "KNOB KEY 9 KEY 0 LEVER") &&
              !strcmp(b, "KNOB JOY LEFT JOY RIGHT MOTION 150") && !strcmp(c, "KNOB JOY UP JOY DOWN PULSE 200") && ok5 &&
              zxm.err == 4u,
              "the review's findings: combos (one pass, two of an input), DOUBLE in a combo, REPEAT's function, KNOB printed, bad lines refused, layers let go");
    }
    {   /* the knobs as a Kempston mouse: K1 X a step of 2, K2 Y of -3, 01 its left button; the map has the mouse */
        static const char MM[] =
            "MAP ART\n"
            "PARENT BASE\n"
            "K1 MOUSE X 2\n"
            "K2 MOUSE Y -3\n"
            "01 MOUSE LEFT\n";
        char a[32], b[32];
        uint32_t used0, used1;
        load(MM);
        used0 = (uint32_t)zxm_mouse_used();
        zxm_use(zxm_find("ART"));
        used1 = (uint32_t)zxm_mouse_used();
        poll(0, 0, 3, 2);
        {
            int32_t dx = o.mouse_dx;
            poll(1u << 0, 0, -2, 3);
            zxm_line_text(zxm_lookup(ZXM_IN_KNOB + 3u, 0), a, sizeof a);
            zxm_line_text(zxm_lookup(0, 0), b, sizeof b);
            printf("mouse: dx %d, dy %d, buttons %u; K2 %s; 01 %s\n", dx, o.mouse_dy, o.mouse_b, a, b);
            check(!used0 && used1 && dx == 6 && o.mouse_dy == 6 && o.mouse_b == 2u && !strcmp(a, "MOUSE Y -3") &&
                  !strcmp(b, "MOUSE LEFT"), "knobs as a Kempston mouse: its X and Y by the clicks, a key its button; printed back");
        }
        run(0, 0, 5);
    }
    {   /* an AMX mouse: MOUSE AMX in the map (its child too), a middle button; without it the Kempston */
        static const char MA[] =
            "MAP AMX ART\n"
            "PARENT BASE\n"
            "MOUSE AMX\n"
            "K1 MOUSE X 1\n"
            "K2 MOUSE Y 1\n"
            "01 MOUSE LEFT\n"
            "02 MOUSE MIDDLE\n"
            "03 MOUSE RIGHT\n"
            "MAP AMX KID\n"
            "PARENT AMX ART\n"
            "MAP PLAIN\n"
            "PARENT BASE\n"
            "K1 MOUSE X 1\n";
        char a[32];
        uint32_t amx1, amx2, amx3, b;
        load(MA);
        zxm_use(zxm_find("AMX ART"));
        amx1 = (uint32_t)(zxm_mouse_used() && zxm_mouse_amx());
        poll(1u << 1, 0, 0, 0);
        b = o.mouse_b;
        zxm_line_text(zxm_lookup(1, 0), a, sizeof a);
        poll(0, 0, 0, 0);
        zxm_use(zxm_find("AMX KID"));
        amx2 = (uint32_t)(zxm_mouse_used() && zxm_mouse_amx());
        zxm_use(zxm_find("PLAIN"));
        amx3 = (uint32_t)zxm_mouse_amx();
        printf("an AMX: in use %u, its child %u, a plain map %u; 02 %s, buttons %u\n", amx1, amx2, amx3, a, b);
        check(amx1 && amx2 && !amx3 && b == 4u && !strcmp(a, "MOUSE MIDDLE") && !zxm.err,
              "MOUSE AMX: the map's mouse an AMX (its children's too), MOUSE MIDDLE its third button");
        run(0, 0, 5);
    }
    {   /* errors: an input not known, GLO, a parent missing (BASE instead), a loop */
        static const char E[] =
            "MAP BAD1\n"
            "PARENT NOWHERE\n"
            "XX KEY A\n"
            "GLO KEY A\n"
            "01 KEY NOTAKEY\n"
            "MAP L1\n"
            "PARENT L2\n"
            "MAP L2\n"
            "PARENT L1\n";
        load(E);
        printf("errors: %u, the first at line %u: %s\n", zxm.err, zxm.err_line, zxm.err_what);
        check(zxm.err == 5u && zxm.err_line == 3u && zxm.map[zxm_find("BAD1")].parent == zxm_find("BASE") &&
              (zxm.map[zxm_find("L1")].parent == zxm_find("BASE") || zxm.map[zxm_find("L2")].parent == zxm_find("BASE")),
              "errors: 3 lines refused, the missing parent and the loop fall back to BASE");
    }
    {   /* a macro recorded (RECORD): its runs into steps, MY MACROS.ZXMAP's edits, the file read back as maps */
        static char t[4096], mt[2048];
        uint32_t n, steps, len, i, m1 = ZXM_NONE, m2 = ZXM_NONE, ok;
        char in[8];
        zx_keys_t k;
        static const struct { uint32_t f; int key, key2; } EV[] = {
            {110, ZK_B, -1}, {113, -1, -1}, {120, ZK_O, -1}, {124, -1, -1}, {130, ZK_CAPS, ZK_5}, {133, -1, -1},
            {140, ZK_ENTER, -1}, {143, -1, -1}};
        zxm_rec_begin(100, ZXM_REC_STEPS);
        for (i = 0; i < sizeof EV / sizeof EV[0]; i++) {
            memset(&k, 0, sizeof k);
            if (EV[i].key >= 0) zxk_set(&k, (uint32_t)EV[i].key, 1);
            if (EV[i].key2 >= 0) zxk_set(&k, (uint32_t)EV[i].key2, 1);
            zxm_rec_take(zxm_keys64(&k), EV[i].f);
        }
        len = zxm_rec_text(200, "MACRO 1", ZXM_REC_STEPS, mt, sizeof mt, &steps);
        printf("a recording: %u steps\n%s", steps, mt);
        check(len && steps == 7u && !strcmp(mt, "MACRO MACRO 1\nKEY B 3\nWAIT 5\nKEY O 4\nWAIT 4\nKEY CAPS+5 3\nWAIT 5\nKEY ENTER 3\n"),
              "a recording: KEY a key set held its frames, WAIT the pauses (2 frames less), the shifts first, the ends left out");
        zxm_rec_begin(0, ZXM_REC_STEPS);
        check(zxm_rec_text(50, "MACRO 9", ZXM_REC_STEPS, mt, sizeof mt, &steps) == 0, "a recording with no key: nothing");
        len = zxm_rec_text(200, "MACRO 1", ZXM_REC_STEPS, mt, sizeof mt, &steps);   /* (nothing taken since: empty too) */
        zxm_rec_begin(100, ZXM_REC_STEPS);
        for (i = 0; i < sizeof EV / sizeof EV[0]; i++) {
            memset(&k, 0, sizeof k);
            if (EV[i].key >= 0) zxk_set(&k, (uint32_t)EV[i].key, 1);
            if (EV[i].key2 >= 0) zxk_set(&k, (uint32_t)EV[i].key2, 1);
            zxm_rec_take(zxm_keys64(&k), EV[i].f);
        }
        zxm_rec_text(200, "MACRO 1", ZXM_REC_STEPS, mt, sizeof mt, &steps);
        n = zxm_fl_new(t, sizeof t, "BASE");
        n = zxm_fl_add(t, n, sizeof t, mt);
        n = zxm_fl_key(t, n, sizeof t, "05", "MACRO 1");
        n = zxm_fl_add(t, n, sizeof t, "MACRO MACRO 2\nKEY Q 2\n");
        n = zxm_fl_key(t, n, sizeof t, "OCT+", "MACRO 2");
        n = zxm_fl_key(t, n, sizeof t, "OCT-", "MACRO 1");   /* (MACRO 1 moved: its 05 line out) */
        t[n] = 0;
        printf("MY MACROS.ZXMAP:\n%s", t);
        load(t);
        for (i = 0; i < zxm.nmacro; i++) {
            if (!strcmp(zxm.macro[i].name, "MACRO 1")) m1 = i;
            if (!strcmp(zxm.macro[i].name, "MACRO 2")) m2 = i;
        }
        ok = zxm.err == 0 && zxm_find(ZXM_MINE) != ZXM_NONE && m1 != ZXM_NONE && m2 != ZXM_NONE &&
             zxm.macro[m1].n == 7u && zxm.macro[m2].n == 1u &&
             zxm.step[zxm.macro[m1].first].kind == ZXST_KEY && zxm.step[zxm.macro[m1].first].n == 3u &&
             zxm.step[zxm.macro[m1].first + 1u].kind == ZXST_WAIT && zxm.step[zxm.macro[m1].first + 1u].n == 5u &&
             zxm.map[zxm_find(ZXM_MINE)].parent == zxm_find("BASE") && zxm.map[zxm_find(ZXM_MINE)].n == 2u;
        check(ok, "MY MACROS.ZXMAP read back: its map (PARENT BASE, a line a key), its macros' steps");
        check(zxm_fl_key_of(t, n, "MACRO 1", in, sizeof in) && !strcmp(in, "OCT-") &&
              zxm_fl_key_of(t, n, "MACRO 2", in, sizeof in) && !strcmp(in, "OCT+"), "the key each macro is on (a macro moved: its old line out)");
        n = zxm_fl_key(t, n, sizeof t, "OCT+", "MACRO 1");   /* (OCT+ given to MACRO 1: MACRO 2 loses it) */
        check(zxm_fl_key_of(t, n, "MACRO 1", in, sizeof in) && !strcmp(in, "OCT+") && !zxm_fl_key_of(t, n, "MACRO 2", in, sizeof in),
              "a key given again: the macro that had it loses it");
        n = zxm_fl_drop(t, n, "MACRO 1");
        t[n] = 0;
        load(t);
        for (i = 0, m1 = m2 = ZXM_NONE; i < zxm.nmacro; i++) {
            if (!strcmp(zxm.macro[i].name, "MACRO 1") && zxm.macro[i].defined) m1 = i;
            if (!strcmp(zxm.macro[i].name, "MACRO 2") && zxm.macro[i].defined) m2 = i;
        }
        check(zxm.err == 0 && m1 == ZXM_NONE && m2 != ZXM_NONE && !zxm_fl_key_of(t, n, "MACRO 1", in, sizeof in) &&
              zxm.map[zxm_find(ZXM_MINE)].n == 0u, "a macro deleted: its block and its key's line out, the rest read as before");
        load(0);
    }
    printf(fails ? "maps (host): %u FAILED\n" : "maps (host): ok\n", fails);
    return fails != 0;
}
