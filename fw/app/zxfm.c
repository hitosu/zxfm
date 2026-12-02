/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxfm.c: ZX/FM, the 48K and the 128K: the app on the device layer (plat.h, app.h). The machine runs in the audio context a half
 * at a time (zxlive.h), its beeper into the half's samples; the main loop draws each new frame (the border's lines
 * above and below, the picture in FIT), the toasts in the bottom strip and GLO's menu over the picture, in ZX/FM's
 * own font; the FM-1's controls are the default map (specs/input.md); SysEx carries what the computer sends.
 *
 * SysEx (F0 7D 50 54 5A cmd ... F7; answers the same head):
 *   01            the state: a line of text (the frame, PC, the tape, TYPE)
 *   10 text       TYPE (7-bit text; "\n" ENTER)                      11 key down   key down (0) or up (1), a key's number
 *   12            RESET                                              13            AUTOLOAD: LOAD "" and ENTER typed
 *                                                                    (the 128K: from its menu, Tape Loader)
 *   14 m          the machine: 0 the 48K, 1 the 128K (a reset)       15            GLO tapped
 *   16 b ms(2)    a button (plat.h's B_*) held ms (60 at least)      17 k n        a knob (K_*) turned n clicks (7-bit signed)
 *   18 n ms(2)    a note key (0 F3 .. 26 G5) held ms (60 at least)    19 d          the joystick held (Kempston's bits)
 *   20 kind size(3)  an upload begins: kind 1 a tape (.tap), 2 a snapshot (.sna, .z80); its size in bytes, 7 bits a
 *                 byte, low first                                    21 seq(2) data  a piece: 448 bytes, 8-to-7 packed
 *   22            the upload ends: the tape inserted, or the snapshot loaded; the answer says how it went
 *   30 i(2)       the frame read back: piece i of its 6,960 bytes (the picture, the border's 24 + 24 lines), 448 a
 *                 piece, packed
 *   31 i(2)       the LCD's picture as drawn (the overlays with it): piece i of its 115,200 bytes (240 x 240 RGB565,
 *                 low byte first), 448 a piece, packed
 *   32 i(2)       the machine as a .z80 (version 3, pages not coded): piece i, 448 a piece, packed; the machine
 *                 stands from piece 0 to the last (or 3 s without a request) */
#include <stdint.h>
#include <string.h>
#include "plat.h"
#include "app.h"
#include "eng/juno/juno.h"

volatile juno_mark_t juno_mark PLAT_NOINIT;   /* (the device's freeze record reads it: the Juno-106's, none here) */
static PLAT_SPARE __attribute__((used)) uint32_t zx_spare32[24576u / 4u];   /* the spare zone's own 24 KB */

#define ZX_POOL PLAT_POOL
#define ZX_NO_BENCH
#define ZX_LIVE
#define ZX_PAGES 12                      /* the 128K's pages too, the +3's ROMs 2 and 3 */
#define ZXAY_FN PLAT_C2                  /* the AY's renderer in core 2's room */
#define ZXAY_RO PLAT_C2_RO
static void ay_job(uint32_t j) PLAT_C2;  /* (below: the AY's half, on core 2 or core 1) */
static uint32_t c2_takes;                /* core 2 takes this half's job (plat_c2_half, at the half's start) */
#define ZXL_AY_RENDER(i) do { if (c2_takes) plat_c2_post(ay_job, (i)); else PLAT_FAR(ay_job)(i); } while (0)
static uint32_t half_t0;                 /* plat_us() at the half's start (FAST: the time left) */
/* FAST FORWARD (the TAPE overlay's SEL): INSTANT and the machine as fast as it goes, for this load only: the mode TAPE
 * LOADS says kept here and put back when the tape has been quiet 2 s (no signal running, no block taken) */
static volatile uint32_t ff_on;
static uint32_t ff_ms, ff_loaded;
static uint8_t ff_real, ff_heard, ff_snd;
#if PLAT_WORK_TIMED
/* FAST: one more half's T-states while the half's time so far and one more such run stay under 4.3 ms of its 5.8 (a
 * run with a frame's end in it costs more than the mean: 4.8 overran now and then) */
static int fast_more(uint32_t k)
{
    uint32_t e = plat_us() - half_t0;
    if (ff_on)                           /* (FAST FORWARD: as much of the half as it gives, silent) */
        return k < 32u && e + e / (k + 1u) < 4800u;
    return k < 8u && e + e / (k + 1u) < 4300u;
}
#define ZXL_FAST(k) fast_more(k)
#else
#define ZXL_FAST(k) ((k) < 4u)           /* (a platform whose clock stands still inside a half: 5x) */
#endif
#include "zx/zx48.h"
#include "zx/zxscreen.h"
#include "zx/zxbeep.h"
#include "zx/zxay.h"
#include "zx/zxkeys.h"
#include "zx/zxmap.h"
#include "zx/zxmap_base.h"
#include "zx/zxtape.h"
#include "zx/zxos.h"                     /* ZX/FM's own ROM: its hand-overs */
#include "zx/zxsnap.h"
#include "zx/zxlib.h"
#include "zx/zxlive.h"
#include "zx/zxrom.h"                    /* the machines' ROMs, from the library (none is part of ZX/FM) */
#include "zxfm_font.h"                   /* zxfm_font[768]: ZX/FM's font, 96 glyphs from ' ' */

static int32_t ts_out[ZXB_N], ts_side[ZXB_N];   /* (TurboSound's second chip's half, added in) */
static void ay_job(uint32_t j)           /* the AY's writes of a half into its samples (core 2's room: calls only there) */
{
    uint32_t c, k, n = zx.ts_on ? 2u : 1u;
    for (c = 0; c < n; c++)              /* (one renderer: core 2's room is small) */
        zxay_half(c ? &zxl.ay2 : &zxl.ay, zxl.ay_ev[j], zxl.ay_n[j], c ? ts_out : zxl.ay_out[j], c ? ts_side : zxl.ay_side[j]);
    if (n > 1u)
        for (k = 0; k < ZXB_N; k++) {
            zxl.ay_out[j][k] += ts_out[k];
            zxl.ay_side[j][k] += ts_side[k];
        }
}

/* ------------------------------------------------------------- the sound --- */
static void (*audio_out)(const int32_t *lr, int at, int n);
static volatile uint8_t muted;
void app_audio_out(void (*out)(const int32_t *lr, int at, int n)) { audio_out = out; }
/* USB audio (the device layer's, an input on the computer): the half's mix, the same as the speaker's (stereo when
 * SOUND is STEREO ABC, silent when MUTED), handed over in its blocks of 64 frames (uac.h's UA_BLK) */
static void (*audio_usb)(const int32_t *lr, const int16_t *click, int n);
void app_audio_usb(void (*usb)(const int32_t *lr, const int16_t *click, int n)) { audio_usb = usb; }

void app_audio(int16_t *lr, int frames)
{
    static int16_t s[ZXB_N];
    static int32_t o[2 * ZXB_N];
    int i;
    half_t0 = plat_us();
    c2_takes = (uint32_t)plat_c2_half();
    zxl_half(s);
    if (frames > ZXB_N)
        frames = ZXB_N;
    for (i = 0; i < frames; i++) {       /* (mono: both alike; ABC stereo: the AY's difference added and taken away) */
        int32_t l = s[i] + zxl.side[i], r = s[i] - zxl.side[i];
        o[2 * i] = muted ? 0 : l > 32767 ? 32767 : l < -32768 ? -32768 : l;
        o[2 * i + 1] = muted ? 0 : r > 32767 ? 32767 : r < -32768 ? -32768 : r;
    }
    if (lr) {
        for (i = 0; i < 2 * frames; i++)
            lr[i] = (int16_t)o[i];
        return;
    }
    if (audio_usb)
        for (i = 0; i < frames; i += 64)
            audio_usb(o + 2 * i, 0, frames - i < 64 ? frames - i : 64);
    if (muted || !audio_out)
        return;                          /* (the half stays silent: the device clears it first) */
    audio_out(o, 0, frames);
}

/* ----------------------------------------------------------- the screen --- */
static uint16_t band[240u * 24u] PLAT_POOL;   /* a band of the LCD's rows, made before they go out */
static uint32_t lcd_hash[240];           /* each LCD row's hash as sent: a row goes out only when its hash changed */
#define C_TEXT zx_pal[15]
#define C_DIM zx_pal[5]
#define C_HI zx_pal[14]
#define C_BOX zx_pal[1]

static char toast[31];
static uint32_t toast_until;             /* plat_ms(): 0 none */
static void say_for(const char *s, uint32_t ms)
{
    uint32_t i;
    for (i = 0; i < 30u && s[i]; i++)
        toast[i] = s[i];
    toast[i] = 0;
    toast_until = plat_ms() + ms;
    if (!toast_until)
        toast_until = 1;
}
static void say(const char *s) { say_for(s, 2000u); }

static uint32_t machine = ZXK_48K;       /* the machine chosen (ZXK_*; a snapshot of another changes it) */
static uint32_t own_rom;                 /* the machine runs ZX/FM's own ROM: its owner's ROMs are not in the library */
static uint32_t unk_said, unk_base;      /* a program entered the ROM where ZX/FM's has nothing (zxos.unknown_n past
                                          * unk_base): said once a reset */
static uint32_t rom_pref;                /* MACHINE's ROM row: 0 the owner's when there, 1 ZX/FM's always */
static uint32_t rom_lacks(uint32_t m);   /* (below: machine m's first ROM missing, 1 + ZXR_*; 0 none) */
static const char *const KIND[ZXK_N] = {"48K", "128K", "+2", "PENTAGON", "+2A/+3", "16K"};
static const char *const KIND_TITLE[ZXK_N] = {"ZX/FM  48K", "ZX/FM  128K", "ZX/FM  +2", "ZX/FM  PENTAGON", "ZX/FM  +2A/+3",
                                              "ZX/FM  16K"};
static const uint8_t MACH_ORDER[ZXK_N] = {ZXK_16K, ZXK_48K, ZXK_128K, ZXK_PLUS2, ZXK_PENT, ZXK_PLUS3};   /* (MACHINE's list) */
/* GLO's menu: GLO opens it (its top, on the row picked last there) and closes it; SELECT picks a row, K1 or ALGORITHM
 * (the two alike) change a value row's value (a step a click, stopping at both ends: short settings, harmless and seen at
 * once), EDIT runs an action (most close the menu, the machine going on; DELETE keeps it open), REC opens a submenu (a
 * row with > at its right) and GLO goes back from it; three hint lines say so. Eight rows show; a longer list scrolls
 * (^ and v in the title). The top is an index of submenus; a choice that resets (the machine) or of many (the files,
 * the maps) is a list, a row each, EDIT taking the one picked; a file's row also opens its own actions (REC). */
enum { M_RESET, M_AUTOLOAD, M_FILES, M_TAPES, M_MACHINE, M_JOY, M_SOUND, M_SCREEN,
       M_FILE, M_LOAD, M_DELETE, M_BLOCKS, M_REWIND, M_PLAY, M_TAPE, M_FIT, M_FILTER, M_GLOW, M_PAL, M_TS, M_SOUNDS,
       M_EJECT, M_KEYS, M_MAP, M_MAPS, M_CHIP, M_NEWDISK,
       M_DISK, M_SNAPS, M_SSAVE, M_SLOAD, M_SLOT, M_SLOTS, M_REC, M_MACH, M_MAPI, M_FACT, M_NMI, M_FAST, M_PAUSE, M_ROMI,
       M_ROMS, M_PRN, M_MACROS, M_MREC, M_MACI, M_MACT, M_MPLAY, M_MKEY, M_MDEL, M_SPEED, M_N };
#define M_SUB(m) ((m) == M_FILES || (m) == M_TAPES || (m) == M_DISK || (m) == M_SNAPS || (m) == M_MACHINE || \
                  (m) == M_KEYS || (m) == M_SOUNDS || (m) == M_SCREEN || (m) == M_MAP || (m) == M_FILE || \
                  (m) == M_MACROS || (m) == M_MACI)
                                         /* a submenu's row (REC opens it; a file's row: its actions) */
#define M_VALUE(m) ((m) == M_PLAY || (m) == M_TAPE || (m) == M_REC || (m) == M_SLOT || (m) == M_JOY || (m) == M_SOUND || \
                    ((m) >= M_FIT && (m) <= M_TS) || (m) == M_CHIP || (m) == M_FAST || (m) == M_PAUSE || (m) == M_PRN || \
                    (m) == M_SPEED)
                                         /* a value row (K1 / ALGORITHM) */
#define M_ACTION(m) (!M_VALUE(m) && (!M_SUB(m) || (m) == M_FILE || (m) == M_MACI))   /* EDIT runs it (a file's row:
                                         * loads it; a macro's: plays it) */
static const char *const MENU[M_N] = {"RESET", "AUTOLOAD", "FILES", "TAPE", "MACHINE", "JOYSTICK", "OUTPUT", "SCREEN",
                                      "FILE", "LOAD", "DELETE", "TAPES AND BLOCKS",
                                      "TAPE TO ITS START", "TAPE SIGNAL", "TAPE LOADS", "FIT", "FILTER", "AFTERGLOW",
                                      "PALETTE", "TURBOSOUND", "SOUND", "EJECT THE DISK", "KEYS", "MAP", "MAPS", "CHIP", "NEW DISK",
                                      "DISK", "SNAPSHOTS", "SAVE", "LOAD", "SLOT", "ALL SLOTS", "RECORDING", "", "", "",
                                      "NMI", "FAST", "PAUSE", "", "ROMS", "ZX PRINTER", "MACROS", "RECORD", "", "", "PLAY",
                                      "GIVE IT A KEY", "DELETE", "SPEED"};
static const uint8_t MENU_TOP[] = {M_FILES, M_TAPES, M_DISK, M_SNAPS, M_MACHINE, M_KEYS, M_SOUNDS, M_SCREEN};
static const uint8_t MENU_KEYS[] = {M_MAP, M_JOY, M_MAPS, M_MACROS};
static const uint8_t MENU_MACT[] = {M_MPLAY, M_MKEY, M_MDEL};   /* (a recorded macro's actions) */
static const uint8_t MENU_SOUND[] = {M_SOUND, M_CHIP, M_TS};
static const uint8_t MENU_SCREEN[] = {M_FIT, M_FILTER, M_GLOW, M_PAL};
static const uint8_t MENU_TAPES[] = {M_AUTOLOAD, M_BLOCKS, M_REWIND, M_PLAY, M_TAPE, M_REC};
static const uint8_t MENU_DISK[] = {M_EJECT, M_NEWDISK};
static const uint8_t MENU_SNAPS[] = {M_SSAVE, M_SLOAD, M_SLOT, M_SLOTS};
static const uint8_t MENU_FACT[] = {M_LOAD, M_DELETE};
static const uint8_t MENU_MACH[] = {M_RESET, M_NMI, M_FAST, M_SPEED, M_PAUSE, M_PRN};
#define SPEED_N 6u                       /* (MACHINE > SPEED's values) */
static const uint16_t SPEED_PCT[SPEED_N] = {50, 75, 100, 125, 150, 200};
static const char *const SPEED_TXT[SPEED_N] = {"50%", "75%", "100%", "125%", "150%", "200%"};   /* (MACHINE's rows after the machines) */
static uint32_t menu_open, menu_sub = M_N, menu_at, menu_top;   /* the list open (its submenu; M_N the top), the row
                                          * picked in it, the first row shown */
static uint32_t menu_depth, menu_st[3][3];   /* the lists above the one open: (submenu, row, first row shown) */
static uint32_t menu_mac;                /* the macro whose actions are open (M_MACT): zxm.macro's, */
static char menu_mac_name[ZXM_NAME];     /* and its name: found again by it (the maps may be read again meanwhile) */
static uint32_t menu_mac_now(void)       /* that macro's index now; zxm.nmacro when it is gone */
{
    uint32_t i, k;
    for (i = 0; i < zxm.nmacro; i++) {
        for (k = 0; k < ZXM_NAME && zxm.macro[i].name[k] == menu_mac_name[k] && menu_mac_name[k]; k++)
            ;
        if (k == ZXM_NAME || (zxm.macro[i].name[k] == menu_mac_name[k]))
            return i;                    /* (the same to the end of both) */
    }
    return zxm.nmacro;
}
static uint32_t mine_list(uint32_t k, uint32_t *idx);   /* (below: MY MACROS's macros) */
static uint32_t menu_file;               /* the file whose actions are open (M_FACT): the library's file */
static uint32_t menu_arg;                /* the row picked's own: its file, machine or map (menu_item) */
static uint32_t map_n;                   /* (below, with the maps) */
static const uint8_t *menu_list(uint32_t *n)   /* a fixed list's rows */
{
    switch (menu_sub) {
    case M_TAPES: *n = sizeof MENU_TAPES; return MENU_TAPES;
    case M_DISK: *n = sizeof MENU_DISK; return MENU_DISK;
    case M_SNAPS: *n = sizeof MENU_SNAPS; return MENU_SNAPS;
    case M_SCREEN: *n = sizeof MENU_SCREEN; return MENU_SCREEN;
    case M_SOUNDS: *n = sizeof MENU_SOUND; return MENU_SOUND;
    case M_KEYS: *n = sizeof MENU_KEYS; return MENU_KEYS;
    case M_FACT: *n = sizeof MENU_FACT; return MENU_FACT;
    case M_MACT: *n = sizeof MENU_MACT; return MENU_MACT;
    default: *n = sizeof MENU_TOP; return MENU_TOP;
    }
}
static uint32_t menu_rows(void)          /* the list open: its rows */
{
    uint32_t n;
    switch (menu_sub) {
    case M_FILES: return zxlib.shown ? zxlib.shown : 1u;   /* (none: one row, NO FILES) */
    case M_MACHINE: return ZXK_N + sizeof MENU_MACH + 2u;   /* (the machines, RESET ... PAUSE, the two ROMs' rows) */
    case M_MAP: return map_n ? map_n : 1u;
    case M_MACROS: return 1u + mine_list(0, 0);   /* (RECORD, then MY MACROS's macros) */
    default: menu_list(&n); return n;
    }
}
static uint32_t menu_row(uint32_t k, uint32_t *arg)   /* row k of the list open: its item (M_*), its own in *arg */
{
    uint32_t n;
    const uint8_t *l;
    *arg = k;
    switch (menu_sub) {
    case M_FILES: return M_FILE;
    case M_MACHINE:
        if (k < ZXK_N) {
            *arg = MACH_ORDER[k];
            return M_MACH;
        }
        if (k - ZXK_N >= sizeof MENU_MACH) {   /* (the ROMs' rows: the owner's, ZX/FM's) */
            *arg = k - ZXK_N - sizeof MENU_MACH;
            return M_ROMI;
        }
        return MENU_MACH[k - ZXK_N];
    case M_MAP: return M_MAPI;
    case M_MACROS:
        if (!k)
            return M_MREC;
        *arg = 0;
        mine_list(k - 1u, arg);
        return M_MACI;
    default:
        l = menu_list(&n);
        *arg = 0;
        return l[k < n ? k : 0];
    }
}
static uint32_t menu_item(void)          /* the row picked: its item (M_*), its own in menu_arg */
{
    return menu_row(menu_at, &menu_arg);
}
static const char *menu_value(uint32_t m);   /* (below, with the values) */
static const char *menu_label(uint32_t m, uint32_t arg);   /* (below: a row's name) */
static const char *menu_mark(uint32_t m, uint32_t arg);    /* (below: IN USE at a list's row in use) */
static uint32_t fn_run(uint32_t f);      /* (below: a function an input fired) */
static uint32_t user_pause;              /* PAUSE: the machine stands till the next */
static uint32_t fmt_dec(char *d, uint32_t v);
/* the TAPE overlay (PLAY): the library's tapes (the one in first), the picked one's blocks with data (zxtape.h's list:
 * > marks the one the tape stands at); SELECT the tape, ALGORITHM or K1 the block, PLAY puts it in at that block (no
 * reset; its signal stopped, a loader starts it), EDIT AUTOLOADs from that block, GLO closes */
#define OV_MAX 255u
static uint32_t ov_open, ov_tape, ov_tn, ov_block, ov_top, ov_n;
static uint32_t sov_open, sov_mode, sov_at;   /* the SNAPSHOT overlay: open, its mode (0 SAVE, 1 LOAD, 2 DELETE), the
                                          * slot picked (0-7) */
static uint32_t snap_cur = 1;            /* the current slot (1-8): SAVE's and SEL's */
static uint8_t sov_scr[6912];            /* the picked slot's screen (sov_pick), its machine (ZXK_*; -1: none) */
static int32_t sov_scr_m = -1;
static uint32_t snap_freeze;             /* a press of SAVE or SEL not yet told a tap or a hold: the machine stands */
static int32_t slot_file(uint32_t n);    /* (below) */
static void slot_name(uint32_t n, char *out);
static uint32_t prog_name(char *out);
static uint32_t ov_res_play, ov_res_manual, ov_res_ear, ov_res_skip;   /* the signal as the overlay found it (stopped
                                          * while it is open): GLO, SEL on that block, go on from the very pulse */
static uint8_t ov_t[ZXLIB_BLOCKS];       /* the tapes listed: the library's files (zxlib.f's indexes) */
static uint32_t ov_at[OV_MAX];           /* the picked tape's blocks: their places */
static uint32_t tape_addr;               /* the tape inserted: its file's place in the library (0 none) */
static uint32_t disk_addr;               /* the disk in drive A: its file's place in the library (0 none) */
static char snap_name[ZXLIB_NAME + 1];   /* the snapshot loaded last: its file's name ("" none; a reset forgets it): the
                                          * program's name when no tape or disk is in (by name: its file may be replaced or
                                          * moved) */
static int disk_machine(void)            /* the machine running reads the disk in: a +2A / +3's, or a Pentagon's TR-DOS
                                          * disk (.trd, .scl) */
{
    return zx.kind == ZXK_PLUS3 ? !zx_fdc.wd : zx.kind == ZXK_PENT && zx_fdc.wd && zx.beta_on;
}
static char prog_keep[ZXLIB_NAME + 1];   /* the program's tape while another tape is in, put in with no reset as the
                                          * program ran (a song for a tracker, a game's side B): its name; "" none */
static uint32_t prog_key(void)           /* the program in: the tape's place (the program's kept tape's name's CRC), the
                                          * disk's in a +2A / +3's drive, the snapshot's name's CRC; 0 none */
{
    uint32_t n;
    for (n = 0; prog_keep[n]; n++)
        ;
    if (n)
        return zxlib_crc(0, (const uint8_t *)prog_keep, n) | 2u;
    if (tape_addr)
        return tape_addr;
    if (disk_addr && disk_machine())
        return disk_addr;
    for (n = 0; snap_name[n]; n++)
        ;
    return n ? zxlib_crc(0, (const uint8_t *)snap_name, n) | 1u : 0u;
}
static void snap_named(const char *name) /* the snapshot loaded last */
{
    prog_keep[0] = 0;
    memcpy(snap_name, name, sizeof snap_name);
    snap_name[ZXLIB_NAME] = 0;
}
#define MENU_ROW 17u                     /* an item's rows (a row, then its text 16) */
#define MENU_VIS 8u                      /* the rows shown at once */
#define MENU_HINT (24u + MENU_VIS * MENU_ROW + 4u)   /* the hints' three lines (8 rows each, 2 between), from the box's top */
#define MENU_H (MENU_HINT + 30u)
#define MENU_Y (116u - MENU_H / 2u)      /* the box's top: centred on the picture, clear of the toast's strip */
#define C_OFF ZX_RGB(0x80, 0x80, 0xE0)    /* a hint that does nothing on the row picked */
static volatile uint32_t glo_req;        /* GLO tapped from SysEx (15): the main loop takes it as a press */
static volatile uint32_t sim_btn, sim_until;   /* a button held from SysEx (16) until plat_ms() reaches sim_until */
static volatile int32_t sim_knob[K_COUNT];     /* knob clicks from SysEx (17), taken at the next pass */
static volatile uint32_t sim_note, sim_note_until;   /* a note key held from SysEx (18) until plat_ms() reaches it */

static void text_row(const char *s, uint32_t py, uint32_t sy, uint16_t ink, uint16_t paper, uint32_t x0, uint16_t *out)
{
    char l[31];
    uint32_t k = 0, i, w;
    uint16_t tmp[240];
    while (s[k] && k < 30u - x0 / 8u) {
        l[k] = s[k];
        k++;
    }
    l[k] = 0;
    zx_text_row(zxfm_font, l, py, sy, ink, paper, 0, tmp);
    w = k * 8u;
    for (i = 0; i < w && x0 + i < 240u; i++)
        out[x0 + i] = tmp[i];
}

/* the boxes (GLO's menu, the TAPE and SNAPSHOT overlays) in the 128's menu's look: a black title bar, its four colour
 * stripes at the right, the rows on white in a thin black frame, the one picked on cyan */
#define BOX_PAPER zx_pal[15]
#define BOX_INK zx_pal[0]
#define BOX_PICK zx_pal[13]
#define BOX_VAL zx_pal[1]                  /* a value, a submenu's > */
#define BOX_MARK zx_pal[2]                 /* how far the tape is into its block */
#define BOX_KEY zx_pal[1]                  /* a hint's key */
#define BOX_OFF ZX_RGB(0xA8, 0xA8, 0xA8)   /* a hint that does nothing on the row picked; an empty slot */
#define BOX_BAR 22u                        /* the title bar's rows (its text 4-19) */
static void bar_row(uint32_t ry, uint32_t h, uint32_t x0, uint32_t x1, uint16_t *row)   /* a title bar's row ry of h, x0
                                          * to x1: black, the 128's four stripes at its right end */
{
    static const uint8_t STRIPE[6] = {0, 10, 14, 12, 13, 0};   /* (black, red, yellow, green, cyan, black: bright) */
    uint32_t i;
    for (i = x0; i < x1; i++)
        row[i] = zx_pal[0];
    for (i = 0; i < 64u; i++) {          /* (slanted as the 128's, one pixel a row, 10 wide: the lowest row's from i 0) */
        int32_t v = (int32_t)(i + ry + 1u + 10u) - (int32_t)h;
        uint32_t band = v < 0 ? 0u : (uint32_t)v / 10u;
        row[x1 - 64u + i] = zx_pal[STRIPE[band < 6u ? band : 5u]];
    }
}
static void box_row(uint32_t ry, uint16_t *row)   /* the box's row ry (from its top), behind its text */
{
    uint32_t i;
    if (ry < BOX_BAR) {
        bar_row(ry, BOX_BAR, 16u, 224u, row);
        return;
    }
    for (i = 17u; i < 223u; i++)
        row[i] = BOX_PAPER;
    row[16] = row[223] = BOX_INK;
    if (ry == MENU_H - 1u)
        for (i = 16u; i < 224u; i++)
            row[i] = BOX_INK;
}

static void menu_hint(const char *key, const char *what, uint32_t py, uint32_t x0, int on, uint16_t *row)
{
    text_row(key, py, 1, on ? BOX_KEY : BOX_OFF, BOX_PAPER, x0, row);
    text_row(what, py, 1, on ? BOX_INK : BOX_OFF, BOX_PAPER, x0 + ((uint32_t)strlen(key) + 1u) * 8u, row);
}

static uint32_t keys_until, keys_held;   /* the keys' picture shown (till a key is pressed; 0 none); the note keys held */
static void keys_row(uint32_t y, uint16_t *row);   /* (below, with the map) */

/* the overlays on row y (the keys' picture or the toast at the foot, the menu's box over the picture) */
static void maps_row(uint32_t y, uint16_t *row);   /* (below) */
static uint32_t maps_open;
static void pv_row(uint32_t y, uint16_t *row);     /* (below: the printout viewer) */
static uint32_t pv_open;
static void overlay_row(uint32_t y, uint16_t *row)
{
    uint32_t i;
    if (pv_open) {                       /* the printout viewer: the whole screen */
        pv_row(y, row);
        return;
    }
    if (maps_open) {                     /* the MAPS screen: the whole screen */
        maps_row(y, row);
        return;
    }
    if (keys_until && !menu_open && !ov_open && y >= 168u) {   /* (the menu, opened meanwhile, over it) */
        keys_row(y, row);
        return;
    }
    if (toast_until && y >= 220u && y < 236u) {
        uint32_t n = (uint32_t)strlen(toast), x0 = n * 8u < 240u ? (240u - n * 8u) / 2u : 0;
        for (i = 0; i < 240u; i++)
            row[i] = zx_pal[0];
        text_row(toast, y - 220u, 2, C_TEXT, zx_pal[0], x0, row);
    }
    if (menu_open && y >= MENU_Y && y < MENU_Y + MENU_H) {
        uint32_t ry = y - MENU_Y, n = menu_rows();
        box_row(ry, row);
        if (ry >= 4u && ry < 20u) {      /* the title: ZX/FM and the model, the submenu's name, or the file's */
            char t[21];
            const char *s = menu_sub == M_FACT ? zxlib.f[menu_file].name : menu_sub == M_MACT ? menu_mac_name :
                            menu_sub != M_N ? MENU[menu_sub] :
                            KIND_TITLE[machine < ZXK_N ? machine : 0u];
            for (i = 0; i < 13u && s[i]; i++)   /* (as much as fits before ^ v and the stripes) */
                t[i] = s[i];
            t[i] = 0;
            text_row(t, ry - 4u, 2, C_TEXT, zx_pal[0], 24, row);
            if (menu_top)                /* (rows above, rows below: the list scrolls) */
                text_row("^", ry - 4u, 2, C_HI, zx_pal[0], 136, row);
            if (menu_top + MENU_VIS < n)
                text_row("v", ry - 4u, 2, C_HI, zx_pal[0], 144, row);
        } else if (ry >= 24u && ry < MENU_HINT - 4u) {   /* the rows: a name; a value, or > for a submenu, at the right */
            uint32_t k = menu_top + (ry - 24u) / MENU_ROW, r = (ry - 24u) % MENU_ROW;
            if (k < n && r >= 1u && r < 17u) {
                uint32_t arg, m = menu_row(k, &arg), right = 208u;
                int sel = k == menu_at;
                uint16_t paper = sel ? BOX_PICK : BOX_PAPER;
                const char *v = M_VALUE(m) ? menu_value(m) : menu_mark(m, arg);
                char lb[25];
                const char *s = menu_label(m, arg);
                if (sel)
                    for (i = 17u; i < 223u; i++)
                        row[i] = paper;
                if (*v)
                    right = 216u - (uint32_t)strlen(v) * 8u;
                for (i = 0; s[i] && 24u + (i + 1u) * 8u < right; i++)   /* (the label cut before the right's text) */
                    lb[i] = s[i];
                lb[i] = 0;
                text_row(lb, r - 1u, 2, BOX_INK, paper, 24, row);
                if (*v)
                    text_row(v, r - 1u, 2, BOX_VAL, paper, right, row);
                else if (M_SUB(m))
                    text_row(">", r - 1u, 2, BOX_VAL, paper, 208, row);
            }
        } else if (ry >= MENU_HINT && ry < MENU_HINT + 28u && (ry - MENU_HINT) % 10u < 8u) {   /* the hints */
            uint32_t py = (ry - MENU_HINT) % 10u, line = (ry - MENU_HINT) / 10u, m = menu_item();
            int val = M_VALUE(m), sub = M_SUB(m) && !(m == M_FILE && !zxlib.shown);
            if (line == 0) {
                menu_hint("SELECT", "ROW", py, 20, 1, row);
                menu_hint("K1/ALG", "VALUE", py, 120, val, row);
            } else if (line == 1) {
                menu_hint("EDIT", m == M_FILE && menu_arg < zxlib.shown && zxlib.f[menu_arg].kind == ZXLIB_PRN ? "SHOW" :
                          m == M_FILE || m == M_LOAD ? "LOAD" : m == M_MACH || m == M_MAPI || m == M_ROMI ? "PICK" :
                          m == M_MACI ? "PLAY" : "RUN", py,
                          20, M_ACTION(m) && !(m == M_FILE && !zxlib.shown), row);
                menu_hint("REC", "OPEN", py, 120, sub, row);
            } else
                menu_hint("GLO", menu_sub != M_N ? "BACK" : "CLOSE", py, 20, 1, row);
        }
    }
    if (sov_open && y >= MENU_Y && y < MENU_Y + MENU_H) {   /* the SNAPSHOT overlay */
        static const char *const MODE[3] = {"SAVE INTO", "LOAD FROM", "DELETE"};
        uint32_t ry = y - MENU_Y;
        box_row(ry, row);
        if (ry >= 4u && ry < 20u) {      /* its mode */
            text_row(MODE[sov_mode], ry - 4u, 2, C_TEXT, zx_pal[0], 24, row);
        } else if (ry >= 24u && ry < MENU_HINT - 4u) {   /* the 8 slots (> the current one, its number, its KB), the
                                                      * picked one's screen at half size beside them, its machine under it */
            uint32_t k = (ry - 24u) / MENU_ROW, r = (ry - 24u) % MENU_ROW;
            if (k < 8u && r >= 1u && r < 17u) {
                char t[16];
                uint32_t j = 0;
                int32_t f = slot_file(k + 1u);
                int sel = k == sov_at;
                uint16_t paper = sel ? BOX_PICK : BOX_PAPER;
                const char *s;
                if (sel)
                    for (i = 17u; i < 90u; i++)
                        row[i] = paper;
                t[j++] = k + 1u == snap_cur ? '>' : ' ';
                j += fmt_dec(t + j, k + 1u);
                t[j++] = ' ';
                if (f >= 0) {
                    j += fmt_dec(t + j, (zxlib.f[f].size + 1023u) / 1024u);
                    t[j++] = 'K'; t[j++] = 'B';
                } else
                    for (s = "EMPTY"; *s; )
                        t[j++] = *s++;
                t[j] = 0;
                text_row(t, r - 1u, 2, sel || f >= 0 ? BOX_INK : BOX_OFF, paper, 24, row);
            }
            if (ry < 24u + 96u) {        /* the picture: each pixel the mix of the 2 x 2 it covers */
                uint32_t ty = ry - 24u, y = ty * 2u, tx;
                const uint8_t *b0 = sov_scr + ((y & 0xC0u) << 5 | (y & 7u) << 8 | (y & 0x38u) << 2);
                const uint8_t *at = sov_scr + 6144u + (y >> 3) * 32u;
                for (tx = 0; tx < 128u; tx++) {
                    uint32_t c = tx >> 2, sh = 6u - (tx & 3u) * 2u, a = at[c], br = (a >> 3) & 8u, n;
                    uint32_t p0 = b0[c] >> sh & 3u, p1 = b0[c + 256u] >> sh & 3u;
                    if (sov_scr_m < 0) {
                        row[92u + tx] = zx_pal[0];
                        continue;
                    }
                    n = (p0 & 1u) + (p0 >> 1) + (p1 & 1u) + (p1 >> 1);
                    row[92u + tx] = (uint16_t)zx_mix(zx_pic[br | (a & 7u)], zx_pic[br | ((a >> 3) & 7u)], n * 4u);
                }
            } else if (ry >= 24u + 100u && ry < 24u + 116u) {   /* its machine */
                text_row(sov_scr_m >= 0 && sov_scr_m < (int)ZXK_N ? KIND[sov_scr_m] : "EMPTY", ry - 124u, 2,
                         sov_scr_m >= 0 ? BOX_VAL : BOX_OFF, BOX_PAPER, 92, row);
            } else if (ry >= 24u + 118u && ry < 24u + 134u) {   /* the program the slots are named after */
                char t[ZXLIB_NAME + 1];
                uint32_t k;
                if (!(k = prog_name(t))) {
                    t[0] = 'S'; t[1] = 'L'; t[2] = 'O'; t[3] = 'T';
                    k = 4;
                }
                if (k > 15u)
                    k = 15u;
                t[k] = 0;
                text_row(t, ry - 142u, 2, BOX_INK, BOX_PAPER, 92, row);
            }
        } else if (ry >= MENU_HINT && ry < MENU_HINT + 28u && (ry - MENU_HINT) % 10u < 8u) {
            uint32_t py = (ry - MENU_HINT) % 10u, line = (ry - MENU_HINT) / 10u;
            if (line == 0) {
                menu_hint("SELECT", "SLOT", py, 20, 1, row);
                menu_hint("K4", "MODE", py, 120, 1, row);
            } else if (line == 1) {
                menu_hint(sov_mode == 1u ? "ARP" : "SAVE", sov_mode == 0u ? "SAVE" : sov_mode == 1u ? "LOAD" : "DELETE",
                          py, 20, 1, row);
                menu_hint("EDIT", sov_mode == 0u ? "SAVE" : sov_mode == 1u ? "LOAD" : "DELETE", py, 120, 1, row);
            } else
                menu_hint("GLO", "CLOSE", py, 20, 1, row);
        }
    }
    if (ov_open && y >= MENU_Y && y < MENU_Y + MENU_H) {   /* the TAPE overlay */
        uint32_t ry = y - MENU_Y, fi = ov_t[ov_tape];
        const zxlib_file_t *f = &zxlib.f[fi];
        box_row(ry, row);
        if (ry >= 4u && ry < 20u) {      /* the tape's name; which of how many (before the stripes) */
            char t[24], c[12];
            uint32_t k, j, most;
            k = fmt_dec(c, ov_tape + 1u);
            c[k++] = '/';
            k += fmt_dec(c + k, ov_tn);
            c[k] = 0;
            text_row(c, ry - 4u, 2, C_HI, zx_pal[0], 152u - k * 8u, row);
            most = (152u - k * 8u - 8u - 24u) / 8u;
            for (j = 0; j < most && j < 17u && f->name[j]; j++)
                t[j] = f->name[j];
            t[j] = 0;
            if (f->name[j])                /* (cut: its extension first) */
                for (j = 0; t[j]; j++)
                    if (t[j] == '.' && j)
                        t[j] = 0;
            text_row(t, ry - 4u, 2, C_TEXT, zx_pal[0], 24, row);
        } else if (ry >= 24u && ry < MENU_HINT - 4u) {   /* its blocks: > where the tape stands, the number, the line */
            uint32_t k = ov_top + (ry - 24u) / MENU_ROW, r = (ry - 24u) % MENU_ROW;
            if (k < ov_n && r >= 1u && r < 17u) {
                char t[48];
                uint32_t j = 0;
                int sel = k == ov_block;
                uint16_t paper = sel ? BOX_PICK : BOX_PAPER;
                if (sel)
                    for (i = 17u; i < 223u; i++)
                        row[i] = paper;
                uint32_t pct = 255u, here = tape_addr == f->addr ? zx_tape_here(&pct) : OV_MAX;
                t[j++] = k == here ? '>' : ' ';
                j += fmt_dec(t + j, k + 1u);
                t[j++] = ' ';
                zx_tape_label(zxlib_data(fi), f->size, ov_at[k], t + j);
                t[24] = 0;
                if (k == here && pct < 100u) {   /* (how far its signal is into it, at the line's end) */
                    char c[6];
                    uint32_t n = fmt_dec(c, pct);
                    c[n++] = '%';
                    c[n] = 0;
                    t[19] = 0;
                    text_row(c, r - 1u, 2, BOX_MARK, paper, 216u - n * 8u, row);
                }
                text_row(t, r - 1u, 2, BOX_INK, paper, 24, row);
            }
        } else if (ry >= MENU_HINT && ry < MENU_HINT + 28u && (ry - MENU_HINT) % 10u < 8u) {
            uint32_t py = (ry - MENU_HINT) % 10u, line = (ry - MENU_HINT) / 10u;
            if (line == 0) {
                menu_hint("SELECT", "TAPE", py, 20, ov_tn > 1u, row);
                menu_hint("ALG", "BLOCK", py, 120, ov_n > 1u, row);
            } else if (line == 1) {
                menu_hint("PLAY", "LOAD", py, 20, 1, row);
                menu_hint("EDIT", "AUTOLOAD", py, 120, 1, row);
            } else {
                menu_hint("GLO", "CLOSE", py, 20, 1, row);
                menu_hint("SEL", "FAST FORWARD", py, 96, 1, row);   /* (ending at the box's edge, as EDIT AUTOLOAD) */
            }
        }
    }
}

/* the LCD's row y of the picture in buffer s (zxlive.h's), the frame before it under it while the afterglow is on
 * (zxl.glow: its weight in 32ths; a CRT's phosphor still glowing: what changed since shows faintly, never adding up),
 * then the overlays */
static int same_line(const zx_frame_t *f, const zx_frame_t *p, uint32_t s)   /* the source line s (zx_row_src's) alike */
{
    uint32_t l = s - 24u, bm, at;
    if (s < 24u)                         /* (the border's lines above, below: their colours) */
        return !((f->top[s] ^ p->top[s]) & 7u);
    if (s >= 216u)
        return !((f->bottom[s - 216u] ^ p->bottom[s - 216u]) & 7u);
    if ((f->number ^ p->number) & 16u)   /* (FLASH's phase changed between them: the cells may differ) */
        return 0;
    if (zx_scr_mode == ZXS_BORDER && ((f->side[l] ^ p->side[l]) & 7u))
        return 0;
    bm = ((l & 0xC0u) << 5) | ((l & 7u) << 8) | ((l & 0x38u) << 2);   /* (its 32 bytes of bitmap, its 32 attributes) */
    at = 6144u + (l >> 3) * 32u;
    return !memcmp(f->scr + bm, p->scr + bm, 32) && !memcmp(f->scr + at, p->scr + at, 32);
}

static int same_row(const zx_frame_t *f, const zx_frame_t *p, uint32_t y)   /* the two frames make LCD row y alike */
{
    uint32_t a, w;
    if (!zx_row_src(y, &a, &w))          /* (black: BORDER's above and below) */
        return 1;
    return same_line(f, p, a) && (w >= 16u || same_line(f, p, a + 1u));
}
static void pic_row(int32_t s, uint32_t y, uint16_t *row)
{
    const zx_frame_t *f = &zxl.fr[s];
    uint32_t w = zxl.glow, i;
    zx_screen_row(f, y, (f->number >> 4) & 1u, row);
    if (w && !same_row(f, &zxl.prev[s], y)) {   /* (only where the frame before differs: else the mix changes nothing) */
        uint16_t pr[240];
        const zx_frame_t *p = &zxl.prev[s];
        zx_screen_row(p, y, (p->number >> 4) & 1u, pr);
        for (i = 0; i < 240u; i++)
            if (pr[i] != row[i])
                row[i] = (uint16_t)zx_mix32(pr[i], row[i], w);
    }
    overlay_row(y, row);
}
static int32_t held = -1;                /* the buffer drawn last, kept till the next is taken (the machine's frames go
                                          * to the other meanwhile): redraws and the LCD read back use it */
/* The picture made a band of 24 rows at a time, each row's hash (FNV-1a over its pixels) compared with the one the LCD
 * shows: only the rows that changed go out (runs of them in the band, a lone unchanged row between two joined in). A
 * row's RGB565 is not kept (the picture's sources are: the frames, the overlays): its hash is enough to know. */
static uint32_t lcd_all = 1;             /* the next draw sends every row (the start, a screen of the platform's over ours) */
static uint32_t lcd_every;               /* SysEx 25's: every row every draw (the strips' way, to compare) */
static uint32_t lcd_n, lcd_fps, lcd_sec, lcd_us, lcd_rows;   /* the state line's: draws in the last second, the last
                                                              * draw's us and rows sent */
/* Rows not drawn again: a digest of each source line's bytes (its border colour; a picture line's 32 bitmap and 32
 * attribute bytes, FLASH's phase when it has a flashing cell, its side border in BORDER), and of each LCD row's (its
 * line or two, the fit, the filter), kept from the row's last drawing; a row whose digest is the same, with nothing over
 * it (the menu, an overlay, a toast, the keys' picture) and no AFTERGLOW mixing on it, is neither converted nor sent */
static uint32_t line_dig[240], row_dig[240];   /* (row_dig 0: drawn again next time) */
static int overlay_on(uint32_t y)
{
    return (keys_until && y >= 168u) || (toast_until && y >= 220u && y < 236u) ||
           ((menu_open || ov_open || sov_open) && y >= MENU_Y && y < MENU_Y + MENU_H) || maps_open || pv_open;
}
static void line_digests(const zx_frame_t *f)
{
    uint32_t s, i;
    for (s = 0; s < 240u; s++) {
        uint32_t h = 2166136261u, l = s - 24u, fl = 0;
        if (s < 24u || s >= 216u)
            h = (h ^ (0x100u | ((s < 24u ? f->top[s] : f->bottom[s - 216u]) & 7u))) * 16777619u;
        else {
            const uint8_t *bm = f->scr + (((l & 0xC0u) << 5) | ((l & 7u) << 8) | ((l & 0x38u) << 2));
            const uint8_t *at = f->scr + 6144u + (l >> 3) * 32u;
            for (i = 0; i < 32u; i++) {
                h = (h ^ bm[i]) * 16777619u;
                h = (h ^ at[i]) * 16777619u;
                fl |= at[i];
            }
            if (fl & 0x80u)
                h = (h ^ (0x200u | ((f->number >> 4) & 1u))) * 16777619u;
            if (zx_scr_mode == ZXS_BORDER)
                h = (h ^ (0x400u | (f->side[l] & 7u))) * 16777619u;
        }
        line_dig[s] = h;
    }
}
static uint32_t row_digest(uint32_t y)
{
    uint32_t a, w, h = (2166136261u ^ ((uint32_t)zx_pan_zoom << 20 | (uint32_t)zx_pan_crop << 16 | (uint32_t)zx_pic_id << 8 |
                                       zx_scr_mode << 4 | zx_fit_filter)) * 16777619u;   /* (a pan: every row anew) */
    if (zx_row_src(y, &a, &w)) {
        h = (h ^ line_dig[a]) * 16777619u;
        h = (h ^ w) * 16777619u;
        if (w < 16u)
            h = (h ^ line_dig[a + 1u]) * 16777619u;
    }
    return h | 1u;
}

static void draw(void)
{
    uint32_t b, y, i, t0 = plat_us(), sent = 0;
    uint8_t dirty[24], made[24];
    const zx_frame_t *f;
    if (held < 0)
        return;
    f = &zxl.fr[held];
    line_digests(f);
    for (b = 0; b < 240u; b += 24u) {
        for (y = 0; y < 24u; y++) {
            uint16_t *row = band + y * 240u;
            uint32_t h = 2166136261u, d = row_digest(b + y);
            int keep = !overlay_on(b + y) && !(zxl.glow && !same_row(f, &zxl.prev[held], b + y));
            if (keep && !lcd_all && !lcd_every && d == row_dig[b + y]) {
                dirty[y] = made[y] = 0;   /* (as it was drawn last) */
                continue;
            }
            pic_row(held, b + y, row);
            for (i = 0; i < 240u; i++)
                h = (h ^ row[i]) * 16777619u;
            dirty[y] = (uint8_t)(lcd_all || lcd_every || h != lcd_hash[b + y]);
            made[y] = 1;
            lcd_hash[b + y] = h;
            row_dig[b + y] = keep ? d : 0u;
        }
        for (y = 0; y < 24u; ) {
            uint32_t e = y + 1u;
            if (!dirty[y]) {
                y++;
                continue;
            }
            while (e < 24u && (dirty[e] || (e + 1u < 24u && dirty[e + 1u] && made[e])))
                e++;
            plat_lcd_rows((int)(b + y), (int)(e - y), band + y * 240u);
            sent += e - y;
            y = e;
        }
    }
    lcd_all = 0;
    lcd_us = plat_us() - t0;
    lcd_rows = sent;
    lcd_n++;
}

/* -------------------------------------------------------- the controls --- */
enum { J_KEMPSTON, J_SINCLAIR1, J_SINCLAIR2, J_CURSOR, J_QAOP, J_N };
static const char *const JOY_VAL[J_N] = {"KEMPSTON", "SINCLAIR 1", "SINCLAIR 2", "CURSOR", "QAOP SPACE"};
static const char *const JOY_PAGE[J_N] = {"KEMPSTON", "SINCLAIR 1", "SINCLAIR 2", "CURSOR", "QAOP SPACE"};
/* each type's keys for right, left, down, up, fire (Kempston's bits in that order) */
static const uint8_t JOY_KEYS[J_N][5] = {
    {0, 0, 0, 0, 0},
    {ZK_7, ZK_6, ZK_8, ZK_9, ZK_0},
    {ZK_2, ZK_1, ZK_3, ZK_4, ZK_5},
    {ZK_8, ZK_5, ZK_6, ZK_7, ZK_0},
    {ZK_P, ZK_O, ZK_A, ZK_Q, ZK_SPACE}};
static uint32_t joy;                     /* the joystick's type (J_*) */
static zx_keys_t sx_keys;                /* the keys SysEx (11) holds down, beside the panel's */
static volatile uint32_t sx_joy;         /* the joystick SysEx (19) holds (Kempston's bits), beside the GAME page */

/* The keys' picture: the FM-1's 27 keys as they lie (16 white, 11 black), each with what it is on the page now, the
 * held ones lit, over the picture's foot for a moment after a page change */
static const uint8_t WHITE_NOTE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_NOTE[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static const uint8_t BLACK_AFTER[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};   /* the white key on its left */
static const char *key_label(uint32_t n)  /* up to two characters (drawn one above the other): what the maps make it */
{
    static char t[3];
    zxm_label(n, t);
    return t;
}
static void key_text(const char *l, uint32_t ky, uint32_t top, uint32_t x0, uint32_t w, uint16_t ink, uint16_t paper,
                     uint16_t *row)       /* a key's label: its first character at row top, the second under it */
{
    char c[2] = {0, 0};
    uint32_t k = ky < top ? 2u : (ky - top) / 9u;
    if (k > 1u || (ky - top) % 9u > 7u || !l[0] || !l[k])   /* (l[1] only after l[0]: "" has none) */
        return;
    c[0] = l[k];
    text_row(c, (ky - top) % 9u, 1, ink, paper, x0 + (w - 8u) / 2u, row);
}
static void keys_row(uint32_t y, uint16_t *row)
{
    uint32_t i, w, b;
    for (i = 0; i < 240u; i++)
        row[i] = zx_pal[0];
    if (y >= 170u && y < 178u) {
        char t[64];                      /* (the page's title, else its name; a page of the chosen joystick: which) */
        const char *s = t;
        uint32_t n = 0, pm = zxm_page_map(), j;
        if (pm >= zxm.nmap)
            s = "KEYS";
        else {
            const char *p = zxm.map[pm].title[0] ? zxm.map[pm].title : zxm.map[pm].name;
            if (zxm.top != zxm_find("BASE"))   /* (a map other than BASE: its name first) */
                for (j = 0; zxm.map[zxm.top].name[j] && n < 20u; j++)
                    t[n++] = zxm.map[zxm.top].name[j];
            if (n) {
                t[n++] = ':';
                t[n++] = ' ';
            }
            while (*p && n < 40u)
                t[n++] = *p++;
            if (zxm.map[pm].joy) {
                t[n++] = ':';
                t[n++] = ' ';
                for (j = 0; JOY_PAGE[joy][j] && n < 62u; j++)
                    t[n++] = JOY_PAGE[joy][j];
            }
            t[n] = 0;
        }
        n = (uint32_t)strlen(s);
        text_row(s, y - 170u, 1, C_TEXT, zx_pal[0], n * 8u < 240u ? (240u - n * 8u) / 2u : 0u, row);
    }
    if (y < 182u || y >= 238u)
        return;
    y -= 182u;                           /* (0-55: the white keys 54 high, the black 30) */
    for (w = 0; w < 16u; w++) {
        uint32_t x0 = w * 15u, n = WHITE_NOTE[w];
        uint16_t c = (keys_held >> n & 1u) ? zx_pal[14] : zx_pal[7];
        if (y < 54u)
            for (i = x0; i < x0 + 14u; i++)
                row[i] = c;
        key_text(key_label(n), y, 34u, x0, 14u, zx_pal[0], c, row);
    }
    for (b = 0; b < 11u; b++) {
        uint32_t x0 = (BLACK_AFTER[b] + 1u) * 15u - 6u, n = BLACK_NOTE[b];
        uint16_t c = (keys_held >> n & 1u) ? zx_pal[6] : zx_pal[1];
        if (y >= 30u)
            continue;
        for (i = x0; i < x0 + 11u; i++)
            row[i] = c;
        key_text(key_label(n), y, 6u, x0, 11u, C_TEXT, c, row);
    }
}


/* the MAPS screen (GLO held; KEYS > MAPS): the map in use and its parents on top, the page (ALGORITHM turns it), the
 * note keys as it makes them, then every input that does something, its line as the map has it, coloured by where it
 * comes from (yellow a map of the library's, cyan the page's, white BASE's); SELECT picks one, its whole line at the
 * foot; GLO closes */
#define MAPS_LIST_Y 92u
#define MAPS_ROW 10u
#define MAPS_VIS 11u
static uint32_t maps_at, maps_top, maps_n;
static uint8_t maps_in[ZXM_INPUTS];
static void maps_list(void)              /* the inputs that do something, in order: the note keys, the buttons, the knobs */
{
    uint32_t i;
    maps_n = 0;
    for (i = 0; i < ZXM_INPUTS; i++)
        if (i != ZXM_IN_BUTTON + 7u && zxm_lookup(i, 0))
            maps_in[maps_n++] = (uint8_t)i;
    if (maps_at >= maps_n)
        maps_at = maps_n ? maps_n - 1u : 0u;
    if (maps_at < maps_top)
        maps_top = maps_at;
    if (maps_at >= maps_top + MAPS_VIS)
        maps_top = maps_at + 1u - MAPS_VIS;
}
static void maps_show(void)
{
    maps_open = 1;
    maps_at = maps_top = 0;
    maps_list();
}
static uint16_t maps_colour(const zxm_line_t *l)   /* where a line comes from: a library map's red, the page's blue, BASE's
                                          * black (on the 128's white) */
{
    uint32_t m = zxm_line_map(l), p = zxm_page_map(), steps = 0;
    if (m < zxm.nmap && zxm.map[m].lib)
        return zx_pal[2];
    while (p < zxm.nmap && steps++ <= ZXM_MAPS) {
        if (p == m)
            return zx_pal[1];
        p = zxm.map[p].parent;
    }
    return zx_pal[0];
}
static void maps_row(uint32_t y, uint16_t *row)
{
    uint32_t i, n = 0, steps = 0, m;
    char t[64];
    const char *s;
    for (i = 0; i < 240u; i++)
        row[i] = BOX_PAPER;             /* (the 128's menu's look: a black title bar, the rest on white) */
    if (y < 16u) {                       /* MAPS: the map in use < its parents (before the stripes) */
        bar_row(y, 16u, 0, 240u, row);
        for (s = "MAPS: "; *s; ) t[n++] = *s++;
        for (m = zxm.top; m < zxm.nmap && steps++ < 4u && n < 40u; m = zxm.map[m].parent) {
            if (steps > 1u)
                t[n++] = '<';
            for (s = zxm.map[m].name; *s && n < 46u; ) t[n++] = *s++;
        }
        t[n < 21u ? n : 21u] = 0;
        text_row(t, y, 2, C_TEXT, zx_pal[0], 0, row);
    } else if (y < 32u) {                /* the page */
        uint32_t pm = zxm_page_map();
        for (s = "PAGE "; *s; ) t[n++] = *s++;
        if (pm < zxm.nmap)
            for (s = zxm.map[pm].title[0] ? zxm.map[pm].title : zxm.map[pm].name; *s && n < 40u; ) t[n++] = *s++;
        t[n] = 0;
        text_row(t, y - 16u, 2, BOX_VAL, BOX_PAPER, 0, row);
    } else if (y >= 34u && y < 90u)      /* the note keys (the keys' picture's) */
        keys_row(y - 34u + 182u, row);
    else if (y >= MAPS_LIST_Y && y < MAPS_LIST_Y + MAPS_VIS * MAPS_ROW) {   /* the inputs */
        uint32_t k = maps_top + (y - MAPS_LIST_Y) / MAPS_ROW, r = (y - MAPS_LIST_Y) % MAPS_ROW;
        if (k < maps_n && r >= 1u && r < 9u) {
            const zxm_line_t *l = zxm_lookup(maps_in[k], 0);
            uint16_t ink = maps_colour(l), paper = BOX_PAPER;
            if (k == maps_at) {
                paper = BOX_PICK;
                for (i = 0; i < 240u; i++)
                    row[i] = paper;
            }
            zxm_in_name(maps_in[k], t);
            for (n = 0; t[n]; n++)
                ;
            while (n < 8u)
                t[n++] = ' ';
            zxm_line_text(l, t + n, sizeof t - n);
            text_row(t, r - 1u, 1, ink, paper, 0, row);
        }
    } else if (y >= 203u && y < 223u) {  /* the picked one's whole line, on a band of its own (two rows of 30) */
        char line[96];
        uint32_t part = (y - 204u) / 9u, len;
        if (y == 203u)                   /* (a rule above it) */
            for (i = 0; i < 240u; i++)
                row[i] = BOX_INK;
        if (y < 204u || y >= 221u || (y - 204u) % 9u >= 8u || maps_at >= maps_n)
            return;
        zxm_in_name(maps_in[maps_at], line);
        for (n = 0; line[n]; n++)
            ;
        line[n++] = ' ';
        zxm_line_text(zxm_lookup(maps_in[maps_at], 0), line + n, sizeof line - n);
        for (len = 0; line[len]; len++)
            ;
        if (part * 30u < len)
            text_row(line + part * 30u, (y - 204u) % 9u, 1, BOX_INK, BOX_PAPER, 0, row);
    } else if (y >= 224u && y < 240u && (y - 224u) % 8u < 8u) {   /* the hints, two lines */
        if (y < 232u) {
            menu_hint("SELECT", "INPUT", y - 224u, 0, maps_n > 1u, row);
            menu_hint("ALG", "PAGE", y - 224u, 120, zxm_pages() != 0, row);
        } else
            menu_hint("GLO", "CLOSE", y - 232u, 0, 1, row);
    }
}

/* the printout viewer (FILES: EDIT on a printout): its rows on the whole screen, its 256 dots narrowed to 240 pixels (a
 * pixel dark when any dot under it is), the paper the printer's grey; SELECT 8 rows a click, ALGORITHM a page, GLO
 * closes. Read where the file lies in the flash; found again by its name at each pass (the library may move it) */
#define PV_Y 16u                         /* the paper's first row on the screen */
#define PV_VIS 206u                      /* its rows shown (16-221), the hints under them */
static char pv_name[ZXLIB_NAME + 1];
static uint32_t pv_file, pv_top;
static uint32_t pv_rows(void)
{
    return pv_open && pv_file < zxlib.n ? zxlib.f[pv_file].size / 32u : 0u;
}
static void pv_show(uint32_t i)
{
    uint32_t k;
    for (k = 0; k < ZXLIB_NAME && zxlib.f[i].name[k]; k++)
        pv_name[k] = zxlib.f[i].name[k];
    pv_name[k] = 0;
    pv_file = i;
    pv_top = 0;
    pv_open = 1;
}
static void pv_scroll(int32_t d)
{
    int32_t most = (int32_t)pv_rows() - (int32_t)PV_VIS, t = (int32_t)pv_top + d;
    if (most < 0)
        most = 0;
    pv_top = (uint32_t)(t < 0 ? 0 : t > most ? most : t);
}
static void pv_row(uint32_t y, uint16_t *row)
{
    uint32_t i, n = 0, rows = pv_rows();
    char t[48];
    for (i = 0; i < 240u; i++)
        row[i] = BOX_PAPER;
    if (y < PV_Y) {                      /* the title: the file's name */
        bar_row(y, 16u, 0, 240u, row);
        text_row(pv_name, y, 2, C_TEXT, zx_pal[0], 0, row);
    } else if (y < PV_Y + PV_VIS) {      /* the paper */
        uint32_t r = pv_top + (y - PV_Y);
        if (r < rows) {
            const uint8_t *d = (const uint8_t *)zxlib_data(pv_file) + r * 32u;
            for (i = 0; i < 240u; i++) {
                uint32_t k = i * 256u / 240u, b = ((i + 1u) * 256u - 1u) / 240u, on = 0;
                for (; k <= b; k++)
                    on |= (uint32_t)(d[k >> 3] >> (7u - (k & 7u))) & 1u;
                row[i] = on ? zx_pal[0] : zx_pal[7];
            }
        }
    } else if (y == PV_Y + PV_VIS + 1u) {   /* (a rule under it) */
        for (i = 0; i < 240u; i++)
            row[i] = BOX_INK;
    } else if (y >= 224u) {              /* the hints, two lines, and where the view is */
        if (y < 232u) {
            menu_hint("SELECT", "ROWS", y - 224u, 0, rows > PV_VIS, row);
            menu_hint("ALG", "PAGE", y - 224u, 120, rows > PV_VIS, row);
        } else {
            menu_hint("GLO", "CLOSE", y - 232u, 0, 1, row);
            n = fmt_dec(t, rows ? pv_top + 1u : 0u);
            t[n++] = '-';
            n += fmt_dec(t + n, pv_top + PV_VIS < rows ? pv_top + PV_VIS : rows);
            t[n++] = ' '; t[n++] = 'O'; t[n++] = 'F'; t[n++] = ' ';
            n += fmt_dec(t + n, rows);
            t[n] = 0;
            text_row(t, y - 232u, 1, BOX_INK, BOX_PAPER, 240u - n * 8u, row);
        }
    }
}

/* the joystick's d (Kempston's bits: right, left, down, up, fire) as the type chosen: Kempston's port, or its keys
 * added to k */
static uint8_t joy_apply(uint32_t d, zx_keys_t *k)
{
    uint32_t i;
    if (joy == J_KEMPSTON)
        return (uint8_t)d;
    for (i = 0; i < 5u; i++)
        if (d >> i & 1u)
            zxk_set(k, JOY_KEYS[joy][i], 1);
    return 0;
}


/* ------------------------------------------------------- what it does --- */
static int machine_reset(uint32_t m)     /* (the caller holds plat_lock; m ZXK_*: its ROMs, its timing): 0, or -1 for no such
                                          * machine; its ROMs not in the library: ZX/FM's own in every ROM slot */
{
    const uint8_t *r[4];
    if (m >= ZXK_N)
        return -1;
    own_rom = rom_pref || zxrom_for(m, r) != 0 || (m == ZXK_PENT && zx_fdc.wd && !zxrom_trdos());   /* (a TR-DOS disk in
                                          * without the owner's TR-DOS: ZX/FM's ROMs, its TR-DOS beside its 48 BASIC) */
    if (own_rom)
        r[0] = r[1] = r[2] = r[3] = zxfm48_rom;
    if (m == ZXK_PENT)                   /* (the Pentagon's Beta 128: the owner's TR-DOS with the owner's 128 ROMs, ZX/FM's
                                          * TR-DOS with ZX/FM's ROMs) */
        r[2] = own_rom ? zxfmtrd_rom : zxrom_trdos();
    zxl_reset_roms(m, r);
    if (own_rom)
        zxos_font(zxfm_rom_font);       /* (its character set: ZX/FM's font with the Spectrum's ↑ and £) */
    machine = zx.kind;
    return 0;
}
static uint32_t rom_lacks(uint32_t m)    /* machine m's first ROM missing (1 + ZXR_*), 0 when it has them all */
{
    const uint8_t *r[4];
    return zxrom_for(m, r);
}
static void machine_start_any(uint32_t want)   /* power-on: the machine wanted (the caller holds plat_lock) */
{
    machine_reset(want < ZXK_N ? want : ZXK_48K);
}
/* the library (zxlib.h: tapes and snapshots in the user area, read where they lie) */
static uint32_t up_kind, up_size, up_next, up_last;   /* an upload coming in (SysEx 20-22): straight into the library */
static uint8_t up_only;                  /* (its kind's bit 6: into the library only, a tape not put in, a snapshot not
                                          * loaded, a disk not started: INTERFACE's SEND) */
static uint32_t file_at;                 /* the menu's FILE: the library's file picked (the newest first) */
static void say_name(const char *what, const char *name)   /* a toast: what, then a name, cut to fit */
{
    char b[31];
    uint32_t k = 0;
    while (*what && k < 30u)
        b[k++] = *what++;
    while (*name && k < 30u)
        b[k++] = *name++;
    b[k] = 0;
    say(b);
}
static void tape_out(void)               /* (under the lock) */
{
    zx.tape_on = 0;
    zx_tape.blocks = zx_tape.block = 0;
    zx_tape_stop();
    tape_addr = 0;
}
/* ------------------------------------------------------------- the maps --- */
/* BASE (built in), then the library's map files, the oldest first (a newer one replaces a map of its name); MAP's
 * values: BASE, then the maps the library's files define; the map in use kept by its name (gone: BASE) */
/* the macro running (specs/maps.md): its steps in the machine's time, counted in its frames (a key held its frames, then
 * 2 frames let go; TYPE till typed; a function at once); a REPEAT's again and again while held */
static struct {
    uint32_t m;                          /* the macro (ZXM_NONE: none) */
    uint32_t step, phase, left, last;    /* its step; 0 to begin it, 1 its frames, 2 a key's gap, 3 typing; frames left */
    uint32_t again;                      /* a REPEAT's */
    zxm_act_t hold;                      /* what the step holds now */
} mac = {ZXM_NONE, 0, 0, 0, 0, 0, {0, 0, 0, 0}};
static void mac_stop(void)
{
    mac.m = ZXM_NONE;
    mac.hold.t = ZXA_NONE;
}
static uint8_t map_choice[ZXM_MAPS];
static uint32_t map_n, map_sig = 0xFFFFFFFFu;
static uint32_t map_perr, map_pline;     /* the newest map file's errors, the first's line and why */
static uint32_t map_up;                  /* (a map chosen by an upload: the settings written after it) */
static const char *map_pwhat = "";
static uint32_t prog_seen = 1;           /* (the program's file looked at last: 1 none yet, so it is looked at) */
static uint32_t prog_off;                /* (the program whose own map a reset put away: the map chosen till another
                                          * program, or none, is in; 0 none) */
static uint32_t maps_sig(void)           /* (the library's map files: their numbers and sizes) */
{
    uint32_t i, s = 0;
    for (i = 0; i < zxlib.n; i++)        /* (their places in the list too: a map's file is known by it) */
        if (zxlib.f[i].kind == ZXLIB_MAP)
            s = s * 31u + zxlib.f[i].seq * 7u + zxlib.f[i].size + i * 131u + 1u;
    return s;
}
static void mouse_follow(void)           /* the map in use's mouse: none, a Kempston's ports, or an AMX (MOUSE AMX: its PIO
                                          * as at power-on when it comes or goes) */
{
    uint32_t used = (uint32_t)zxm_mouse_used(), amx = used && zxm_mouse_amx(), was;
    zx.mouse_on = (uint8_t)(used && !amx);
    if (amx != zx.amx_on) {
        was = plat_lock();
        zx_amx_reset();
        zx.amx_on = (uint8_t)amx;
        plat_unlock(was);
    }
}
static void maps_load(void)
{
    char keep[ZXM_NAME];
    uint32_t i, k, page = zxm.page;
    int32_t f;
    const char *s = zxm.top < zxm.nmap ? zxm.map[zxm.top].name : "BASE";
    for (i = 0; i < ZXM_NAME - 1u && s[i]; i++)
        keep[i] = s[i];
    keep[i] = 0;
    map_sig = maps_sig();
    mac_stop();                          /* (a macro's number goes with the maps) */
    zxm_reset();
    zxm.src = ZXM_NONE;
    zxm_parse(ZXM_BASE, (uint32_t)sizeof ZXM_BASE - 1u);
    zxm.lib = 1;
    for (f = (int32_t)zxlib.n - 1; f >= 0; f--)
        if (zxlib.f[f].kind == ZXLIB_MAP) {
            zxm.src = (uint32_t)f;
            zxm_parse((const char *)zxlib_data((uint32_t)f), zxlib.f[f].size);
        }
    zxm.lib = 0;
    map_perr = zxm.p_err;                /* (the newest file's own errors, before the links add every file's) */
    map_pline = zxm.p_line;
    map_pwhat = zxm.p_what;
    zxm_link();
    map_n = 0;
    map_choice[map_n++] = (uint8_t)zxm_find("BASE");
    for (i = 0; i < zxm.nmap; i++)       /* (those that can be in use: with pages of their own or a parent's) */
        if (zxm.map[i].defined && zxm.map[i].lib && zxm_usable(i) && map_n < ZXM_MAPS)
            map_choice[map_n++] = (uint8_t)i;
    k = zxm_find(keep);
    zxm_use(k);
    if (k != ZXM_NONE && zxm_pages() && page < zxm_pages()->npages)
        zxm.page = page;
    prog_seen = 1;                       /* (the program's map looked for again) */
    mouse_follow();
}
static void map_pick(uint32_t m)         /* the map in use (its page the first); the mouse there when it has one */
{
    zxm_use(m);
    zxm_release();
    mouse_follow();
}
static char map_chosen[ZXM_NAME];        /* the map chosen (KEYS > MAP, an upload, LOAD THE FILE; the settings keep it): "" BASE */
static void map_choose(uint32_t m)       /* a map chosen: in use, and kept */
{
    const char *s = m < zxm.nmap && m != zxm_find("BASE") ? zxm.map[m].name : "";
    uint32_t i;
    for (i = 0; i < ZXM_NAME - 1u && s[i]; i++)
        map_chosen[i] = s[i];
    map_chosen[i] = 0;
    map_pick(m);
}
/* a map named as the program in (its tape's name, else its disk's, without the extension) is in use while that program
 * is in; else the map chosen */
static void map_follow(void)
{
    char nm[ZXLIB_NAME + 1];
    uint32_t m = prog_name(nm) ? zxm_find(nm) : ZXM_NONE;
    prog_seen = prog_key();
    if (prog_seen != prog_off)
        prog_off = 0;
    if (m != ZXM_NONE && zxm_usable(m) && !prog_off) {
        if (m != zxm.top) {
            map_pick(m);
            say_name("MAP: ", zxm.map[m].name);
        }
        return;
    }
    m = map_chosen[0] ? zxm_find(map_chosen) : ZXM_NONE;
    if (m == ZXM_NONE)
        m = zxm_find("BASE");
    if (m != zxm.top)
        map_pick(m);
}
static uint32_t map_of_file(uint32_t f)  /* the first map library file f defines that can be in use, or ZXM_NONE */
{
    uint32_t i, best = ZXM_NONE;
    for (i = 0; i < zxm.nmap; i++)       /* (the first written: its lines first in zxm.line) */
        if (zxm.map[i].defined && zxm.map[i].lib && zxm.map[i].src == f && zxm_usable(i) &&
            (best == ZXM_NONE || zxm.map[i].first < zxm.map[best].first))
            best = i;
    return best;
}
/* map m is a program's own: a tape, disk or snapshot in the library has its name (the extension and a snapshot slot's
 * number dropped, any case) */
static int map_is_programs(uint32_t m)
{
    uint32_t i, end, k;
    const char *mn, *s;
    if (m >= zxm.nmap)
        return 0;
    mn = zxm.map[m].name;
    for (i = 0; i < zxlib.n; i++) {
        if (zxlib.f[i].kind != ZXLIB_TAPE && zxlib.f[i].kind != ZXLIB_DISK && zxlib.f[i].kind != ZXLIB_SNAP)
            continue;
        s = zxlib.f[i].name;
        for (end = 0; end < ZXLIB_NAME && s[end]; end++)
            ;
        for (k = end; k > 0u && s[k - 1u] != '.'; k--)
            ;
        if (k > 1u)
            end = k - 1u;
        if (zxlib.f[i].kind == ZXLIB_SNAP && end >= 3u && s[end - 2u] == ' ' && s[end - 1u] >= '1' && s[end - 1u] <= '8')
            end -= 2u;
        while (end && s[end - 1u] == ' ')
            end--;
        if (end && zxm_eq(s, end, mn))
            return 1;
    }
    return 0;
}
static void map_say(uint32_t m, uint32_t errs, uint32_t line, const char *what)   /* MAP: NAME, or MAP LINE n: why (a
                                          * toast keeps 30 characters) */
{
    char t[64];
    uint32_t n = 0;
    const char *s = errs ? "MAP LINE " : "MAP: ";
    while (*s) t[n++] = *s++;
    if (errs) {
        n += fmt_dec(t + n, line);
        t[n++] = ':';
        t[n++] = ' ';
        for (s = what; *s && n < 62u; ) t[n++] = *s++;
    } else
        for (s = m < zxm.nmap ? zxm.map[m].name : "NONE (NO MAP TO USE)"; *s && n < 62u; ) t[n++] = *s++;
    t[n] = 0;
    say(t);
}

static void dchg_name(const char *disk, char *out);   /* (below) */
static void lib_changed(void)            /* after a write or a delete: the tape out if its file went, FILE in range */
{
    uint32_t i;
    ov_open = 0;                         /* (the TAPE overlay's list is the library's: shut, opened anew) */
    ov_res_play = 0;
    for (i = 0; i < zxlib.n && zxlib.f[i].addr != tape_addr; i++)
        ;
    if (tape_addr && i == zxlib.n) {
        uint32_t was = plat_lock();
        tape_out();
        plat_unlock(was);
    }
    for (i = 0; i < zxlib.n && zxlib.f[i].addr != disk_addr; i++)
        ;
    if (disk_addr && i == zxlib.n) {     /* (its file gone: the disk out) */
        uint32_t was = plat_lock();
        zx_fdc_eject();
        disk_addr = 0;
        plat_unlock(was);
    }
    if (file_at >= zxlib.shown)
        file_at = zxlib.shown ? zxlib.shown - 1u : 0u;
    for (i = 0; i < zxlib.n; i++)        /* (a disk's changes whose disk is gone: gone too) */
        if (zxlib.f[i].kind == ZXLIB_DCHG) {
            uint32_t j;
            char cn[ZXLIB_NAME + 1];
            for (j = 0; j < zxlib.n; j++) {
                if (zxlib.f[j].kind != ZXLIB_DISK)
                    continue;
                dchg_name(zxlib.f[j].name, cn);
                if (zxlib_same(cn, zxlib.f[i].name))
                    break;
            }
            if (j == zxlib.n && !zxlib_delete(i))
                i = (uint32_t)-1;        /* (the list read again: from its start) */
        }
    if (maps_sig() != map_sig)           /* (a map file came or went: the maps read again) */
        maps_load();
    if (zxrom_scan() && own_rom && !rom_lacks(machine))   /* (its ROMs came: a reset starts it on them; the program
                                          * running goes on meanwhile) */
        say("ROMS IN: RESET STARTS ON THEM");
}
static int tape_from(uint32_t i)         /* the library's file i the tape inserted: 0, or ZX_SNAP_KIND (not a tape) */
{
    uint32_t was = plat_lock();
    int rc = zx_tape_insert(zxlib_data(i), zxlib.f[i].size) ? ZX_SNAP_KIND : 0;
    tape_addr = rc ? 0u : zxlib.f[i].addr;
    plat_unlock(was);
    if (!rc) {                           /* (a tape put in, the same one too: its own map, if any, in use again; the program's
                                          * tape kept: ov_put sets it again when the program goes on) */
        prog_keep[0] = 0;
        prog_off = 0;
        prog_seen = 1;
    }
    return rc;
}
static int tape_say_128(void)           /* the tape in is for the 128K (its BASIC uses PLAY or SPECTRUM) and the machine is
                                          * the 16K or the 48K: the toast THIS TAPE NEEDS A 128K, 4 s, instead of the
                                          * usual one; the machine left as it is. 1 when said */
{
    if (!zx_tape.blocks || !ZXK_IS48(machine) || !zx_tape_basic128(zx_tape.data, zx_tape.len))
        return 0;
    say_for("THIS TAPE NEEDS A 128K", 4000u);
    return 1;
}
/* a snapshot loaded (from where it lies): 0, or ZX_SNAP_*. The machine stands meanwhile, so the checks and the decoding
 * (a coded 48K's from the flash: longer than a half) run with the sound going on (a standing machine's halves touch
 * none of what they change); the lock only for the model's reset and the AY (core 2's) */
/* zxlib_begin, the library compacted first when the room is there but not in a row (MAKING ROOM: seconds, the machine
 * standing); the tape in stays in, at its block, when its file moved */
/* a name as the library keeps it (32 characters at most, printable): a longer one its first 15, ~, its last 16, so
 * names that differ at their ends (Side A, Side B) stay apart */
static void name_fit(const uint8_t *s, uint32_t n, char *out)
{
    uint32_t i, k = 0;
    if (n > 96u)
        n = 96u;
    for (i = 0; i < n; i++)
        if (n <= ZXLIB_NAME || i < ZXLIB_NAME - 17u || i >= n - 16u) {
            if (n > ZXLIB_NAME && i == n - 16u)
                out[k++] = '~';
            out[k++] = s[i] >= 32u && s[i] < 127u ? (char)s[i] : '_';
        }
    out[k] = 0;
}

/* a disk's changes (specs/disks.md): the sectors written on it, kept in the library as "#" and the disk's name (kind
 * ZXLIB_DCHG, not listed), written when the drive's motor stops (or when the controller's RAM fills), given to the
 * controller when the disk goes in, deleted with the disk */
static void dchg_name(const char *disk, char *out)   /* "#" and the disk's name; a name of 32: "#", its first 22,
                                          * "~" and its CRC-32 in hex (one name for one disk) */
{
    uint32_t i, n;
    for (n = 0; n < ZXLIB_NAME && disk[n]; n++)
        ;
    out[0] = '#';
    if (n < ZXLIB_NAME) {
        for (i = 0; i < n; i++)
            out[i + 1u] = disk[i];
        out[n + 1u] = 0;
        return;
    }
    {
        uint32_t c = zxlib_crc(0, (const uint8_t *)disk, n);
        for (i = 0; i < 22u; i++)
            out[i + 1u] = disk[i];
        out[23] = '~';
        for (i = 0; i < 8u; i++)
            out[24u + i] = "0123456789ABCDEF"[c >> (28u - 4u * i) & 15u];
        out[32] = 0;
    }
}
static void disk_changes_in(void)        /* the disk in: its changes file (found by name) to the controller */
{
    char nm[ZXLIB_NAME + 1];
    uint32_t i, j, was = plat_lock();
    zx_fdc_kept(0, 0);
    for (i = 0; i < zxlib.n && disk_addr; i++)
        if (zxlib.f[i].addr == disk_addr) {
            dchg_name(zxlib.f[i].name, nm);
            for (j = 0; j < zxlib.n; j++)
                if (zxlib.f[j].kind == ZXLIB_DCHG && zxlib_same(zxlib.f[j].name, nm))
                    zx_fdc_kept(zxlib_data(j), zxlib.f[j].size);
        }
    plat_unlock(was);
}
static int lib_room(uint32_t kind, uint32_t size, const char *name)
{
    int rc = zxlib_begin(kind, size, name);
    if (rc == ZXLIB_NOROOM && zxlib_free_kb() * 1024u >= zxlib_blocks_for(size) * 4096u) {
        char tn[ZXLIB_NAME + 1], dn[ZXLIB_NAME + 1];
        uint32_t tb = zx_tape.block, i, had = 0, hadd = 0, was;
        for (i = 0; i < zxlib.n; i++) {
            if (tape_addr && zxlib.f[i].addr == tape_addr) {
                memcpy(tn, zxlib.f[i].name, sizeof tn);
                had = 1;
            }
            if (disk_addr && zxlib.f[i].addr == disk_addr) {
                memcpy(dn, zxlib.f[i].name, sizeof dn);
                hadd = 1;
            }
        }
        zxl.paused = 1;
        say("MAKING ROOM");
        draw();
        zxlib_make_room(zxlib_blocks_for(size));   /* (files moved out of the way, either way, between the regions) */
        for (i = 0; had && i < zxlib.n && !zxlib_same(zxlib.f[i].name, tn); i++)
            ;
        if (had && i < zxlib.n && zxlib.f[i].addr != tape_addr) {
            char pk[ZXLIB_NAME + 1];
            memcpy(pk, prog_keep, sizeof pk);
            if (!tape_from(i)) {
                memcpy(prog_keep, pk, sizeof prog_keep);   /* (the same tape moved: the program kept as it was) */
                was = plat_lock();
                zx_tape_seek(tb);
                plat_unlock(was);
            }
        }
        for (i = 0; hadd && i < zxlib.n && !zxlib_same(zxlib.f[i].name, dn); i++)
            ;
        if (hadd && i < zxlib.n && zxlib.f[i].addr != disk_addr) {   /* (the disk moved: in again where it lies now) */
            was = plat_lock();
            zx_fdc_moved(zxlib_data(i));   /* (a read under way goes on) */
            disk_addr = zxlib.f[i].addr;
            plat_unlock(was);
        }
        if (hadd)
            disk_changes_in();           /* (its changes file may have moved too) */
        lib_changed();
        rc = zxlib_begin(kind, size, name);
    }
    return rc;
}
static void disk_changes_save(void);     /* (below) */
static int snap_from(const uint8_t *d, uint32_t n)
{
    int m, rc;
    uint32_t i, was, keep;
    m = zx_snap_model(d, n);             /* (the disk's changes kept by the callers first: they find d after) */
    keep = zxl.paused;
    zxl.paused = 1;
    rc = m < 0 ? ZX_SNAP_KIND : zx_snap_check(d, n);   /* (checked before anything changes) */
    if (!rc && ((uint32_t)m != zx.kind || (own_rom && !rom_lacks((uint32_t)m)))) {
        was = plat_lock();
        if (machine_reset((uint32_t)m))  /* (that machine's ROMs and timing in first: ZX/FM's own ROM without them) */
            rc = ZX_SNAP_MACHINE;
        plat_unlock(was);
    }
    if (!rc)
        rc = zx_snap_load(d, n);
    if (!rc) {
        was = plat_lock();
        zxl_retime();
        machine = zx.kind;
        for (i = 0; i < 16u; i++)       /* (the AY as the snapshot left it: core 2 is quiet under the lock) */
            zxay_write(&zxl.ay, i, zx.ay_reg[i]);
        plat_unlock(was);
    }
    zxl.paused = keep;
    return rc;
}

static void map_reset(void)              /* a reset: a program's own map put away (the map chosen in use) while that
                                          * program stays in; AUTOLOAD, or the program in again, brings it back */
{
    prog_off = prog_key();
    map_follow();
}
static void do_reset(void)
{
    uint32_t was = plat_lock();
    snap_name[0] = 0;                    /* (the snapshot's program gone) */
    prog_keep[0] = 0;                    /* (the program kept gone: the tape in is the one) */
    machine_reset(machine);
    plat_unlock(was);
    map_reset();
    unk_said = 0; unk_base = zxos.unknown_n;
    say_name(own_rom ? "RESET, ZX/FM ROM: " : "RESET: ", KIND[machine]);
}
static void do_machine(uint32_t m)       /* (m: ZXK_*) */
{
    uint32_t was;
    int rc;
    if (m >= ZXK_N)
        return;
    was = plat_lock();
    rc = machine_reset(m);
    plat_unlock(was);
    if (!rc)
        map_reset();
    if (!rc)
        say_name(own_rom ? "ZX/FM ROM: " : "MACHINE: ", KIND[machine]);
}
static void do_type(const char *s, uint32_t n)
{
    uint32_t was = plat_lock();
    zxt_start(s, n);
    plat_unlock(was);
}
static void do_autoload(void)            /* a reset, then the 48K: LOAD "" typed; the 128K: from its menu, Tape Loader */
{
    uint32_t was;
    prog_keep[0] = 0;
    if (!zx_tape.blocks) {               /* (no tape in: the library's newest) */
        uint32_t i;
        for (i = 0; i < zxlib.n && zxlib.f[i].kind != ZXLIB_TAPE; i++)
            ;
        if (i < zxlib.n)
            tape_from(i);
    }
    was = plat_lock();
    machine_reset(machine);              /* (typing into a program that runs does what that program does with keys) */
    zx_tape_rewind();                    /* (from the tape's start: a program may have read on) */
    plat_unlock(was);
    prog_off = 0;                        /* (the program loaded again: its own map back) */
    map_follow();
    if (!ZXK_IS48(machine))              /* (the 128K-class machines, on either ROM: the menu's Tape Loader) */
        do_type("\x01\x01\x01\x01\x01\x01\x01\x01\n", 9);   /* (the menu up, then ENTER: Tape Loader) */
    else
        do_type("\x01\x01\x01\x01\x01\x01\x01\x01\x01LOAD \"\"\n", 17);   /* (the ROM started, then LOAD "") */
    if (!tape_say_128())
        say(!zx_tape.blocks ? "AUTOLOAD: NO TAPE IN" : !ZXK_IS48(machine) ? "TAPE LOADER" : "LOAD \"\"");
}

/* a disk: the library's file i into drive A, the +2A / +3 started with it in (+3DOS then finds drive A), then its
 * menu's Loader (AUTOLOAD's way; without the +2A / +3's ROMs, ZX/FM's own +3DOS): 0, or ZX_SNAP_KIND (not a .dsk) */
static int dchg_in_ram(uint32_t t, uint32_t r)
{
    uint32_t i;
    for (i = 0; i < zxf_nram; i++)
        if (zxf_ram[i].t == t && zxf_ram[i].r == r)
            return 1;
    return 0;
}
static void dchg_write(void);
static void disk_changes_save(void)      /* (not while an upload writes: the library has one writer) */
{
    if (!up_kind)
        dchg_write();
}
static void dchg_write(void)             /* the controller's changes not yet kept, with those kept: a new changes file */
{
    char nm[ZXLIB_NAME + 1];
    uint8_t h[12];
    uint32_t i, n = 0, size, was;
    int32_t d = -1;
    int rc;
    if (!zx_fdc.dirty || !disk_addr)
        return;
    for (i = 0; i < zxlib.n; i++)
        if (zxlib.f[i].addr == disk_addr)
            d = (int32_t)i;
    if (d < 0)
        return;
    dchg_name(zxlib.f[d].name, nm);
    for (i = 0; i < zxf_nkept; i++)      /* (the kept ones a newer write leaves out) */
        if (!dchg_in_ram(zxf_kept[i * ZXF_REC], zxf_kept[i * ZXF_REC + 1u]))
            n++;
    n += zxf_nram;
    size = 12u + n * ZXF_REC;
    zxl.paused = 1;                      /* (the machine stands: the flash's work) */
    rc = lib_room(ZXLIB_DCHG, size, nm);
    if (rc) {
        say(rc == ZXLIB_NOROOM ? "DISK: NO ROOM FOR ITS CHANGES" : "DISK: CHANGES NOT KEPT");
        return;
    }
    say("DISK: KEEPING ITS CHANGES");
    draw();
    disk_changes_in();                   /* (the kept ones where they lie now: room made may have moved them) */
    memcpy(h, "ZXFMCHG1", 8);
    zxlib_wr32(h + 8, n);
    rc = zxlib_write(h, 12);
    for (i = 0; i < zxf_nkept && !rc; i++)
        if (!dchg_in_ram(zxf_kept[i * ZXF_REC], zxf_kept[i * ZXF_REC + 1u]))
            rc = zxlib_write(zxf_kept + i * ZXF_REC, ZXF_REC);
    for (i = 0; i < zxf_nram && !rc; i++)
        rc = zxlib_write((const uint8_t *)&zxf_ram[i], ZXF_REC);
    if (rc)
        zxlib_abort();
    else
        rc = zxlib_end();
    lib_changed();
    if (rc) {
        say("DISK: CHANGES NOT KEPT");
        disk_changes_in();
        return;
    }
    was = plat_lock();
    zxf_nram = 0;
    zx_fdc.dirty = 0;
    plat_unlock(was);
    disk_changes_in();
    say("DISK: CHANGES KEPT");
}
/* FILES > NEW DISK: a blank +3 disk (a standard .dsk: 40 tracks of 9 sectors of 512, filled 0xE5; the +3's format in
 * track 0's first sector) written into the library a piece at a time, "DISK n.DSK", then in drive A, the +3 started
 * with it at its menu (nothing to boot) */
static int disk_new(void)
{
    static const uint8_t SPEC[10] = {0, 0, 40, 9, 2, 1, 3, 2, 0x2A, 0x52};   /* (+3DOS's disk spec: type 0, one side, 40
                                          * tracks, 9 sectors of 512, a reserved track, 1 KB blocks, 2 directory ones) */
    uint8_t b[256];
    char nm[ZXLIB_NAME + 1];
    uint32_t size = 0x100u + 40u * 0x1300u, t, s, k, i;
    int rc;
    dchg_write();                        /* (the disk in before: its changes kept first; without the +2A / +3's ROMs
                                          * ZX/FM's own +3DOS runs it) */
    k = 0;
    for (t = 0; t < 5u; t++)
        nm[k++] = "DISK "[t];
    k += fmt_dec(nm + k, zxlib.seq + 1u);
    for (t = 0; t < 4u; t++)
        nm[k++] = ".DSK"[t];
    nm[k] = 0;
    zxl.paused = 1;
    rc = lib_room(ZXLIB_DISK, size, nm);
    if (rc) {
        say(rc == ZXLIB_NOROOM ? "NO ROOM: DELETE A FILE" : "NOT MADE");
        return rc;
    }
    say("MAKING A DISK");
    draw();
    memset(b, 0, sizeof b);              /* the Disk-Info block */
    memcpy(b, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34);
    b[0x30] = 40;
    b[0x31] = 1;
    b[0x32] = 0x00;
    b[0x33] = 0x13;                      /* (a track 0x1300 bytes: its info and 9 x 512) */
    rc = zxlib_write(b, 256);
    for (t = 0; t < 40u && !rc; t++) {
        memset(b, 0, sizeof b);          /* a Track-Info block */
        memcpy(b, "Track-Info\r\n", 12);
        b[0x10] = (uint8_t)t;
        b[0x14] = 2;
        b[0x15] = 9;
        b[0x16] = 0x52;
        b[0x17] = 0xE5;
        for (s = 0; s < 9u; s++) {
            b[0x18u + 8u * s] = (uint8_t)t;
            b[0x1Au + 8u * s] = (uint8_t)(s + 1u);
            b[0x1Bu + 8u * s] = 2;
        }
        rc = zxlib_write(b, 256);
        for (s = 0; s < 9u * 2u && !rc; s++) {   /* (its sectors, 256 bytes a piece) */
            memset(b, 0xE5, sizeof b);
            if (t == 0u && s == 0u) {    /* (track 0, sector 1: the spec, the rest 0) */
                memset(b, 0, sizeof b);
                for (i = 0; i < sizeof SPEC; i++)
                    b[i] = SPEC[i];
            } else if (t == 0u && s == 1u)
                memset(b, 0, sizeof b);
            rc = zxlib_write(b, 256);
        }
    }
    if (rc)
        zxlib_abort();
    else
        rc = zxlib_end();
    lib_changed();
    if (rc) {
        say("NOT MADE");
        return rc;
    }
    for (i = 0; i < zxlib.n && !(zxlib.f[i].kind == ZXLIB_DISK && zxlib_same(zxlib.f[i].name, nm)); i++)
        ;
    if (i >= zxlib.n)
        return -1;
    {
        uint32_t was = plat_lock();
        rc = zx_fdc_insert(zxlib_data(i), zxlib.f[i].size) ? -1 : 0;
        disk_addr = rc ? 0u : zxlib.f[i].addr;
        if (!rc)
            machine_reset(ZXK_PLUS3);
        plat_unlock(was);
    }
    if (!rc) {
        disk_changes_in();
        say_name("NEW DISK IN: ", nm);
    }
    return rc;
}
static int disk_from(uint32_t i)
{
    uint32_t was;
    int rc;
    if (zx_fdc.dirty) {                  /* (the disk in before: its changes kept first; the files' places may change; an
                                          * upload's end calls here with its file whole: no writer then) */
        char nm[ZXLIB_NAME + 1];
        memcpy(nm, zxlib.f[i].name, sizeof nm);
        dchg_write();
        for (i = 0; i < zxlib.n && !(zxlib.f[i].kind == ZXLIB_DISK && zxlib_same(zxlib.f[i].name, nm)); i++)
            ;
        if (i >= zxlib.n)
            return ZX_SNAP_KIND;
    }
    was = plat_lock();
    rc = zx_fdc_insert(zxlib_data(i), zxlib.f[i].size) ? ZX_SNAP_KIND : 0;
    disk_addr = rc ? 0u : zxlib.f[i].addr;
    if (!rc && zx_fdc.wd) {              /* (.trd, .scl: the Pentagon, its Beta 128 booting the disk: on the owner's 128 ROMs
                                          * and TR-DOS when all are sent, else on ZX/FM's ROMs and TR-DOS) */
        machine_reset(ZXK_PENT);
        zx_beta_boot();
    } else if (!rc)
        machine_reset(ZXK_PLUS3);
    plat_unlock(was);
    if (!rc)
        disk_changes_in();
    if (!rc) {
        if (!zx_fdc.wd)
            do_type("\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\n", 16);   /* (the menu up, then ENTER: Loader) */
        say_name("DISK IN: ", zxlib.f[i].name);
    }
    return rc;
}

/* the snapshot slot: a file of the library, SLOT.Z80 (a .z80 with its pages coded), either model's; SAVE writes it
 * (the old one deleted once the new one is whole), SEL loads it */
/* REC: the recording, a tape file of the library named after its first header (its name, spaces at the end dropped,
 * .TAP; a name taken: 2, 3, ...), else REC <n>.TAP; each block 48 BASIC's SA-BYTES gives appended as it comes (the
 * machine waiting at SA-BYTES meanwhile): the file written anew, the old one's bytes read where they lie, the block's
 * from the machine's memory, a .tap block (its length, the flag, the bytes, the checksum) */
static char rec_name[ZXLIB_NAME + 1];
static uint32_t rec_blocks, rec_written;  /* (the block waiting written: the machine goes on once SPACE is up) */
static int32_t lib_find(const char *name)
{
    uint32_t i;
    for (i = 0; i < zxlib.n; i++)
        if (zxlib_same(zxlib.f[i].name, name))
            return (int32_t)i;
    return -1;
}
static uint8_t rec_peek(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void rec_name_new(void)
{
    char base[24];
    uint32_t k = 0, i, n, j;
    if (zx.rec_a == 0u && zx.rec_de == 17u) {
        for (i = 0; i < 10u; i++) {
            uint8_t c = rec_peek(zx.rec_ix + 1u + i);
            base[k++] = c >= 32u && c < 127u ? (char)c : '_';
        }
        while (k && base[k - 1u] == ' ')
            k--;
    }
    if (!k) {
        const char *s = "REC ";
        while (*s)
            base[k++] = *s++;
        k += fmt_dec(base + k, zxlib.seq + 1u);
    }
    for (n = 1; ; n++) {
        j = 0;
        for (i = 0; i < k; i++)
            rec_name[j++] = base[i];
        if (n > 1u) {
            rec_name[j++] = ' ';
            j += fmt_dec(rec_name + j, n);
        }
        rec_name[j++] = '.'; rec_name[j++] = 'T'; rec_name[j++] = 'A'; rec_name[j++] = 'P';
        rec_name[j] = 0;
        if (lib_find(rec_name) < 0 || n > 98u)
            break;
    }
}
static void rec_block(void)              /* (the main loop, zx.rec_wait) */
{
    uint8_t b[256];
    uint32_t de = zx.rec_de, len = de + 2u, old, at, n, i, sum = zx.rec_a, was;
    int32_t fi;
    int rc;
    if (!rec_name[0])
        rec_name_new();
    fi = lib_find(rec_name);
    old = fi >= 0 ? zxlib.f[fi].size : 0u;
    say_name("SAVING: ", rec_name);
    draw();
    rc = lib_room(ZXLIB_TAPE, old + 2u + len, rec_name);
    if (!rc) {
        fi = lib_find(rec_name);         /* (the room made may have moved it) */
        rc = old && fi < 0 ? -1 : old ? zxlib_write(zxlib_data((uint32_t)fi), old) : 0;
        b[0] = (uint8_t)(len & 0xFFu);
        b[1] = (uint8_t)(len >> 8);
        b[2] = zx.rec_a;
        if (!rc)
            rc = zxlib_write(b, 3);
        for (at = 0; !rc && at < de; at += n) {
            n = de - at < sizeof b ? de - at : (uint32_t)sizeof b;
            for (i = 0; i < n; i++) {
                b[i] = rec_peek(zx.rec_ix + at + i);
                sum ^= b[i];
            }
            rc = zxlib_write(b, n);
        }
        b[0] = (uint8_t)sum;
        if (!rc)
            rc = zxlib_write(b, 1);
        if (rc)
            zxlib_abort();
        else
            rc = zxlib_end();
        lib_changed();
    }
    if (!rc)
        rec_blocks++;
    if (rc == ZXLIB_NOROOM)
        say("NO ROOM: NOT SAVED");
    else
        say_name(rc ? "NOT SAVED: " : "SAVED: ", rec_name);
    rec_written = 1;
    (void)was;
}
/* the ZX Printer's paper (zxprint.h's ring) into the library: the rows appended to the current printout (kind 8,
 * PRINTOUT n.PRN: 32 bytes a row, the leftmost dot bit 7, 1 black, the first row first) once the printer has stood a
 * second, or its ring is half full: the file written anew, its old rows read where they lie (REC's way), the machine
 * standing meanwhile; a new printout after 10 s without printing or past 2,048 rows (64 KB); the toast PRINTED: and
 * its name */
static char prn_name[ZXLIB_NAME + 1];
static uint32_t prn_last;                /* (plat_ms of the last rows kept, | 1) */
static uint8_t prn_busy;                 /* (writing: the machine stands) */
static void prn_poll(void)
{
    uint32_t n, idle, was, at, old;
    int32_t fi;
    int rc;
    was = plat_lock();
    n = zxp_rows();
    idle = zxp_idle((uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)zx.cpu.t);
    plat_unlock(was);
    if (!n || (idle < zx.cpu_hz && n < ZXP_ROWS / 2u))
        return;
    prn_busy = 1;
    zxl.paused = 1;
    fi = prn_name[0] ? lib_find(prn_name) : -1;
    old = fi >= 0 ? zxlib.f[fi].size : 0u;
    if (fi < 0 || !prn_last || plat_ms() - prn_last > 10000u || old + n * 32u > 65536u) {   /* (a new printout) */
        uint32_t k;
        for (k = 1; k < 999u; k++) {
            uint32_t j = 0;
            const char *s = "PRINTOUT ";
            while (*s) prn_name[j++] = *s++;
            j += fmt_dec(prn_name + j, k);
            prn_name[j++] = '.'; prn_name[j++] = 'P'; prn_name[j++] = 'R'; prn_name[j++] = 'N';
            prn_name[j] = 0;
            if (lib_find(prn_name) < 0)
                break;
        }
        old = 0;
    }
    rc = lib_room(ZXLIB_PRN, old + n * 32u, prn_name);
    if (!rc) {
        fi = lib_find(prn_name);         /* (the room made may have moved it) */
        rc = old && fi < 0 ? -1 : old ? zxlib_write(zxlib_data((uint32_t)fi), old) : 0;
        for (at = 0; !rc && at < n; at++) {
            uint8_t r[32];
            was = plat_lock();
            memcpy(r, zxp_row(at), 32u);
            plat_unlock(was);
            rc = zxlib_write(r, 32u);
        }
        if (rc)
            zxlib_abort();
        else
            rc = zxlib_end();
        lib_changed();
    }
    was = plat_lock();
    zxp_take(n);                         /* (the rows gone either way: the paper torn off) */
    plat_unlock(was);
    prn_last = plat_ms() | 1u;
    prn_busy = 0;
    if (rc == ZXLIB_NOROOM)
        say("NO ROOM: PRINTOUT NOT KEPT");
    else
        say_name(rc ? "PRINTOUT NOT KEPT: " : "PRINTED: ", prn_name);
}
static void rec_go_on(void)              /* (the block written: on through SA/LD-RET once SPACE is up, which SA/LD-RET
                                          * would take for BREAK: a key pressed for "Start tape" is still down then) */
{
    uint32_t was;
    if (!(zx.keys[7] & 1u))
        return;
    was = plat_lock();
    zx_tape_save_done();
    plat_unlock(was);
    rec_written = 0;
}

/* the snapshot slots: "<the program> n.Z80" (n 1-8), the program the tape's name in (else the disk's), its
 * extension dropped, else SLOT; the current slot is SAVE's and SEL's (the SNAPSHOT overlay picks it) */
static uint32_t prog_name(char *out)     /* the program's name: the tape's in (else the disk's, else the snapshot's loaded
                                          * last, a slot's number dropped), its extension dropped, 23 characters at most
                                          * (a map's name); its length (0: none) */
{
    const char *src = "";
    uint32_t i, k = 0, end, key = prog_key(), snap = !prog_keep[0] && !tape_addr && !(disk_addr && disk_machine());
    for (i = 0; i < zxlib.n && key && !snap; i++)
        if (zxlib.f[i].addr == key)
            src = zxlib.f[i].name;
    if (snap)
        src = snap_name;
    if (prog_keep[0])
        src = prog_keep;
    for (end = 0; src[end]; end++)
        ;
    for (i = end; i > 0u && src[i - 1u] != '.'; i--)
        ;
    if (i > 1u)
        end = i - 1u;                    /* (the extension dropped) */
    if (snap && end >= 3u && src[end - 2u] == ' ' && src[end - 1u] >= '1' && src[end - 1u] <= '8')
        end -= 2u;                       /* (a slot's: "NAME 3.Z80" is NAME's) */
    if (end > ZXM_NAME - 1u)
        end = ZXM_NAME - 1u;
    for (i = 0; i < end; i++)
        out[k++] = src[i];
    while (k && out[k - 1u] == ' ')
        k--;
    out[k] = 0;
    return k;
}
static void slot_name(uint32_t n, char *out)
{
    uint32_t k = prog_name(out);
    if (!k) {
        out[k++] = 'S'; out[k++] = 'L'; out[k++] = 'O'; out[k++] = 'T';
    }
    out[k++] = ' ';
    k += fmt_dec(out + k, n);
    out[k++] = '.'; out[k++] = 'Z'; out[k++] = '8'; out[k++] = '0';
    out[k] = 0;
}
static int32_t slot_file(uint32_t n)     /* slot n's file in the library, or -1 */
{
    char nm[ZXLIB_NAME + 1];
    slot_name(n, nm);
    return lib_find(nm);
}
/* a snapshot's tape (in its file's header from ZXLIB_EXTRA, 180 bytes): "ZXFMTAP1", the tape's name (32), zx_tape's
 * state as 34 words (its pointers as places in the tape; the signal's times from the frame's T-state, a load starting
 * the frame at 0), a CRC-32 of the 176: loading the snapshot puts that tape in again where it stood */
#define TAPE_KEPT 180u
#define TAPE_WORDS 34u
static uint32_t tape_keep(uint8_t *x)    /* the tape in as x, or 0: none */
{
    const zx_tape_t *t = &zx_tape;
    uint32_t v[TAPE_WORDS], k = 0, i;
    int32_t f = -1;
    for (i = 0; i < zxlib.n && tape_addr; i++)
        if (zxlib.f[i].addr == tape_addr)
            f = (int32_t)i;
    if (f < 0 || !t->data)
        return 0;
    memcpy(x, "ZXFMTAP1", 8);
    memcpy(x + 8, zxlib.f[f].name, ZXLIB_NAME);
    v[k++] = t->tzx; v[k++] = t->pos; v[k++] = t->block; v[k++] = t->blocks; v[k++] = t->loaded;
    v[k++] = t->phase; v[k++] = t->level; v[k++] = t->half; v[k++] = t->used;
    v[k++] = (uint32_t)(t->edge_t - zx.cpu.t);
    v[k++] = t->bp >= t->data && t->bp <= t->data + t->len ? (uint32_t)(t->bp - t->data) : 0xFFFFFFFFu;   /* (one left
                                                                         * from another tape: none) */
    v[k++] = t->bn; v[k++] = t->bi; v[k++] = t->bit; v[k++] = t->count;
    v[k++] = t->seq >= t->data && t->seq <= t->data + t->len ? (uint32_t)(t->seq - t->data) : 0xFFFFFFFFu;
    v[k++] = t->p_pilot; v[k++] = t->p_sync1; v[k++] = t->p_sync2; v[k++] = t->p_zero; v[k++] = t->p_one;
    v[k++] = t->pause_ms; v[k++] = t->t_sample; v[k++] = t->loop_pos; v[k++] = t->loop_n; v[k++] = t->cur;
    v[k++] = t->manual; v[k++] = t->idle; v[k++] = zx.tape_play; v[k++] = zx.ear_in; v[k++] = t->len;
    v[k++] = 0; v[k++] = 0; v[k++] = 0;   /* (kept for later) */
    for (i = 0; i < TAPE_WORDS; i++)
        zxlib_wr32(x + 40u + 4u * i, v[i]);
    zxlib_wr32(x + 176u, zxlib_crc(0, x, 176u));
    return TAPE_KEPT;
}
static int tape_resume(const uint8_t *x) /* after a snapshot's load: its tape in again where it stood; 0, 1 (none kept),
                                          * -1 (that tape not in the library) */
{
    zx_tape_t *t = &zx_tape;
    uint32_t v[TAPE_WORDS], i, was;
    int32_t f = -1;
    if (!x || memcmp(x, "ZXFMTAP1", 8) || zxlib_rd32(x + 176u) != zxlib_crc(0, x, 176u))
        return 1;
    for (i = 0; i < TAPE_WORDS; i++)
        v[i] = zxlib_rd32(x + 40u + 4u * i);
    for (i = 0; i < zxlib.shown; i++)
        if (zxlib.f[i].kind == ZXLIB_TAPE && zxlib.f[i].size == v[30] && !memcmp(zxlib.f[i].name, x + 8, ZXLIB_NAME))
            f = (int32_t)i;
    if (f < 0 || tape_from((uint32_t)f))
        return -1;
    if (v[0] != t->tzx || v[1] > t->len || v[25] > t->len || v[3] != t->blocks ||   /* (the same tape, places in it) */
        (v[10] != 0xFFFFFFFFu && (v[10] > t->len || v[11] > t->len - v[10])) ||
        (v[15] != 0xFFFFFFFFu && v[15] > t->len))
        return 0;                       /* (else at its start) */
    was = plat_lock();
    t->pos = v[1]; t->block = v[2]; t->loaded = v[4];
    t->phase = (uint8_t)v[5]; t->level = (uint8_t)v[6]; t->half = (uint8_t)v[7]; t->used = (uint8_t)v[8];
    t->edge_t = (int32_t)v[9] + zx.cpu.t;
    t->bp = v[10] == 0xFFFFFFFFu ? 0 : t->data + v[10];
    t->bn = v[11]; t->bi = v[12]; t->bit = v[13]; t->count = v[14];
    t->seq = v[15] == 0xFFFFFFFFu ? 0 : t->data + v[15];
    t->p_pilot = v[16]; t->p_sync1 = v[17]; t->p_sync2 = v[18]; t->p_zero = v[19]; t->p_one = v[20];
    t->pause_ms = v[21]; t->t_sample = v[22]; t->loop_pos = v[23]; t->loop_n = v[24]; t->cur = v[25];
    t->manual = (uint8_t)v[26]; t->idle = v[27];
    zx.tape_play = (uint8_t)(v[28] ? 1u : 0u);
    zx.ear_in = (uint8_t)(v[29] & 1u);
    plat_unlock(was);
    return 0;
}
/* a snapshot's disk (when no tape is kept: the header's same bytes): "ZXFMDSK1", the disk's name (32), the cylinders
 * under the heads (2), a CRC-32 of the 42: loading the snapshot puts that disk in drive A again, no reset */
#define DISK_KEPT 46u
static uint32_t disk_keep(uint8_t *x)    /* the disk in as x, or 0: none */
{
    uint32_t i;
    int32_t f = -1;
    for (i = 0; i < zxlib.n && disk_addr; i++)
        if (zxlib.f[i].addr == disk_addr)
            f = (int32_t)i;
    if (f < 0 || !zx_fdc.img)
        return 0;
    memcpy(x, "ZXFMDSK1", 8);
    memcpy(x + 8, zxlib.f[f].name, ZXLIB_NAME);
    x[40] = zx_fdc.pcn[0];
    x[41] = zx_fdc.pcn[1];
    zxlib_wr32(x + 42u, zxlib_crc(0, x, 42u));
    return DISK_KEPT;
}
static int disk_resume(const uint8_t *x) /* after a snapshot's load: its disk in drive A again; 0, 1 (none kept), -1 (that
                                          * disk not in the library) */
{
    uint32_t i, was;
    int32_t f = -1;
    if (!x || memcmp(x, "ZXFMDSK1", 8) || zxlib_rd32(x + 42u) != zxlib_crc(0, x, 42u))
        return 1;
    for (i = 0; i < zxlib.shown; i++)
        if (zxlib.f[i].kind == ZXLIB_DISK && !memcmp(zxlib.f[i].name, x + 8, ZXLIB_NAME))
            f = (int32_t)i;
    if (f < 0)
        return -1;
    was = plat_lock();
    if (zx_fdc_insert(zxlib_data((uint32_t)f), zxlib.f[f].size)) {
        plat_unlock(was);
        return -1;
    }
    zx_fdc.present = 1;
    zx_fdc.pcn[0] = x[40];
    zx_fdc.pcn[1] = x[41];
    disk_addr = zxlib.f[f].addr;
    plat_unlock(was);
    disk_changes_in();
    return 0;
}
static const char *keep_resume(const uint8_t *x)   /* a snapshot's tape, else its disk, in again: the toast's words */
{
    int r = tape_resume(x);
    if (r == 1)
        return disk_resume(x) < 0 ? "ITS DISK IS GONE: " : "LOADED: ";
    return r < 0 ? "ITS TAPE IS GONE: " : "LOADED: ";
}
static void do_save(uint32_t n)          /* the machine into slot n (it stands meanwhile: the main loop runs between the
                                          * halves) */
{
    static zx_z80c_t e;
    uint8_t b[256], tk[TAPE_KEPT];
    char nm[ZXLIB_NAME + 1];
    uint32_t len, at, tkn;
    int32_t old;
    int rc;
    zxl.paused = 1;
    slot_name(n, nm);
    len = zx_snap_z80c_begin(&e);
    rc = lib_room(ZXLIB_SNAP, len, nm);
    old = lib_find(nm);
    if (rc == ZXLIB_NOROOM && old >= 0 &&   /* (no room beside the old one: it goes first, when its blocks and the free
                                              * ones are enough; a power cut now loses it) */
        zxlib_free_kb() / 4u + zxlib_blocks_for(zxlib.f[old].size) >= zxlib_blocks_for(len)) {
        zxlib_delete((uint32_t)old);
        lib_changed();
        rc = lib_room(ZXLIB_SNAP, len, nm);   /* (files moved out of the way when the room is in pieces) */
    }
    if (rc) {
        say(rc == ZXLIB_NOROOM ? "NO ROOM: DELETE A FILE" : "NOT SAVED");
        return;
    }
    say("SAVING");
    draw();                              /* (the toast up before the flash's work) */
    tkn = 0;                             /* (in the file's header: the disk in, on the +2A / +3 running it; else the tape in,
                                          * where it stands; else the disk) */
    if ((zx.kind == ZXK_PLUS3 && zx_fdc.present) || disk_machine())
        tkn = disk_keep(tk);
    if (!tkn)
        tkn = tape_keep(tk);
    if (!tkn)
        tkn = disk_keep(tk);
    if (tkn)
        zxlib_extra(tk, tkn);
    for (at = 0; at < len && !rc; at += sizeof b) {
        uint32_t k = len - at < sizeof b ? len - at : (uint32_t)sizeof b;
        zx_snap_z80c_next(&e, b, k);
        rc = zxlib_write(b, k);
    }
    if (rc)
        zxlib_abort();
    else
        rc = zxlib_end();
    lib_changed();
    if (rc)
        say("NOT SAVED");
    else
        say_name("SAVED: ", nm);
}
static void sov_pick(void)              /* the SNAPSHOT overlay's picked slot's screen read from its file */
{
    int32_t f = slot_file(sov_at + 1u);
    sov_scr_m = -1;
    if (f >= 0 && !zx_snap_screen(zxlib_data((uint32_t)f), zxlib.f[f].size, sov_scr))
        sov_scr_m = zx_snap_model(zxlib_data((uint32_t)f), zxlib.f[f].size);
}
static void do_load(uint32_t n)
{
    char nm[ZXLIB_NAME + 1];
    int32_t i;
    disk_changes_save();                 /* (the disk's changes kept before the machine goes; files may move) */
    slot_name(n, nm);
    i = lib_find(nm);
    if (i < 0) {
        say_name("EMPTY: ", nm);
        return;
    }
    if (snap_from(zxlib_data((uint32_t)i), zxlib.f[i].size))
        say_name("NOT LOADED: ", nm);
    else {
        snap_named(nm);
        say_name(keep_resume(zxlib_extra_of((uint32_t)i)), nm);
    }
}

static void do_rewind(void)
{
    uint32_t was = plat_lock();
    zx_tape_rewind();
    plat_unlock(was);
    say(zx_tape.blocks ? "TAPE AT ITS START" : "NO TAPE IN");
}

/* the menu's values: what a value row shows, and a change to it (at once) */
static const uint8_t GLOW_W[5] = {0, 5, 8, 16, 24};   /* AFTERGLOW's weights, in 32ths: OFF, 15%, 25%, 50%, 75% */
static uint32_t menu_count(uint32_t m)
{
    return m == M_SLOT ? 8u : m == M_JOY ? J_N : m == M_SOUND ? 4u : m == M_TAPE ? 3u : m == M_GLOW ? 5u :
           m == M_MACHINE ? ZXK_N : m == M_ROMS ? 2u : m == M_FIT ? ZXS_N : m == M_FILTER ? ZXF_N : m == M_PAL ? ZXP_N : m == M_TS ? 2u : m == M_CHIP ? 3u : m == M_SPEED ? SPEED_N :
           M_VALUE(m) ? 2u : 0u;
}
static uint32_t menu_get(uint32_t m)
{
    switch (m) {
    case M_SLOT: return snap_cur - 1u;
    case M_REC: return zx.rec_on ? 1u : 0u;
    case M_FAST: return zxl.user_fast ? 1u : 0u;
    case M_PAUSE: return user_pause ? 1u : 0u;
    case M_PRN: return zxp_attach;
    case M_FIT: return zx_scr_mode;
    case M_FILTER: return zx_fit_filter;
    case M_PAL: return zx_pic_id;
    case M_TS: return zx.ts_on;
    case M_CHIP: return zxl_ay_none ? 2u : zxl.ay.ym ? 1u : 0u;
    case M_SPEED: {
        uint32_t i;
        for (i = 0; i < SPEED_N && SPEED_PCT[i] != zxl_speed; i++)
            ;
        return i < SPEED_N ? i : 2u;
    }
    case M_PLAY: return zx.tape_play ? 1u : 0u;
    case M_TAPE: return ff_on ? (ff_real ? (ff_heard ? 2u : 1u) : 0u) : zx.tape_real ? (zx.tape_heard ? 2u : 1u) : 0u;
    case M_MACHINE: return machine < ZXK_N ? machine : 0u;
    case M_ROMS: return rom_pref;
    case M_JOY: return joy;
    case M_MAP:                          /* (the map in use's place in the MAP list) */
    {
        uint32_t i;
        for (i = 0; i < map_n && map_choice[i] != zxm.top; i++)
            ;
        return i < map_n ? i : 0u;
    }
    case M_SOUND: return muted ? 3u : zxl.stereo ? (zxl.ay.acb ? 2u : 1u) : 0u;
    case M_GLOW: {
        uint32_t i = 0;
        while (i < 4u && GLOW_W[i] != zxl.glow)
            i++;
        return i;
    }
    default: return 0;
    }
}
static const char *menu_value(uint32_t m)
{
    static const char *const PLAY[2] = {"STOPPED", "PLAYING"}, *const TAPE[3] = {"INSTANT", "REAL", "REAL+SOUND"},
                             *const MACH[ZXK_N] = {"48K", "128K", "+2", "PENTAGON", "+2A/+3", "16K"}, *const SOUND[4] = {"MONO", "STEREO ABC", "STEREO ACB", "MUTED"},
                             *const GLOW[5] = {"OFF", "15%", "25%", "50%", "75%"},
                             *const FIT[ZXS_N] = {"FIT", "STRETCH", "CROP", "ZOOM", "BORDER"},
                             *const FILTER[ZXF_N] = {"AVERAGE", "NEAREST", "SHARP"},
                             *const PAL[ZXP_N] = {"SPECTRUM", "GREYSCALE", "GREEN", "AMBER"};
    static const char *const SLOT[8] = {"1", "2", "3", "4", "5", "6", "7", "8"};
    uint32_t v = menu_get(m);
    switch (m) {
    case M_SLOT: return SLOT[v < 8u ? v : 0u];
    case M_REC: case M_FAST: case M_PAUSE: case M_PRN: return v ? "ON" : "OFF";
    case M_PLAY: return PLAY[v];
    case M_TAPE: return TAPE[v];
    case M_MACHINE: return MACH[v];
    case M_JOY: return JOY_VAL[v];
    case M_SOUND: return SOUND[v];
    case M_GLOW: return GLOW[v];
    case M_FIT: return FIT[v];
    case M_FILTER: return FILTER[v];
    case M_PAL: return PAL[v];
    case M_TS: return v ? "ON" : "OFF";
    case M_CHIP: return v == 2u ? "NONE" : v ? "YM2149" : "AY-3-8912";
    case M_SPEED: return SPEED_TXT[v < SPEED_N ? v : 2u];
    default: return "";
    }
}
static const char *menu_label(uint32_t m, uint32_t arg)
{
    switch (m) {
    case M_FILE: return zxlib.shown && arg < zxlib.shown ? zxlib.f[arg].name : "NO FILES";
    case M_MACH: return KIND[arg < ZXK_N ? arg : 0u];
    case M_ROMI: return arg ? "ZX/FM'S ROM" : "OWNER'S ROMS";
    case M_MAPI: return map_n ? zxm.map[map_choice[arg < map_n ? arg : 0u]].name : "BASE";
    case M_MACI: return arg < zxm.nmacro ? zxm.macro[arg].name : "";
    case M_LOAD: {                       /* (as the file's kind is taken: a tape AUTOLOADed, a disk started, a map used) */
        uint32_t k = menu_file < zxlib.n ? zxlib.f[menu_file].kind : 0u;
        return k == ZXLIB_TAPE ? "AUTOLOAD" : k == ZXLIB_DISK ? "START THE +3 WITH IT" : k == ZXLIB_MAP ? "USE" :
               k == ZXLIB_ROM ? "START ITS MACHINE" : k == ZXLIB_PRN ? "SHOW IT" : "LOAD";
    }
    default: return MENU[m];
    }
}
static const char *menu_mark(uint32_t m, uint32_t arg)
{
    if (m == M_MACH)
        return arg == machine ? "IN USE" : rom_lacks(arg) || rom_pref ? "ZX/FM ROM" : "";
    if (m == M_ROMI)
        return arg == own_rom ? "IN USE" : !arg && rom_lacks(machine) ? "NOT SENT" : "";
    if (m == M_MAPI)
        return arg < map_n && map_choice[arg] == zxm.top ? "IN USE" : "";
    if (m == M_MACI && arg < zxm.nmacro) {   /* (the key it is on) */
        static char on[12];
        int32_t f = lib_find(ZXM_MINE ".ZXMAP");
        if (f >= 0 && zxm_fl_key_of((const char *)zxlib_data((uint32_t)f), zxlib.f[f].size, zxm.macro[arg].name, on, sizeof on))
            return on;
    }
    return "";
}
static void menu_set(uint32_t m, uint32_t v)
{
    uint32_t was;
    switch (m) {
    case M_SLOT: {                       /* the current slot: SAVE's and SEL's */
        char nm[ZXLIB_NAME + 1];
        snap_cur = v + 1u;
        slot_name(snap_cur, nm);
        say_name(slot_file(snap_cur) >= 0 ? "SLOT: " : "SLOT (EMPTY): ", nm);
        break;
    }
    case M_ROMS:                         /* the ROM the machines run: the owner's (ZX/FM's when not sent), ZX/FM's; a reset */
        if (v != rom_pref) {
            rom_pref = v;
            was = plat_lock();
            machine_reset(machine);
            plat_unlock(was);
            say_name(own_rom ? "ZX/FM ROM: " : "MACHINE: ", KIND[machine]);
        }
        break;
    case M_REC: fn_run(ZXFN_REC); break;
    case M_FAST: fn_run(ZXFN_FAST); break;
    case M_PAUSE: fn_run(ZXFN_PAUSE); break;
    case M_PRN:                          /* the ZX Printer on the edge connector (16K, 48K, 128K, +2): at once, no reset */
        was = plat_lock();
        zxp_attach = (uint8_t)v;
        zxp.on = (uint8_t)(v && ZXP_FITS(zx.kind));
        if (!zxp.on) zxp_reset();
        plat_unlock(was);
        say(!v ? "ZX PRINTER: OFF" : zxp.on ? "ZX PRINTER: ON" : "ZX PRINTER: NOT ON THIS MACHINE");
        break;
    case M_FIT: zx_scr_mode = (uint8_t)v; break;   /* (the rows' hashes see the new picture: every row goes out) */
    case M_FILTER: zx_fit_filter = (uint8_t)v; break;
    case M_PAL: zx_palette(v); break;
    case M_CHIP:                         /* the AY-3-8912 or Yamaha's YM2149 (its envelope's 32 steps), both chips; or NONE:
                                          * no sound chip (its ports as on a Spectrum without one) */
        was = plat_lock();
        zxl_ay_none = (uint8_t)(v == 2u);
        zx.ay_on = (uint8_t)!zxl_ay_none;
        if (v < 2u) {
            zxay_set_ym(&zxl.ay, v);
            zxay_set_ym(&zxl.ay2, v);
        }
        plat_unlock(was);
        break;
    case M_SPEED:                        /* the machine's speed: its time a half, its sound and the tape with it */
        was = plat_lock();
        zxl_speed = SPEED_PCT[v < SPEED_N ? v : 2u];
        zxl_speed_apply();
        plat_unlock(was);
        break;
    case M_TS:                           /* TurboSound: a second AY (FFFD 0xFE picks it, 0xFF the first) */
        was = plat_lock();
        zx.ts_on = (uint8_t)v;
        zx.ay_chip = 0;
        plat_unlock(was);
        break;
    case M_PLAY:                         /* the tape's signal started or stopped by hand (a loader AUTO PLAY misses) */
        if (!zx_tape.blocks) {
            say("NO TAPE IN");
            break;
        }
        was = plat_lock();
        zx_tape_play(v ? 1 : 0);
        plat_unlock(was);
        break;
    case M_TAPE:                         /* INSTANT (the ROM's loads at once), REAL (every block as its signal), REAL+SOUND
                                          * (the same heard, at its own speed: no FAST) */
        was = plat_lock();
        ff_on = 0;                       /* (a choice here ends a FAST FORWARD: this is the mode now) */
        zx.tape_real = v ? 1u : 0u;
        zx.tape_heard = v == 2u ? 1u : 0u;
        if (!zx.tape_heard)
            zx.tape_snd = 0;
        zx.tape_on = zx_tape.blocks && !zx.tape_real;
        plat_unlock(was);
        break;
    case M_MACHINE: do_machine(v); break;   /* (a reset) */
    case M_JOY: joy = v; break;
    case M_MAP: map_choose(map_choice[v]); break;
    case M_SOUND:                        /* MONO (the speaker plays one side), STEREO ABC (the AY's A left, C right), STEREO
                                          * ACB (A left, B right), MUTED */
        muted = v == 3u ? 1u : 0u;
        zxl.stereo = v == 1u || v == 2u ? 1u : 0u;
        was = plat_lock();
        zxl.ay.acb = zxl.ay2.acb = v == 2u ? 1u : 0u;
        plat_unlock(was);
        break;
    case M_GLOW:                         /* (switched on: the picture shown is its own frame before, till the next) */
        if (!zxl.glow && GLOW_W[v] && held >= 0)
            memcpy(&zxl.prev[held], &zxl.fr[held], sizeof zxl.fr[0]);
        zxl.glow = GLOW_W[v];
        break;
    default: break;
    }
}
/* GLO's options kept: a file of the library's own (SETTINGS, kind ZXLIB_SET, not listed), written when the menu closes
 * with one changed, read at power-on: "ZXFMSET1", then (id, value) pairs, the ids fixed for good (1 MACHINE, 2 JOYSTICK,
 * 3 SOUND's OUTPUT, 4 TAPE LOADS, 5 FIT, 6 FILTER, 7 AFTERGLOW, 8 PALETTE, 9 TURBOSOUND, 10 CHIP, 11 ROMS, 12 ZX PRINTER,
 * 13 SPEED; values as the menu's); an id or a value this build does not
 * know is skipped */
#define SET_NAME "SETTINGS"
static const uint8_t SET_ROW[13] = {M_MACHINE, M_JOY, M_SOUND, M_TAPE, M_FIT, M_FILTER, M_GLOW, M_PAL, M_TS, M_CHIP,
                                    M_ROMS, M_PRN, M_SPEED};
static uint8_t set_kept[sizeof SET_ROW];   /* (as the flash has them) */
static char set_map_kept[ZXM_NAME];      /* (the map in use, by its name: pairs 0x40 + i, its characters) */
static int set_map_same(void)
{
    const char *s = map_chosen;
    uint32_t i;
    for (i = 0; i < ZXM_NAME; i++) {
        if (s[i] != set_map_kept[i])
            return 0;
        if (!s[i])
            return 1;
    }
    return 1;
}
static void set_map_keep(void)
{
    const char *s = map_chosen;
    uint32_t i;
    for (i = 0; i < ZXM_NAME - 1u && s[i]; i++)
        set_map_kept[i] = s[i];
    set_map_kept[i] = 0;
}
static void settings_now(uint8_t *v)
{
    uint32_t k;
    for (k = 0; k < sizeof SET_ROW; k++)
        v[k] = (uint8_t)menu_get(SET_ROW[k]);
}
static void settings_load(void)
{
    uint32_t i, k, pass;
    for (i = 0; i < zxlib.n && !(zxlib.f[i].kind == ZXLIB_SET && zxlib_same(zxlib.f[i].name, SET_NAME)); i++)
        ;
    if (i < zxlib.n && zxlib.f[i].size >= 8u && !memcmp(zxlib_data(i), "ZXFMSET1", 8)) {
        const uint8_t *d = zxlib_data(i);
        uint32_t n = zxlib.f[i].size;
        char mn[ZXM_NAME];
        uint32_t mk = 0;
        for (pass = 0; pass < 2u; pass++)   /* (the machine first: it is a reset) */
            for (k = 8; k + 1u < n; k += 2u) {
                uint32_t id = d[k], v = d[k + 1u], m;
                if (pass == 1u && id >= 0x40u && id < 0x40u + ZXM_NAME - 1u && id - 0x40u == mk)
                    mn[mk++] = (char)v;  /* (the map in use's name) */
                if (!id || id > sizeof SET_ROW || (id == 1u) != (pass == 0u))
                    continue;
                m = SET_ROW[id - 1u];
                if (v < menu_count(m) && v != menu_get(m))
                    menu_set(m, v);
            }
        mn[mk] = 0;
        if (mk && zxm_find(mn) != ZXM_NONE)
            map_choose(zxm_find(mn));
    }
    settings_now(set_kept);
    set_map_keep();
}
static void settings_save(void)
{
    uint8_t b[8 + 2 * sizeof SET_ROW + 2 * ZXM_NAME], v[sizeof SET_ROW];
    uint32_t k, n;
    const char *mn = map_chosen;
    int rc;
    settings_now(v);
    if ((!memcmp(v, set_kept, sizeof v) && set_map_same()) || up_kind)
        return;                          /* (unchanged; an upload writing: at the next close) */
    memcpy(b, "ZXFMSET1", 8);
    for (k = 0; k < sizeof SET_ROW; k++) {
        b[8 + 2 * k] = (uint8_t)(k + 1u);
        b[9 + 2 * k] = v[k];
    }
    n = 8u + 2u * sizeof SET_ROW;
    for (k = 0; k < ZXM_NAME - 1u && mn[k]; k++) {   /* (the map in use: its name, a character a pair) */
        b[n++] = (uint8_t)(0x40u + k);
        b[n++] = (uint8_t)mn[k];
    }
    zxl.paused = 1;                      /* (the menu just closed: the machine still stands) */
    rc = lib_room(ZXLIB_SET, n, SET_NAME);
    if (!rc) {
        rc = zxlib_write(b, n);
        if (rc)
            zxlib_abort();
        else
            rc = zxlib_end();
    }
    lib_changed();
    if (rc)
        say("SETTINGS NOT SAVED");
    else {
        memcpy(set_kept, v, sizeof v);
        set_map_keep();
    }
}

static void menu_turn(int32_t d)         /* K1 / ALGORITHM: the row's value d steps on, stopping at both ends */
{
    uint32_t m = menu_item();
    int32_t n = (int32_t)menu_count(m), v;
    if (!M_VALUE(m) || !n) {
        say(M_SUB(m) ? "REC OPENS IT" : "EDIT RUNS IT");
        return;
    }
    v = (int32_t)menu_get(m) + d;
    v = v < 0 ? 0 : v >= n ? n - 1 : v;
    if ((uint32_t)v != menu_get(m))
        menu_set(m, (uint32_t)v);
}

/* the TAPE overlay's work */
static void ov_blocks(void)              /* the picked tape's blocks listed, the one it stands at picked (or the first) */
{
    const zxlib_file_t *f = &zxlib.f[ov_t[ov_tape]];
    ov_n = zx_tape_list(zxlib_data(ov_t[ov_tape]), f->size, ov_at, OV_MAX);
    if (ov_n > OV_MAX)
        ov_n = OV_MAX;
    uint32_t here = zx_tape_here(NULL);
    ov_block = tape_addr == f->addr && here < ov_n ? here : 0u;
    ov_top = ov_block >= MENU_VIS ? ov_block + 1u - MENU_VIS : 0u;
}
static void ov_show(void)                /* the overlay opened (the menu closed); none without a tape in the library */
{
    uint32_t i, k = 0, was;
    for (i = 0; i < zxlib.n; i++)        /* (the tape in first, then the others, the newest first) */
        if (zxlib.f[i].kind == ZXLIB_TAPE && zxlib.f[i].addr == tape_addr)
            ov_t[k++] = (uint8_t)i;
    for (i = 0; i < zxlib.n; i++)
        if (zxlib.f[i].kind == ZXLIB_TAPE && zxlib.f[i].addr != tape_addr)
            ov_t[k++] = (uint8_t)i;
    ov_tn = k;
    menu_open = 0;
    if (!k) {
        say("NO TAPES: SEND ONE FROM A PC");
        return;
    }
    ov_tape = 0;
    ov_blocks();
    was = plat_lock();                   /* (a signal running: stopped where it is, kept to go on from) */
    ov_res_play = zx.tape_play;
    ov_res_manual = zx_tape.manual;
    ov_res_ear = zx.ear_in;
    ov_res_skip = zx.skip_pc;
    if (zx.tape_play)
        zx_tape_play(0);
    plat_unlock(was);
    ov_open = 1;
}

static void ov_resume(void)              /* the signal the overlay stopped going on from the very pulse */
{
    uint32_t was;
    if (!ov_res_play || !zx_tape.blocks)
        return;
    was = plat_lock();
    zx.tape_play = 1;
    zx_tape.manual = (uint8_t)ov_res_manual;
    zx_tape.idle = 0;
    zx.ear_in = (uint8_t)ov_res_ear;
    zx.skip_pc = ov_res_skip;
    plat_unlock(was);
    ov_res_play = 0;
}
static void ov_put(int autoload)         /* the picked tape in at the picked block (PLAY: 0), or AUTOLOADed from it
                                          * (EDIT: 1); SEL (2), FAST FORWARD: TAPE LOADS made INSTANT and the load
                                          * going on, no reset: on the block the tape stands at, the ROM's loader
                                          * waiting for its block taken by the trap at once (zx_tape_ff), else the
                                          * signal from the very pulse (FAST); on another, the tape put in as PLAY */
{
    uint32_t fi = ov_t[ov_tape], k = ov_block, was, j;
    int same = zxlib.f[fi].addr == tape_addr && k == zx_tape_here(NULL);
    char b[64], kept[ZXLIB_NAME + 1];
    ov_open = 0;
    kept[0] = 0;                         /* (another tape: the running program's, kept if it goes on) */
    if (zxlib.f[fi].addr != tape_addr) {
        if (prog_keep[0])
            memcpy(kept, prog_keep, sizeof kept);
        else
            for (j = 0; tape_addr && j < zxlib.n; j++)
                if (zxlib.f[j].addr == tape_addr) {
                    memcpy(kept, zxlib.f[j].name, ZXLIB_NAME);
                    kept[ZXLIB_NAME] = 0;
                }
    }
    if (zxlib.f[fi].addr != tape_addr && tape_from(fi)) {
        ov_res_play = 0;
        say("NOT A TAPE");
        return;
    }
    if (!autoload) {                     /* PLAY: loads it. A loader waiting (48 BASIC's LD-BYTES, a loader's edge loop, the
                                          * signal running): the tape put in there (on the block it stands at, the
                                          * signal on from the very pulse); the machine idle in the editor or the
                                          * 128's menu (in ROM, FLAGS' bit 7 clear: no program running): AUTOLOAD
                                          * from there; a program running: put in, for its next load */
        uint32_t pc = zx.cpu.pc;
        int loading = ov_res_play || zx_tape.det_n >= ZXT_DETECT ||
                      (pc >= 0x0556u && pc < 0x0605u && zx.rd[0] == zx.rom48);
        if (loading && same) {
            ov_resume();
            say("THE LOAD GOES ON");
            return;
        }
        if (!loading && pc < 0x4000u && !(zx.rd[1][0x1C3Bu] & 0x80u))
            autoload = 1;
    }
    if (autoload == 2) {                 /* (INSTANT for this load: TAPE LOADS's mode kept, put back by ff_follow) */
        was = plat_lock();
        if (!ff_on) {
            ff_real = zx.tape_real;
            ff_heard = zx.tape_heard;
            ff_snd = zx.tape_snd;
            ff_on = 1;
        }
        ff_ms = plat_ms();
        ff_loaded = zx_tape.loaded;
        zx.tape_real = 0;
        zx.tape_heard = 0;
        zx.tape_snd = 0;
        zx.tape_on = zx_tape.blocks > 0;
        plat_unlock(was);
        if (same) {
            was = plat_lock();
            j = (uint32_t)(zx_tape_ff() || zo_ld_ff());   /* (the original's loader, or ZX/FM's ROM's) */
            plat_unlock(was);
            if (j)
                ov_res_play = 0;
            else
                ov_resume();
            say("FAST FORWARD");
            return;
        }
    }
    ov_res_play = 0;
    if (autoload != 1 && kept[0]) {      /* (put in as the program goes on: still its program, its map kept) */
        memcpy(prog_keep, kept, sizeof prog_keep);
        prog_seen = 1;
    }
    if (autoload == 1)
        do_autoload();                   /* (a reset, the tape to its start, LOAD "" typed: then the block picked) */
    was = plat_lock();
    zx_tape_seek(k);
    plat_unlock(was);
    if (autoload != 1 && !tape_say_128()) {   /* (a toast: AT 6: Bytes: name) */
        b[0] = 'A'; b[1] = 'T'; b[2] = ' ';
        j = 3u + fmt_dec(b + 3, k + 1u);
        b[j++] = ':';
        b[j++] = ' ';
        zx_tape_label(zxlib_data(fi), zxlib.f[fi].size, ov_at[k], b + j);
        b[30] = 0;
        say(b);
    }
}

static void file_load(uint32_t i);      /* (below) */
static void menu_pop(void);              /* (below) */
static void mac_start(uint32_t m, uint32_t again);   /* (below, with the macros) */
static void mrec_start(void);
static void mrec_ask(uint32_t m);
static void mrec_delete(uint32_t m);
static void menu_run(void)               /* EDIT: the action picked runs; the menu closes (the machine goes on), but for
                                          * DELETE */
{
    uint32_t m = menu_item(), a = menu_arg;
    if (!M_ACTION(m))
        return;
    if (m != M_DELETE && m != M_MDEL)
        menu_open = 0;
    switch (m) {
    case M_FILE:                         /* a file's row: loaded, put in or used, as its kind is */
        if (!zxlib.shown)
            say("NO FILES: SEND ONE FROM A PC");
        else
            file_load(a);
        break;
    case M_MACH: do_machine(a); break;  /* (a reset) */
    case M_ROMI: menu_set(M_ROMS, a); break;   /* (a reset) */
    case M_MAPI:
        if (a < map_n) {
            map_choose(map_choice[a]);
            say_name("MAP: ", zxm.map[map_choice[a]].name);
        }
        break;
    case M_SSAVE: fn_run(ZXFN_SAVE); break;
    case M_SLOAD: fn_run(ZXFN_LOAD); break;
    case M_SLOTS: fn_run(ZXFN_SAVE_SLOTS); break;
    case M_NMI: fn_run(ZXFN_NMI); break;
    case M_BLOCKS: ov_show(); break;
    case M_MAPS: maps_show(); break;
    case M_RESET: do_reset(); break;
    case M_AUTOLOAD: do_autoload(); break;
    case M_NEWDISK:                      /* a blank +3 disk made, in drive A */
        disk_new();
        break;
    case M_EJECT: {                      /* the disk out of drive A (+3DOS then finds it not ready); its changes kept first */
        uint32_t was;
        disk_changes_save();
        was = plat_lock();
        zx_fdc_eject();
        plat_unlock(was);
        say(disk_addr ? "THE DISK IS OUT" : "NO DISK IN");
        disk_addr = 0;
        break;
    }
    case M_LOAD: file_load(menu_file); break;   /* (the file's actions: LOAD, AUTOLOAD, USE ...) */
    case M_DELETE:                       /* (the file's actions: back to the files, the menu open) */
        if (menu_file < zxlib.shown) {
            char name[ZXLIB_NAME + 1];
            memcpy(name, zxlib.f[menu_file].name, sizeof name);
            say_name(zxlib_delete(menu_file) ? "NOT DELETED: " : "DELETED: ", name);
            lib_changed();
        }
        menu_pop();
        if (menu_at >= menu_rows())
            menu_at = menu_rows() - 1u;
        file_at = menu_at;
        break;
    case M_REWIND: do_rewind(); break;
    case M_MREC: mrec_start(); break;
    case M_MACI: mac_start(a, 0); break;
    case M_MPLAY:
        if (menu_mac_now() < zxm.nmacro)
            mac_start(menu_mac_now(), 0);
        break;
    case M_MKEY: mrec_ask(menu_mac_now()); break;
    case M_MDEL:                         /* (back to MACROS, the menu open) */
        mrec_delete(menu_mac_now());
        menu_pop();
        if (menu_at >= menu_rows())
            menu_at = menu_rows() - 1u;
        break;
    default: break;
    }
}
static void file_load(uint32_t i)        /* the library's file i: a tape inserted and AUTOLOADed, a snapshot loaded, a disk
                                          * put in (the +3 started with it), a map used */
{
    if (i >= zxlib.shown)
        return;
    if (zxlib.f[i].kind == ZXLIB_TAPE) {
        if (tape_from(i))
            say("NOT A TAPE");
        else
            do_autoload();
    } else if (zxlib.f[i].kind == ZXLIB_ROM) {   /* (a ROM: its machine started) */
        do_machine(zxrom_machine(zxlib_data(i), zxlib.f[i].size));
    } else if (zxlib.f[i].kind == ZXLIB_PRN) {   /* (a printout: shown, the paper scrolled; the install page's GET gives
                                          * it as a picture) */
        pv_show(i);
    } else if (zxlib.f[i].kind == ZXLIB_DISK) {
        if (disk_from(i) == ZX_SNAP_KIND)
            say("NOT A DISK");
    } else if (zxlib.f[i].kind == ZXLIB_MAP) {   /* (a map: the first it defines in use) */
        uint32_t m = map_of_file(i);
        if (m != ZXM_NONE)
            map_choose(m);
        map_say(m, 0, 0, "");
    } else {                             /* a snapshot: the disk's changes kept first (files may move: found again by
                                          * name), loaded, its tape or disk in again where it stood */
        char nm[ZXLIB_NAME + 1];
        int32_t f;
        memcpy(nm, zxlib.f[i].name, sizeof nm);
        disk_changes_save();
        f = lib_find(nm);
        if (f < 0 || snap_from(zxlib_data((uint32_t)f), zxlib.f[f].size))
            say_name("NOT LOADED: ", nm);
        else {
            snap_named(nm);
            say_name(keep_resume(zxlib_extra_of((uint32_t)f)), nm);
        }
    }
}
/* the menu's lists: REC opens a submenu (pushed), GLO goes back (popped); the lists of choices open on the one in use */
static void menu_push(void)
{
    uint32_t m = menu_item(), a = menu_arg;
    if (!M_SUB(m) || menu_depth >= 3u)
        return;
    if (m == M_FILE && !zxlib.shown) {
        say("NO FILES: SEND ONE FROM A PC");
        return;
    }
    menu_st[menu_depth][0] = menu_sub;
    menu_st[menu_depth][1] = menu_at;
    menu_st[menu_depth][2] = menu_top;
    menu_depth++;
    menu_at = menu_top = 0;
    if (m == M_FILE) {                   /* (a file's row: its actions) */
        menu_sub = M_FACT;
        menu_file = a;
    } else if (m == M_MACI) {            /* (a macro's row: its actions) */
        uint32_t k;
        menu_sub = M_MACT;
        menu_mac = a;
        for (k = 0; k + 1u < ZXM_NAME && a < zxm.nmacro && zxm.macro[a].name[k]; k++)
            menu_mac_name[k] = zxm.macro[a].name[k];
        menu_mac_name[k] = 0;
    } else {
        menu_sub = m;
        if (m == M_FILES)
            menu_at = file_at < menu_rows() ? file_at : 0u;
        else if (m == M_MACHINE)
            for (menu_at = 0; menu_at + 1u < ZXK_N && MACH_ORDER[menu_at] != machine; menu_at++)
                ;
        else if (m == M_MAP)
            menu_at = menu_get(M_MAP);
    }
    if (menu_at >= MENU_VIS)
        menu_top = menu_at + 1u - MENU_VIS;
}
static void menu_pop(void)
{
    if (!menu_depth)
        return;
    menu_depth--;
    menu_sub = menu_st[menu_depth][0];
    menu_at = menu_st[menu_depth][1];
    menu_top = menu_st[menu_depth][2];
}

/* ---------------------------------------------------------------- SysEx --- */
static uint8_t sx[640];
static void sx_reply(uint32_t cmd, const uint8_t *body, uint32_t n)
{
    uint32_t k = 0, i;
    sx[k++] = 0xF0u; sx[k++] = 0x7Du; sx[k++] = 0x50u; sx[k++] = 0x54u; sx[k++] = 0x5Au; sx[k++] = (uint8_t)cmd;
    for (i = 0; i < n && k < sizeof sx - 1u; i++)
        sx[k++] = (uint8_t)(body[i] & 0x7Fu);
    sx[k++] = 0xF7u;
    plat_sysex_send(sx, k);
}
static uint32_t pack7(const uint8_t *in, uint32_t n, uint8_t *out)
{
    uint32_t acc = 0, nb = 0, o = 0;
    while (n--) {
        acc |= (uint32_t)*in++ << nb;
        nb += 8u;
        while (nb >= 7u) { out[o++] = (uint8_t)(acc & 0x7Fu); acc >>= 7; nb -= 7u; }
    }
    if (nb)
        out[o++] = (uint8_t)(acc & 0x7Fu);
    return o;
}
static uint32_t unpack7(const uint8_t *in, uint32_t n, uint8_t *out, uint32_t max)
{
    uint32_t acc = 0, nb = 0, o = 0;
    while (n--) {
        acc |= (uint32_t)(*in++ & 0x7Fu) << nb;
        nb += 7u;
        if (nb >= 8u) {
            if (o < max)
                out[o] = (uint8_t)acc;
            o++;
            acc >>= 8;
            nb -= 8u;
        }
    }
    return o;
}
static uint32_t fmt_hex(char *d, uint32_t v, uint32_t digits)
{
    uint32_t i;
    for (i = 0; i < digits; i++) {
        uint32_t x = (v >> (4u * (digits - 1u - i))) & 15u;
        d[i] = (char)(x < 10u ? '0' + x : 'A' + x - 10u);
    }
    return digits;
}
static uint32_t fmt_dec(char *d, uint32_t v)
{
    char t[12];
    uint32_t n = 0, i;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    for (i = 0; i < n; i++)
        d[i] = t[n - 1u - i];
    return n;
}
static void state_reply(void)
{
    char b[320];                         /* (the longest: about 275) */
    uint32_t k = 0;
    const char *s;
    for (s = KIND[zx.kind < ZXK_N ? zx.kind : 0u]; *s; ) b[k++] = *s++;
    for (s = own_rom ? " ZX/FM ROM" : ""; *s; ) b[k++] = *s++;
    for (s = " FRAME "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, zx.frames);
    for (s = " PC "; *s; ) b[k++] = *s++;
    k += fmt_hex(b + k, zx.cpu.pc, 4);
    for (s = " TAPE "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, zx_tape.block);
    b[k++] = '/';
    k += fmt_dec(b + k, zx_tape.blocks);
    for (s = zx.tape_play ? (zxl.fast ? " PLAYING FAST" : " PLAYING") : ""; *s; ) b[k++] = *s++;
    for (s = zxt.active ? " TYPING" : ""; *s; ) b[k++] = *s++;
    for (s = muted ? " MUTED" : ""; *s; ) b[k++] = *s++;
    for (s = zx.rec_on ? " REC" : ""; *s; ) b[k++] = *s++;
    for (s = zx.ts_on ? " TS" : ""; *s; ) b[k++] = *s++;
    for (s = disk_addr ? " DISK" : ""; *s; ) b[k++] = *s++;
    if (mac.m < zxm.nmacro) {            /* (a macro running) */
        for (s = " MACRO "; *s; ) b[k++] = *s++;
        for (s = zxm.macro[mac.m].name; *s; ) b[k++] = *s++;
    }
    if (zxm.top < zxm.nmap && zxm.top != zxm_find("BASE")) {   /* (the map in use, when not BASE; names have spaces: last before LCD) */
        for (s = " MAP "; *s; ) b[k++] = *s++;
        for (s = zxm.map[zxm.top].name; *s; ) b[k++] = *s++;
    }
    for (s = " LCD "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, lcd_fps);
    for (s = " FPS "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, lcd_us / 1000u);
    for (s = " MS "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, lcd_rows);
    for (s = lcd_every ? " ROWS EVERY" : " ROWS"; *s; ) b[k++] = *s++;
    for (s = " FILES "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, zxlib.shown);
    for (s = " FREE "; *s; ) b[k++] = *s++;
    k += fmt_dec(b + k, zxlib_free_kb());
    b[k++] = 'K';
    {
        plat_cpu_t c;
        plat_cpu(&c, 0);                 /* the audio context: the machine's half, as the device times it */
        for (s = " HALF US "; *s; ) b[k++] = *s++;
        k += fmt_dec(b + k, c.last_us);
        for (s = " MOST "; *s; ) b[k++] = *s++;
        k += fmt_dec(b + k, c.max_us);
        for (s = " LATE "; *s; ) b[k++] = *s++;
        k += fmt_dec(b + k, c.late);
        for (s = c.c2_state == PLAT_C2_ON ? " CORE2 ON " : c.c2_state == PLAT_C2_STARTING ? " CORE2 STARTING " :
                 c.c2_state == PLAT_C2_OFF ? " CORE2 OFF " : " CORE2 STOPPED "; *s; ) b[k++] = *s++;
        k += fmt_dec(b + k, c.c2_last_us);
        for (s = " MOST "; *s; ) b[k++] = *s++;
        k += fmt_dec(b + k, c.c2_max_us);
    }
    sx_reply(1, (const uint8_t *)b, k);
}

#define PIECE 448u
static uint32_t snap_len, snap_last;     /* a .z80 being read (SysEx 32): its length; plat_ms() at its last piece */
static int32_t rd_slot;                  /* the buffer being read back (SysEx 30, 31): the one drawn last at its first
                                          * piece, kept (no new frame taken) till its last or 3 s without a piece */
static uint32_t rd_until;                /* (plat_ms; 0 none) */
void app_sysex(const uint8_t *msg, uint32_t n)
{
    uint8_t r[8];
    uint32_t len;
    if (n < 7u || msg[4] != 0x5Au)
        return;
    len = n - 7u;                        /* the bytes after the command, before F7 */
    switch (msg[5]) {
    case 0x01:
        state_reply();
        break;
    case 0x10: {
        static char t[ZXT_MAX];
        uint32_t i;
        for (i = 0; i < len && i < ZXT_MAX; i++)
            t[i] = (char)msg[6 + i];
        do_type(t, i);
        sx_reply(0x10, 0, 0);
        break;
    }
    case 0x11:
        if (len >= 2u) {
            uint32_t was = plat_lock();
            zxk_set(&sx_keys, msg[6], !msg[7]);
            plat_unlock(was);
        }
        sx_reply(0x11, 0, 0);
        break;
    case 0x02:                           /* the toast: its words while one is up, else none */
        sx_reply(0x02, (const uint8_t *)toast, toast_until ? (uint32_t)strlen(toast) : 0u);
        break;
    case 0x12:
        do_reset();
        sx_reply(0x12, 0, 0);
        break;
    case 0x13:
        do_autoload();
        sx_reply(0x13, 0, 0);
        break;
    case 0x16:                           /* a button held for a time: b (plat.h's B_*), ms(2) (a tap: 0, held 60 ms) */
        if (len >= 1u && msg[6] < 14u) {
            uint32_t ms = len >= 3u ? (uint32_t)msg[7] | (uint32_t)msg[8] << 7 : 0u;
            sim_until = (plat_ms() + (ms < 60u ? 60u : ms)) | 1u;
            sim_btn = 1u << msg[6];
        }
        sx_reply(0x16, 0, 0);
        break;
    case 0x19:                           /* the joystick held: d (bits 0 right, 1 left, 2 down, 3 up, 4 fire), as the
                                          * type chosen (a gamepad's, the computer's arrows) */
        sx_joy = len >= 1u ? msg[6] & 0x1Fu : 0u;
        sx_reply(0x19, 0, 0);
        break;
    case 0x18:                           /* a note key held for a time: n (0 F3 .. 26 G5), ms(2) (60 at least) */
        if (len >= 1u && msg[6] < 27u) {
            uint32_t ms = len >= 3u ? (uint32_t)msg[7] | (uint32_t)msg[8] << 7 : 0u;
            sim_note_until = (plat_ms() + (ms < 60u ? 60u : ms)) | 1u;
            sim_note = 1u << msg[6];
        }
        sx_reply(0x18, 0, 0);
        break;
    case 0x17:                           /* a knob turned: k (plat.h's K_*), clicks (7 bits, signed: 64.. negative) */
        if (len >= 2u && msg[6] < K_COUNT)
            sim_knob[msg[6]] += msg[7] >= 64u ? (int32_t)msg[7] - 128 : (int32_t)msg[7];
        sx_reply(0x17, 0, 0);
        break;
    case 0x15:                           /* GLO tapped (its menu opened or closed) */
        glo_req = 1;
        sx_reply(0x15, 0, 0);
        break;
    case 0x14:                           /* the machine: 0 the 48K, 1 the 128K (a reset) */
        do_machine(len >= 1u && msg[6] < ZXK_N ? msg[6] : ZXK_48K);
        r[0] = (uint8_t)machine;
        sx_reply(0x14, r, 1);
        break;
    case 0x20: {                         /* an upload: kind (1 a tape, 2 a snapshot), size (3), then its name (none:
                                          * TAPE 7, SNAPSHOT 8, the upload's number); straight into the library: 0, 1
                                          * refused, 2 no room for it */
        char name[ZXLIB_NAME + 1];
        uint32_t i;
        int rc;
        if (up_kind)
            zxlib_abort();
        up_kind = len >= 4u ? msg[6] & 0x3Fu : 0u;
        up_only = len >= 4u && (msg[6] & 0x40u) && (up_kind == 1u || up_kind == 2u || up_kind == 4u);
        if (up_kind == ZXLIB_SET || up_kind == ZXLIB_DCHG)
            up_kind = 0;                 /* (the app's own files: not sent from outside) */
        up_size = len >= 4u ? (uint32_t)msg[7] | (uint32_t)msg[8] << 7 | (uint32_t)msg[9] << 14 : 0u;
        up_next = 0;
        name_fit(len > 4u ? msg + 10 : msg, len > 4u ? len - 4u : 0u, name);
        i = (uint32_t)strlen(name);
        if (!i) {
            const char *s = up_kind == 2u ? "SNAPSHOT " : up_kind == 5u ? "MAP " : up_kind == 4u ? "DISK " :
                            up_kind == ZXLIB_ROM ? "ROM " : "TAPE ";
            while (*s)
                name[i++] = *s++;
            i += fmt_dec(name + i, zxlib.seq + 1u);
            name[i] = 0;
        }
        rc = lib_room(up_kind, up_size, name);
        r[0] = !rc ? 0u : rc == ZXLIB_NOROOM ? 2u : 1u;
        if (rc) {
            up_kind = 0;
            if (r[0] == 2u)
                say("NO ROOM: DELETE A FILE");
        } else {
            up_last = plat_ms();
            say_name("RECEIVING ", name);
        }
        sx_reply(0x20, r, 1);
        break;
    }
    case 0x21: {                         /* piece seq (in order; one sent again is taken already) */
        uint32_t seq = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u, at = seq * PIECE, want, got;
        uint8_t piece[PIECE];
        r[0] = msg[6]; r[1] = msg[7]; r[2] = 0;
        if (!up_kind || len < 2u || seq > up_next || at >= up_size)
            r[2] = 1;
        else if (seq == up_next) {
            want = up_size - at > PIECE ? PIECE : up_size - at;
            got = unpack7(msg + 8, len - 2u, piece, want);
            if (got != want)
                r[2] = 1;
            else if (zxlib_write(piece, got)) {
                r[2] = 1;
                up_kind = 0;
                say("THE FLASH FAILED");
            } else {
                up_next++;
                up_last = plat_ms();
            }
        }
        sx_reply(0x21, r, 3);
        break;
    }
    case 0x22: {                         /* the upload's end: the file whole, then a tape inserted, a snapshot loaded:
                                          * 0, 1 cut short, 2 another machine's, 3 not a tape / snapshot (deleted
                                          * again), 5 the flash failed */
        int rc = 9;
        const uint8_t *d = up_kind ? zxlib_written() : 0;
        if (d && (up_kind == 1u ? !zx_tape_valid(d, up_size) :
                  up_kind == 4u ? !zx_fdc_is_dsk(d, up_size) && !zx_fdc_is_trd(d, up_size) :
                  up_kind == ZXLIB_ROM ? !zxrom_known(d, up_size) : up_kind == 5u ? 0 : zx_snap_model(d, up_size) < 0)) {
            zxlib_abort();               /* (not a tape, not a snapshot, not a disk, no ROM known: not put in the library;
                                          * an old file of its name stays) */
            say(up_kind == 1u ? "NOT A TAPE" : up_kind == 4u ? "NOT A DISK (.DSK, .TRD, .SCL)" :
                up_kind == ZXLIB_ROM ? "NOT A SPECTRUM ROM ZX/FM KNOWS" : "NOT A SNAPSHOT");
            rc = 3;
        } else if (up_kind) {
            rc = zxlib_end();
            if (rc == ZXLIB_BAD)
                rc = 1;
            else if (rc)
                rc = 5;
            else if (up_kind == ZXLIB_ROM) {   /* (ROMs: read with the rest; a machine waiting for them starts) */
                char nm[ZXLIB_NAME + 1];
                memcpy(nm, zxlib.f[0].name, sizeof nm);
                say_name("ROM IN: ", nm);
                file_at = 0;
                lib_changed();
            } else if (up_kind == 5u) {    /* (a map: read with the rest, the first it defines in use; a program's own
                                          * map is not chosen: it is in use while its program is in, and a choice of it
                                          * made before goes back to BASE) */
                uint32_t m;
                file_at = 0;
                lib_changed();
                m = map_of_file(0);
                if (m != ZXM_NONE && !map_is_programs(m))
                    map_choose(m);
                else if (m != ZXM_NONE) {
                    if (zxm_eq(map_chosen, (uint32_t)strlen(map_chosen), zxm.map[m].name))
                        map_choose(zxm_find("BASE"));
                    prog_off = 0;        /* (a program's map sent: in use, after a reset too) */
                    map_follow();
                }
                map_say(m, map_perr, map_pline, map_pwhat);
                map_up = 1;
                rc = 0;
            } else {
                if (up_kind == 4u) {     /* (a disk sent again is a fresh disk: the changes kept for its name go) */
                    char cn[ZXLIB_NAME + 1];
                    uint32_t j;
                    dchg_name(zxlib.f[0].name, cn);
                    for (j = 0; j < zxlib.n; j++)
                        if (zxlib.f[j].kind == ZXLIB_DCHG && zxlib_same(zxlib.f[j].name, cn)) {
                            zxlib_delete(j);
                            break;
                        }
                }
                if (up_only) {           /* (into the library only: said so, nothing put in) */
                    char nm[ZXLIB_NAME + 1];
                    memcpy(nm, zxlib.f[0].name, sizeof nm);
                    say_name("ADDED: ", nm);
                    rc = 0;
                } else if (up_kind == 2u) {     /* (a snapshot: the disk's changes kept first, the file found again by name) */
                    char sn[ZXLIB_NAME + 1];
                    int32_t f;
                    memcpy(sn, zxlib.f[0].name, sizeof sn);
                    dchg_write();
                    f = lib_find(sn);
                    rc = f < 0 ? ZX_SNAP_SHORT : snap_from(zxlib_data((uint32_t)f), zxlib.f[f].size);
                    if (rc == ZX_SNAP_KIND && f >= 0)
                        zxlib_delete((uint32_t)f);
                    else if (!rc)
                        snap_named(sn);   /* (the snapshot's program, till a reset or a tape) */
                } else {
                    rc = up_kind == 1u ? tape_from(0) : disk_from(0);
                    if (rc == ZX_SNAP_KIND)
                        zxlib_delete(0);
                }
                file_at = 0;
                lib_changed();
            }
            if (!rc && map_chosen[0] && map_is_programs(zxm_find(map_chosen))) {
                map_choose(zxm_find("BASE"));   /* (a map chosen before its program came: the program's own now, in use
                                         * only while it is in; the choice back to BASE, kept) */
                map_up = 1;
                map_follow();
            }
            if (up_only && !rc)
                ;                        /* (ADDED said) */
            else if (up_kind == 1u && !rc && tape_say_128())
                ;                        /* (a tape for the 128K on the 16K / 48K: said so) */
            else if ((up_kind != 4u && up_kind != 5u && up_kind != ZXLIB_ROM) || rc)
                say(up_kind == 1u ? (rc ? "NOT A TAPE" : "TAPE IN") : up_kind == 4u ? "THE DISK: NOT IN" :
                    rc ? "SNAPSHOT NOT LOADED" : "SNAPSHOT LOADED");
        }
        up_kind = 0;
        if (map_up)                      /* (a map chosen by its upload: kept, as KEYS > MAP's choice is) */
            settings_save();
        map_up = 0;
        r[0] = (uint8_t)(rc < 0 ? -rc : rc);
        sx_reply(0x22, r, 1);
        break;
    }
    case 0x25:                           /* the LCD: 1 every row every draw (the strips' way, to compare), 0 the rows
                                          * that changed (the default) */
        lcd_every = len >= 1u && msg[6];
        sx_reply(0x25, 0, 0);
        break;
    case 0x23: {                         /* the library's file i (the newest first): i (2), kind, size (3), its name;
                                          * past the last: i (2), 0, the KB free (2), the most one file can take (2) */
        uint32_t i = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u, k = 2;
        uint8_t b[48];
        b[0] = (uint8_t)(i & 0x7Fu);
        b[1] = (uint8_t)(i >> 7);
        if (i < zxlib.shown) {
            const zxlib_file_t *f = &zxlib.f[i];
            const char *s;
            b[k++] = f->kind;
            b[k++] = (uint8_t)(f->size & 0x7Fu);
            b[k++] = (uint8_t)((f->size >> 7) & 0x7Fu);
            b[k++] = (uint8_t)((f->size >> 14) & 0x7Fu);
            for (s = f->name; *s; )
                b[k++] = (uint8_t)*s++;
        } else {
            uint32_t fr = zxlib_free_kb(), lg = zxlib_largest_kb();
            b[k++] = 0;
            b[k++] = (uint8_t)(fr & 0x7Fu);
            b[k++] = (uint8_t)(fr >> 7);
            b[k++] = (uint8_t)(lg & 0x7Fu);
            b[k++] = (uint8_t)(lg >> 7);
        }
        sx_reply(0x23, b, k);
        break;
    }
    case 0x24: {                         /* the library's file i deleted (its name after: the file of that name, wherever
                                          * the list has it now): 0, or 1 */
        uint32_t i = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : ~0u;
        if (len > 2u) {
            char nm[ZXLIB_NAME + 1];
            name_fit(msg + 8, len - 2u, nm);
            for (i = 0; i < zxlib.n && !zxlib_same(zxlib.f[i].name, nm); i++)
                ;
        }
        r[0] = i < zxlib.n && !zxlib_delete(i) ? 0u : 1u;
        lib_changed();
        sx_reply(0x24, r, 1);
        break;
    }
    case 0x32: {                         /* the machine as a .z80 (version 3): piece i; held still from piece 0 to the
                                          * last (or 3 s without a request) */
        static uint8_t head[87], pk[600];
        uint32_t i = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u, off = i * PIECE, k, n;
        uint8_t bytes[PIECE];
        if (i == 0) {
            zxl.paused = 1;              /* (the machine stands: the main loop runs only between the sound's halves) */
            snap_len = zx_snap_z80_head(head);
        }
        n = snap_len && off < snap_len ? (snap_len - off > PIECE ? PIECE : snap_len - off) : 0u;
        zx_snap_z80_read(head, off, bytes, n);
        snap_last = plat_ms() | 1u;
        pk[0] = (uint8_t)(i & 0x7Fu); pk[1] = (uint8_t)(i >> 7); pk[2] = (uint8_t)(n && off + n < snap_len);
        k = pack7(bytes, n, pk + 3);
        if (!pk[2]) {                    /* (the last piece: the machine goes on) */
            snap_len = 0;
            zxl.paused = menu_open;
        }
        sx_reply(0x32, pk, 3u + k);
        break;
    }
    case 0x31: {                         /* the LCD's picture as drawn: piece i of its 240 x 240 x 2 bytes (RGB565, low
                                          * byte first), the overlays with it; all of it as it was at piece 0 (nothing
                                          * drawn till the last piece, or 3 s without one; the toast and the menu kept
                                          * from then) */
        static uint16_t rows[2 * 240];
        static uint8_t pk[600];
        static char rd_toast[sizeof toast];
        static uint32_t rd_toast_on, rd_menu_open, rd_menu_at, rd_menu_top, rd_menu_sub, rd_keys_on, rd_keys_held;
        char keep[sizeof toast];
        uint32_t i = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u, off = i * PIECE, k, y, n;
        uint32_t kt = toast_until, km = menu_open, ka = menu_at, kp = menu_top, ks = menu_sub, kk = keys_until,
                 kh = keys_held;
        uint8_t bytes[PIECE];
        if (i == 0) {
            rd_slot = held >= 0 ? held : 0;
            memcpy(rd_toast, toast, sizeof toast);
            rd_toast_on = toast_until != 0;
            rd_menu_open = menu_open;
            rd_menu_at = menu_at;
            rd_menu_top = menu_top;
            rd_menu_sub = menu_sub;
            rd_keys_on = keys_until != 0;
            rd_keys_held = keys_held;
        }
        memcpy(keep, toast, sizeof toast);   /* (the overlays drawn as they were: main-loop context, nothing draws meanwhile) */
        memcpy(toast, rd_toast, sizeof toast);
        toast_until = rd_toast_on;
        menu_open = rd_menu_open;
        menu_at = rd_menu_at;
        menu_top = rd_menu_top;
        menu_sub = rd_menu_sub;
        keys_until = rd_keys_on;
        keys_held = rd_keys_held;
        n = off < 115200u ? (115200u - off > PIECE ? PIECE : 115200u - off) : 0u;
        y = off / 480u;
        for (k = 0; k < 2u && y + k < 240u; k++)
            pic_row(rd_slot, y + k, rows + k * 240u);
        memcpy(toast, keep, sizeof toast);
        toast_until = kt;
        menu_open = km;
        menu_at = ka;
        menu_top = kp;
        menu_sub = ks;
        keys_until = kk;
        keys_held = kh;
        for (k = 0; k < n; k++) {
            uint32_t b = off + k - y * 480u;
            uint16_t px = rows[b / 2u];
            bytes[k] = (uint8_t)((b & 1u) ? px >> 8 : px);
        }
        rd_until = off + n < 115200u ? (plat_ms() + 3000u) | 1u : 0u;
        pk[0] = (uint8_t)(i & 0x7Fu); pk[1] = (uint8_t)(i >> 7); pk[2] = (uint8_t)(off + n < 115200u);
        k = pack7(bytes, n, pk + 3);
        sx_reply(0x31, pk, 3u + k);
        break;
    }
    case 0x27: {                         /* the library's layout: every file's kind, first block (2) and blocks, the list's
                                          * order (the settings last), then the blocks in all (2) */
        static uint8_t b[4 + 4u * ZXLIB_BLOCKS];
        uint32_t i, k = 0;
        for (i = 0; i < zxlib.n; i++) {
            b[k++] = zxlib.f[i].kind;
            b[k++] = (uint8_t)(zxlib.f[i].first & 0x7Fu);
            b[k++] = (uint8_t)(zxlib.f[i].first >> 7);
            b[k++] = (uint8_t)(zxlib.f[i].blocks & 0x7Fu);
        }
        b[k++] = (uint8_t)(ZXLIB_BLOCKS & 0x7Fu);
        b[k++] = (uint8_t)(ZXLIB_BLOCKS >> 7);
        sx_reply(0x27, b, k);
        break;
    }
    case 0x26: {                         /* the library's file f (the list's order, SysEx 23's), piece i of its bytes: i
                                          * (2), more, the piece packed (f past the list: i, 0) */
        static uint8_t pk[600];
        uint32_t fi = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : ~0u;
        uint32_t i = len >= 4u ? (uint32_t)msg[8] | (uint32_t)msg[9] << 7 : 0u, off = i * PIECE, m = 0, k, size;
        size = fi < zxlib.shown ? zxlib.f[fi].size : 0u;
        if (off < size)
            m = size - off < PIECE ? size - off : PIECE;
        pk[0] = (uint8_t)(i & 0x7Fu);
        pk[1] = (uint8_t)(i >> 7);
        pk[2] = (uint8_t)(off + m < size);
        if (m && zxlib.f[fi].kind == ZXLIB_DISK) {   /* (a disk: with its changes in, kept and not yet kept) */
            static uint8_t tmp[PIECE];
            char cn[ZXLIB_NAME + 1];
            const uint8_t *kd = 0;
            uint32_t j, kn = 0, ks = 0;
            dchg_name(zxlib.f[fi].name, cn);
            for (j = 0; j < zxlib.n; j++)
                if (zxlib.f[j].kind == ZXLIB_DCHG && zxlib_same(zxlib.f[j].name, cn)) {
                    kd = zxlib_data(j);
                    ks = zxlib.f[j].size;
                }
            if (kd && ks >= 12u && !memcmp(kd, "ZXFMCHG1", 8)) {
                kn = zxlib_rd32(kd + 8);
                if (kn > (ks - 12u) / ZXF_REC)   /* (a count past the file: none; no wrap) */
                    kn = 0;
                kd += 12;
            }
            zxf_with_changes(zxlib_data(fi), size, kd, kn, zxf_ram, disk_addr == zxlib.f[fi].addr ? zxf_nram : 0u,
                             off, m, tmp);
            k = pack7(tmp, m, pk + 3);
        } else
            k = m ? pack7(zxlib_data(fi) + off, m, pk + 3) : 0;
        sx_reply(0x26, pk, 3u + k);
        break;
    }
    case 0x30: {
        static uint8_t pk[600];
        uint8_t fb[PIECE];
        uint32_t i = len >= 2u ? (uint32_t)msg[6] | (uint32_t)msg[7] << 7 : 0u, off = i * PIECE, k, m;
        const zx_frame_t *fr;
        if (i == 0)                      /* (the frame drawn last, kept for the rest: the picture stands meanwhile) */
            rd_slot = held >= 0 ? held : 0;
        fr = &zxl.fr[rd_slot];
        for (m = 0; m < PIECE && off + m < 6960u; m++)   /* (the picture's 6,912, then the border's 24 + 24) */
            fb[m] = off + m < 6912u ? fr->scr[off + m] : off + m < 6936u ? fr->top[off + m - 6912u]
                                                                         : fr->bottom[off + m - 6936u];
        rd_until = off + PIECE < 6960u ? (plat_ms() + 3000u) | 1u : 0u;
        pk[0] = (uint8_t)(i & 0x7Fu); pk[1] = (uint8_t)(i >> 7); pk[2] = (uint8_t)(off + PIECE < 6960u);
        k = m ? pack7(fb, m, pk + 3) : 0;
        sx_reply(0x30, pk, 3u + k);
        break;
    }
    default:
        break;
    }
}

/* -------------------------------------------------------------- the app --- */
void app_init(void)
{
    plat_c2_enable(1);                   /* (core 2: the AY's halves; the device starts it a moment after power-on) */
    z80_tables();
    zxl.glow = GLOW_W[3];                /* (AFTERGLOW 50% at power-on) */
    zx_fit_filter = ZXF_SHARP;           /* (FILTER: SHARP at power-on) */
    zxlib_mount();                       /* (the library: the user area read where it lies) */
    maps_load();                         /* (the maps: BASE, built in; the library's) */
    zxrom_scan();                        /* (the machines' ROMs: the library's) */
    machine_start_any(ZXK_48K);
    say(own_rom ? "ZX/FM 48K: ZX/FM'S OWN ROM" : "ZX/FM 48K");
    settings_load();                     /* (GLO's options as they were: the machine too) */
}

/* ------------------------------------------------- the maps' functions --- */
#define LONG_HINT_MS 400                 /* (a long hold's toast from then) */
static uint32_t long_said;               /* a long hold's toast said */
static uint32_t glo_t0;                  /* GLO down since (plat_ms | 1): a tap or a hold */
static uint32_t motor_off;               /* the +3's motor stopped since (plat_ms | 1): a disk's changes kept a second after */
static void menu_show(void)              /* GLO's menu: at its top, on the row picked last there */
{
    if (menu_depth) {                    /* (back to the top, on the row the lists were opened from) */
        menu_sub = M_N;
        menu_at = menu_st[0][1];
        menu_depth = 0;
    }
    menu_top = menu_at >= MENU_VIS ? menu_at + 1u - MENU_VIS : 0u;
    menu_open = 1;
}
/* the maps' joysticks: the chosen type's (the menu's JOYSTICK) and each named one's; Kempston's port bits back, the
 * others' keys into k */
static uint8_t joy_out(const zxm_out_t *mo, zx_keys_t *k)
{
    uint32_t t, i;
    uint8_t kemp = (uint8_t)(mo->joy[ZXJ_KEMPSTON] | joy_apply(mo->chosen, k));
    for (t = ZXJ_SINCLAIR1; t < ZXJ_N; t++)
        for (i = 0; i < 5u; i++)
            if (mo->joy[t] >> i & 1u)
                zxk_set(k, JOY_KEYS[t][i], 1);
    return kemp;
}
static uint32_t fn_run(uint32_t f);      /* (below) */
static void mac_start(uint32_t m, uint32_t again)
{
    if (m >= zxm.nmacro)
        return;
    mac.m = m;
    mac.step = mac.phase = 0;
    mac.again = again;
    mac.hold.t = ZXA_NONE;
    mac.last = zx.frames;
    if (!again)
        say_name("MACRO: ", zxm.macro[m].name);
}
static uint32_t mac_run(zxm_out_t *mo)   /* each pass; what it holds into mo; 1: the screen to draw again */
{
    uint32_t f = zx.frames, d = f != mac.last ? (f > mac.last ? f - mac.last : 1u) : 0u, guard = 0, dirty = 0;
    mac.last = f;
    mac.left = mac.left > d ? mac.left - d : 0u;
    while (mac.m < zxm.nmacro && guard++ < 16u) {
        const zxm_macro_t *mc = &zxm.macro[mac.m];
        const zxm_step_t *s;
        if (mac.step >= mc->n) {         /* (its end: again while a REPEAT holds it) */
            if (mac.again) {
                mac.step = mac.phase = 0;
                if (!mc->n)
                    break;
                continue;
            }
            mac_stop();
            break;
        }
        s = &zxm.step[mc->first + mac.step];
        if (mac.phase == 0) {
            mac.hold.t = ZXA_NONE;
            if (s->kind == ZXST_KEY || s->kind == ZXST_JOY || s->kind == ZXST_WAIT) {
                if (s->kind != ZXST_WAIT)
                    mac.hold = s->act;
                mac.left = s->n;
                mac.phase = 1;
            } else if (s->kind == ZXST_TYPE) {
                do_type(zxm.text + s->off, s->n);
                mac.phase = 3;
            } else {                     /* (a function, a page: at once) */
                if (s->act.t == ZXA_FN)
                    dirty |= fn_run(s->act.a);
                else if (s->act.t == ZXA_PAGE) {
                    zxm_out_t t;
                    memset(&t, 0, sizeof t);
                    zxm_fire(&s->act, &t);
                    dirty |= fn_run(ZXFN_PAGE);
                }
                mac.step++;
                continue;
            }
        }
        if (mac.phase == 1) {
            if (mac.left)
                break;
            mac.hold.t = ZXA_NONE;
            if (s->kind == ZXST_KEY) {
                mac.left = 2;
                mac.phase = 2;
                break;
            }
            mac.step++;
            mac.phase = 0;
            continue;
        }
        if (mac.phase == 2) {
            if (mac.left)
                break;
            mac.step++;
            mac.phase = 0;
            continue;
        }
        if (zxt.active)                  /* (typing) */
            break;
        mac.step++;
        mac.phase = 0;
    }
    if (mac.m != ZXM_NONE && mac.hold.t)
        zxm_hold(&mac.hold, mo, 0);
    return dirty;
}

/* a macro recorded (specs/maps.md, macros recorded on the FM-1): RECORD, the keys the machine gets taken at each pass
 * (zxmap.h's runs) till GLO, then a key asked for, the machine standing; MY MACROS.ZXMAP (its text in mrec_buf while
 * it is edited) written anew at each change, the maps read again */
enum { MR_OFF, MR_REC, MR_KEY };
static struct {
    uint32_t phase, said, notes, full;
    char name[ZXM_NAME];
} mrec;
static char mrec_buf[6144];
static uint32_t mine_list(uint32_t k, uint32_t *idx)   /* MY MACROS's macros: how many; *idx the k-th's (zxm.macro) */
{
    int32_t f = lib_find(ZXM_MINE ".ZXMAP");
    uint32_t i, n = 0;
    if (f < 0)
        return 0;
    for (i = 0; i < zxm.nmacro; i++)
        if (zxm.macro[i].defined && zxm.macro[i].src == (uint8_t)f) {
            if (n == k && idx)
                *idx = i;
            n++;
        }
    return n;
}
static void mrec_say(const char *a, const char *b, const char *c, uint32_t ms)
{
    char t[48];
    uint32_t k = zxm_put(t, 0, sizeof t, a);
    k = zxm_put(t, k, sizeof t, b);
    k = zxm_put(t, k, sizeof t, c);
    t[k] = 0;
    say_for(t, ms);
}
static uint32_t mine_text(uint32_t room) /* MY MACROS.ZXMAP's text into mrec_buf (begun when there is none: PARENT the map
                                          * in use), room bytes left free after it (a recording's 3,000; a key line's 64;
                                          * a delete's none): its length; 0 when it does not fit so */
{
    int32_t f = lib_find(ZXM_MINE ".ZXMAP");
    if (f >= 0) {
        uint32_t n = zxlib.f[f].size;
        if (n + room + 2u > sizeof mrec_buf)
            return 0;
        memcpy(mrec_buf, zxlib_data((uint32_t)f), n);
        return n;
    }
    return zxm_fl_new(mrec_buf, sizeof mrec_buf, zxm.top < zxm.nmap ? zxm.map[zxm.top].name : "BASE");
}
static int mine_write(uint32_t n)        /* mrec_buf's n bytes as MY MACROS.ZXMAP (the old one replaced once it is whole);
                                          * the maps read again */
{
    int rc;
    zxl.paused = 1;                      /* (the machine stands: the flash's work) */
    draw();
    rc = lib_room(ZXLIB_MAP, n, ZXM_MINE ".ZXMAP");
    if (!rc) {
        rc = zxlib_write((const uint8_t *)mrec_buf, n);
        if (rc)
            zxlib_abort();
        else
            rc = zxlib_end();
        lib_changed();
    }
    maps_load();
    return rc;
}
static void mrec_start(void)             /* RECORD: the smallest free MACRO n, the keys taken from now */
{
    uint32_t no, i, k, used = 1;
    {
        int32_t f = lib_find(ZXM_MINE ".ZXMAP");
        if (zxm.nmacro >= ZXM_MACROS || zxm.nstep + 2u >= ZXM_STEPS ||
            (f >= 0 && zxlib.f[f].size + 3002u > sizeof mrec_buf)) {
            say("NO ROOM FOR A MACRO");
            return;
        }
    }
    for (no = 1; no < 100u && used; no++) {
        k = zxm_put(mrec.name, 0, sizeof mrec.name, "MACRO ");
        k = zxm_putn(mrec.name, k, sizeof mrec.name, no);
        mrec.name[k] = 0;
        for (i = 0, used = 0; i < zxm.nmacro && !used; i++)
            used = zxm_eq(mrec.name, k, zxm.macro[i].name);
    }
    zxm_rec_begin(zx.frames, ZXM_STEPS - zxm.nstep);
    mrec.phase = MR_REC;
    mrec.said = 0;
    mrec.full = 0;
}
static void mrec_ask(uint32_t m)         /* GIVE IT A KEY (and after a recording): the next note key or button gets it */
{
    uint32_t i;
    if (m >= zxm.nmacro)
        return;
    for (i = 0; i + 1u < sizeof mrec.name && zxm.macro[m].name[i]; i++)
        mrec.name[i] = zxm.macro[m].name[i];
    mrec.name[i] = 0;
    mrec.phase = MR_KEY;
    mrec.notes = 0x7FFFFFFu;             /* (the note keys held now count once let go) */
    mrec.said = 0;
    mrec.full = 0;                       /* (mrec_stop sets it after, when so) */
}
static void mrec_stop(void)              /* GLO (or the runs full): the macro kept, then its key asked for */
{
    uint32_t n, len = 0, steps = 0, most = ZXM_STEPS > zxm.nstep ? ZXM_STEPS - zxm.nstep : 0u, m;
    mrec.phase = MR_OFF;
    n = mine_text(3000u);
    if (n && n + 2u < sizeof mrec_buf) {
        if (mrec_buf[n - 1u] != '\n')
            mrec_buf[n++] = '\n';
        len = zxm_rec_text(zx.frames, mrec.name, most, mrec_buf + n, sizeof mrec_buf - n, &steps);
        if (len && n + len + 1u >= sizeof mrec_buf)
            n = 0;                       /* (no room to keep it whole) */
    }
    if (!n) {
        say("MACRO NOT KEPT");
        return;
    }
    if (!len) {
        say("NOTHING RECORDED");
        return;
    }
    if (mine_write(n + len)) {
        say("MACRO NOT KEPT");
        return;
    }
    for (m = 0; m < zxm.nmacro && !zxm_eq(mrec.name, (uint32_t)strlen(mrec.name), zxm.macro[m].name); m++)
        ;
    mrec_ask(m);
    if (steps >= ZXM_REC_STEPS || steps >= most || mrec.full)
        mrec.full = 1;
}
static void mrec_take(const zx_keys_t *k)   /* each pass while it records: the keys taken; the toast kept up */
{
    if (zxm_rec_take(zxm_keys64(k), zx.frames)) {
        mrec.full = 1;
        mrec_stop();
        return;
    }
    if (!mrec.said || (int32_t)(plat_ms() - mrec.said) >= 1500) {
        mrec_say("RECORDING ", mrec.name, ": GLO STOPS", 2000u);
        mrec.said = plat_ms() | 1u;
    }
}
static void mrec_key_poll(uint32_t notes, uint32_t pressed)   /* the key asked for: a new note key or button gets it,
                                          * GLO none */
{
    uint32_t nn = notes & ~mrec.notes, b, in = ZXM_NONE, n, m;
    char nm[12];
    mrec.notes = notes;
    if (pressed & (1u << B_GLO)) {
        mrec.phase = MR_OFF;
        mrec_say(mrec.name, " KEPT, NO KEY", "", 2000u);
        return;
    }
    for (b = 0; b < 27u && in == ZXM_NONE; b++)
        if (nn >> b & 1u)
            in = b;
    for (b = 0; b < ZXM_BUTTONS && in == ZXM_NONE; b++)
        if (b != B_GLO && (pressed >> b & 1u))
            in = ZXM_IN_BUTTON + b;
    if (in == ZXM_NONE) {
        if (!mrec.said || (int32_t)(plat_ms() - mrec.said) >= 1500) {
            if (mrec.full)
                mrec_say("MACRO FULL: PRESS A KEY FOR IT", "", "", 2000u);
            else
                mrec_say(mrec.name, ": PRESS A KEY FOR IT", "", 2000u);
            mrec.said = plat_ms() | 1u;
        }
        return;
    }
    mrec.phase = MR_OFF;
    mrec.full = 0;
    zxm_in_name(in, nm);
    n = mine_text(64u);
    if (n)
        n = zxm_fl_key(mrec_buf, n, sizeof mrec_buf, nm, mrec.name);
    if (!n || mine_write(n)) {
        say("MACRO NOT KEPT");
        return;
    }
    m = zxm_find(ZXM_MINE);
    if (m != ZXM_NONE) {
        map_choose(m);
        settings_save();                 /* (kept, as KEYS > MAP's choice is) */
        prog_seen = prog_key();          /* (the maps read again would follow the program in to its own map at once: this
                                          * choice stands; MY MACROS's PARENT is the map that was in use) */
    }
    mrec_say(mrec.name, " ON ", nm, 2000u);
}
static void mrec_delete(uint32_t m)      /* DELETE: its block and its key's line out of MY MACROS.ZXMAP */
{
    char nm[ZXM_NAME];
    uint32_t i, n;
    if (m >= zxm.nmacro)
        return;
    for (i = 0; i + 1u < sizeof nm && zxm.macro[m].name[i]; i++)
        nm[i] = zxm.macro[m].name[i];
    nm[i] = 0;
    n = mine_text(0);
    if (n) {
        uint32_t was = n;
        n = zxm_fl_drop(mrec_buf, n, nm);
        if (n == was)
            n = 0;                       /* (not there: nothing deleted) */
    }
    if (!n || mine_write(n))
        say_name("NOT DELETED: ", nm);
    else
        say_name("DELETED: ", nm);
}

static int btn_does(uint32_t b, uint32_t fn)   /* the map in use gives button b that function (any of its line's) */
{
    const zxm_line_t *l = zxm_lookup(ZXM_IN_BUTTON + b, 0);
    uint32_t s;
    for (s = 0; l && s < 4u; s++)
        if (l->a[s].t == ZXA_FN && l->a[s].a == fn)
            return 1;
    return 0;
}
static uint32_t fn_run(uint32_t f)       /* a function an input fired; 1: the screen to draw again */
{
    char nm[ZXLIB_NAME + 1];
    uint32_t was;
    switch (f) {
    case ZXFN_MENU:
        menu_show();
        return 1;
    case ZXFN_TAPE:                       /* the TAPE overlay (a tape playing: stopped where it is first) */
        ov_show();
        return 1;
    case ZXFN_REC:                        /* 48 BASIC's SAVE into a new tape, or that stopped */
        zx.rec_on = (uint8_t)!zx.rec_on;
        if (zx.rec_on) {
            rec_name[0] = 0;
            rec_blocks = 0;
            say("REC: SAVE GOES TO A NEW TAPE");
        } else if (rec_blocks)
            say_name("REC STOPPED: ", rec_name);
        else
            say("REC STOPPED: NOTHING SAVED");
        return 0;
    case ZXFN_FAST:                       /* the machine as fast as it goes, silent, till the next */
        zxl.user_fast = !zxl.user_fast;
        say(zxl.user_fast ? "FAST ON" : "FAST OFF");
        return 0;
    case ZXFN_SAVE:
        if (up_kind)
            say("WAIT: A FILE IS COMING IN");   /* (the library has one writer) */
        else
            do_save(snap_cur);
        return 0;
    case ZXFN_LOAD:
        do_load(snap_cur);
        return 0;
    case ZXFN_SAVE_SLOTS:
    case ZXFN_LOAD_SLOTS:                 /* the SNAPSHOT overlay in that mode, on the current slot */
        sov_open = 1;
        sov_mode = f == ZXFN_SAVE_SLOTS ? 0u : 1u;
        sov_at = snap_cur - 1u;
        sov_pick();
        return 1;
    case ZXFN_SLOT_UP:
    case ZXFN_SLOT_DOWN:                  /* the current slot, round 1-8 */
        snap_cur = f == ZXFN_SLOT_UP ? snap_cur % 8u + 1u : (snap_cur + 6u) % 8u + 1u;
        slot_name(snap_cur, nm);
        say_name(slot_file(snap_cur) >= 0 ? "SLOT: " : "SLOT (EMPTY): ", nm);
        return 0;
    case ZXFN_PAUSE:
        user_pause = !user_pause;
        say(user_pause ? "PAUSED" : "GOING ON");
        return 0;
    case ZXFN_RESET:
        do_reset();
        return 0;
    case ZXFN_NMI:
        was = plat_lock();
        zx.cpu.nmi = 1;
        plat_unlock(was);
        say("NMI");
        return 0;
    case ZXFN_MUTE:
        muted = (uint8_t)!muted;
        say(muted ? "MUTED" : "SOUND ON");
        return 0;
    case ZXFN_AUTOLOAD:
        do_autoload();
        return 0;
    case ZXFN_PAN_LEFT:
    case ZXFN_PAN_RIGHT: {               /* CROP's and ZOOM's pan, a cell (8 pixels) a click; the edges say so */
        uint8_t *p = zx_scr_mode == ZXS_CROP ? &zx_pan_crop : zx_scr_mode == ZXS_ZOOM ? &zx_pan_zoom : 0;
        uint32_t most = zx_scr_mode == ZXS_CROP ? ZX_PAN_CROP_MAX : ZX_PAN_ZOOM_MAX;
        if (!p) {
            say("PAN: IN CROP AND ZOOM");
            return 0;
        }
        if (f == ZXFN_PAN_LEFT ? *p == 0 : *p >= most) {
            say(f == ZXFN_PAN_LEFT ? "PAN: THE LEFT EDGE" : "PAN: THE RIGHT EDGE");
            return 0;
        }
        *p = (uint8_t)(f == ZXFN_PAN_LEFT ? *p - 1u : *p + 1u);
        return 1;
    }
    case ZXFN_PAGE:                       /* the note keys' page changed: the keys' picture, its title the page's, till
                                          * a note key or a button is pressed */
        keys_until = 1u;
        toast_until = 0;
        return 1;
    default:
        return 0;
    }
}

void app_poll(void)
{
    static uint32_t prev, last_draw;
    plat_input_t in;
    uint32_t pressed, dirty = 0, engine = 0;
    int32_t f;
    zx_keys_t k, rec_keys;
    uint8_t kemp = 0;
    zxk_clear(&rec_keys);
    plat_input(&in);
    if (own_rom && !unk_said && zxos.unknown_n != unk_base) {   /* (a BASIC extender or the like: ZX/FM's ROM lacks what
                                          * it calls; the owner's ROMs run it) */
        unk_said = 1;
        say_for("NEEDS THE OWNER'S ROMS", 4000u);
    }
    if (sim_btn) {
        if ((int32_t)(plat_ms() - sim_until) < 0)
            in.buttons |= sim_btn;
        else
            sim_btn = 0;
    }
    if (sim_note) {
        if ((int32_t)(plat_ms() - sim_note_until) < 0)
            in.notes |= sim_note;
        else
            sim_note = 0;
    }
    {
        uint32_t i;
        for (i = 0; i < K_COUNT; i++)
            if (sim_knob[i]) {
                in.knob[i] = (int16_t)(in.knob[i] + sim_knob[i]);
                sim_knob[i] = 0;
            }
    }
    pressed = in.buttons & ~prev;
    prev = in.buttons;
    if (glo_req) {
        glo_req = 0;
        pressed |= 1u << B_GLO;
    }
    if (menu_open) {
        uint32_t n = menu_rows();
        if (menu_at >= n)                /* (a list grown shorter: the files, the maps) */
            menu_at = n - 1u;
        if (in.knob[K_SELECT]) {
            int32_t m = (int32_t)menu_at + in.knob[K_SELECT];
            menu_at = (uint32_t)(m < 0 ? 0 : m >= (int32_t)n ? (int32_t)n - 1 : m);
            dirty = 1;
        }
        if (menu_at < menu_top)          /* (the list scrolled to keep the row picked in sight) */
            menu_top = menu_at;
        if (menu_at >= menu_top + MENU_VIS)
            menu_top = menu_at + 1u - MENU_VIS;
        if (in.knob[K_K1] + in.knob[K_ALG]) {
            menu_turn(in.knob[K_K1] + in.knob[K_ALG]);
            dirty = 1;
        }
        if (menu_sub == M_FILES)         /* (the files' row picked, kept for the next time) */
            file_at = menu_at;
        if ((pressed & (1u << B_REC)) && M_SUB(menu_item())) {   /* (a submenu in) */
            menu_push();
            dirty = 1;
        }
        if (pressed & (1u << B_EDIT)) {
            menu_run();
            dirty = 1;
        }
        if (pressed & (1u << B_GLO)) {   /* (back from a submenu; from the top, closed) */
            if (menu_depth)
                menu_pop();
            else
                menu_open = 0;
            dirty = 1;
        }
        zxk_clear(&k);                   /* (no keys reach the machine while the menu is open) */
    } else if (pv_open) {                /* the printout viewer: SELECT 8 rows a click, ALGORITHM a page, GLO closes */
        int32_t f = lib_find(pv_name);
        if (f < 0 || zxlib.f[f].kind != ZXLIB_PRN)
            pv_open = 0;                 /* (gone meanwhile) */
        else
            pv_file = (uint32_t)f;
        if (in.knob[K_SELECT])
            pv_scroll(in.knob[K_SELECT] * 8);
        if (in.knob[K_ALG])
            pv_scroll(in.knob[K_ALG] * (int32_t)PV_VIS);
        if (pressed & (1u << B_GLO))
            pv_open = 0;
        dirty = 1;
        zxk_clear(&k);
    } else if (maps_open) {              /* the MAPS screen: SELECT the input, ALGORITHM the page, GLO closes */
        if (in.knob[K_SELECT] && maps_n) {
            int32_t a = (int32_t)maps_at + in.knob[K_SELECT];
            maps_at = (uint32_t)(a < 0 ? 0 : a >= (int32_t)maps_n ? (int32_t)maps_n - 1 : a);
            maps_list();
            dirty = 1;
        }
        if (in.knob[K_ALG] && zxm_pages()) {
            uint32_t np = zxm_pages()->npages;
            zxm.page = (uint32_t)(((int32_t)zxm.page + in.knob[K_ALG] % (int32_t)np + (int32_t)np) % (int32_t)np);
            maps_list();
            dirty = 1;
        }
        if (pressed & (1u << B_GLO)) {
            maps_open = 0;
            dirty = 1;
        }
        zxk_clear(&k);
    } else if (sov_open) {               /* the SNAPSHOT overlay: SELECT the slot, K4 the mode; SAVE / ARP / EDIT do it */
        uint32_t go = pressed & (1u << B_EDIT | (sov_mode == 0u ? 1u << B_SAVE : sov_mode == 1u ? 1u << B_ARP :
                                                  (1u << B_SAVE | 1u << B_ARP)));
        if (in.knob[K_SELECT]) {
            int32_t a = (int32_t)sov_at + in.knob[K_SELECT];
            sov_at = (uint32_t)(a < 0 ? 0 : a > 7 ? 7 : a);
            sov_pick();
            dirty = 1;
        }
        if (in.knob[K_K4]) {
            sov_mode = (sov_mode + (in.knob[K_K4] > 0 ? 1u : 2u)) % 3u;
            dirty = 1;
        }
        if (go) {
            snap_cur = sov_at + 1u;
            if (sov_mode == 0u) {
                sov_open = 0;
                if (up_kind)
                    say("WAIT: A FILE IS COMING IN");
                else
                    do_save(snap_cur);
            } else if (sov_mode == 1u) {
                sov_open = 0;
                do_load(snap_cur);
            } else {                     /* (DELETE: the overlay stays) */
                int32_t f = slot_file(snap_cur);
                if (f < 0)
                    say("EMPTY");
                else {
                    char nm[ZXLIB_NAME + 1];
                    memcpy(nm, zxlib.f[f].name, sizeof nm);
                    say_name(zxlib_delete((uint32_t)f) ? "NOT DELETED: " : "DELETED: ", nm);
                    lib_changed();
                    sov_pick();
                }
            }
        } else if (pressed & (1u << B_GLO))
            sov_open = 0;
        if (pressed)
            dirty = 1;
        zxk_clear(&k);
    } else if (ov_open) {
        if (in.knob[K_SELECT] && ov_tn) {   /* (another tape) */
            int32_t t = (int32_t)ov_tape + in.knob[K_SELECT];
            ov_tape = (uint32_t)(t < 0 ? 0 : t >= (int32_t)ov_tn ? (int32_t)ov_tn - 1 : t);
            ov_blocks();
            dirty = 1;
        }
        if (in.knob[K_K1] + in.knob[K_ALG] && ov_n) {   /* (another block) */
            int32_t b = (int32_t)ov_block + in.knob[K_K1] + in.knob[K_ALG];
            ov_block = (uint32_t)(b < 0 ? 0 : b >= (int32_t)ov_n ? (int32_t)ov_n - 1 : b);
            if (ov_block < ov_top)
                ov_top = ov_block;
            if (ov_block >= ov_top + MENU_VIS)
                ov_top = ov_block + 1u - MENU_VIS;
            dirty = 1;
        }
        if (pressed & (1u << B_PLAY))
            ov_put(0);
        else if (pressed & (1u << B_EDIT))
            ov_put(1);
        else if (pressed & (1u << B_SEL))
            ov_put(2);
        else if (pressed & (1u << B_GLO)) {
            ov_open = 0;
            ov_resume();                 /* (nothing picked: the signal goes on as it was) */
        }
        if (pressed)
            dirty = 1;
        zxk_clear(&k);
    } else if (mrec.phase == MR_KEY) {   /* (a macro's key asked for: the next note key or button, GLO none) */
        mrec_key_poll(in.notes, pressed);
        zxk_clear(&k);
        dirty = 1;
    } else {
        if ((pressed & (1u << B_GLO)) && mrec.phase == MR_REC) {   /* (GLO stops a recording: no menu) */
            pressed &= ~(1u << B_GLO);
            mrec_stop();
            dirty = 1;
        }
        if (pressed & (1u << B_GLO))     /* GLO: a tap the menu (at its top, on the row picked last there), held the MAPS
                                          * screen */
            glo_t0 = plat_ms() | 1u;
        if (glo_t0) {
            if (!(in.buttons >> B_GLO & 1u)) {
                menu_show();
                glo_t0 = 0;
                dirty = 1;
            } else if ((int32_t)(plat_ms() - glo_t0) >= 500) {
                maps_show();
                glo_t0 = 0;
                dirty = 1;
            }
        }
        {                                /* the maps (specs/maps.md): the inputs into keys, joysticks and functions */
            zxm_in_t mi;
            zxm_out_t mo;
            uint32_t i;
            engine = 1;
            mi.notes = in.notes;
            mi.buttons = in.buttons;
            for (i = 0; i < ZXM_KNOBS; i++)
                mi.knob[i] = in.knob[i];
            zxm_poll(&mi, plat_ms(), &mo);
            snap_freeze = mo.freeze;
            for (i = 0; i < mo.nev; i++)
                if (mo.ev[i] == ZXFN_MACRO) {    /* (a macro: run once; pressed again while it runs, stopped) */
                    if (mac.m == mo.arg[i])
                        mac_stop();
                    else
                        mac_start(mo.arg[i], 0);
                } else
                    dirty |= fn_run(mo.ev[i]);
            if (mo.mac_hold) {           /* (a REPEAT's macro: again and again while held) */
                if (mac.m != mo.mac_hold - 1u || !mac.again)
                    mac_start(mo.mac_hold - 1u, 1);
            } else if (mac.again)
                mac_stop();
            rec_keys = mo.keys;          /* (a macro recorded takes the inputs' keys, not a macro's playing) */
            dirty |= mac_run(&mo);
            if (mo.long_in != ZXM_NONE && mo.long_ms >= LONG_HINT_MS) {   /* (a long hold under way: "HOLD HOME: RESET",
                                                                       * so a touch does nothing unseen) */
                if (!long_said) {
                    char t[48];
                    uint32_t n = 0;
                    const char *s = "HOLD ";
                    while (*s) t[n++] = *s++;
                    zxm_in_name(mo.long_in, t + n);
                    while (t[n]) n++;
                    t[n++] = ':';
                    t[n++] = ' ';
                    for (s = zxm_act_name(mo.long_act); *s && n < 46u; ) t[n++] = *s++;
                    t[n] = 0;
                    say(t);
                    long_said = 1;
                }
            } else if (mo.long_in == ZXM_NONE)
                long_said = 0;
            k = mo.keys;
            kemp = joy_out(&mo, &k);
            zx.mouse_x = (uint8_t)(zx.mouse_x + mo.mouse_dx);   /* (the knobs' mouse: counts as a Kempston mouse's) */
            zx.mouse_y = (uint8_t)(zx.mouse_y + mo.mouse_dy);
            zx.mouse_b = mo.mouse_b;
            if (zx.amx_on) {             /* (an AMX: the steps given as its PIO takes them, at most 1,000 waiting) */
                uint32_t was = plat_lock();
                int32_t x = zx.amx_dx + mo.mouse_dx, y = zx.amx_dy + mo.mouse_dy;
                zx.amx_dx = (int16_t)(x > 1000 ? 1000 : x < -1000 ? -1000 : x);
                zx.amx_dy = (int16_t)(y > 1000 ? 1000 : y < -1000 ? -1000 : y);
                plat_unlock(was);
                zx.amx_b = mo.mouse_b;
            }
        }
        zxk_or(&k, &sx_keys);
        zxk_or(&rec_keys, &sx_keys);
        kemp |= joy_apply(sx_joy, &k);
    }
    zxl.keys_in = k;
    zx.kempston = kemp;
    if (mrec.phase == MR_REC)            /* (a macro recorded: the keys typed, as the machine gets them, a macro's own
                                          * playing left out) */
        mrec_take(&rec_keys);
    if (prog_key() != prog_seen)         /* (another program in: its map, or the one chosen) */
        map_follow();
    if (ff_on) {                         /* (FAST FORWARD: over when the tape has been quiet 2 s: TAPE LOADS's mode back) */
        if (zx.tape_play || zx_tape.loaded != ff_loaded) {
            ff_ms = plat_ms();
            ff_loaded = zx_tape.loaded;
        } else if (plat_ms() - ff_ms > 2000u) {
            uint32_t was = plat_lock();
            zx.tape_real = ff_real;
            zx.tape_heard = ff_heard;
            zx.tape_snd = ff_snd;
            zx.tape_on = zx_tape.blocks && !zx.tape_real;
            ff_on = 0;
            plat_unlock(was);
        }
    }
    if (zx_fdc.dirty && disk_addr && !up_kind && engine) {   /* (a disk written: its changes kept when the motor has
                                          * stopped a second, or when the controller's RAM fills) */
        uint32_t motor = zx_fdc.wd ? zxw.hld : (zx.p1ffd & 8u);   /* (the Beta's: its head loaded) */
        if (zxf_nram >= ZXF_CHG / 2u || (!motor && motor_off &&   /* (half: a track's format, 9, fits in what is left) */
                                         (int32_t)(plat_ms() - motor_off) >= 1000)) {
            disk_changes_save();
            motor_off = 0;
            dirty = 1;
        } else if (motor)
            motor_off = 0;
        else if (!motor_off)
            motor_off = plat_ms() | 1u;
    }
    if (!engine) {                       /* (the menu or an overlay had the inputs: those held now count only once let go) */
        zxm_hush(in.notes, in.buttons);
        zx.mouse_b = zx.amx_b = 0;
    }
    {                                    /* the lights: with the menu or an overlay open, exactly the buttons that do
                                          * something there (GLO always: back or closed); else the machine's state */
        uint32_t i, m = menu_open ? menu_item() : M_N, none = menu_open && m == M_FILE && !zxlib.shown,
                 over = menu_open || ov_open || sov_open || maps_open, has = slot_file(snap_cur) >= 0;
        for (i = 0; i < 27u; i++)        /* (pressed; while the keys' picture shows, dim on the keys with a job) */
            plat_led(LED_NOTE(i), over ? 0 : (in.notes >> i & 1u) ? 255 : keys_until && key_label(i)[0] ? 60 : 0);
        if (over) {
            plat_led(B_SAVE, sov_open && sov_mode != 1u ? 255 : 0);
            plat_led(B_ARP, sov_open && sov_mode != 0u ? 255 : 0);
            plat_led(B_SEL, ov_open ? 255 : 0);   /* (TAPE: FAST FORWARD) */
            plat_led(B_PLAY, ov_open ? 255 : 0);
            plat_led(B_GLO, 255);
            plat_led(B_EDIT, ov_open || sov_open || (menu_open && M_ACTION(m) && !none) ? 255 : 0);
            plat_led(B_REC, menu_open && M_SUB(m) && !none ? 255 : 0);
        } else {
            plat_led(B_SAVE, has && btn_does(B_SAVE, ZXFN_SAVE) ? 80 : 0);   /* (the current slot holds a snapshot: the
                                         * buttons the map gives SAVE and LOAD) */
            plat_led(B_ARP, has && btn_does(B_ARP, ZXFN_LOAD) ? 80 : 0);
            plat_led(B_SEL, has && btn_does(B_SEL, ZXFN_LOAD) ? 80 : 0);
            plat_led(B_PLAY, zx.tape_play ? (plat_ms() & 256u ? 255 : 40) : zx_tape.blocks ? 80 : 0);
            plat_led(B_GLO, 40);
            plat_led(B_EDIT, 0);
            plat_led(B_REC, zx.rec_on ? 255 : 0);
        }
        if (mrec.phase == MR_REC)        /* (a macro recorded: GLO stops it) */
            plat_led(B_GLO, plat_ms() & 256u ? 255 : 40);
        else if (mrec.phase == MR_KEY) { /* (its key asked for: the note keys and GLO) */
            for (i = 0; i < 27u; i++)
                plat_led(LED_NOTE(i), (in.notes >> i & 1u) ? 255 : 60);
            plat_led(B_GLO, 255);
        }
    }
    if (snap_len && (int32_t)(plat_ms() - snap_last) > 3000)   /* (a .z80's read left off: the machine goes on) */
        snap_len = 0;
    if (up_kind && plat_ms() - up_last > 3000u) {   /* (an upload left off: given up, its blocks free) */
        zxlib_abort();
        up_kind = 0;
        say("THE UPLOAD STOPPED");
    }
    if (zx.rec_broken) {                 /* (REC, a SAVE at its own speed stopped short: nothing recorded) */
        zx.rec_broken = 0;
        say("SAVE STOPPED: NOT RECORDED");
    }
    if (zx.rec_wait) {                   /* (REC: a block SAVE gave, appended to the recording) */
        if (!rec_written)
            rec_block();
        rec_go_on();
    } else
        rec_written = 0;                 /* (a reset or a snapshot forgot the block: the next one written) */
    prn_poll();
    {                                    /* (the menu closed: its options kept, when one changed) */
        static uint32_t menu_was;
        if (menu_was && !menu_open)
            settings_save();
        menu_was = menu_open;
    }
    zxl.paused = menu_open || ov_open || sov_open || maps_open || pv_open || snap_freeze || user_pause || snap_len || up_kind ||
                 mrec.phase == MR_KEY ||
                 prn_busy;   /* (the machine stands while the menu is open, while a .z80 is
                                                      * read, while a file comes in) */
    if (toast_until && (int32_t)(plat_ms() - toast_until) >= 0) {
        toast_until = 0;
        dirty = 1;
    }
    if (keys_until && ((in.notes & ~keys_held) || pressed ||
                       (in.knob[K_SELECT] | in.knob[K_ALG] | in.knob[K_K1] | in.knob[K_K2] | in.knob[K_K3] | in.knob[K_K4]))) {   /* (the keys' picture: gone at the
                                          * first key, button or knob, a job of its own or none; PRESETS turns the page) */
        keys_until = 0;
        dirty = 1;
    }
    keys_held = in.notes;
    if (rd_until && (int32_t)(plat_ms() - rd_until) >= 0)
        rd_until = 0;
    if (plat_screen_lost()) {            /* (a screen of the platform's over ours: every row again) */
        lcd_all = 1;
        dirty = 1;
    }
    if (plat_ms() - lcd_sec >= 1000u) {  /* (the state line's draws a second) */
        lcd_fps = lcd_n;
        lcd_n = 0;
        lcd_sec = plat_ms();
    }
    if (!rd_until) {                     /* (a read back under way: the picture it reads stays, nothing drawn) */
        f = zxl_take();
        if (f >= 0) {
            held = f;                    /* (kept till the next: no zxl_done) */
            draw();
            last_draw = plat_ms();
        } else if (dirty || plat_ms() - last_draw > 500u) {
            draw();                      /* (the machine stood still: the overlays redrawn on the last picture) */
            last_draw = plat_ms();
        }
    }
}
