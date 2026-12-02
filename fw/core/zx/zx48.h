/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zx48.h: the Spectrum: the 48K (16 KB of ROM, 48 KB of RAM) and, with ZX_PAGES 12, the 128K's model (two ROMs, the
 * 128 BASIC editor's and 48 BASIC's; eight 16 KB pages of RAM, page 5 at 0x4000, 2 at 0x8000, any at 0xC000 through
 * port 7FFD, the screen in page 5 or 7): the 128K, the +2, the Pentagon 128 and the +2A / +3 (four ROMs, port 1FFD's
 * maps; zx.kind says which). The ULA contends 0x4000-0x7FFF (and on the 128K an odd page at 0xC000) while it fetches
 * the picture; its port: the border, MIC, EAR and the keyboard's rows. Each model's timing is the machine's own:
 *   48K   69,888 T-states a frame, 224 a line, the first contended T-state 14,335, INT 32 T-states, 3.5 MHz
 *   128K  70,908 T-states a frame, 228 a line, 14,361, INT 36, 3.5469 MHz
 * One machine, zx, in the file that includes this once, after defining (all optional):
 *   ZX_POOL        where the big arrays go (a section on the FM-1)
 *   ZX_RAM_ATTR    where the instances that must be fast go (RAM on the FM-1)
 *   ZX_PAGES       16 KB pages kept: 4 (the 48K alone, the default) or 12 (the 128K's model too: 8 of RAM, 4 of ROM)
 *
 * The core comes in four instances, alike but for their bus and place:
 *   zx_exec        contention; where ZX_RAM_ATTR puts it
 *   zx_exec_xip    contention; left in the flash
 *   zx_exec_flat   no contention checks at all (what contention costs); where ZX_RAM_ATTR puts it
 *   zx_exec_cnt    contention, counting the instructions it starts in zx.insns
 *
 * Code in the flash calls the instances in RAM through a pointer (a direct call cannot reach RAM from the flash).
 *
 *   zx_reset(rom)                  the 48K at power-on, its ROM (16 KB) copied in
 *   zx_reset_model(m, rom0, rom1)  a model at power-on (ZX_48K: rom0 its ROM; ZX_128K: rom0 the 128 editor's, rom1
 *                                  48 BASIC's), its ROMs copied in
 *   zx_model(m)                    the model changed in place, its RAM kept (a snapshot's model)
 *   zx_frame(exec)                 one frame run by that instance
 *   zx_delay(t)                    the contention the ULA adds at T-state t of a frame (0-6)
 *   zx_screen()                    the picture's 6,912 bytes (page 5, or 7 on the 128K when 7FFD says)
 *   zx_page(v)                     what an OUT to 7FFD does (the 128K)
 *
 * ZX_NO_BENCH leaves the four out (the app); ZX_LIVE adds the app's instance, zx_exec_live: contention, in the flash,
 * the tape's trap at 48 BASIC's LD-BYTES (0x0556: zx_tape_trap, which the includer defines: zxtape.h) and ZX/FM's own
 * ROM's hand-overs (ED 0F n while it is paged at 0x0000: zxos_trap, zxos.h, included after zxtape.h). Every change of
 * the ULA's port (the border, MIC, EAR) and every write to the AY is logged with its T-state in zx.ev (ZX_EV_N at most
 * a run; zx.ev_n reset by the caller): the beeper's and the AY's sound and the border's lines come from it.
 */
#include <string.h>
#include "z80/z80.h"
#include "zx/zxfdc.h"
#include "zx/zxbeta.h"

#ifndef ZX_POOL
#define ZX_POOL
#endif
#include "zx/zxprint.h"
#ifndef ZX_RAM_ATTR
#define ZX_RAM_ATTR
#endif
#ifndef ZX_PAGES
#define ZX_PAGES 4
#endif
#define ZX_FRAME_T 69888                /* (the 48K's: the bench's frames) */
#define ZX_LINE_T 224u
#define ZX_INT_LEN 32
#ifndef ZX_EV_N
#define ZX_EV_N 1024u                   /* the port's changes logged a run (a half: hundreds for a beeper engine) */
#endif
enum { ZX_48K, ZX_128K };               /* the model's class: its memory, paging, AY, editor */
enum { ZXK_48K, ZXK_128K, ZXK_PLUS2, ZXK_PENT, ZXK_PLUS3, ZXK_16K, ZXK_N };   /* the machine: the 48K; the 128K, the +2
                                         * (the 128K's hardware, its own ROMs), the Pentagon 128 (its timing: 320 lines
                                         * of 224 T-states, no contention) and the +3 (the +2A's and the +3's gate array:
                                         * port 1FFD, four ROMs, pages 4-7 contended) of the 128K's class; the 16K (the
                                         * 48K's class, its ROM and timing, nothing at 0x8000-0xFFFF: reads 0xFF) */
#define ZXK_IS48(k) ((k) == ZXK_48K || (k) == ZXK_16K)   /* (the 48K's class) */

typedef void zx_exec_fn(z80_t *z, int32_t t_end);

typedef struct {
    z80_t cpu;
    uint8_t *rd[4], *wr[4];             /* the four 16 KB pages, to read and to write */
    uint8_t cont[4];                    /* contended pages */
    uint8_t border, mic, ear, ear_in;   /* the ULA's port: the border's colour, MIC and EAR out; EAR in */
    uint8_t keys[8];                    /* the keyboard's half-rows, 5 bits each, 0 = pressed */
    uint32_t frames, insns;
    uint8_t model;                      /* ZX_48K, ZX_128K: the class */
    uint8_t kind;                       /* ZXK_*: the machine (its timing, ROMs, snapshots' hardware) */
    uint8_t p1ffd;                      /* the +3's paging: its port 1FFD's last value (bit 0 the all-RAM maps) */
    uint8_t nm_cont, io_cont;           /* the ULA contends the Z80's cycles without MREQ, the ports (not the +3) */
    const uint8_t *pat;                 /* the contention's delays by T-state in each 8 */
    uint8_t p7ffd;                      /* the 128K's paging: its last value (bit 5: locked till a reset) */
    uint8_t port;                       /* the port's last value written: border | MIC << 3 | EAR << 4 */
    uint8_t ay_on;                      /* an AY at FFFD / BFFD (the 128K's ports; on a 48K, an interface) */
    uint8_t mouse_on, mouse_x, mouse_y, mouse_b;   /* a Kempston mouse (while a key map moves it): its X and Y counts,
                                         * its buttons down (bit 0 right, 1 left) */
    uint8_t beta_on, beta_in;           /* the Beta 128 (the Pentagon with a TR-DOS ROM in ZX_ROM2): there; its ROM paged in
                                         * at 0x0000 now (zxbeta.h's ports answer) */
    uint8_t bas48;                      /* 48 BASIC started without the 128's menu (the Beta's boot): a 128K's editor is
                                         * 48 BASIC's till a reset, its paging unlocked */
    uint8_t amx_on;                     /* an AMX mouse instead (a key map's MOUSE AMX): a Z80 PIO, data A 1F (X), data B
                                         * 3F (Y), control 5F / 7F, an interrupt a step; its buttons on DF */
    struct {                            /* the PIO's ports A, B (mode 1, input: a step's strobe latches data, asks INT) */
        uint8_t vec, mode, icw, mask, ie, data, req, srv, next;   /* next: the next control byte a mask (1), the
                                         * directions (2), else a word */
    } pio[2];
    int16_t amx_dx, amx_dy;             /* the steps still to give, as the knobs turned (+: right, up) */
    uint8_t amx_b;                      /* its buttons down, as the maps' (bit 0 right: CANCEL, 1 left: EXECUTE, 2 middle:
                                         * MOVE) */
    uint8_t kempston;                   /* a Kempston joystick: what its port reads (bits 0 right, 1 left, 2 down, 3 up,
                                         * 4 fire; 1 = pressed), on any port with A5, A6 and A7 low (31) */
    uint8_t ay_sel;                     /* the AY's register selected */
    uint8_t ay_reg[16];                 /* its registers as the CPU reads them back */
    uint8_t ts_on;                      /* TurboSound: a second AY on the same ports (FFFD: 0xFF picks the first, 0xFE
                                         * the second; each its own register selected) */
    uint8_t ay_chip, ay_sel1, ay_reg1[16];   /* the chip picked; the second's register selected and registers */
    uint8_t tape_on;                    /* a tape with blocks left: the live instance traps LD-BYTES */
    uint8_t tape_real;                  /* REAL for every block (the trap off); 0: INSTANT for the ROM's loads */
    uint8_t tape_play;                  /* the tape's signal runs (zxtape.h's REAL) */
    uint32_t skip_pc;                   /* a loader's edge loop the live instance runs in C (zxtape.h; 0x10000 none) */
    uint32_t gs_pc;                     /* any loader's edge loop, learned, run ahead in C (zxtape.h zx_gs_*: its IN's
                                         * address; 0x10000 none) */
    uint32_t wcount;                    /* (the live instance's memory writes: a loop that writes is not run ahead) */
    uint32_t gs_in;                     /* (the last even port's IN: its next M1's T-state kept in gs_m1) */
    int32_t gs_m1;
    int32_t run_end;                    /* the T-state the run going on ends at (a hand-over or a hook sees it: zxload.h) */
    uint8_t tape_heard;                 /* REAL+SOUND: the signal heard in the speaker (bit 5 of the port's events), no
                                         * FAST */
    uint8_t tape_snd;                   /* its level heard now */
    uint8_t rec_on;                     /* REC: 48 BASIC's SA-BYTES trapped, its block for the recording (zxtape.h) */
    volatile uint8_t rec_wait;          /* a block trapped, the machine waiting (1: at SA-BYTES; 2: where a SAVE at its own
                                         * speed returned to) till the caller has it */
    uint8_t rec_a, rec_iff1, rec_iff2;  /* the block's flag; the interrupts as they were */
    uint16_t rec_ix, rec_de;            /* where, how long */
    uint8_t rec_real, rec_broken;       /* REC with TAPE LOADS REAL: SA-BYTES running at its own speed; it returned short */
    uint16_t rec_ret;                   /* where it returns to, */
    uint32_t rec_sp;                    /* the stack then (SP + 2: 0x10000 at the top of memory) */
    uint32_t rec_pc;                    /* the PC the M1 hook stops at: SA-BYTES (0x04C2), else rec_ret while it runs */
    uint32_t rec_edges;                 /* MIC's and EAR's changes (a SAVE's half-waves) */
    const uint8_t *rom48;               /* 48 BASIC's ROM page: where LD-BYTES is the trap's */
    const uint8_t *hook_page;           /* ZX/FM's own 48 BASIC's page when it is the machine's (else 0): the original's
                                         * entry points programs call are served at their addresses (zx_hookmap, zxos.h's
                                         * zxos_hook), whatever bytes lie there */
    int32_t frame_t;                    /* the model's timing (above) */
    uint32_t line_t, c_start, c_span, recip, cpu_hz;
    uint32_t ev_n;                      /* the port's changes logged since the caller reset it */
    uint32_t ev[ZX_EV_N];               /* the ULA's: its T-state << 6 | the tape's level heard << 5 | the port's value (5
                                         * bits); the AY's: bit 31, its
                                         * T-state << 12, the register << 8, the value */
} zx48_t;

static zx48_t zx;
#ifdef ZX_LIVE
static uint32_t zx_hookmap[512];        /* (the addresses of 48 BASIC's served by zxos_hook: bit a & 31 of word a >> 5) */
#endif
/* the pages: 0 the 48K's ROM or the 128 editor's; 1, 2, 3 RAM pages 5, 2, 0 (0x4000, 0x8000, 0xC000 at a reset); then
 * the 128K's: RAM pages 1, 3, 4, 6, 7; 9 48 BASIC's ROM */
static ZX_POOL uint8_t zx_mem[ZX_PAGES][16384];
static ZX_POOL uint8_t zx_sink[16384];      /* where writes to the ROM go */
static const uint8_t zx_pat[8] = {6, 5, 4, 3, 2, 1, 0, 0};
/* ZX/FM's own ROM paged at 0x0000: its start's hand-over, ED 0F 01, at 0x0004 (fw/rom/zxfm48.asm) */
#define ZX_OWN_ROM() (zx.rd[0][4] == 0xEDu && zx.rd[0][5] == 0x0Fu && zx.rd[0][6] == 0x01u)
/* ZX/FM's own TR-DOS paged at 0x0000 (the Beta 128's ROM): its start's hand-over, ED 0F 23, there (fw/rom/zxfmtrd.asm) */
#define ZX_OWN_TRD() (zx.rd[0][4] == 0xEDu && zx.rd[0][5] == 0x0Fu && zx.rd[0][6] == 0x23u)
static const uint8_t zx_pat3[8] = {1, 0, 7, 6, 5, 4, 3, 2};   /* (the +3's) */
static const uint8_t ZX_PI[8] = {3, 4, 2, 5, 6, 1, 7, 8};   /* a RAM page's place in zx_mem */
#define ZX_ROM1 9u
#define ZX_ROM2 10u                     /* (the +3's ROMs 2 and 3: with ZX_PAGES 12) */
#define ZX_ROM3 11u

#define ZX_INLINE static inline __attribute__((always_inline))
#ifdef ZX_LIVE
static void zx_tape_ear(int32_t t);     /* (zxtape.h: the tape's signal up to T-state t) */
static void zx_tape_detect(uint32_t pc, uint32_t b, int32_t t);   /* (zxtape.h: a loader polling the port?) */
#endif

/* (always inline: the instances in RAM must call nothing in the flash, which a direct call cannot reach from there) */
ZX_INLINE uint32_t zx_delay(int32_t t)
{
    uint32_t d = (uint32_t)t - zx.c_start, l, x;
    if (d >= zx.c_span)
        return 0;
    l = (d * zx.recip) >> 24;           /* d / the line's length (exact for d < c_span) */
    x = d - l * zx.line_t;
    return x < 128u ? zx.pat[x & 7u] : 0u;
}

static void zx_timing(uint32_t k)        /* (k: ZXK_*) */
{
    zx.kind = (uint8_t)k;
    zx.model = (uint8_t)(ZXK_IS48(k) ? ZX_48K : ZX_128K);
    zx.pat = k == ZXK_PLUS3 ? zx_pat3 : zx_pat;
    zx.nm_cont = zx.io_cont = k != ZXK_PLUS3;
    if (k == ZXK_PLUS3) {               /* (the +3: the 128K's lines; its contention from 14,365, 1 0 7 6 5 4 3 2) */
        zx.frame_t = 70908; zx.line_t = 228u; zx.c_start = 14365u; zx.cpu.int_len = 32; zx.cpu_hz = 3546900u;
        zx.recip = 73584u;
        zx.c_span = 192u * zx.line_t;
        return;
    }
    if (k == ZXK_PENT) {                /* (the Pentagon: no contention at all, the port's included) */
        zx.frame_t = 71680; zx.line_t = 224u; zx.c_start = 0; zx.cpu.int_len = ZX_INT_LEN; zx.cpu_hz = 3500000u;
        zx.recip = 74899u;
        zx.c_span = 0;
        return;
    }
    if (zx.model == ZX_128K) {
        zx.frame_t = 70908; zx.line_t = 228u; zx.c_start = 14361u; zx.cpu.int_len = 36; zx.cpu_hz = 3546900u;
        zx.recip = 73584u;              /* ceil(2^24 / 228) */
    } else {
        zx.frame_t = 69888; zx.line_t = 224u; zx.c_start = 14335u; zx.cpu.int_len = ZX_INT_LEN; zx.cpu_hz = 3500000u;
        zx.recip = 74899u;              /* ceil(2^24 / 224) */
    }
    zx.c_span = 192u * zx.line_t;
}

/* the 128K's port 7FFD: bits 0-2 the RAM page at 0xC000, 3 the screen in page 7, 4 the ROM (48 BASIC), 5 locked */
#if ZX_PAGES >= 12
/* the +3's map from 7FFD and 1FFD: 1FFD bit 0 clear, the ROM (1FFD bit 2, 7FFD bit 4: 0-3) and the 128K's pages;
 * set, all RAM: 0 1 2 3, 4 5 6 7, 4 5 6 3 or 4 7 6 3 (1FFD bits 1-2); pages 4-7 contended */
static void zx_map3(void)
{
    static const uint8_t SPECIAL[4][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {4, 5, 6, 3}, {4, 7, 6, 3}};
    uint32_t s, pg[4];
    if (zx.p1ffd & 1u) {
        for (s = 0; s < 4u; s++) {
            pg[s] = SPECIAL[(zx.p1ffd >> 1) & 3u][s];
            zx.rd[s] = zx.wr[s] = zx_mem[ZX_PI[pg[s]]];
            zx.cont[s] = pg[s] >= 4u;
        }
        return;
    }
    s = ((zx.p1ffd >> 1) & 2u) | ((zx.p7ffd >> 4) & 1u);
    zx.rd[0] = zx_mem[s == 0 ? 0u : s == 1u ? ZX_ROM1 : s == 2u ? ZX_ROM2 : ZX_ROM3];
    zx.wr[0] = zx_sink;
    zx.cont[0] = 0;
    pg[1] = 5; pg[2] = 2; pg[3] = zx.p7ffd & 7u;
    for (s = 1; s < 4u; s++) {
        zx.rd[s] = zx.wr[s] = zx_mem[ZX_PI[pg[s]]];
        zx.cont[s] = pg[s] >= 4u;
    }
}
static void zx_page3(uint32_t v)        /* the +3's port 1FFD (locked with 7FFD) */
{
    if (zx.p7ffd & 0x20u)
        return;
    zx.p1ffd = (uint8_t)v;
    zx_map3();
}
#endif

static void zx_page(uint32_t v)
{
#if ZX_PAGES >= 10
    uint8_t *p;
    if (zx.model != ZX_128K || (zx.p7ffd & 0x20u))
        return;
    zx.p7ffd = (uint8_t)v;
#if ZX_PAGES >= 12
    if (zx.kind == ZXK_PLUS3) {
        zx_map3();
        return;
    }
#endif
    p = zx_mem[ZX_PI[v & 7u]];
    zx.rd[3] = zx.wr[3] = p;
    zx.cont[3] = (uint8_t)(zx.kind != ZXK_PENT && (v & 1u));   /* (the odd pages are the contended ones) */
    zx.rd[0] = (v & 0x10u) ? zx_mem[ZX_ROM1] : zx_mem[0];
#if ZX_PAGES >= 12
    if (zx.beta_in)                     /* (the Beta 128's ROM stays in till a fetch from RAM) */
        zx.rd[0] = zx_mem[ZX_ROM2];
#endif
#else
    (void)v;
#endif
}
/* the Beta 128's ROM paged in by a fetch from 3D00-3DFF with 48 BASIC's ROM in, out by a fetch from RAM (the live
 * engine's M1 hook, zx.beta_on) */
static inline void zx_beta_boot(void)   /* (after a reset: the interface's ROM run from its start, 48 BASIC's chosen, as its
                                         * boot switch does: TR-DOS starts and runs the disk's "boot") */
{
#if ZX_PAGES >= 12
    if (!zx.beta_on)
        return;
    zx_page(zx.p7ffd | 0x10u);
    zx.beta_in = 1;
    zx.bas48 = 1;
    zx.rd[0] = zx_mem[ZX_ROM2];
    zx.cpu.pc = 0;
#endif
}
static inline void zx_beta_m1(uint32_t pc)
{
#if ZX_PAGES >= 12
    if (zx.beta_in) {
        if (pc >= 0x4000u) {
            zx.beta_in = 0;
            zx.rd[0] = (zx.p7ffd & 0x10u) ? zx_mem[ZX_ROM1] : zx_mem[0];
        }
    } else if ((pc & 0xFF00u) == 0x3D00u && zx.rd[0] == zx_mem[ZX_ROM1]) {
        zx.beta_in = 1;
        zx.rd[0] = zx_mem[ZX_ROM2];
    }
#else
    (void)pc;
#endif
}

static inline const uint8_t *zx_screen(void)
{
#if ZX_PAGES >= 10
    if (zx.model == ZX_128K && (zx.p7ffd & 8u))
        return zx_mem[ZX_PI[7]];
#endif
    return zx_mem[1];
}

/* a port's 4 T-states: the high byte's page contends the first, the ULA (low bit 0) the other three, else a
 * contended high byte each of them. The T-states go in and come back by value, so the core keeps them in a register:
 * zx_in returns the new T-states << 8 | the byte read */
ZX_INLINE int32_t zx_io_early(int32_t t, uint32_t p)
{
    if (zx.cont[p >> 14] && zx.io_cont)
        t += (int32_t)zx_delay(t);
    return t + 1;
}
ZX_INLINE int32_t zx_io_late(int32_t t, uint32_t p)
{
    if (!(p & 1u))
        return t + (zx.io_cont ? (int32_t)zx_delay(t) : 0) + 3;
    if (zx.cont[p >> 14] && zx.io_cont) {
        int i;
        for (i = 0; i < 3; i++)
            t += (int32_t)zx_delay(t) + 1;
        return t;
    }
    return t + 3;
}
/* the floating bus (the 48K, the 128K, the +2): a port nothing answers reads what the ULA fetches at T-state t: in each
 * 8 T-states of a picture line from the first contended one + 3 (14,338 on the 48K, 14,364 on the 128K) a bitmap
 * byte, its attribute, the next column's two, then 0xFF for four; 0xFF in the borders (the Pentagon, the +2A / +3:
 * always) */
ZX_INLINE uint8_t zx_float(int32_t t)
{
    uint32_t d = (uint32_t)t - (zx.c_start + 3u), l, x, c;
    const uint8_t *s;
    if (d >= zx.c_span || zx.kind == ZXK_PLUS3)
        return 0xFF;
    l = (d * zx.recip) >> 24;
    x = d - l * zx.line_t;
    if (x >= 128u || (x & 7u) >= 4u)
        return 0xFF;
    c = (x >> 3) * 2u + ((x >> 1) & 1u);
    s = zx_screen();
    return (x & 1u) ? s[6144u + (l >> 3) * 32u + c] : s[((l & 0xC0u) << 5) | ((l & 7u) << 8) | ((l & 0x38u) << 2) | c];
}

/* the AMX mouse's Z80 PIO (zx.amx_on): two ports, A the X steps, B the Y, in mode 1 (input): a step latches its sign
 * into the port's data (bit 0: 0 right or up, 1 left or down) and asks for an interrupt (its vector on the bus: IM 2);
 * A before B, and none while one is in service till its RETI (the daisy chain). Its buttons on DF, 0 down: bit 7
 * EXECUTE (left), 6 MOVE (middle), 5 CANCEL (right), the others 1. Measured with AMX's own software (its control
 * program's set-up: I E9, IM 2, vectors D0 / D2, mode 1, interrupt word 87; its counts and its buttons' status) */
static void zx_pio_raise(void)
{
    uint32_t k;
    zx.cpu.irq = 0;
    for (k = 0; k < 2u; k++) {
        if (zx.pio[k].srv)
            return;
        if (zx.pio[k].req && zx.pio[k].ie) {
            zx.cpu.irq = 1;
            zx.cpu.irq_bus = (uint8_t)(zx.pio[k].vec & 0xFEu);
            return;
        }
    }
}
static void zx_amx_step(void)            /* a step given to a port that is free: X to A, Y to B */
{
    if (!zx.pio[0].req && !zx.pio[0].srv && zx.amx_dx) {
        zx.pio[0].data = zx.amx_dx < 0 ? 1u : 0u;
        zx.amx_dx = (int16_t)(zx.amx_dx < 0 ? zx.amx_dx + 1 : zx.amx_dx - 1);
        zx.pio[0].req = 1;
    }
    if (!zx.pio[1].req && !zx.pio[1].srv && zx.amx_dy) {
        zx.pio[1].data = zx.amx_dy < 0 ? 1u : 0u;
        zx.amx_dy = (int16_t)(zx.amx_dy < 0 ? zx.amx_dy + 1 : zx.amx_dy - 1);
        zx.pio[1].req = 1;
    }
    zx_pio_raise();
}
static void zx_pio_iack(void)            /* (the core: its INT taken) */
{
    uint32_t k;
    for (k = 0; k < 2u; k++)
        if (zx.pio[k].req && zx.pio[k].ie && !zx.pio[k].srv) {
            zx.pio[k].req = 0;
            zx.pio[k].srv = 1;
            break;
        }
    zx.cpu.irq = 0;
}
static void zx_pio_reti(void)            /* (the core: a RETI) */
{
    uint32_t k;
    for (k = 0; k < 2u; k++)
        if (zx.pio[k].srv) {
            zx.pio[k].srv = 0;
            break;
        }
    if (zx.amx_on)
        zx_amx_step();
}
static void zx_pio_ctrl(uint32_t k, uint8_t v)   /* a control byte to port k */
{
    if (zx.pio[k].next == 1u) {          /* (the mask after an interrupt control word) */
        zx.pio[k].mask = v;
        zx.pio[k].next = 0;
    } else if (zx.pio[k].next == 2u)     /* (mode 3's directions) */
        zx.pio[k].next = 0;
    else if (!(v & 1u))                  /* the vector */
        zx.pio[k].vec = v;
    else if ((v & 0x0Fu) == 0x0Fu) {     /* the mode */
        zx.pio[k].mode = (uint8_t)(v >> 6);
        if (zx.pio[k].mode == 3u)
            zx.pio[k].next = 2;
    } else if ((v & 0x0Fu) == 0x07u) {  /* the interrupt control word (and a mask after it) */
        zx.pio[k].icw = v;
        zx.pio[k].ie = (uint8_t)(v >> 7);
        if (v & 0x10u)
            zx.pio[k].next = 1;
    } else if ((v & 0x0Fu) == 0x03u)    /* interrupts on or off */
        zx.pio[k].ie = (uint8_t)(v >> 7);
    zx_pio_raise();
}
static void zx_amx_reset(void)           /* (a reset: the PIO's interrupts off, nothing waiting) */
{
    memset(zx.pio, 0, sizeof zx.pio);
    zx.amx_dx = zx.amx_dy = 0;
    zx.cpu.irq = 0;
}

ZX_INLINE uint32_t zx_in_body(int32_t t, uint32_t p)
{
    uint8_t v = 0xFF;
    t = zx_io_early(t, p);
    if (!(p & 1u)) {                    /* the ULA: the rows whose address bit is 0, ANDed; bit 6 EAR in */
        uint32_t r, h = p >> 8;
        for (r = 0; r < 8; r++)
            if (!(h & (1u << r)))
                v &= (uint8_t)(zx.keys[r] | 0xE0u);
#ifdef ZX_LIVE
        if (zx.tape_play)
            zx_tape_ear(t);             /* (the tape's signal up to now) */
#endif
        if (!zx.ear_in)
            v &= 0xBF;
    } else if (zxp.on && !(p & 4u))     /* the ZX Printer (A2 low; with A0 low too the ULA's answer) */
        v = zxp_in((uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)t);
    else
        v = zx_float(t);                /* (a port nothing below answers: the floating bus) */
#if ZX_PAGES >= 12
    if (zx.kind == ZXK_PLUS3 && zx_fdc.present && (p & 0xE002u) == 0x2000u)   /* 2FFD, 3FFD: the disk controller's */
        v = (p & 0x1000u) ? zx_fdc_rd() : zx_fdc_msr();
#endif
    if (zx.ay_on && (p & 0xC002u) == 0xC000u)   /* FFFD: the AY's register selected (TurboSound: the chip picked's) */
        v = zx.ay_chip ? zx.ay_reg1[zx.ay_sel1] : zx.ay_reg[zx.ay_sel];
    if (!(p & 0xE0u))                   /* the Kempston joystick's port (31): always there */
        v = zx.kempston;
    if (zx.mouse_on && (p & 0xFFu) == 0xDFu)   /* a Kempston mouse: FADF its buttons (0: down), FBDF X, FFDF Y (A8, A10) */
        v = (p & 0x0400u) ? zx.mouse_y : (p & 0x0100u) ? zx.mouse_x : (uint8_t)(0xFFu & ~zx.mouse_b);
    if (zx.amx_on) {                     /* the AMX: its PIO's data A (X), B (Y), its buttons */
        uint32_t lo = p & 0xFFu;
        if (lo == 0x1Fu)
            v = zx.pio[0].data;
        else if (lo == 0x3Fu)
            v = zx.pio[1].data;
        else if (lo == 0xDFu)
            v = (uint8_t)(0xFFu & ~(((zx.amx_b >> 1) & 1u) << 7 | ((zx.amx_b >> 2) & 1u) << 6 | (zx.amx_b & 1u) << 5));
    }
    if (zx.beta_in && (p & 0x1Fu) == 0x1Fu)   /* the Beta 128's ports, while its ROM is in (zxbeta.h) */
        v = zxw_in(p, (uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)t);
#ifdef ZX_IO_TRACE
    ZX_IO_TRACE(p, v);                  /* (a host tool's trace of the reads) */
#endif
    t = zx_io_late(t, p);
    return (uint32_t)t << 8 | v;
}
/* the AY-3-8912's registers keep only their used bits (read back, the others are 0) */
static const uint8_t zx_ay_mask[16] = {0xFF, 0x0F, 0xFF, 0x0F, 0xFF, 0x0F, 0x1F, 0xFF,
                                       0x1F, 0x1F, 0x1F, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF};
ZX_INLINE int32_t zx_out_body(int32_t t, uint32_t p, uint8_t v)
{
    t = zx_io_early(t, p);
#ifdef ZX_OUT_TRACE
    ZX_OUT_TRACE(t, p, v);              /* (a host test's trace of the writes) */
#endif
    if (!(p & 1u)) {
        uint32_t nv = v & 0x1Fu;
#ifdef ZX_LIVE
        if (zx.tape_heard && zx.tape_play)
            zx_tape_ear(t);             /* (the tape's edges heard before this change: the log in time's order) */
#endif
        if (nv != zx.port && zx.ev_n < ZX_EV_N)
            zx.ev[zx.ev_n++] = (uint32_t)t << 6 | (uint32_t)zx.tape_snd << 5 | nv;
        zx.rec_edges += ((nv ^ zx.port) & 0x18u) != 0u;
        zx.port = (uint8_t)nv;
        zx.border = v & 7u;
        zx.mic = (v >> 3) & 1u;
        zx.ear = (v >> 4) & 1u;
    } else if (zxp.on && !(p & 4u))     /* the ZX Printer (A2 low, A0 high) */
        zxp_out((uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)t, v);
    else if (zx.beta_in && (p & 0x1Fu) == 0x1Fu)   /* the Beta 128's, while its ROM is in (theirs alone: an AMX's
                                                    * PIO shares 5F and 7F) */
        zxw_out(p, v, (uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)t);
    else if (zx.amx_on && ((p & 0xFFu) == 0x5Fu || (p & 0xFFu) == 0x7Fu))   /* the AMX's PIO: control A, B */
        zx_pio_ctrl((p & 0x20u) ? 1u : 0u, v);
    if (zx.model == ZX_128K) {
#if ZX_PAGES >= 12
        if (zx.kind == ZXK_PLUS3) {     /* the +3's: 7FFD (A15, A1 low, A14 high), 1FFD (A15-A13, A1 low, A12 high) */
            if ((p & 0xC002u) == 0x4000u)
                zx_page(v);
            else if ((p & 0xF002u) == 0x1000u)
                zx_page3(v);
            else if ((p & 0xF002u) == 0x3000u && zx_fdc.present)
                zx_fdc_wr(v);           /* (3FFD: the disk controller's data: zxfdc.h) */
        } else
#endif
        if (!(p & 0x8002u))             /* 7FFD (A15 and A1 low): the 128K's paging */
            zx_page(v);
    }
    if (zx.ay_on && (p & 0x8002u) == 0x8000u) {   /* FFFD selects a register, BFFD writes it (the AY's event: bit 30
                                                 * the chip, 12-29 the T-state, 8-11 the register, 0-7 the value) */
        if (p & 0x4000u) {
            if (zx.ts_on && v >= 0xFEu)
                zx.ay_chip = (uint8_t)(v == 0xFEu);
            else if (zx.ay_chip)
                zx.ay_sel1 = v & 15u;
            else
                zx.ay_sel = v & 15u;
        } else {
            uint32_t c = zx.ay_chip, r = c ? zx.ay_sel1 : zx.ay_sel;
            if (c)
                zx.ay_reg1[r] = (uint8_t)(v & zx_ay_mask[r]);
            else
                zx.ay_reg[r] = (uint8_t)(v & zx_ay_mask[r]);
            if (zx.ev_n < ZX_EV_N)
                zx.ev[zx.ev_n++] = 0x80000000u | c << 30 | ((uint32_t)t & 0x3FFFFu) << 12 | r << 8 | v;
        }
    }
    return zx_io_late(t, p);
}
/* one copy where the RAM instances live, one in the flash */
#ifndef ZX_NO_BENCH
static ZX_RAM_ATTR __attribute__((noinline)) uint32_t zx_in_ram(int32_t t, uint32_t p) { return zx_in_body(t, p); }
static ZX_RAM_ATTR __attribute__((noinline)) int32_t zx_out_ram(int32_t t, uint32_t p, uint8_t v) { return zx_out_body(t, p, v); }
#endif
static __attribute__((noinline)) uint32_t zx_in_xip(int32_t t, uint32_t p) { return zx_in_body(t, p); }
static __attribute__((noinline)) int32_t zx_out_xip(int32_t t, uint32_t p, uint8_t v) { return zx_out_body(t, p, v); }
#define ZX_IN(fn, p) ({ uint32_t r_ = fn(t, (p)); t = (int32_t)(r_ >> 8); (uint8_t)r_; })

/* the bus, with contention */
#define ZX_CT(a) do { if (zx.cont[(a) >> 14]) t += (int32_t)zx_delay(t); } while (0)
#define Z80_CONT_M1(a)    do { ZX_CT(a); t += 4; } while (0)
#ifndef ZX_TRACE_RD                     /* (a host tool's trace: each data read's address, the census's) */
#define ZX_TRACE_RD(a) ((void)0)
#endif
#ifndef ZX_TRACE_WR                     /* (a host test's trace: each write's address and T-state) */
#define ZX_TRACE_WR(a, t) ((void)0)
#endif
#define Z80_CONT_RD(a, n) do { ZX_TRACE_RD(a); ZX_CT(a); t += (n); } while (0)
#define Z80_CONT_WR(a, n) do { ZX_TRACE_WR(a, t); ZX_CT(a); t += (n); } while (0)
#define Z80_CONT_NR(a, n) do { if (zx.cont[(a) >> 14] && zx.nm_cont) { int zn_ = (n); while (zn_--) t += (int32_t)zx_delay(t) + 1; } \
                               else t += (n); } while (0)
#define Z80_CONT_NW(a, n) Z80_CONT_NR(a, n)
#define Z80_RD(a)         (zx.rd[(a) >> 14][(a) & 0x3FFFu])
#define Z80_WR(a, v)      (zx.wr[(a) >> 14][(a) & 0x3FFFu] = (uint8_t)(v))
#define Z80_IN(p)         ZX_IN(zx_in_ram, p)
#define Z80_OUT(p, v)     (t = zx_out_ram(t, (p), (uint8_t)(v)))

#define Z80_HOOK_IACK() zx_pio_iack()   /* (the AMX's PIO: an interrupt of its taken; a RETI ends its service) */
#define Z80_HOOK_RETI() do { if (zx.pio[0].srv | zx.pio[1].srv) zx_pio_reti(); } while (0)
#ifndef ZX_NO_BENCH
#define Z80_EXEC_NAME zx_exec
#define Z80_EXEC_ATTR ZX_RAM_ATTR __attribute__((noinline))
#include "z80/z80_core.h"
#endif
#undef Z80_IN
#undef Z80_OUT
#define Z80_IN(p)         ZX_IN(zx_in_xip, p)
#define Z80_OUT(p, v)     (t = zx_out_xip(t, (p), (uint8_t)(v)))
#ifndef ZX_NO_BENCH
#define Z80_EXEC_NAME zx_exec_xip
#define Z80_EXEC_ATTR __attribute__((noinline))
#include "z80/z80_core.h"
#undef Z80_HOOK_M1
#define Z80_HOOK_M1() (zx.insns++)
#define Z80_EXEC_NAME zx_exec_cnt
#define Z80_EXEC_ATTR __attribute__((noinline))
#include "z80/z80_core.h"
#undef Z80_HOOK_M1
#define Z80_HOOK_M1() ((void)0)
#endif
#ifdef ZX_LIVE
static uint32_t zx_tape_trap(z80_t *z, uint32_t pc);
static int32_t zx_tape_skip(z80_t *z, int32_t t, int32_t t_end);
static int32_t zx_gs_skip(z80_t *z, int32_t t, int32_t t_end);
static void zx_gs_read(z80_t *z, uint32_t pc, int32_t t, uint32_t p, uint8_t v);
static int zx_tape_save_hook(z80_t *z, uint32_t pc);
static uint32_t zxos_trap(z80_t *z, uint32_t pc);   /* (zxos.h: ZX/FM's own ROM's hand-overs, ED 0F n) */
static uint32_t zxos_hook(z80_t *z, uint32_t pc);   /* (zxos.h: an entry point of the original's, served at its address) */
static void zxos_hooks_fill(void);      /* (zxos.h: zx_hookmap from its list) */
#undef Z80_HOOK_ED
#define Z80_HOOK_ED(e) do { if ((e) == 0x0Fu && pc < 0x4000u && (ZX_OWN_ROM() || ZX_OWN_TRD())) { \
                              zx.run_end = t_end; z->t = t; z->pc = (uint16_t)pc; pc = zxos_trap(z, pc); t = z->t; } } while (0)
#undef Z80_HOOK_M1                      /* (the tape's trap at LD-BYTES; a loader's edge loop run in C: zxtape.h) */
#ifndef ZX_TRACE_M1                     /* (a host test's trace: each instruction's pc, before the hooks below) */
#define ZX_TRACE_M1(z, pc, t) ((void)0)
#endif
/* (REC: at SA-BYTES the block taken, then the machine marks time there, 4 T-states a step, interrupts off, till the
 * caller has written it and moved the PC on; TAPE LOADS REAL: SA-BYTES runs, the block taken where it returns to:
 * zx_tape_save_hook) */
#define Z80_HOOK_M1() if (pc == zx.rec_pc && zx_tape_save_hook(z, pc)) { \
                          t += 4; continue; } else \
                      if (pc < 0x4000u && zx.rd[0] == zx.hook_page && ((zx_hookmap[pc >> 5] >> (pc & 31u)) & 1u)) { \
                          ZX_TRACE_M1(z, pc, t); \
                          zx.run_end = t_end; z->t = t; z->pc = (uint16_t)pc; pc = zxos_hook(z, pc); t = z->t; continue; } else \
                      do { ZX_TRACE_M1(z, pc, t); \
                           if (zx.beta_on) zx_beta_m1(pc); \
                           if (pc == 0x0556u && zx.tape_on && zx.rd[0] == zx.rom48) pc = zx_tape_trap(z, pc); \
                           else if (pc == zx.skip_pc && zx.tape_play) t = zx_tape_skip(z, t, t_end); \
                           else if (pc == zx.gs_pc && zx.tape_play) t = zx_gs_skip(z, t, t_end); \
                           if (pc == zx.gs_in) zx.gs_m1 = t; } while (0)
#undef Z80_IN                           /* (a read of the ULA's port told to the tape's loader detection: its PC and B; then
                                         * to the general loop skipping, with the value read) */
#define Z80_IN(p) ({ uint32_t p_ = (p); uint8_t v_; \
                     if (!(p_ & 1u)) { zx_tape_detect(pc, z->bc.b.h, t); } \
                     v_ = ZX_IN(zx_in_xip, p_); \
                     if (!(p_ & 1u) && zx.tape_play) { zx_gs_read(z, pc, t, p_, v_); } \
                     v_; })
#undef Z80_WR                           /* (writes counted: zx_gs_read's "nothing written in a pass") */
#define Z80_WR(a, v)      (zx.wcount++, zx.wr[(a) >> 14][(a) & 0x3FFFu] = (uint8_t)(v))
#define Z80_EXEC_NAME zx_exec_live
#define Z80_EXEC_ATTR __attribute__((noinline))
#include "z80/z80_core.h"
#undef Z80_WR
#define Z80_WR(a, v)      (zx.wr[(a) >> 14][(a) & 0x3FFFu] = (uint8_t)(v))
#undef Z80_HOOK_ED
#define Z80_HOOK_ED(e) ((void)0)
#undef Z80_HOOK_M1
#define Z80_HOOK_M1() ((void)0)
#undef Z80_IN
#define Z80_IN(p)         ZX_IN(zx_in_xip, p)
#endif

#ifndef ZX_NO_BENCH
/* the bus with no contention at all */
#undef Z80_CONT_M1
#undef Z80_CONT_RD
#undef Z80_CONT_WR
#undef Z80_CONT_NR
#undef Z80_CONT_NW
#define Z80_CONT_M1(a)    (t += 4)
#define Z80_CONT_RD(a, n) (t += (n))
#define Z80_CONT_WR(a, n) (t += (n))
#define Z80_CONT_NR(a, n) (t += (n))
#define Z80_CONT_NW(a, n) (t += (n))
#undef Z80_IN
#undef Z80_OUT
#define Z80_IN(p)         ZX_IN(zx_in_ram, p)
#define Z80_OUT(p, v)     (t = zx_out_ram(t, (p), (uint8_t)(v)))
#define Z80_EXEC_NAME zx_exec_flat
#define Z80_EXEC_ATTR ZX_RAM_ATTR __attribute__((noinline))
#include "z80/z80_core.h"
#endif

/* the model's pages and timing, its RAM as it is (a snapshot of another model loads into it) */
static void zx_model(uint32_t m)
{
    uint32_t p;
#if ZX_PAGES < 10
    m = ZX_48K;
#endif
    zx_timing(m);
    zx.rd[0] = zx_mem[0];
    zx.wr[0] = zx_sink;
    for (p = 1; p < 4u; p++)
        zx.rd[p] = zx.wr[p] = zx_mem[p];
    zx.cont[0] = 0; zx.cont[1] = zx.kind != ZXK_PENT; zx.cont[2] = 0; zx.cont[3] = 0;
#if ZX_PAGES >= 5
    if (zx.kind == ZXK_16K) {           /* (the 16K: no RAM above 0x8000: reads 0xFF, writes lost; a page the 48K's class
                                         * leaves unused stands for it) */
        memset(zx_mem[4], 0xFF, 16384u);
        zx.rd[2] = zx.rd[3] = zx_mem[4];
        zx.wr[2] = zx.wr[3] = zx_sink;
    }
#endif
    zx.p7ffd = 0;
    zx.p1ffd = 0;
    zx.rom48 = zx_mem[0];
#if ZX_PAGES >= 10
    if (zx.model == ZX_128K)
        zx.rom48 = zx_mem[ZX_ROM1];
#endif
#if ZX_PAGES >= 12
    if (zx.kind == ZXK_PLUS3)
        zx.rom48 = zx_mem[ZX_ROM3];     /* (the +3's 48 BASIC: ROM 3) */
#endif
}

/* a machine at power-on with its ROMs (roms[0] the 48K's or the 128K-class editor's, [1] 48 BASIC's; the +3's [0]-[3]) */
static void zx_reset_roms(uint32_t m, const uint8_t *const *roms)
{
    uint32_t i, n = !ZXK_IS48(m) ? ZX_PAGES : 4u;
    if (n > ZX_PAGES)
        n = ZX_PAGES;
    memcpy(zx_mem[0], roms[0], 16384u);  /* (by words: the caller holds the sound's interrupt off meanwhile) */
    memset(zx_mem[1], 0, (n - 1u) * 16384u);   /* (the model's RAM: the 48K leaves the pages only the 128K sees alone) */
#if ZX_PAGES >= 10
    if (!ZXK_IS48(m) && roms[1])
        memcpy(zx_mem[ZX_ROM1], roms[1], 16384u);
#endif
#if ZX_PAGES >= 12
    if (m == ZXK_PLUS3 && roms[2] && roms[3]) {
        memcpy(zx_mem[ZX_ROM2], roms[2], 16384u);
        memcpy(zx_mem[ZX_ROM3], roms[3], 16384u);
    }
#endif
    z80_reset(&zx.cpu);
    zx_model(m);
    zx.cpu.t = 0;
    zx.cpu.int_t = 0;
    zx.cpu.bus = 0xFF;
    zx.cpu.type = Z80_NMOS;
    zx.border = 7; zx.mic = 0; zx.ear = 0; zx.ear_in = 1;
    zx.skip_pc = 0x10000u;
    zx.gs_pc = 0x10000u;
    zx.gs_in = 0x10000u;
    zx.rec_pc = 0x04C2u;                /* (a SAVE at its own speed, or a block waiting, forgotten: REC's hook back at
                                         * SA-BYTES) */
    zx.rec_real = zx.rec_wait = zx.rec_broken = 0;
    zx_amx_reset();                     /* (the AMX's PIO as at power-on: no interrupts) */
    zx.beta_on = zx.beta_in = 0;
    zx.bas48 = 0;
#if ZX_PAGES >= 12
    if (m == ZXK_PENT && roms[2]) {      /* (the Pentagon with a TR-DOS ROM: the Beta 128 there) */
        memcpy(zx_mem[ZX_ROM2], roms[2], 16384u);
        zx.beta_on = 1;
    }
#endif
    memset(&zxw, 0, sizeof zxw);         /* (a power-on: the drives' heads at track 0 too) */
    zxw_reset();
    zx.tape_play = 0;                   /* (the tape's signal stops; where it was, it goes on from: zxtape.h) */
    zx.port = 7;
    zx.ev_n = 0;
    zx.ay_sel = zx.ay_sel1 = zx.ay_chip = 0;
    for (i = 0; i < 16u; i++)
        zx.ay_reg[i] = zx.ay_reg1[i] = 0;
    for (i = 0; i < 8u; i++)
        zx.keys[i] = 0x1F;
    zx.frames = 0;
    zx.insns = 0;
    zx_fdc_reset();                     /* (the disk stays in) */
    zxp_reset();                        /* (the ZX Printer on the machines whose edge connector takes it: the paper kept) */
    zxp.on = (uint8_t)(zxp_attach && ZXP_FITS(m));
    zx.hook_page = 0;                   /* (ZX/FM's own 48 BASIC there: its served entries on, zxos.h) */
#ifdef ZX_LIVE
    if (zx.rom48 && zx.rom48[4] == 0xEDu && zx.rom48[5] == 0x0Fu && zx.rom48[6] == 0x01u) {
        zxos_hooks_fill();
        zx.hook_page = zx.rom48;
    }
#endif
}

static void zx_reset_model(uint32_t m, const uint8_t *rom0, const uint8_t *rom1)   /* (two ROMs at most) */
{
    const uint8_t *r[4];
    r[0] = rom0;
    r[1] = rom1;
    r[2] = r[3] = 0;
    zx_reset_roms(m, r);
}

static void zx_reset(const uint8_t *rom)
{
    zx_reset_model(ZX_48K, rom, 0);
}

static void zx_frame(zx_exec_fn *ex)
{
    ex(&zx.cpu, zx.frame_t);
    zx.cpu.t -= zx.frame_t;
    zx.frames++;
}
