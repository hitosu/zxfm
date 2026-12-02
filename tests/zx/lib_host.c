/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* tests/zx/lib_host.c: the library in the user area (zxlib.h) on a flash of the PC's, as the FM-1's behaves: an erase
 * makes a 4 KB block 0xFF, a program only clears bits (one that would set a bit counts as a fault: a write without its
 * erase), both only in the user area; the area full of another firmware's leftovers at first. Files written in pieces
 * as uploads come, read back where they lie, the mount after a restart, a replacement, an upload cut short, a power
 * cut between a replacement's header and the old one's deletion, deletes, the room running out. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t fl[0x100000];
static unsigned faults, erases, progs, fail_live;
static int user(uint32_t a, uint32_t n)
{
    return (a >= 0x93000u && a + n <= 0xE0000u) || (a >= 0xE5000u && a + n <= 0xFF000u);
}
const uint8_t *plat_flash_ptr(uint32_t a) { return a >= 0x93000u && a < 0x100000u ? fl + a : 0; }
int plat_flash_erase(uint32_t a)
{
    if ((a & 0xFFFu) || !user(a, 4096u)) {
        faults++;
        return -1;
    }
    memset(fl + a, 0xFF, 4096);
    erases++;
    return 0;
}
int plat_flash_prog(uint32_t a, const void *s, uint32_t n)
{
    const uint8_t *p = s;
    uint32_t i;
    if (!n || n > 256u || (a & 0xFFu) + n > 256u || !user(a, n)) {
        faults++;
        return -1;
    }
    if (fail_live && (a & 0xFFFu) == 60u && n == 1u)   /* (a power cut before the old one's deletion) */
        return -1;
    for (i = 0; i < n; i++) {
        if ((fl[a + i] & p[i]) != p[i])
            faults++;
        fl[a + i] &= p[i];
    }
    progs++;
    return 0;
}
#include "zx/zxlib.h"

static unsigned fails;
static void check(int ok, const char *what)
{
    printf("%-72s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok)
        fails++;
}
static uint32_t rnd = 12345u;
static uint8_t r8(void) { rnd = rnd * 1103515245u + 12345u; return (uint8_t)(rnd >> 16); }
static uint8_t data[160000];
static void fill(uint32_t seed, uint32_t n) { rnd = seed; for (uint32_t i = 0; i < n; i++) data[i] = r8(); }
/* an upload: begin, the pieces (448 B each), end */
static const uint8_t *up_extra;         /* (the next upload's header bytes from ZXLIB_EXTRA, up_extra_n of them) */
static uint32_t up_extra_n;
static int upload(uint32_t kind, uint32_t n, const char *name, int cut)
{
    int rc = zxlib_begin(kind, n, name);
    if (rc)
        return rc;
    if (up_extra_n)
        zxlib_extra(up_extra, up_extra_n);
    up_extra_n = 0;
    for (uint32_t at = 0; at < n; at += 448u) {
        if (cut && at >= n / 2u) {
            zxlib_abort();
            return 1;
        }
        if (zxlib_write(data + at, n - at > 448u ? 448u : n - at))
            return -1;
    }
    return zxlib_end();
}
static int find(const char *name)
{
    for (uint32_t i = 0; i < zxlib.n; i++)
        if (!strcmp(zxlib.f[i].name, name))
            return (int)i;
    return -1;
}
static void restart(void) { memset(&zxlib, 0, sizeof zxlib); zxlib_mount(); }

int main(void)
{
    int i;
    check(zxlib_crc(0, (const uint8_t *)"123456789", 9) == 0xCBF43926u, "CRC-32: 123456789 is CBF43926");
    rnd = 7u;
    for (uint32_t a = 0; a < sizeof fl; a++)          /* another firmware's leftovers, and a header half written */
        fl[a] = r8();
    memcpy(fl + 0x95000u, "ZXFMLIB1", 8);
    restart();
    check(zxlib.n == 0 && zxlib_free_kb() == 412u && zxlib_largest_kb() == 307u,
          "the area full of others' data: no file, 412 KB free, 307 KB the most for one");

    fill(1, 118898u);
    i = upload(ZXLIB_TAPE, 118898u, "THE_LAST.TAP", 0);
    check(i == 0 && zxlib.n == 1 && zxlib.f[0].kind == ZXLIB_TAPE && !memcmp(zxlib_data(0), data, 118898u),
          "a tape (118,898 B) written as an upload comes: read back where it lies");
    fill(2, 131182u);
    i = upload(ZXLIB_SNAP, 131182u, "GAME.Z80", 0);
    check(i == 0 && zxlib.n == 2 && !strcmp(zxlib.f[0].name, "GAME.Z80") && !memcmp(zxlib_data(0), data, 131182u),
          "a 128K .z80 (131,182 B): the newest first");
    restart();
    fill(1, 118898u);
    check(zxlib.n == 2 && find("THE_LAST.TAP") == 1 && !memcmp(zxlib_data(1), data, 118898u),
          "after a restart: both found by the mount, the bytes the same");
    for (uint32_t k = 0; k < zxlib.n; k++)
        check(zxlib.f[k].first + zxlib.f[k].blocks <= (zxlib.f[k].first < ZXLIB_B1 ? ZXLIB_B1 : ZXLIB_BLOCKS),
              "a file inside one region");

    fill(3, 50000u);
    i = upload(ZXLIB_TAPE, 50000u, "THE_LAST.TAP", 0);
    restart();
    check(i == 0 && zxlib.n == 2 && find("THE_LAST.TAP") == 0 && zxlib.f[0].size == 50000u &&
          !memcmp(zxlib_data(0), data, 50000u), "the same name again: the new one replaces it (after a restart too)");

    fill(4, 40000u);
    i = upload(ZXLIB_TAPE, 40000u, "CUT.TAP", 1);
    restart();
    check(i == 1 && zxlib.n == 2 && find("CUT.TAP") < 0, "an upload cut short: no file, its blocks free");

    fill(5, 9000u);
    upload(ZXLIB_SNAP, 9000u, "TWICE.SNA", 0);
    fill(6, 9100u);
    fail_live = 1;                                    /* the new one whole, the old one not deleted ... */
    i = upload(ZXLIB_SNAP, 9100u, "TWICE.SNA", 0);
    fail_live = 0;
    restart();                                        /* ... the next mount deletes the older */
    restart();
    check(i == 0 && zxlib.n == 3 && zxlib.f[0].size == 9100u && find("TWICE.SNA") == 0 &&
          !memcmp(zxlib_data(0), data, 9100u), "a power cut between the two: the newer counts, the older deleted");

    {
        unsigned k = 0;
        int rc = 0;
        char name[24];
        while (!rc && k < 40u) {
            snprintf(name, sizeof name, "FILL%02u.TAP", k++);
            fill(10u + k, 30000u);
            rc = upload(ZXLIB_TAPE, 30000u, name, 0);
        }
        check(rc == ZXLIB_NOROOM && zxlib_largest_kb() < 30u, "filled up: NO ROOM once 30 KB in a row are not left");
        i = find("GAME.Z80");
        check(zxlib_delete((uint32_t)i) == 0 && find("GAME.Z80") < 0, "a file deleted");
        fill(99, 120000u);
        rc = upload(ZXLIB_TAPE, 120000u, "BIG.TAP", 0);
        restart();
        check(rc == 0 && find("BIG.TAP") >= 0 && !memcmp(zxlib_data((uint32_t)find("BIG.TAP")), data, 120000u),
              "its blocks taken again by a new one");
    }
    {   /* compaction: every other file deleted, a file too big for any run though the room is there, then moved whole */
        char order[64][ZXLIB_NAME + 1];
        uint32_t n0, k, before, free0;
        int rc, moved;
        for (k = 0; zxlib.n > 0 && k < 40u; k++) {    /* (a fresh area: five files of 40 KB, every other deleted) */
            zxlib_delete(0);
        }
        for (k = 0; k < 7u; k++) {
            char name[24];
            snprintf(name, sizeof name, "PART%u.TAP", k);
            fill(200u + k, 40000u);
            upload(ZXLIB_TAPE, 40000u, name, 0);
        }
        zxlib_delete((uint32_t)find("PART1.TAP"));
        zxlib_delete((uint32_t)find("PART3.TAP"));
        zxlib_delete((uint32_t)find("PART5.TAP"));
        free0 = zxlib_free_kb();
        fill(300, 150000u);
        rc = zxlib_begin(ZXLIB_TAPE, 150000u, "BIG2.TAP");
        check(rc == ZXLIB_NOROOM && free0 * 1024u > 150000u + 4096u, "in pieces: the room is there, not in a row");
        n0 = zxlib.n;
        for (k = 0; k < n0; k++)
            memcpy(order[k], zxlib.f[k].name, sizeof order[k]);
        before = faults;
        fail_live = 1;                                /* (the first move's old copy not deleted: a power cut) */
        moved = zxlib_compact();
        fail_live = 0;
        restart();
        moved = zxlib_compact();
        restart();
        rc = 1;
        for (k = 0; k < n0 && k < zxlib.n; k++)
            if (strcmp(order[k], zxlib.f[k].name))
                rc = 0;
        for (k = 0; k < zxlib.n; k++) {
            unsigned p;
            if (sscanf(zxlib.f[k].name, "PART%u.TAP", &p) == 1) {
                fill(200u + p, 40000u);
                if (memcmp(zxlib_data(k), data, 40000u))
                    rc = 0;
            }
        }
        check(moved >= 0 && zxlib.n == n0 && rc && faults == before, "compacted (a power cut in a move too): the same files, bytes and order");
        fill(300, 150000u);
        rc = upload(ZXLIB_TAPE, 150000u, "BIG2.TAP", 0);
        check(rc == 0 && !memcmp(zxlib_data((uint32_t)find("BIG2.TAP")), data, 150000u), "then the big one fits in a row");
    }
    {   /* room made where moving down cannot: R1 [10 free][F1 20][10 free][F2 20][17 free], R2 empty; a 30-block file:
           F2 moved into R2 (down-only compaction leaves 17 at most in a row) */
        uint32_t k, nb30 = 30u * 4096u - ZXLIB_HEAD;
        int rc, ok = 1;
        while (zxlib.n)
            zxlib_delete(0);
        fill(501, 20u * 4096u - ZXLIB_HEAD); upload(ZXLIB_TAPE, 20u * 4096u - ZXLIB_HEAD, "F1.TAP", 0);
        zxlib_move((uint32_t)find("F1.TAP"), 10u);   /* (placed by hand: uploads keep big runs whole) */
        fill(503, 20u * 4096u - ZXLIB_HEAD);
        up_extra = (const uint8_t *)"F2's own header bytes (a snapshot's tape)";
        up_extra_n = 42u;
        upload(ZXLIB_TAPE, 20u * 4096u - ZXLIB_HEAD, "F2.TAP", 0);
        zxlib_move((uint32_t)find("F2.TAP"), 40u);
        rc = zxlib_begin(ZXLIB_TAPE, nb30, "BIG3.TAP");
        zxlib_compact();
        k = zxlib_room(30u);
        printf("room in pieces: %u KB free, %u KB the most in a row; moving down only: %s\n", zxlib_free_kb(),
               zxlib_largest_kb(), k < ZXLIB_BLOCKS ? "room" : "no room");
        check(rc == ZXLIB_NOROOM && k == ZXLIB_BLOCKS, "in pieces where moving down cannot help: 30 blocks wanted, 17 in a row");
        rc = zxlib_make_room(30u);
        restart();
        for (k = 0; k < 2u; k++) {       /* (the files moved are the same bytes) */
            int f = find(k ? "F2.TAP" : "F1.TAP");
            fill(501u + 2u * k, 20u * 4096u - ZXLIB_HEAD);
            if (f < 0 || memcmp(zxlib_data((uint32_t)f), data, 20u * 4096u - ZXLIB_HEAD))
                ok = 0;
        }
        fill(505, nb30);
        check(rc == 0 && ok && upload(ZXLIB_TAPE, nb30, "BIG3.TAP", 0) == 0 &&
              !memcmp(zxlib_data((uint32_t)find("BIG3.TAP")), data, nb30),
              "room made by moving a file out of the way, into the other region: the 30 blocks fit");
        {
            const uint8_t *x = zxlib_extra_of((uint32_t)find("F2.TAP")), *y = zxlib_extra_of((uint32_t)find("F1.TAP"));
            check(find("F2.TAP") >= 0 && x && !memcmp(x, "F2's own header bytes (a snapshot's tape)", 42) &&
                  x[42] == 0xFFu && y && y[0] == 0xFFu,
                  "a file's own header bytes (zxlib_extra) kept through two moves; another file's left 0xFF");
        }
    }
    {   /* placement: a big file (more than the second region) at the first region's end, small ones into the tightest
           runs (the second region first): after THE_LAST and four small tapes, 33 blocks still fit in a row */
        uint32_t k, sizes[4] = {29277u, 24970u, 34343u, 555u};
        while (zxlib.n)
            zxlib_delete(0);
        for (k = 0; k < 4u; k++) {
            char name[16];
            snprintf(name, sizeof name, "SMALL%u.TAP", k);
            fill(600u + k, sizes[k]);
            upload(ZXLIB_TAPE, sizes[k], name, 0);
        }
        fill(610, 118898u);
        upload(ZXLIB_TAPE, 118898u, "THE_LAST.TAP", 0);
        k = (uint32_t)find("THE_LAST.TAP");
        printf("placement: THE_LAST at blocks %u-%u (the first region ends at %u); %u KB the most in a row\n",
               zxlib.f[k].first, zxlib.f[k].first + zxlib.f[k].blocks - 1u, ZXLIB_B1 - 1u, zxlib_largest_kb());
        fill(611, 131182u);
        check(zxlib.f[k].first + zxlib.f[k].blocks == ZXLIB_B1 && upload(ZXLIB_SNAP, 131182u, "saved128.z80", 0) == 0,
              "placement: a big file at the first region's end, small ones packed: a 128K snapshot still fits");
    }
    check(zxlib_begin(ZXLIB_TAPE, 0, "X") == ZXLIB_BAD && zxlib_begin(ZXLIB_PRN + 1u, 10, "X") == ZXLIB_BAD &&
          zxlib_begin(ZXLIB_SNAP, 400000u, "X") == ZXLIB_BAD, "an empty file, an unknown kind, one too big: refused");
    {                                   /* the app's settings (kind 3): the newest, yet listed last and not shown */
        static const uint8_t s[16] = "ZXFMSET1\1\0\2\0";
        uint32_t n0 = zxlib.n, sh0 = zxlib.shown;
        int ok = !zxlib_begin(ZXLIB_SET, sizeof s, "SETTINGS") && !zxlib_write(s, sizeof s) && !zxlib_end();
        zxlib_mount();
        check(ok && zxlib.n == n0 + 1u && zxlib.shown == sh0 && zxlib.f[zxlib.n - 1u].kind == ZXLIB_SET &&
              !memcmp(zxlib_data(zxlib.n - 1u), s, sizeof s), "the settings' file: kept, listed last, not shown");
    }
    printf("the flash: %u erases, %u programs, %u faults\n", erases, progs, faults);
    check(faults == 0, "no program over bits not erased, nothing outside the user area");
    printf(fails ? "library (host): %u FAILED\n" : "library (host): ok\n", fails);
    return fails ? 1 : 0;
}
