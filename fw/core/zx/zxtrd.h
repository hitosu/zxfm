/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxtrd.h: ZX/FM's own TR-DOS, the work behind fw/rom/zxfmtrd.asm's hand-overs (specs/disks.md; the proposal
 * specs/proposals/202611261755-trdos.md). Written from TR-DOS's manual and its disk format; its machine-code
 * interface and its variables measured on TR-DOS 5.04 as a black box (registers in; then the registers, the memory
 * and the disk), never from its code. It runs beside ZX/FM's own 48 BASIC (zxos.h, zxbasic.h), whose work it calls in
 * C, on drive A's disk (zxbeta.h: the image, its writes kept over it), a sector at a time, at once (no controller
 * commands: the controller is left as TR-DOS leaves it, for loaders that go on with it themselves). The ROM is left as
 * a real one must: through the RET at 0x5CC2 (in RAM: a fetch there pages it out).
 *   zt_trap(z, n)       routine n (ZT_TRD_*): the new pc
 * The catalogue: track 0's sectors 1-8, 16 bytes a file (its name, 8; its kind; for BASIC its length with its
 * variables and its program's length, else its start and length; its sectors; its first sector; its first track;
 * 0 at the start: the end, 1: deleted); sector 9 the disk's (0xE1 the first free sector, 0xE2 its track, 0xE4 the
 * files, 0xE5 the free sectors, 0xE7 TR-DOS's mark 0x10, 0xF4 the deleted, 0xF5 the label). A BASIC file's bytes are
 * followed by 0x80 0xAA and its start line. */
#include "zx/zxfmtrd_rom.h"             /* zxfmtrd_rom[16384] and its addresses, ZTR_* (fw/rom/zxfmtrd.asm) */
typedef char zt_check_t[ZTR_T_TRD_BOOT == ZT_TRD_BOOT && ZTR_T_TRD_ENTER == ZT_TRD_ENTER &&
                        ZTR_T_TRD_CMD == ZT_TRD_CMD && ZTR_T_TRD_FN == ZT_TRD_FN && ZTR_T_TRD_KEY == ZT_TRD_KEY &&
                        ZTR_T_KEYBOARD == ZT_KEYBOARD && ZTR_T_TRD_W == ZT_TRD_W ? 1 : -1];   /* (the numbers agree) */

/* its variables: 112 bytes inserted before the channels (CHANS then 0x5D26, as on TR-DOS 5.04), the first ones the
 * channels' old bytes as the insertion leaves them */
#define TV_BASE   0x5CB6u
#define TV_SIZE   112u
#define TV_RET    0x5CC2u               /* C9: a RET in RAM, the way out of the ROM */
#define TV_MODES  0x5CC8u               /* the drives' kinds (4; FF not known) */
#define TV_DESC   0x5CDDu               /* a file's 16 bytes, as in the catalogue */
#define TV_NEXT   0x5CF4u               /* the sector after the last one read or written, then its track */
#define TV_TEMPD  0x5CF6u               /* the drive of the operation */
#define TV_RATES  0x5CFAu               /* the drives' step rates (4: 08 drive A's set up, FF the others) */
#define TV_LAST   0x5CFEu               /* the controller's last command */
#define TV_FINDN  0x5D06u               /* the characters a find compares (9) */
#define TV_BUFOK  0x5D0Cu
#define TV_MODE   0x5D0Eu               /* FE while "boot" runs */
#define TV_ERR    0x5D0Fu               /* the error, a word: BC on return (a find: the file's number, FF none) */
#define TV_CMDAT  0x5D11u               /* where the command was read (CH_ADD) */
#define TV_SYSREG 0x5D16u               /* the interface's port FF as written */
#define TV_TITLE  0x5D17u               /* AA: the title shown */
#define TV_DRIVE  0x5D19u               /* the default drive */
#define TV_FILE   0x5D1Eu               /* the file a find found */
#define TV_TBUF   0x5D25u

enum { TE_OK = 0, TE_NOFILE = 1, TE_EXISTS = 2, TE_NOSPACE = 3, TE_DIRFULL = 4, TE_NODISK = 6, TE_DISK = 7,
       TE_SYNTAX = 8 };                 /* (the errors returned in BC: the manual's) */

static uint8_t zt_b[256];
static const uint8_t *zt_rd(uint32_t lt, uint32_t s)   /* logical track lt (cylinder x 2 + side), sector s (0-15) */
{
    return zxw_sector(lt >> 1, lt & 1u, s + 1u, zt_b) ? 0 : zt_b;
}
static void zt_head(uint32_t lt, uint32_t s, uint8_t cmd)   /* the controller as TR-DOS leaves it after a sector: the
                                         * head at the track, the registers, the head loaded; port FF written */
{
    uint8_t sys = (uint8_t)(0x2Cu | ((lt & 1u) ? 0u : 0x10u));
    zxw.cyl[0] = zxw.trk = (uint8_t)(lt >> 1);
    zxw.sec = (uint8_t)(s + 1u);
    zxw.sys = sys;
    zxw.hld = 1;
    zxw.type = 2; zxw.st = 0; zxw.busy = zxw.drq = 0; zxw.intrq = 1;
    zxw.phase = 0; zxw.ending = zxw.wait_drq = 0;
    zxw.cmd = cmd;
    zxw.unload = zxw_now + 15u * ZXW_TURN;
    zo_po(TV_SYSREG, sys);
    zo_po(TV_LAST, cmd);
}
static uint32_t zt_prompt(z80_t *z);   /* (below: TR-DOS's prompt) */
static uint32_t zt_out(z80_t *z, uint32_t pc)   /* on to pc: in RAM at once, in 48 BASIC's ROM through 0x5CC2's RET */
{
    if (pc >= 0x4000u)
        return pc;
    zo_push(z, pc);
    return TV_RET;
}
static int zt_vars(void)                /* TR-DOS's variables in, once: 0, or -1 (no room; the channels moved by a program) */
{
    uint32_t a;
    if (zo_pk2(SV_CHANS) == TV_BASE + TV_SIZE)
        return 0;
    if (zo_pk2(SV_CHANS) != TV_BASE || zb_make_room(TV_BASE, TV_SIZE))
        return -1;
    zo_po(TV_RET, 0xC9);
    for (a = TV_MODES; a < TV_BASE + TV_SIZE; a++)
        zo_po(a, 0);
    for (a = 0; a < 4u; a++) {
        zo_po(TV_MODES + a, 0xFF);
        zo_po(TV_RATES + a, a ? 0xFFu : 0x08u);
    }
    zo_po(TV_FINDN, 9);
    zo_po(TV_BUFOK, 0xFF);
    zo_po(TV_SYSREG, 0x3C);
    zo_po(TV_TITLE, 0xAA);
    zo_po(TV_TBUF, 0xFF);
    return 0;
}
static int zt_entry(uint32_t i, uint8_t *e)   /* the catalogue's entry i (0-127) into e[16]: 0, -1 no disk */
{
    const uint8_t *s = zt_rd(0, i / 16u);
    if (!s)
        return -1;
    memcpy(e, s + (i % 16u) * 16u, 16);
    return 0;
}
static int zt_find(const uint8_t *nm, uint32_t n)   /* the file whose name and kind begin with nm's n characters: its
                                         * number, -1 none */
{
    uint8_t e[16];
    uint32_t i;
    for (i = 0; i < 128u; i++) {
        if (zt_entry(i, e) || !e[0])
            return -1;                  /* (the catalogue's end) */
        if (e[0] != 1u && !memcmp(e, nm, n))
            return (int)i;
    }
    return -1;
}
static int zt_load(const uint8_t *e, uint32_t dest, uint32_t len)   /* len bytes of file e from its first sector into
                                         * memory at dest: 0, -1 a disk error */
{
    uint32_t s = e[14], t = e[15], i = 0, k;
    while (i < len) {
        const uint8_t *p = zt_rd(t, s);
        if (!p)
            return -1;
        for (k = 0; k < 256u && i < len; k++, i++)
            zo_po(dest + i, p[k]);
        zt_head(t, s, 0x80);
        if (++s == 16u) { s = 0; t++; }
    }
    zo_po(TV_NEXT, s);
    zo_po(TV_NEXT + 1u, t);
    return 0;
}
static uint32_t zt_tail(const uint8_t *e, uint32_t off)   /* the file's byte at off (past its length: the start line) */
{
    const uint8_t *p = zt_rd(e[15] + (e[14] + off / 256u) / 16u, (e[14] + off / 256u) % 16u);
    return p ? p[off % 256u] : 0u;
}
/* a BASIC file in as the program (its variables too); started at its line (run: else at its start), else 0 OK: the
 * new pc, 0 when it is only in */
static uint32_t zt_basic(z80_t *z, const uint8_t *e, int run)
{
    uint32_t total = e[9] | (uint32_t)e[10] << 8, prog = e[11] | (uint32_t)e[12] << 8, len = total, line = 0x8000u, dest;
    if (zt_tail(e, total + 1u) == 0xAAu)   /* (the start line after AA; the byte before it not checked: 5.04 runs a
                                         * program whose byte there is 0x94) */
        line = zt_tail(e, total + 2u) | zt_tail(e, total + 3u) << 8;
    memset(zb.hdr, 0, sizeof zb.hdr);
    zb.hdr[11] = (uint8_t)total; zb.hdr[12] = (uint8_t)(total >> 8);
    zb.hdr[13] = (uint8_t)line; zb.hdr[14] = (uint8_t)(line >> 8);
    zb.hdr[15] = (uint8_t)prog; zb.hdr[16] = (uint8_t)(prog >> 8);
    zb.ld_kind = 0; zb.ld_how = 0; zb.ld_start = 0; zb.ld_len = 0;
    zb.err = 0;
    dest = zb_ld_dest(&len);
    if (zb.err)
        return zt_out(z, zo_raise(z, zb.err - 1u));
    if (zt_load(e, dest, len)) {
        zo_po(TV_ERR, TE_DISK);
        return 0;
    }
    {                                   /* (the next sector past the 4 bytes after the program, 80 AA and the start line:
                                         * 5.04 reads them in; a loader then reads on from 5CF4: measured, a program of
                                         * 254 bytes leaves the file's third sector there) */
        uint32_t k = e[14] + (total + 3u) / 256u + 1u;
        zo_po(TV_NEXT, k % 16u);
        zo_po(TV_NEXT + 1u, e[15] + k / 16u);
    }
    zo_cls();                           /* (a BASIC file in: the screen cleared, as TR-DOS 5.03 / 5.04 do, LINE or not) */
    if ((line >= 32768u || !line) && !run)
        return zt_out(z, zo_raise(z, 0));   /* (no start line, or 0, as SAVE without LINE writes it: 0 OK; 5.03 / 5.04's) */
    if (line >= 32768u)
        line = 0;
    zo_po2(SV_DATADD, zo_pk2(SV_PROG) - 1u);
    z->sp.w = (uint16_t)zo_pk2(SV_ERR_SP);   /* (the machine stack as at a statement's start: the caller's gone) */
    zb.in_usr = 0; zb.usr_have = zb.usr_n = 0; zb.phase = 0;
    zo_po2(SV_NEWPPC, line);            /* (as a GO TO to it: TR-DOS 5.04 leaves it so) */
    if (zb_find_stmt(line, 1))
        return zt_out(z, zo_raise(z, 0));
    zb_start_run();
    return zt_out(z, ZXA_RUN_LP);
}
static void zt_desc(const uint8_t *e) { uint32_t k; for (k = 0; k < 16u; k++) zo_po(TV_DESC + k, e[k]); }
static void zt_desc_get(uint8_t *e) { uint32_t k; for (k = 0; k < 16u; k++) e[k] = zo_pk(TV_DESC + k); }

static uint32_t zt_boot(z80_t *z)       /* 0x0000: 48 BASIC set up, TR-DOS's variables, its title; "boot" run */
{
    static const char T1[] = "* TR-DOS (ZX/FM) *", T2[] = "@ ZX/FM v1.0";
    uint8_t e[16];
    int i;
    zxos_init(z);
    if (zt_vars())
        return zt_out(z, ZXA_MAIN);
    zo_cls();
    zo_chan_open(2);
    zo_setpos(1, (32u - (sizeof T1 - 1u)) / 2u); zo_print_str(T1);
    zo_setpos(3, (32u - (sizeof T2 - 1u)) / 2u); zo_print_str(T2);
    i = zt_find((const uint8_t *)"boot    B", 9);
    if (i < 0 || zt_entry((uint32_t)i, e)) {   /* (no "boot": the prompt; RETURN: 48 BASIC's start) */
        zt_pr.boot = 1;
        return zt_prompt(z);
    }
    zt_desc(e);
    zo_po(TV_FILE, (uint32_t)i);
    zo_po(TV_MODE, 0xFE);
    {
        uint32_t pc = zt_basic(z, e, 1);
        return pc ? pc : zt_out(z, ZXA_MAIN);
    }
}
/* RUN, LOAD ["name"] [CODE [start[,length]]] (no name: "boot") at CH_ADD, read: 0, -1 a syntax error */
typedef struct { uint8_t nm[9]; uint32_t run, st, ln; } zt_ld_t;
static int zt_ld_parse(zt_ld_t *p)
{
    zb_val v;
    int32_t st = 0, ln = 0;
    p->run = zo_pk(zo_pk2(SV_CH_ADD)) == 0xF7u;
    zb_next();
    memcpy(p->nm, "boot    B", 9);
    if (!zb_stmt_end() && zb_peek_ch() != 0xAFu) {
        uint32_t k;
        if (zb_expr(&v, 0) || !v.str) { zb.err = 0; return -1; }
        for (k = 0; k < 8u; k++) p->nm[k] = k < v.n ? zb.sp[v.a + k] : ' ';
    }
    if (zb_eat(0xAFu)) {                /* CODE */
        p->nm[8] = 'C';
        if (!zb_stmt_end()) {
            if (zb_int_expr(&st, 0, 65535)) { zb.err = 0; return -1; }
            if (zb_eat(',') && zb_int_expr(&ln, 0, 65535)) { zb.err = 0; return -1; }
        }
    }
    p->st = (uint32_t)st;
    p->ln = (uint32_t)ln;
    return 0;
}
/* the file read in: the new pc when a program or code was started (TR-DOS left), else 0; *found a file found */
static uint32_t zt_ld_do(z80_t *z, const zt_ld_t *p, uint32_t *found)
{
    uint8_t e[16];
    int i = zt_find(p->nm, 9);
    *found = 0;
    if (i < 0 || zt_entry((uint32_t)i, e))
        return 0;
    *found = 1;
    zt_desc(e);
    zo_po(TV_FILE, (uint32_t)i);
    if (p->nm[8] == 'B')
        return zt_basic(z, e, (int)p->run);
    {
        uint32_t at = p->st ? p->st : (e[9] | (uint32_t)e[10] << 8), n = p->ln ? p->ln : (e[11] | (uint32_t)e[12] << 8);
        if (zt_load(e, at, n))
            return 0;
        if (p->run) {                   /* (RUN ... CODE: the code started, the caller's return under it) */
            zo_po2(TV_ERR, 0xFF00u);
            zb.eol = 1;
            return zt_out(z, at);
        }
    }
    return 0;
}

/* MERGE "name": a BASIC file's lines and variables merged into the program's (48 BASIC's MERGE; the screen kept, as
 * 5.04); VERIFY "name" [CODE [start[,length]]]: the file found (its entry in the descriptor, 5D1E its number) and its
 * bytes compared with memory's (CODE at its start or the one given; BASIC at PROG), nothing said either way (5.04):
 * zt_mv_do 0 (VERIFY: the same), 1 (VERIFY: they differ), -1 (no such file, a disk error, no room) */
static int zt_mv_do(const zt_ld_t *p, uint32_t merge)
{
    uint8_t e[16];
    int i = zt_find(p->nm, 9);
    if (i < 0 || zt_entry((uint32_t)i, e))
        return -1;
    zt_desc(e);
    zo_po(TV_FILE, (uint32_t)i);
    if (merge && p->nm[8] == 'B') {
        uint32_t total = e[9] | (uint32_t)e[10] << 8, prog = e[11] | (uint32_t)e[12] << 8, len = total, dest;
        memset(zb.hdr, 0, sizeof zb.hdr);
        zb.hdr[11] = (uint8_t)total; zb.hdr[12] = (uint8_t)(total >> 8);
        zb.hdr[14] = 0x80;              /* (no start line) */
        zb.hdr[15] = (uint8_t)prog; zb.hdr[16] = (uint8_t)(prog >> 8);
        zb.ld_kind = 0; zb.ld_how = 2; zb.ld_start = 0; zb.ld_len = 0;
        zb.err = 0;
        dest = zb_ld_dest(&len);
        if (zb.err || zt_load(e, dest, len)) {
            zb.err = 0;
            zb.ld_how = 0;
            return -1;
        }
        zb_ld_done();
        zb.err = 0;
        zb.ld_how = 0;
    }
    if (!merge) {
        uint32_t at = p->nm[8] == 'B' ? zo_pk2(SV_PROG) : p->st ? p->st : (e[9] | (uint32_t)e[10] << 8);
        uint32_t n = p->nm[8] == 'B' ? (e[9] | (uint32_t)e[10] << 8) : p->ln ? p->ln : (e[11] | (uint32_t)e[12] << 8), k;
        for (k = 0; k < n; k++)
            if (zt_tail(e, k) != zo_pk(at + k))
                return 1;
    }
    return 0;
}
/* SAVE "name" [LINE n] | CODE start,length | SCREEN$ at CH_ADD, read: 0, -1 a syntax error */
typedef struct { uint8_t nm[9]; uint32_t a, n, f9, f11, line, basic; } zt_sv_t;
static int zt_sv_parse(zt_sv_t *p)
{
    zb_val v;
    int32_t a = 0, n = 0;
    uint32_t k;
    zb_next();
    if (zb_expr(&v, 0) || !v.str || !v.n) { zb.err = 0; return -1; }
    for (k = 0; k < 8u; k++) p->nm[k] = k < v.n ? zb.sp[v.a + k] : ' ';
    p->nm[8] = 'B';
    p->line = 0;
    p->basic = 0;
    if (zb_eat(0xAFu)) {                /* CODE start,length */
        if (zb_int_expr(&a, 0, 65535) || !zb_eat(',') || zb_int_expr(&n, 0, 65535)) { zb.err = 0; return -1; }
        p->nm[8] = 'C';
        p->a = p->f9 = (uint32_t)a;
        p->n = p->f11 = (uint32_t)n;
    } else if (zb_eat(0xAAu)) {         /* SCREEN$: CODE 16384,6912 */
        p->nm[8] = 'C';
        p->a = p->f9 = 16384u;
        p->n = p->f11 = 6912u;
    } else {                            /* the program and its variables (the end's 80 left out), then 80 AA and LINE's
                                         * line (0 without LINE: no start, as 5.03 writes it) */
        uint32_t prog = zo_pk2(SV_PROG);
        if (zb_eat(0xCAu) && zb_int_expr(&a, 0, 9999)) { zb.err = 0; return -1; }
        p->basic = 1;
        p->line = (uint32_t)a;
        p->a = prog;
        p->n = p->f9 = zo_pk2(SV_E_LINE) - 1u - prog;
        p->f11 = zo_pk2(SV_VARS) - prog;
    }
    return zb_stmt_end() ? 0 : -1;
}
/* a file written (measured on TR-DOS 5.03, whose SAVE runs on this controller): its sectors from the disk's first free
 * one (sector 9's E1 / E2) on, its bytes from memory (a BASIC file's followed by 80 AA and its line; the rest of its
 * last sector 0), its entry after the catalogue's last, sector 9's first free, files and free sectors brought up to
 * date. Written while the controller's RAM has room for its changes; else the save waits in TRDW (the time going on,
 * the app keeping the sectors waiting) and goes on: zt_save_go 0 done, 1 waiting, -1 not written (a file of that name
 * and kind there, the catalogue or the disk full, a write refused) */
enum { ZW_CMD = 1, ZW_PROMPT, ZW_FN };
enum { ZO_SAVE = 1, ZO_ERASE, ZO_NEW, ZO_MOVE, ZO_FORMAT };
static struct {
    uint8_t cont;                       /* what follows the save: ZW_* */
    uint8_t op;                         /* the work under way: ZO_* */
    zt_sv_t p;
    uint8_t nm[9], nm2[8];              /* ERASE's file; NEW's (old) file and its new name */
    uint32_t i, secs, s, t, fs, ft, files, fr;
    uint8_t cur[16];                    /* MOVE: the file being moved (its entry), k its sectors moved, n the files kept, pos
                                         * the next place (track x 16 + sector), del the deleted ones' sectors */
    uint32_t k, n, pos, del;
} zw;
static struct { uint8_t on, s, rd, rnd; uint32_t rec, n, pos; uint8_t nm[8]; uint8_t buf[4096]; } zt_st;   /* (TR-DOS's
                                         * stream: zt_stream; rd: R, its file's bytes in buf, pos the next) */
static int zt_st_getline(uint32_t s, uint8_t *out, uint32_t max, uint32_t *n)   /* INPUT #s: a line of the stream's
                                         * file (to ENTER): 0, -1 not a TR-DOS stream read, 1 its end */
{
    uint32_t k = 0;
    if (!zt_st.on || !zt_st.rd || zt_st.s != s)
        return -1;
    if (zt_st.pos >= zt_st.n)
        return 1;
    while (zt_st.pos < zt_st.n && zt_st.buf[zt_st.pos] != 0x0Du) {
        if (k < max) out[k++] = zt_st.buf[zt_st.pos];
        zt_st.pos++;
    }
    if (zt_st.pos < zt_st.n) zt_st.pos++;   /* (its ENTER) */
    *n = k;
    return 0;
}
static int zt_save_more(void)
{
    uint8_t w[256];
    uint32_t k;
    const uint8_t *q;
    for (; zw.i < zw.secs; zw.i++) {
        if (zxf_nram >= ZXF_CHG - 3u)
            return 1;
        for (k = 0; k < 256u; k++) {
            uint32_t o = zw.i * 256u + k, len = zw.p.n + (zw.p.basic ? 4u : 0u);
            w[k] = (uint8_t)(o < zw.p.n ? (zw.p.nm[8] == '#' ? zt_st.buf[o] : zo_pk(zw.p.a + o)) : !zw.p.basic || o >= len ? 0u :
                             o == zw.p.n ? 0x80u : o == zw.p.n + 1u ? 0xAAu : o == zw.p.n + 2u ? zw.p.line & 0xFFu : zw.p.line >> 8);
        }
        if (zxw_store(zw.t >> 1, zw.t & 1u, zw.s + 1u, w))
            return -1;
        zt_head(zw.t, zw.s, 0xA0);
        if (++zw.s == 16u) { zw.s = 0; zw.t++; }
    }
    if (zxf_nram >= ZXF_CHG - 3u)
        return 1;
    if (!(q = zt_rd(0, zw.files / 16u)))
        return -1;
    memcpy(w, q, 256);
    {
        uint8_t *e = w + zw.files % 16u * 16u;
        memcpy(e, zw.p.nm, 9);
        e[9] = (uint8_t)zw.p.f9; e[10] = (uint8_t)(zw.p.f9 >> 8);
        e[11] = (uint8_t)zw.p.f11; e[12] = (uint8_t)(zw.p.f11 >> 8);
        e[13] = (uint8_t)zw.secs; e[14] = (uint8_t)zw.fs; e[15] = (uint8_t)zw.ft;
    }
    if (zxw_store(0, 0, zw.files / 16u + 1u, w) || !(q = zt_rd(0, 8)))
        return -1;
    memcpy(w, q, 256);
    w[0xE1] = (uint8_t)zw.s; w[0xE2] = (uint8_t)zw.t;
    w[0xE4] = (uint8_t)(zw.files + 1u);
    w[0xE5] = (uint8_t)(zw.fr - zw.secs); w[0xE6] = (uint8_t)((zw.fr - zw.secs) >> 8);
    if (zxw_store(0, 0, 9, w))
        return -1;
    zo_po(TV_NEXT, zw.s);
    zo_po(TV_NEXT + 1u, zw.t);
    return 0;
}
/* TR-DOS's streams (measured on 5.03): OPEN #n,"name",W a sequential file, its bytes through PRINT #n (a channel of the
 * stream's own, its output ZX/FM's TRD_OUT); CLOSE #n writes it: kind #, 16 sectors kept, its length at 11-12, 2000 at
 * 9-10, as 5.03's. One stream at a time; R and RND not made */
static void zt_st_put(uint32_t c) { if (zt_st.on && !zt_st.rnd && zt_st.n < sizeof zt_st.buf) zt_st.buf[zt_st.n++] = (uint8_t)c; }
static int zt_save_go(const zt_sv_t *p);
static int zt_stream(uint32_t c)        /* OPEN #n,"name",W / CLOSE #n after the keyword: 0 done, 1 waiting for room, -1 not */
{
    int32_t s;
    zb_next();
    zb_eat('#');
    if (zb_int_expr(&s, 0, 15)) { zb.err = 0; return -1; }
    if (c == 0xD3u) {
        zb_val v;
        uint32_t k, at, l, wait = 0;
        if (zt_st.on || !zb_eat(',') || zb_expr(&v, 0) || !v.str || !v.n || !zb_eat(',')) { zb.err = 0; return -1; }
        for (k = 0; k < 8u; k++) zt_st.nm[k] = k < v.n ? zb.sp[v.a + k] : ' ';
        l = zb_ch();
        if (l == 0xA5u) {               /* (RND,n: an empty file of kind # made at once, 16 sectors, its length 0; PRINT #
                                         * to it writes nothing (measured on 5.03; its records' forms not found)) */
            int32_t rl;
            zt_sv_t p;
            uint8_t nm9[9];
            int r;
            zb_next();
            if (!zb_eat(',') || zb_int_expr(&rl, 1, 65535)) { zb.err = 0; return -1; }
            memcpy(nm9, zt_st.nm, 8); nm9[8] = '#';
            memset(&p, 0, sizeof p);
            memcpy(p.nm, nm9, 9); p.f9 = 0x2000u;
            if (zt_find(nm9, 9) < 0 && (r = zt_save_go(&p)) < 0) return r;
            wait = zt_find(nm9, 9) < 0;      /* (the file still waiting for room: the stream opened, then the wait) */
            zt_st.rnd = 1; zt_st.rd = 0;
        } else {
            l = zb_up(l);
            if (l != 'W' && l != 'R') return -1;
            zb_next();
            zt_st.rnd = 0;
        }
        zt_st.rd = !zt_st.rnd && l == 'R';
        if (zt_st.rd) {                 /* (R: the file of kind # read in whole, up to its length) */
            uint8_t nm9[9], e[16];
            int i;
            uint32_t len, j;
            memcpy(nm9, zt_st.nm, 8); nm9[8] = '#';
            if ((i = zt_find(nm9, 9)) < 0 || zt_entry((uint32_t)i, e)) return -1;
            len = e[11] | (uint32_t)e[12] << 8;
            if (len > sizeof zt_st.buf) len = sizeof zt_st.buf;
            for (j = 0; j < len; j += 256u) {
                uint32_t sc = e[14] + j / 256u, k;
                const uint8_t *q = zt_rd(e[15] + sc / 16u, sc % 16u);
                if (!q) return -1;
                for (k = 0; k < 256u && j + k < len; k++) zt_st.buf[j + k] = q[k];
            }
            zt_st.n = len; zt_st.pos = 0;
        }
        at = zo_pk2(SV_PROG) - 1u;      /* (the channel's record before the channels' end, 80) */
        if (zb_make_room(at, 5u)) { zb.err = 0; return -1; }
        zo_po2(at, zt_st.rd ? ZXA_REPORT_J : ZXA_TRD_OUT); zo_po2(at + 2u, ZXA_REPORT_J); zo_po(at + 4u, 'D');
        zo_po2(SV_STRMS + ((uint32_t)s + 3u) * 2u, at - zo_pk2(SV_CHANS) + 1u);
        zt_st.on = 1; zt_st.s = (uint8_t)s; zt_st.rec = at;
        if (!zt_st.rd) zt_st.n = 0;
        return wait ? 1 : 0;
    }
    if (!zt_st.on || zt_st.s != (uint32_t)s)
        return -1;
    zo_po2(SV_STRMS + ((uint32_t)s + 3u) * 2u, 0);
    zb_reclaim(zt_st.rec, 5u);
    zt_st.on = 0;
    if (zt_st.rd || zt_st.rnd)          /* (R, RND: nothing written) */
        return 0;
    {
        zt_sv_t p;
        memset(&p, 0, sizeof p);
        memcpy(p.nm, zt_st.nm, 8); p.nm[8] = '#';
        p.n = p.f11 = zt_st.n; p.f9 = 0x2000u;
        return zt_save_go(&p);
    }
}
static int zt_save_go(const zt_sv_t *p)
{
    const uint8_t *q;
    uint32_t len = p->n + (p->basic ? 4u : 0u);
    if (zt_find(p->nm, 9) >= 0 || !(q = zt_rd(0, 8)))
        return -1;
    zw.op = ZO_SAVE;
    zw.p = *p;
    zw.fs = zw.s = q[0xE1]; zw.ft = zw.t = q[0xE2];
    zw.files = q[0xE4]; zw.fr = q[0xE5] | (uint32_t)q[0xE6] << 8;
    zw.secs = p->nm[8] == '#' ? 16u : (len + 255u) / 256u;   /* (a stream's file: 16 sectors kept, as 5.03's) */
    zw.i = 0;
    if (zw.files >= 128u || zw.secs > zw.fr)
        return -1;
    return zt_save_more();
}

/* ERASE "name" [CODE] (measured on 5.03): the last file's entry ends the catalogue (its first byte 0), its sectors free
 * again (sector 9's first free its first, the files one fewer); another's marked deleted (01), sector 9's deleted
 * count (F4) up. NEW "new","old" [CODE]: the old file named new, its kind kept (a file of that name and kind there:
 * refused). Each: 0 done, 1 waiting for room, -1 not done (no such file, a write refused) */
static int zt_erase_more(void)
{
    uint8_t c[256], s9[256], *e;
    const uint8_t *q;
    int i;
    uint32_t files;
    if (zxf_nram >= ZXF_CHG - 3u)
        return 1;
    if ((i = zt_find(zw.nm, 9)) < 0 || !(q = zt_rd(0, 8)))
        return -1;
    memcpy(s9, q, 256);
    if (!(q = zt_rd(0, (uint32_t)i / 16u)))
        return -1;
    memcpy(c, q, 256);
    e = c + (uint32_t)i % 16u * 16u;
    files = s9[0xE4];
    if ((uint32_t)i + 1u == files) {
        uint32_t fr = (s9[0xE5] | (uint32_t)s9[0xE6] << 8) + e[13];
        e[0] = 0;
        s9[0xE1] = e[14]; s9[0xE2] = e[15];
        s9[0xE4] = (uint8_t)(files - 1u);
        s9[0xE5] = (uint8_t)fr; s9[0xE6] = (uint8_t)(fr >> 8);
    } else {
        e[0] = 1;
        s9[0xF4]++;
    }
    if (zxw_store(0, 0, (uint32_t)i / 16u + 1u, c) || zxw_store(0, 0, 9, s9))
        return -1;
    return 0;
}
static int zt_new_more(void)
{
    uint8_t c[256], chk[9];
    const uint8_t *q;
    int i;
    if (zxf_nram >= ZXF_CHG - 3u)
        return 1;
    memcpy(chk, zw.nm2, 8);
    chk[8] = zw.nm[8];
    if ((i = zt_find(zw.nm, 9)) < 0 || zt_find(chk, 9) >= 0 || !(q = zt_rd(0, (uint32_t)i / 16u)))
        return -1;
    memcpy(c, q, 256);
    memcpy(c + (uint32_t)i % 16u * 16u, zw.nm2, 8);
    return zxw_store(0, 0, (uint32_t)i / 16u + 1u, c) ? -1 : 0;
}
/* MOVE (measured on 5.03): nothing when no file is deleted; else the files kept moved up over the deleted ones, data and
 * entries, in order; the old entries from the new count to the old last: 00 and the first free place (one a moved file
 * left also no sectors; their other bytes as they were); sector 9's first free place, files, deleted count 0, free
 * sectors with the deleted ones' back */
static int zt_entry_put(uint32_t i, const uint8_t *e)   /* (entry i written: 0, -1) */
{
    uint8_t c[256];
    const uint8_t *q = zt_rd(0, i / 16u);
    if (!q)
        return -1;
    memcpy(c, q, 256);
    memcpy(c + i % 16u * 16u, e, 16);
    return zxw_store(0, 0, i / 16u + 1u, c);
}
static int zt_move_more(void);
static int zt_move_go(void)
{
    const uint8_t *q = zt_rd(0, 8);
    uint8_t e[16];
    if (!q)
        return -1;
    zw.op = ZO_MOVE;
    zw.files = q[0xE4];
    zw.i = zw.k = zw.n = zw.del = zw.secs = 0;
    zw.cur[0] = 0;
    zw.pos = !zt_entry(0, e) && e[0] ? e[15] * 16u + e[14] : 16u;   /* (from the first file's place: track 1) */
    {
        uint32_t i;
        for (i = 0; i < zw.files && !zt_entry(i, e) && e[0] && e[0] != 1u; i++)
            ;
        if (i >= zw.files || zt_entry(i, e) || e[0] != 1u)
            return 0;                   /* (none deleted: nothing written) */
    }
    return zt_move_more();
}
static int zt_move_more(void)
{
    uint8_t e[16], w[256];
    const uint8_t *q;
    for (;;) {
        if (!zw.cur[0]) {               /* (the next file kept, deleted ones counted) */
            if (zw.i >= zw.files || zt_entry(zw.i, e) || !e[0])
                break;
            if (e[0] == 1u) {
                zw.del += e[13];
                zw.i++;
                continue;
            }
            memcpy(zw.cur, e, 16);
            zw.k = 0;
        }
        while (zw.k < zw.cur[13]) {     /* (its sectors, one at a time, to their place) */
            uint32_t src = zw.cur[15] * 16u + zw.cur[14] + zw.k, dst = zw.pos + zw.k;
            if (src != dst) {
                if (zxf_nram >= ZXF_CHG - 3u)
                    return 1;
                if (!(q = zt_rd(src / 16u, src % 16u)))
                    return -1;
                memcpy(w, q, 256);
                if (zxw_store(dst / 16u >> 1, dst / 16u & 1u, dst % 16u + 1u, w))
                    return -1;
                zt_head(dst / 16u, dst % 16u, 0xA0);
            }
            zw.k++;
        }
        if (zxf_nram >= ZXF_CHG - 3u)
            return 1;
        zw.cur[14] = (uint8_t)(zw.pos % 16u);
        zw.cur[15] = (uint8_t)(zw.pos / 16u);
        if (zt_entry_put(zw.n, zw.cur))
            return -1;
        zw.pos += zw.cur[13];
        zw.n++;
        zw.i++;
        zw.cur[0] = 0;
    }
    if (zxf_nram >= ZXF_CHG - 3u)
        return 1;
    if (!zw.secs)
        zw.secs = zw.n + 1u;            /* (the files kept, plus 1: E4 below) */
    for (; zw.n < zw.files; zw.n++) {   /* (the old entries past the new last) */
        if (zt_entry(zw.n, e))
            return -1;
        if (e[0] != 1u)                 /* (a file kept and moved away: no sectors left there) */
            e[13] = 0;
        e[0] = 0;
        e[14] = (uint8_t)(zw.pos % 16u);
        e[15] = (uint8_t)(zw.pos / 16u);
        if (zt_entry_put(zw.n, e))
            return -1;
    }
    if (!(q = zt_rd(0, 8)))
        return -1;
    memcpy(w, q, 256);
    {
        uint32_t fr = (w[0xE5] | (uint32_t)w[0xE6] << 8) + zw.del;
        w[0xE1] = (uint8_t)(zw.pos % 16u); w[0xE2] = (uint8_t)(zw.pos / 16u);
        w[0xE4] = (uint8_t)(zw.secs - 1u);
        w[0xF4] = 0;
        w[0xE5] = (uint8_t)fr; w[0xE6] = (uint8_t)(fr >> 8);
    }
    return zxw_store(0, 0, 9, w) ? -1 : 0;
}
/* FORMAT "label": track 0 written anew (the catalogue empty; sector 9: the first free place track 1, 80 tracks two
 * sides (16), no files, 2544 free, TR-DOS's mark, 9 spaces at EA, the label), the other tracks left as they were (a
 * whole disk's changes would not fit the FM-1's library; the catalogue says nothing is there) */
static int zt_format_more(void)
{
    uint8_t w[256];
    for (; zw.i < 16u; zw.i++) {
        if (zxf_nram >= ZXF_CHG - 3u)
            return 1;
        memset(w, 0, sizeof w);
        if (zw.i == 8u) {
            w[0xE2] = 1;
            w[0xE3] = 0x16;
            w[0xE5] = 2544u & 0xFFu; w[0xE6] = 2544u >> 8;
            w[0xE7] = 0x10;
            memset(w + 0xEA, ' ', 9);
            memcpy(w + 0xF5, zw.nm2, 8);
        }
        if (zxw_store(0, 0, zw.i + 1u, w))
            return -1;
        zt_head(0, zw.i, 0xA0);
    }
    return 0;
}
static int zt_more(void)
{
    switch (zw.op) {
    case ZO_FORMAT: return zt_format_more();
    case ZO_SAVE: return zt_save_more();
    case ZO_ERASE: return zt_erase_more();
    case ZO_NEW: return zt_new_more();
    case ZO_MOVE: return zt_move_more();
    default: return -1;
    }
}
static int zt_name_arg(uint8_t *nm8)    /* a name at CH_ADD (a string, its first 8 characters, spaces after): 0, -1 */
{
    zb_val v;
    uint32_t k;
    if (zb_expr(&v, 0) || !v.str || !v.n) { zb.err = 0; return -1; }
    for (k = 0; k < 8u; k++) nm8[k] = k < v.n ? zb.sp[v.a + k] : ' ';
    return 0;
}
static int zt_en_parse(uint32_t c)      /* ERASE "name" [CODE] / NEW "new","old" [CODE] / FORMAT "label" after its keyword
                                         * c, into zw: 0, -1 */
{
    zb_next();
    if (c == 0xD0u) {                   /* FORMAT */
        if (zt_name_arg(zw.nm2)) return -1;
        zw.op = ZO_FORMAT;
        zw.i = 0;
        return zb_stmt_end() ? 0 : -1;
    }
    if (c == 0xE6u) {                   /* NEW */
        if (zt_name_arg(zw.nm2) || !zb_eat(',') || zt_name_arg(zw.nm)) return -1;
        zw.op = ZO_NEW;
    } else {
        if (zt_name_arg(zw.nm)) return -1;
        zw.op = ZO_ERASE;
    }
    zw.nm[8] = zb_eat(0xAFu) ? 'C' : 'B';
    return zb_stmt_end() ? 0 : -1;
}

/* ------------------------------------------------------------------------------------ the prompt (15616) --- */
/* TR-DOS's prompt: its loop in the interface's ROM (PROMPT: HALT, a key at each interrupt), the editor's line its
 * command line, A> (the drive's letter) before it; the stack left as the caller had it, so RETURN goes back there (a
 * program under RANDOMIZE USR 15616 goes on). A message (No disk, *ERROR*) over the line, the line kept to be put
 * right. CAT and LIST as TR-DOS 5.04 lays them out (measured). */
static void zt_ps(const char *s) { while (*s) zo_print_char((uint8_t)*s++); }
static void zt_pn(uint32_t n, uint32_t w, uint32_t zero)   /* n in w places at least, right, spaces or zeros */
{
    char b[6];
    uint32_t k = 0, i;
    do { b[k++] = (char)('0' + n % 10u); n /= 10u; } while (n && k < sizeof b);
    for (i = k; i < w; i++)
        zo_print_char(zero ? '0' : ' ');
    while (k)
        zo_print_char((uint8_t)b[--k]);
}
static uint32_t zt_digits(uint32_t n) { uint32_t k = 1; while (n >= 10u) { n /= 10u; k++; } return k; }
static void zt_count(uint32_t *files, uint32_t *del)   /* the catalogue's files and deleted ones, up to its end */
{
    uint8_t e[16];
    uint32_t i;
    *files = *del = 0;
    for (i = 0; i < 128u && !zt_entry(i, e) && e[0]; i++) {
        if (e[0] == 1u) (*del)++;
        else (*files)++;
    }
}
static void zt_name(const uint8_t *e)    /* a file's name, its kind and its sectors: name    <C>  n */
{
    uint32_t k;
    for (k = 0; k < 8u; k++)
        zo_print_char(e[k]);
    zo_print_char('<');
    zo_print_char(e[8]);
    zo_print_char('>');
    zt_pn(e[13], 3, 0);
}
static void zt_cat(void)                /* CAT: the screen cleared, "3 File(s)", "0 Del. File", a blank line, then the
                                         * files two to a line: A:boot    <B>  1:game    <C>  4 */
{
    uint8_t e[16];
    uint32_t i, files, del, k = 0;
    zt_count(&files, &del);
    zo_cls();
    zo_chan_open(2);
    zt_pn(files, 0, 0); zt_ps(" File(s)\r");
    zt_pn(del, 0, 0); zt_ps(" Del. File\r\r");
    for (i = 0; i < 128u && !zt_entry(i, e) && e[0]; i++) {
        if (e[0] == 1u)
            continue;
        if (!(k & 1u))
            zo_print_char('A' + zt_pr.drive);
        zo_print_char(':');
        zt_name(e);
        if (k & 1u)
            zo_print_char(13);
        k++;
    }
}
static void zt_list(void)               /* LIST: the disk's title, drive, files, kind, the free sectors, then a line a file:
                                         * its name, kind, sectors, start, length (5 digits) and a BASIC file's line */
{
    static const char *const KIND[4] = {"80 Track D. Side", "40 Track D. Side", "80 Track S. Side", "40 Track S. Side"};
    uint8_t e[16], title[8];
    uint32_t i, files, del, fr, ty;
    const uint8_t *s9 = zt_rd(0, 8);
    if (!s9)
        return;
    memcpy(title, s9 + 0xF5, 8);
    fr = s9[0xE5] | (uint32_t)s9[0xE6] << 8;
    ty = s9[0xE3] >= 0x16u && s9[0xE3] <= 0x19u ? s9[0xE3] - 0x16u : 0u;
    zt_count(&files, &del);
    zo_cls();
    zo_chan_open(2);
    zt_ps("Title: ");
    for (i = 0; i < 8u; i++) zo_print_char(title[i]);
    zt_ps("  Disk Drive: ");
    zo_print_char('A' + zt_pr.drive);
    zo_print_char(13);
    zt_pn(files, 0, 0); zt_ps(" File(s)");
    for (i = zt_digits(files) + 8u; i < 16u; i++) zo_print_char(' ');
    zt_ps(KIND[ty]);
    zo_print_char(13);
    zt_pn(del, 0, 0); zt_ps(" Del. File(s)");
    for (i = zt_digits(del) + 13u; i < 16u; i++) zo_print_char(' ');
    zt_ps("Free Sector ");
    zt_pn(fr, 0, 0);
    zt_ps("\r\r  File Name    Start Length Line");
    for (i = 0; i < 128u && !zt_entry(i, e) && e[0]; i++) {
        if (e[0] == 1u)
            continue;
        zo_print_char(13);              /* (each file on a line of its own, the print position left after the last) */
        zt_name(e);
        zt_ps("  ");
        zt_pn(e[9] | (uint32_t)e[10] << 8, 5, 1);
        zo_print_char(' ');
        zt_pn(e[11] | (uint32_t)e[12] << 8, 5, 1);
        if (e[8] == 'B') {
            uint32_t total = e[9] | (uint32_t)e[10] << 8;
            uint8_t f[16];
            memcpy(f, e, 16);
            if (zt_tail(f, total) == 0x80u && zt_tail(f, total + 1u) == 0xAAu) {
                zo_print_char(' ');
                zt_pn(zt_tail(f, total + 2u) | zt_tail(f, total + 3u) << 8, 0, 0);
            }
        }
    }
}
static uint32_t zt_prompt(z80_t *z)     /* the prompt shown; the new pc: its loop, the interface's ROM in */
{
    (void)z;
    zt_pr.on = 1;
    zt_pr.msg = 0;
    ze_clear();
    ze_show();
#if ZX_PAGES >= 12
    zx.beta_in = 1;
    zx.rd[0] = zx_mem[ZX_ROM2];
#endif
    return ZTR_PROMPT;
}
static uint32_t zt_line(z80_t *z, uint32_t pc)   /* ENTER at the prompt: the line as a TR-DOS command, read from the work
                                         * space (BASIC's lines untouched: a program may wait under the prompt) */
{
    uint8_t tok[320];
    uint32_t n = zb_tokenize(ze.eb, ze.en, tok, sizeof tok), at = zo_pk2(SV_STKBOT), ch = zo_pk2(SV_CH_ADD), c, i;
    uint32_t r = 0, found, keep = 0, ld = 0;
    zt_ld_t p;
    zt_sv_t sv;
    zt_pr.msg = 0;
    if (zb_make_room(at, n)) {
        zb.err = 0;
        ze_show();
        return pc + 1u;
    }
    for (i = 0; i < n; i++)
        zo_po(at + i, tok[i]);
    zo_po2(SV_CH_ADD, at);
    c = zo_pk(at);
    while (c == '*') {                  /* *"B:": the drive (the line kept, as 5.04 keeps it; a command may follow) */
        zb_val v;
        zb_next();
        if (zb_expr(&v, 0) || !v.str || !v.n || zb_up(zb.sp[v.a]) < 'A' || zb_up(zb.sp[v.a]) > 'D') {
            zb.err = 0;
            zt_pr.msg = "*ERROR*";
            c = 0;
            break;
        }
        zt_pr.drive = (uint8_t)(zb_up(zb.sp[v.a]) - 'A');
        while (zo_pk(zo_pk2(SV_CH_ADD)) == ' ')
            zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u);
        c = zo_pk(zo_pk2(SV_CH_ADD));
        keep = 1;
    }
    if (c == 0xFEu) {                   /* RETURN: back to the caller (from a boot: 48 BASIC's start) */
        zb_reclaim(at, n);
        zo_po2(SV_CH_ADD, ch);
        zt_pr.on = 0;
        ze_clear();
        z->bc.w = 0x10u;                /* (as 15619's RETURN) */
        if (zt_pr.boot) {
            zt_pr.boot = 0;
            zo_chan_open(2);
            zo_cls();
            zm_copyright();
            return zt_out(z, ZXA_MAIN);
        }
        zo_cls_lower();
        return zt_out(z, zo_pop(z));
    }
    zb.eol = 1;                         /* (a line entered, even an empty one: back in BASIC, the rest of the caller's line
                                         * passed over, as 5.04 does) */
    if (zt_pr.msg) {
        keep = 1;
    } else if (zt_pr.drive && (c == 0xCFu || c == 0xF0u || c == 0xEFu || c == 0xF7u || c == 0xF8u || c == 0xD2u ||
                                c == 0xE6u || c == 0xD1u || c == 0xD0u || c == 0xD5u || c == 0xD6u)) {
        zt_pr.msg = "No disk";          /* (drive A alone has a disk) */
        keep = 1;
    } else if (c == 0xCFu) {
        zt_cat();
        zt_pr.boot = 1;                 /* (after CAT, RETURN is 48 BASIC's start: 5.04's) */
    } else if (c == 0xF0u) {
        zt_list();
    } else if (c == 0xEFu || c == 0xF7u) {
        if (zt_ld_parse(&p)) { zt_pr.msg = "*ERROR*"; keep = 1; }
        else ld = 1;
    } else if (c == 0xF8u) {            /* SAVE */
        if (zt_sv_parse(&sv)) { zt_pr.msg = "*ERROR*"; keep = 1; }
        else ld = 2;
    } else if (c == 0xD2u || c == 0xE6u || c == 0xD0u) {   /* ERASE, NEW, FORMAT */
        if (zt_en_parse(c)) { zt_pr.msg = "*ERROR*"; keep = 1; }
        else ld = 3;
    } else if (c == 0xD1u) {            /* MOVE */
        ld = 4;
    } else if (c == 0xD5u || c == 0xD6u) {   /* MERGE, VERIFY */
        if (zt_ld_parse(&p)) { zt_pr.msg = "*ERROR*"; keep = 1; }
        else ld = c == 0xD5u ? 5u : 6u;
    }                                   /* (anything else passed over, as 5.04 does) */
    zb_reclaim(at, n);
    zo_po2(SV_CH_ADD, ch);
    if ((ld == 2u && zt_save_go(&sv) == 1) || (ld == 3u && zt_more() == 1) || (ld == 4u && zt_move_go() == 1)) {   /* (waiting for room: zt_wait shows the
                                         * prompt again) */
        zw.cont = ZW_PROMPT;
        if (!keep)
            ze_clear();
        return ZTR_TRDW;
    }
    if (ld == 5u || ld == 6u)
        zt_mv_do(&p, ld == 5u);
    if (ld == 1u) {
        r = zt_ld_do(z, &p, &found);
        if (r) {                        /* (a program or code started: TR-DOS left) */
            zt_pr.on = zt_pr.boot = 0;
            ze_clear();
            return r;
        }
    }
    if (!keep)
        ze_clear();
    ze_show();
    return pc + 1u;
}
static uint32_t zt_key(z80_t *z, uint32_t pc)   /* the prompt's interrupt: a key into the line; ENTER the command */
{
    if ((zo_pk(SV_FLAGS) & 0x20u) && zo_pk(SV_LAST_K) == 13u) {
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        return zt_line(z, pc);
    }
    ze_key(z);
    return pc + 1u;
}
static uint32_t zt_cmd_back(z80_t *z, uint32_t found, uint32_t bc)   /* a 15619 command's end: back to the caller, the
                                         * line ended */
{
    zo_po2(TV_ERR, found ? 0xFF00u : zo_pk(TV_ERR + 1u) == 0xFFu ? 1u : 0u);   /* (measured: 00 FF after a file found;
                                         * after none, 01 00 when the one before had found one, else 00 00) */
    zb.eol = 1;
    z->bc.w = (uint16_t)bc;
    return zt_out(z, zo_pop(z));
}
static uint32_t zt_cmd_at(z80_t *z, uint32_t a)   /* the command at a (tokens) */
{
    uint32_t c, bc = 0, found = 0, pc;
    zt_ld_t p;
    zo_po2(TV_CMDAT, a);
    zo_po2(SV_CH_ADD, a);
    c = zo_pk(a);
    if (c == 0xF7u || c == 0xEFu) {     /* RUN, LOAD */
        if (!zt_ld_parse(&p) && (pc = zt_ld_do(z, &p, &found)) != 0)
            return pc;                  /* (a program run, or the code) */
    } else if (c == 0xFEu) {            /* RETURN */
        bc = 0x10u;
    } else if (c == 0xF8u) {            /* SAVE (a name there: refused, silent) */
        zt_sv_t s;
        if (!zt_sv_parse(&s) && zt_save_go(&s) == 1) {
            zw.cont = ZW_CMD;
            return ZTR_TRDW;            /* (waiting for room: zt_wait ends the command) */
        }
    } else if (c == 0xD2u || c == 0xE6u || c == 0xD0u) {   /* ERASE, NEW, FORMAT */
        if (!zt_en_parse(c) && zt_more() == 1) {
            zw.cont = ZW_CMD;
            return ZTR_TRDW;
        }
    } else if (c == 0xD1u) {            /* MOVE */
        if (zt_move_go() == 1) {
            zw.cont = ZW_CMD;
            return ZTR_TRDW;
        }
    } else if (c == 0xD3u || c == 0xD4u) {   /* OPEN #n,"name",W; CLOSE #n */
        if (zt_stream(c) == 1) {
            zw.cont = ZW_CMD;
            return ZTR_TRDW;
        }
    } else if (c == 0xD5u || c == 0xD6u) {   /* MERGE, VERIFY (5D0F-5D10 left 00 00, as 5.04) */
        zo_po2(TV_ERR, !zt_ld_parse(&p) && zt_mv_do(&p, c == 0xD5u) == 1 ? 0x0Du : 0u);   /* (a VERIFY that differs: 0D,
                                         * measured) */
        zb.eol = 1;
        z->bc.w = 0;
        return zt_out(z, zo_pop(z));
    } else if (c == 0xCFu) {            /* CAT: the catalogue, then TR-DOS's prompt (RETURN: 48 BASIC's start, as after CAT
                                         * at the prompt) */
        zt_cat();
        zb.eol = 1;
        zt_pr.boot = 1;
        return zt_prompt(z);
    }
    return zt_cmd_back(z, found, bc);
}
static uint32_t zt_cmd(z80_t *z)        /* 0x3D03 (RANDOMIZE USR 15619: REM : command): the command, then back, the
                                         * line ended (as on TR-DOS 5.04: its last statement the RANDOMIZE; an error
                                         * silent, the program going on; BC 0, after RETURN 0x10); CAT: the catalogue,
                                         * then the prompt (as 5.04); a command spelled in letters after the REM (load"x"
                                         * code30000) read as typed at the prompt (5.04 takes it) */
{
    uint32_t a, c, n = 0, at = 0, r, i;
    uint8_t txt[256], tok[320];
    if (zt_vars())
        return zt_out(z, zo_pop(z));
    a = zo_pk2(SV_CH_ADD);              /* (after the variables: they move the program) */
    while ((c = zo_pk(a)) != 0x0Du && c != 0xEAu)   /* (on to the REM) */
        a++;
    if (c == 0xEAu)
        a++;
    while (zo_pk(a) == ' ' || zo_pk(a) == ':')
        a++;
    if (zb_isalpha(zo_pk(a))) {         /* (letters: the command tokenized into the work space, then read there) */
        uint32_t m = 0;
        while (m < sizeof txt && (c = zo_pk(a + m)) != 0x0Du) { txt[m] = (uint8_t)c; m++; }
        n = zb_tokenize(txt, m, tok, sizeof tok);
        at = zo_pk2(SV_STKBOT);
        if (n && !zb_make_room(at, n)) {
            for (i = 0; i < n; i++) zo_po(at + i, tok[i]);
            r = zt_cmd_at(z, at);
            if (zo_pk2(SV_STKBOT) == at + n && zo_pk(at) == tok[0])   /* (the work space as it was: its room back) */
                zb_reclaim(at, n);
            return r;
        }
        zb.err = 0;
    }
    return zt_cmd_at(z, a);
}
static uint32_t zt_fn_back(z80_t *z, uint32_t de)   /* a function's end: back to the caller (BC the word at 5D0F, A FF,
                                         * F 98, HL ERR_SP: measured, every function) */
{
    z->de.w = (uint16_t)de;
    z->hl.w = (uint16_t)zo_pk2(SV_ERR_SP);
    z->bc.w = (uint16_t)zo_pk2(TV_ERR);
    z->af.b.h = 0xFF;
    z->af.b.l = 0x98;
    return zt_out(z, zo_pop(z));
}
static uint32_t zt_fn(z80_t *z)         /* 0x3D13: function C (measured on TR-DOS 5.04: BC the error word on return,
                                         * A FF) */
{
    uint32_t c = z->bc.b.l, hl = z->hl.w, de = z->de.w, i, k;
    uint8_t e[16];
    zt_vars();
    zo_po2(0x5D02u, hl);                /* (every function first keeps HL at 5D02 and DE at 5D04: measured on 5.04, the */
    zo_po2(0x5D04u, de);                /* functions after them leaving their own there) */
    switch (c) {
    case 0x02:                          /* logical track A: the track register A / 2 (no SEEK: measured on 5.04, which
                                         * then waits ~328,000 T-states when it changed); DE, 5D02, 5D04 5CFA */
        zxw.trk = (uint8_t)(z->af.b.h >> 1);
        zo_po2(0x5D02u, TV_RATES);
        zo_po2(0x5D04u, TV_RATES);
        de = TV_RATES;
        break;
    case 0x18:                          /* the variables for track 0's sector 9 (the disk's information) in the buffer
                                         * (measured on 5.04 after function 1, whatever A, DE, HL: no port touched): the
                                         * next sector and track 9 / 0, 5CFF 8, 5D00 and 5D02 the buffer 5D25, 5D04 the
                                         * drives' kinds 5CC8, 5D16 as function 12h leaves it; DE 5CC8. Another drive in
                                         * 5D16: nothing (5.04's other paths not followed) */
        if (zo_pk(TV_SYSREG) & 3u)
            break;
        zo_po(TV_SYSREG, (zo_pk(TV_SYSREG) & 0xC0u) | 0x3Cu);
        zo_po(TV_NEXT, 9u);
        zo_po(TV_NEXT + 1u, 0u);
        zo_po(0x5CFFu, 8u);
        zo_po2(0x5D00u, TV_TBUF);
        zo_po2(0x5D02u, TV_TBUF);
        zo_po2(0x5D04u, TV_MODES);
        de = TV_MODES;
        break;
    case 0x19: case 0x1A:               /* nothing but DE 3D16 back (measured on 5.04) */
        de = 0x3D16u;
        break;
    case 0x03:                          /* the sector A */
        zo_po(0x5CFFu, z->af.b.h);
        break;
    case 0x04:                          /* the buffer HL */
        zo_po2(0x5D00u, hl);
        break;
    case 0x16:                          /* side 0: port FF and its copy 3C */
        zo_po(0x5D16u, 0x3Cu);
        zxw.sys = 0x3Cu;
        break;
    case 0x17:                          /* side 1: port FF its copy with bit 4 clear (the copy kept) */
        zxw.sys = (uint8_t)(zo_pk(0x5D16u) & 0xEFu);
        break;
    case 0x01:                          /* the drive A: 5D16 3C with it (measured on 5.04); drive A: a READ ADDRESS's
                                         * track, the head's, into the track register */
        zo_po(TV_TEMPD, z->af.b.h & 3u);
        zo_po(TV_SYSREG, 0x3Cu | (z->af.b.h & 3u));
        if (!(z->af.b.h & 3u))
            zxw.trk = zxw.cyl[0];
        break;
    case 0x05: case 0x06: {             /* B sectors from track D, sector E, to (from) memory at HL; then, as 5.04 leaves
                                         * them: 5D00 the last sector's place in memory, 5D02 and 5D04 5CFA, 5CFF its
                                         * sector, a write's 5CCE FF */
        uint32_t t = z->de.b.h, s = z->de.b.l & 15u, n = z->bc.b.h, ls = 0, lb = hl;
        for (i = 0; i < n; i++) {
            ls = s;
            lb = (hl + i * 256u) & 0xFFFFu;
            if (c == 0x05u) {
                const uint8_t *p = zt_rd(t, s);
                if (!p) { zo_po2(TV_ERR, TE_DISK); break; }
                for (k = 0; k < 256u; k++) zo_po(hl + i * 256u + k, p[k]);
            } else {
                uint8_t w[256];
                for (k = 0; k < 256u; k++) w[k] = zo_pk(hl + i * 256u + k);
                if (zxw_store(t >> 1, t & 1u, s + 1u, w)) { zo_po2(TV_ERR, TE_DISK); break; }
            }
            zt_head(t, s, c == 0x05u ? 0x80u : 0xA0u);
            if (++s == 16u) { s = 0; t++; }
        }
        zo_po(TV_NEXT, s);
        zo_po(TV_NEXT + 1u, t);
        if (n) {
            zo_po2(0x5D00u, lb);
            zo_po2(0x5D02u, 0x5CFAu);
            zo_po2(0x5D04u, 0x5CFAu);
            zo_po(0x5CFFu, ls);
            if (c == 0x06u)
                zo_po(0x5CCEu, 0xFFu);
        }
        de = 0x0100u;
        break;
    }
    case 0x08:                          /* the catalogue's entry A into the descriptor */
        if (zt_entry(z->af.b.h, e)) { zo_po2(TV_ERR, TE_NODISK); break; }
        zt_desc(e);
        de = TV_DESC + 16u;
        break;
    case 0x0A: {                        /* the descriptor's file found (its first TV_FINDN characters): C its number, FF */
        uint8_t nm[16];
        int f;
        zt_desc_get(nm);
        f = zt_find(nm, zo_pk(TV_FINDN) > 16u ? 16u : zo_pk(TV_FINDN));
        zo_po2(TV_ERR, f < 0 ? 0xFFu : (uint32_t)f);
        if (f >= 0) zo_po(TV_FILE, (uint32_t)f);
        de = f < 0 ? TV_DESC : TV_DESC + 9u;
        break;
    }
    case 0x0E: {                        /* the file found last (5D1E): its entry into the descriptor, then loaded: A 0 where
                                         * it was saved; 3 DE bytes at HL; FF all at HL; DE its end */
        uint32_t at, n;
        if (zt_entry(zo_pk(TV_FILE), e)) { zo_po2(TV_ERR, TE_NODISK); break; }
        zt_desc(e);
        at = z->af.b.h == 0u ? (e[9] | (uint32_t)e[10] << 8) : hl;
        n = z->af.b.h == 3u ? de : (e[11] | (uint32_t)e[12] << 8);
        if (zt_load(e, at, n)) { zo_po2(TV_ERR, TE_DISK); break; }
        de = (at + n) & 0xFFFFu;
        break;
    }
    case 0x0B: {                        /* the descriptor's name and kind saved: HL its start, DE its length (DE 0100 back;
                                         * measured on 5.03) */
        zt_sv_t s;
        zt_desc_get(e);
        memcpy(s.nm, e, 9);
        s.a = s.f9 = hl;
        s.n = s.f11 = de;
        s.line = 0;
        s.basic = 0;
        if (zt_save_go(&s) == 1) {
            zw.cont = ZW_FN;
            return ZTR_TRDW;            /* (waiting for room: zt_wait ends the call) */
        }
        de = 0x0100u;
        break;
    }
    case 0x12:                          /* drive A's variables set for a disk's work (measured on 5.04, whatever the
                                         * registers, no port touched: the system register's copy 5D16 bits 2-5 set, its
                                         * drive A; the next sector and track 1 / 0; 5D02 5D25; 5D04 the descriptor; 5D07
                                         * 01; 5D08 the descriptor's first byte; 5DC1 / 5DC2 / 5DC5 0; DE the descriptor.
                                         * Another drive in 5D16: 5.04's Disc error, a drive ZX/FM has not: nothing) */
        if (zo_pk(0x5D16u) & 3u)
            break;
        zo_po(0x5D16u, (zo_pk(0x5D16u) & 0xC0u) | 0x3Cu);
        zo_po(0x5CF4u, 1u);
        zo_po(0x5CF5u, 0u);
        zo_po2(0x5D02u, 0x5D25u);
        zo_po2(0x5D04u, TV_DESC);
        zo_po(0x5D07u, 1u);
        zo_po(0x5D08u, zo_pk(TV_DESC));
        zo_po(0x5DC1u, 0u);
        zo_po(0x5DC2u, 0u);
        zo_po(0x5DC5u, 0u);
        de = TV_DESC;
        break;
    case 0x13:                          /* 16 bytes from HL into the descriptor */
        for (k = 0; k < 16u; k++) e[k] = zo_pk(hl + k);
        zt_desc(e);
        de = TV_DESC + 16u;
        break;
    case 0x07:                          /* CAT: the catalogue printed as the command's (5.04 then reads the keyboard in
                                         * the harness: not followed; here back at once) */
        zt_cat();
        break;
    case 0x14:                          /* the descriptor's 16 bytes to HL (DE after them) */
        for (k = 0; k < 16u; k++) zo_po(hl + k, zo_pk(TV_DESC + k));
        de = (hl + 16u) & 0xFFFFu;
        break;
    default:
        break;
    }
    return zt_fn_back(z, de);
}
static uint32_t zt_enter(z80_t *z)      /* 0x3D00 (RANDOMIZE USR 15616): the variables, then the prompt */
{
    if (zt_vars())
        return zt_out(z, zo_pop(z));
    zt_pr.boot = 0;
    return zt_prompt(z);
}
static uint32_t zt_wait(z80_t *z)       /* TRDW: a save waiting for room (the time going on, the app keeping the sectors
                                         * waiting), then what follows it */
{
    int r;
    if (zxf_nram >= ZXF_CHG - 3u) {
        (void)zo_spend(z, 3500);
        return ZTR_TRDW;
    }
    if ((r = zt_more()) == 1)
        return ZTR_TRDW;
    switch (zw.cont) {
    case ZW_CMD: return zt_cmd_back(z, 0, 0);
    case ZW_FN: return zt_fn_back(z, 0x0100u);
    default:
        ze_show();
        return ZTR_PR_LP;
    }
}
static uint32_t zt_trap(z80_t *z, uint32_t n, uint32_t pc)
{
    switch (n) {
    case ZT_TRD_W: return zt_wait(z);
    case ZT_TRD_BOOT: return zt_boot(z);
    case ZT_TRD_ENTER: return zt_enter(z);
    case ZT_TRD_CMD: return zt_cmd(z);
    case ZT_TRD_KEY: return zt_key(z, pc);
    default: return zt_fn(z);
    }
}
