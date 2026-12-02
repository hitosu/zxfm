/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxos.h: ZX/FM's own Spectrum system, the C half of the ZX/FM ROMs (specs/rom.md): written from scratch from the
 * Spectrum's published interface (its entry points and their contracts, the system variables, the screen, channels and
 * streams, the tokens, the number format) and from the original ROMs' behaviour measured as black boxes; none of their
 * code. The ROM image (fw/rom/zxfm48.asm, tools/zxasm.py) holds the Z80 half: the restarts, the interrupt, and at each
 * entry point a hand-over, ED 0F n, that the core's Z80_HOOK_ED passes here as routine n.
 *   zxos_trap(z, pc)    routine n (the byte at pc) run on the machine; the new pc (most return: the address popped)
 * Needs zx48.h (zx, the pages, ZXK_*), zxtape.h (zx_tape), zxfm_rom_font (the character set: ZX/FM's font with the Spectrum's ↑ and £). */

/* the system variables (their documented addresses) */
#define SV_KSTATE 23552u
#define SV_LAST_K 23560u
#define SV_REPDEL 23561u
#define SV_REPPER 23562u
#define SV_DEFADD 23563u
#define SV_K_DATA 23565u
#define SV_TVDATA 23566u
#define SV_STRMS 23568u
#define SV_CHARS 23606u
#define SV_RASP 23608u
#define SV_PIP 23609u
#define SV_ERR_NR 23610u
#define SV_FLAGS 23611u
#define SV_TV_FLAG 23612u
#define SV_ERR_SP 23613u
#define SV_LIST_SP 23615u
#define SV_MODE 23617u
#define SV_NEWPPC 23618u
#define SV_NSPPC 23620u
#define SV_PPC 23621u
#define SV_SUBPPC 23623u
#define SV_BORDCR 23624u
#define SV_E_PPC 23625u
#define SV_VARS 23627u
#define SV_DEST 23629u
#define SV_CHANS 23631u
#define SV_CURCHL 23633u
#define SV_PROG 23635u
#define SV_NXTLIN 23637u
#define SV_DATADD 23639u
#define SV_E_LINE 23641u
#define SV_K_CUR 23643u
#define SV_CH_ADD 23645u
#define SV_X_PTR 23647u
#define SV_WORKSP 23649u
#define SV_STKBOT 23651u
#define SV_STKEND 23653u
#define SV_BREG 23655u
#define SV_MEM 23656u
#define SV_FLAGS2 23658u
#define SV_DF_SZ 23659u
#define SV_S_TOP 23660u
#define SV_OLDPPC 23662u
#define SV_OSPPC 23664u
#define SV_FLAGX 23665u
#define SV_STRLEN 23666u
#define SV_T_ADDR 23668u
#define SV_SEED 23670u
#define SV_FRAMES 23672u
#define SV_UDG 23675u
#define SV_COORDS 23677u
#define SV_P_POSN 23679u
#define SV_PR_CC 23680u
#define SV_ECHO_E 23682u
#define SV_DF_CC 23684u
#define SV_DF_CCL 23686u
#define SV_S_POSN 23688u
#define SV_SPOSNL 23690u
#define SV_SCR_CT 23692u
#define SV_ATTR_P 23693u
#define SV_MASK_P 23694u
#define SV_ATTR_T 23695u
#define SV_MASK_T 23696u
#define SV_P_FLAG 23697u
#define SV_MEMBOT 23698u
#define SV_NMIADD 23728u
#define SV_RAMTOP 23730u
#define SV_P_RAMT 23732u
#define SV_CHINFO 23734u                /* the channels' information, CHANS at the start */

/* the entry points ZX/FM's ROM keeps at their documented addresses (the channels hold some of them) */
#define ZA_PRINT_OUT 0x09F4u
#define ZA_KEY_INPUT 0x10A8u
#define ZA_REPORT_J 0x15C4u
#define ZA_STACK_BC 0x2D2Bu             /* (USR's return: a machine code routine RETs here, its result in BC) */

/* the hand-overs: ED 0F n in the ROM (fw/rom/zxfm48.asm names them the same) */
enum { ZT_INIT = 1, ZT_ERROR, ZT_PRINT_A, ZT_GET_CHAR, ZT_NEXT_CHAR, ZT_FP_CALC, ZT_BC_SPACES, ZT_KEYBOARD,
       ZT_KEY_SCAN, ZT_PRINT_OUT, ZT_KEY_INPUT, ZT_REPORT_J, ZT_CLS, ZT_CL_ALL, ZT_CHAN_OPEN, ZT_EDITOR, ZT_STMT,
       ZT_STACK_BC, ZT_LD_BYTES, ZT_SA_BYTES, ZT_PIXEL_ADD, ZT_PLOT_SUB, ZT_WAIT_KEY, ZT_BEEP, ZT_STACK_A,
       ZT_FP_TO_BC, ZT_REPORT, ZT_BEEP_RUN, ZT_LD_RET, ZT_BURN, ZT_OUT_RET, ZT_TESTER, ZT_DOS, ZT_DOSW,
       ZT_TRD_BOOT, ZT_TRD_ENTER, ZT_TRD_CMD, ZT_TRD_FN, ZT_TRD_KEY, ZT_TRD_W,   /* (ZX/FM's own TR-DOS's, in the Beta
                                         * 128's ROM: zxtrd.h) */
       ZT_ENTRY,                        /* (an entry point of the original's that programs call, by its address: zo_entry) */
       ZT_BURN_RET,                     /* (an entry's time past the frame's end spent, then its RET: zo_then) */
       ZT_LD_RUN,                       /* (LD-BYTES as the original's: a turn, zxload.h) */
       ZT_EDCALL,                       /* (the editor CALLed at 0x0F2C: ze_call) */
       ZT_LDJP,                         /* (LOAD's search for its header, jumped to at 0x075A) */
       ZT_TRDOUT,                       /* (a TR-DOS stream's channel output: zt_st_put) */
       ZT_N, ZT_UNKNOWN = 0xED };

static void zo_chan_swap(z80_t *z)      /* EXX's swap */
{
    uint16_t w;
    w = z->bc.w; z->bc.w = z->bc2.w; z->bc2.w = w;
    w = z->de.w; z->de.w = z->de2.w; z->de2.w = w;
    w = z->hl.w; z->hl.w = z->hl2.w; z->hl2.w = w;
}

static struct {
    uint8_t pending;                    /* NEW: the next start keeps RAMTOP, UDG and P_RAMT */
    uint8_t key, ksym, kcaps;           /* the last new key: its number (KEY-SCAN's), the shifts with it */
    uint16_t unknown;                   /* the last address of the ROM entered where ZX/FM's has no routine (0 none) */
    uint32_t unknown_n;                 /* how many times */
} zxos;

/* the 128's menus (below, before the editor's keys): which is up, its items, the one picked */
enum { ZM_OFF, ZM_MAIN, ZM_OPT, ZM_TEST };
enum { ZMI_LOADER, ZMI_BASIC, ZMI_CALC, ZMI_48, ZMI_TESTER, ZMI_RENUM, ZMI_SCREEN, ZMI_EXIT };
#define ZM_ROWS 6u                      /* (Options' window: its title, 4 items at most, its last row) */
static struct {
    uint8_t on, sel, n, calc, mark;     /* the menu up (ZM_*), its item picked, how many; the Calculator's editor; the
                                         * Tape Tester's marker column */
    uint8_t held;                       /* a start or a menu just up: keys wait till no key is down (the one that
                                         * brought it, ENTER after NEW say, is no choice) */
    uint8_t loader;                     /* the program running came from Tape Loader: the key after its report is the
                                         * menu again (no start line), as the original's */
    uint8_t item[6];
    uint8_t cap, nres, res[40];         /* the Calculator: PRINT's value caught, to be the next line */
    uint8_t save[ZM_ROWS * 14u * 9u];   /* the screen under Options' window */
} zm;

/* the machine's memory as the Z80 sees it now */
static uint8_t zo_pk(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void zo_po(uint32_t a, uint32_t v) { a &= 0xFFFFu; zx.wr[a >> 14][a & 0x3FFFu] = (uint8_t)v; }
static uint32_t zo_pk2(uint32_t a) { return zo_pk(a) | (uint32_t)zo_pk(a + 1u) << 8; }
static void zo_po2(uint32_t a, uint32_t v) { zo_po(a, v & 0xFFu); zo_po(a + 1u, (v >> 8) & 0xFFu); }
static uint32_t zo_pop(z80_t *z) { uint32_t v = zo_pk2(z->sp.w); z->sp.w = (uint16_t)(z->sp.w + 2u); return v; }
static void zo_push(z80_t *z, uint32_t v) { z->sp.w = (uint16_t)(z->sp.w - 2u); zo_po2(z->sp.w, v); }

/* ---------------------------------------------------------------------------------------------------- screen --- */
/* the screen's cell (y 0-23, x 0-31): its 8 pixel rows' addresses, its attribute's */
static uint32_t zo_cell(uint32_t y, uint32_t x, uint32_t r)
{
    return 0x4000u | ((y & 0x18u) << 8) | (r << 8) | ((y & 7u) << 5) | x;
}
static uint32_t zo_attr(uint32_t y, uint32_t x) { return 0x5800u + y * 32u + x; }

static void zo_cls_lines(uint32_t from, uint32_t n, uint32_t attr)   /* lines from..from+n-1 cleared, their attributes attr */
{
    uint32_t y, x, r;
    for (y = from; y < from + n && y < 24u; y++)
        for (x = 0; x < 32u; x++) {
            for (r = 0; r < 8u; r++)
                zo_po(zo_cell(y, x, r), 0);
            zo_po(zo_attr(y, x), attr);
        }
}
static void zo_scroll(uint32_t top, uint32_t bottom, uint32_t attr)   /* lines top..bottom up by one, the last cleared */
{
    uint32_t y, x, r;
    for (y = top; y < bottom; y++)
        for (x = 0; x < 32u; x++) {
            for (r = 0; r < 8u; r++)
                zo_po(zo_cell(y, x, r), zo_pk(zo_cell(y + 1u, x, r)));
            zo_po(zo_attr(y, x), zo_pk(zo_attr(y + 1u, x)));
        }
    zo_cls_lines(bottom, 1, attr);
}

/* where the print position is: the upper screen's (S_POSN: 33 - column, 24 - line) or the lower's (S_POSNL); TV_FLAG
 * bit 0 says which the current channel prints to */
static int zo_lower(void) { return zo_pk(SV_TV_FLAG) & 1u; }

static uint8_t zo_last_attr;            /* (the attribute the last character printed wrote: RST 10's A) */
static void zo_glyph(uint32_t y, uint32_t x, const uint8_t *g)   /* 8 rows at the cell, OVER and INVERSE as P_FLAG */
{
    uint32_t r, pf = zo_pk(SV_P_FLAG), over = pf & 1u, inv = pf & 4u, a = zo_pk(SV_ATTR_T), m = zo_pk(SV_MASK_T),
             at = zo_attr(y, x);
    for (r = 0; r < 8u; r++) {
        uint32_t v = g[r], ad = zo_cell(y, x, r);
        if (inv)
            v ^= 0xFFu;
        if (over)
            v ^= zo_pk(ad);
        zo_po(ad, v);
    }
    a = (zo_pk(at) & m) | (a & ~m);
    if (pf & 0x40u) { a &= 0xC7u; if (!(a & 4u)) a |= 0x38u; }   /* (PAPER 9: white on a dark ink, black on a light) */
    if (pf & 0x10u) { a &= 0xF8u; if (!(a & 0x20u)) a |= 7u; }   /* (INK 9: the same against the paper) */
    zo_po(at, a);
    zo_last_attr = (uint8_t)a;
}

/* the keywords, the tokens 0xA5-0xFF (the Spectrum's character set) */
static const char *const ZO_TOKEN[91] = {
    "RND", "INKEY$", "PI", "FN", "POINT", "SCREEN$", "ATTR", "AT", "TAB", "VAL$", "CODE", "VAL", "LEN", "SIN", "COS",
    "TAN", "ASN", "ACS", "ATN", "LN", "EXP", "INT", "SQR", "SGN", "ABS", "PEEK", "IN", "USR", "STR$", "CHR$", "NOT",
    "BIN", "OR", "AND", "<=", ">=", "<>", "LINE", "THEN", "TO", "STEP", "DEF FN", "CAT", "FORMAT", "MOVE", "ERASE",
    "OPEN #", "CLOSE #", "MERGE", "VERIFY", "BEEP", "CIRCLE", "INK", "PAPER", "FLASH", "BRIGHT", "INVERSE", "OVER",
    "OUT", "LPRINT", "LLIST", "STOP", "READ", "DATA", "RESTORE", "NEW", "BORDER", "CONTINUE", "DIM", "REM", "FOR",
    "GO TO", "GO SUB", "INPUT", "LOAD", "LIST", "LET", "PAUSE", "NEXT", "POKE", "PRINT", "PLOT", "RUN", "SAVE",
    "RANDOMIZE", "IF", "CLS", "DRAW", "CLEAR", "RETURN", "COPY"};
/* the reports, their codes 0-9 then A-R (ERR_NR + 1) */
static const char *const ZO_REPORT[28] = {
    "OK", "NEXT without FOR", "Variable not found", "Subscript wrong", "Out of memory", "Out of screen",
    "Number too big", "RETURN without GO SUB", "End of file", "STOP statement", "Invalid argument",
    "Integer out of range", "Nonsense in BASIC", "BREAK - CONT repeats", "Out of DATA", "Invalid file name",
    "No room for line", "STOP in INPUT", "FOR without NEXT", "Invalid I/O device", "Invalid colour",
    "BREAK into program", "RAMTOP no good", "Statement lost", "Invalid stream", "FN without DEF", "Parameter error",
    "Tape loading error"};
/* 128 BASIC's own reports, a-o (codes 36-50), those ZX/FM gives worded as the original's (measured) */
static const char *const ZO_REPORT128[15] = {
    "?", "Wrong file type", "?", "Too many brackets", "File already exists", "?", "?", "File does not exist", "?", "?",
    "Invalid note name", "?", "?", "Out of range", "?"};

/* a control code waiting for its numbers, as the original keeps it (measured): the current channel's output address set
 * to PO_TV_1 (AT, TAB: their first number to come) or PO_TV_2 (the last), TVDATA the code and the first number; the
 * last number back to PRINT-OUT */
#define ZA_PO_TV_1 0x0A6Du
#define ZA_PO_TV_2 0x0A87u
static uint32_t zo_less;                /* T-states the next entry's time is short by (an entry that goes on into others
                                         * whose own times, entered directly, are longer than on its path; a report drops
                                         * it) */
static uint8_t zo_rnd_via;              /* 0x1E52 reached from 0x1E4F: its path for 0, 5 T-states shorter (a report drops
                                         * it) */
static uint8_t zo_burn_ei;              /* (BURN_RET's: the time spent with the interrupts off, enabled at its end, as the
                                         * original's printer routine; a report drops it) */
static uint32_t zo_spend(z80_t *z, uint32_t c)   /* c T-states of the ROM's own time spent, not past the frame's end
                                         * (the interrupt at the next one's start is not jumped over): those left */
{
    int32_t room = (int32_t)zx.frame_t - z->t;
    if (room <= 0) return c;
    if ((int32_t)c > room) { z->t += room; return c - (uint32_t)room; }
    z->t += (int32_t)c;
    return 0;
}
static struct {                         /* a statement's output stopped and the statement run again after: scroll? (the
                                         * upper screen full while a statement prints, as the original's), the printer's
                                         * rows waiting (zo_lp: too many for its queue), a printer not there */
    uint8_t live;                       /* a statement running: its scrolls count (SCR_CT) and may ask */
    uint8_t ask;                        /* why its output stopped (ZQ_*): nothing more printed; it runs again after */
    uint8_t ok;                         /* answered: the scroll waiting goes on, not counted */
    uint8_t again;                      /* the statement run again (its characters passed over) */
    uint32_t n, skip;                   /* the characters this statement printed (whole); those passed over now */
    uint32_t pn, sub, subskip;          /* the pieces (characters drawn, lines ended) of the character under way so far;
                                         * at a stop, those of the character cut short; passed over now */
    uint32_t cost;                      /* the scrolls' time, the original's (its Z80 moving the screen: about 7,300
                                         * T-states a line, measured), charged with the statement's */
} zo_sq;
enum { ZQ_SCROLL = 1, ZQ_PRINTER, ZQ_RS232 };
static void zo_sq_halt(uint32_t why)    /* the output stops before a piece of the character under way */
{
    if (zo_sq.ask)
        return;
    zo_sq.ask = (uint8_t)why;
    if (zo_sq.live && zo_sq.n) {
        zo_sq.n--;
        zo_sq.sub = zo_sq.pn;
    }
}
static int zo_sq_pass(void)             /* a piece about to be output: 1 when it was output before the stop (passed) */
{
    if (!zo_sq.live || !zo_sq.subskip) return 0;
    zo_sq.subskip--;
    zo_sq.pn++;
    return 1;
}
static void zo_sq_piece(void) { if (zo_sq.live) zo_sq.pn++; }

/* --------------------------------------------------------------------------------------- the ZX Printer --- */
/* 48 BASIC's channel P on the ZX Printer (zxprint.h), as the original's (measured: its ROM driving ZX/FM's printer, the
 * paper compared): a character's 8 rows into PR_BUFF (0x5B00, a row of 32 bytes each), PR_CC 0x5B00 + the column,
 * P_POSN 33 - it; a full line printed when the next character comes, ENTER prints the line (empty or not), the line
 * under way printed at the report (P_POSN 33 after 0 OK and 9 STOP, kept after the others); a line a run of the printer
 * (ZXP_RUN_*: the last two rows slow), the interrupt off, BREAK seen at every row (D). The rows wait in zo_lp till the
 * statement's end; one printing more stops (zo_sq) and runs again after them. COPY: the screen's upper 22 lines, one
 * run. 128 BASIC's and +3 BASIC's channel P is their RS232 / Centronics printer, nothing there: the statement waits
 * till BREAK (L), as the original's. */
#define ZO_LP_N 64u                     /* rows waiting for the printer at most (8 lines) */
static struct {
    uint8_t row[ZO_LP_N][32];
    uint8_t end[ZO_LP_N];               /* 1: the last row of its run (the motor stops after it) */
    uint32_t n, at;                     /* rows waiting, the next printed */
    uint32_t copy;                      /* COPY: the screen's next row + 1 (0 none) */
    uint32_t run;                       /* rows of the run under way printed (0: the motor stopped) */
    uint32_t again, back;               /* after the rows: the statement run again; else the address to go on at (0 the
                                         * statement's end) */
} zo_lp;
static int zo_lp_ch(void) { return (zo_pk(SV_FLAGS) & 2u) != 0; }   /* the printer's channel current (FLAGS bit 1) */
static int zo_lp_128(void) { return zx.model == ZX_128K && !(zx.p7ffd & 0x20u) && !zx.bas48; }   /* 128 BASIC's (+3
                                         * BASIC's) */
static uint32_t zo_lp_col(void) { uint32_t c = zo_pk(SV_PR_CC); return c > 32u ? 32u : c; }
static int zo_lp_flush(int queue)       /* PR_BUFF's line onto the rows waiting (a run of 8), else (no statement printing:
                                         * a program's own code) onto the paper at once; the buffer cleared, PR_CC at its
                                         * start; 1: no room waiting */
{
    uint32_t r, c;
    if (queue && zo_lp.n + 8u > ZO_LP_N) return 1;
    for (r = 0; r < 8u; r++) {
        uint8_t row[32];
        for (c = 0; c < 32u; c++) {
            row[c] = (uint8_t)zo_pk(0x5B00u + r * 32u + c);
            zo_po(0x5B00u + r * 32u + c, 0);
        }
        if (queue) {
            memcpy(zo_lp.row[zo_lp.n], row, 32u);
            zo_lp.end[zo_lp.n++] = r == 7u;
        } else
            zxp_put((uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)zx.cpu.t, row);
    }
    zo_po2(SV_PR_CC, 0x5B00u);
    return 0;
}

static uint32_t zo_upper_lines(void)   /* the upper screen's lines: 24 less the lower's (one at least, whatever a POKE
                                         * left in DF_SZ) */
{
    uint32_t d = zo_pk(SV_DF_SZ);
    return d < 23u ? 24u - d : 1u;
}
/* the print position of the screen printed to, y the screen's line: the upper screen's S_POSN holds 24 - its line, the
 * lower's S_POSNL 24 - its line counted from the lower screen's top, as the original's (so 24 - DF_SZ is past its last
 * line: y 24, the lower screen scrolled only when the next character comes) */
static void zo_pos(uint32_t *y, uint32_t *x)
{
    uint32_t a = zo_lower() ? SV_SPOSNL : SV_S_POSN, v = zo_pk(a + 1u);
    if (zo_lp_ch()) {                   /* (the printer: its column, P_POSN's) */
        *y = 0;
        *x = 33u - zo_pk(SV_P_POSN);
        if (*x > 32u) *x = 0;
        return;
    }
    *x = 33u - zo_pk(a);
    if (*x > 32u) *x = 0;
    if (zo_lower()) {
        *y = v > 24u ? zo_upper_lines() : zo_upper_lines() + (24u - v);
        if (*y > 23u) {                 /* (past the last line by SPOSNL, as AT y in the lower screen leaves it: on line 23
                                         * while DF_CCL is in it, as the original prints there; else past the end) */
            uint32_t d = zo_pk2(SV_DF_CCL);
            *y = d >= 0x50E0u && d < 0x5100u ? 23u : 24u;
        }
        return;
    }
    *y = 24u - v;
    if (*y > 23u) *y = 0;
}
static void zo_setpos(uint32_t y, uint32_t x)
{
    uint32_t lo = zo_lower(), up = zo_upper_lines();
    if (zo_lp_ch()) {                   /* (the printer: P_POSN and PR_CC) */
        if (x > 32u) x = 32u;
        zo_po(SV_P_POSN, 33u - x);
        zo_po2(SV_PR_CC, 0x5B00u + x);
        return;
    }
    zo_po(lo ? SV_SPOSNL : SV_S_POSN, 33u - x);
    {
        uint32_t row = lo ? 24u - (y > up ? y - up : 0u) : 24u - y, v = zo_pk(SV_SPOSNL + 1u);
        if (lo && y == 23u && v <= 24u && up + (24u - v) > 23u)
            row = v;                    /* (a row AT set past the last line kept while printing on it, as the original) */
        zo_po((lo ? SV_SPOSNL : SV_S_POSN) + 1u, row);
    }
    zo_po2(lo ? SV_DF_CCL : SV_DF_CC, (0x4000u | ((y & 0x18u) << 8) | ((y & 7u) << 5)) + (x < 32u ? x : 32u));   /* (past
                                         * a line's end: the next line's first byte, as the original's) */
    if (lo)                             /* (the lower screen's position in ECHO_E too, as the original keeps it: measured,
                                         * entry_host's PR-STRING) */
        zo_po2(SV_ECHO_E, zo_pk2(SV_SPOSNL));
}
static void zo_lower_scroll(void)       /* the lower screen past its last line: a line more of it (DF_SZ), all up a line,
                                         * the last cleared in BORDCR */
{
    uint32_t d = zo_pk(SV_DF_SZ);
    if (d < 23u) {
        zo_po(SV_DF_SZ, d + 1u);
        if (zo_pk(SV_S_POSN + 1u) < d + 1u) {   /* (the upper screen's position in the line taken: past its new last) */
            uint32_t x = 33u - zo_pk(SV_S_POSN);
            zo_po(SV_S_POSN + 1u, d + 1u);
            zo_po2(SV_DF_CC, zo_cell(23u - d, x < 32u ? x : 31u, 0));
        } else {                        /* (DF_CC made again from S_POSN, as the original's: measured, entry_host's 1FF8) */
            uint32_t x = 33u - zo_pk(SV_S_POSN), y = 24u - zo_pk(SV_S_POSN + 1u);
            zo_po2(SV_DF_CC, (0x4000u | ((y & 0x18u) << 8) | ((y & 7u) << 5)) + (x < 32u ? x : 32u));
        }
    }
    zo_scroll(zo_upper_lines(), 23, zo_pk(SV_BORDCR));
}
static int zo_upper_scroll(void)        /* the upper screen up a line, its last cleared in ATTR_P, SCR_CT counted; 1:
                                         * not scrolled, scroll? to be asked first (SCR_CT 1 while a statement runs) */
{
    uint32_t ct = zo_pk(SV_SCR_CT);
    if (zo_sq.live && !zo_sq.ok && ct == 1u) {
        zo_sq_halt(ZQ_SCROLL);
        return 1;
    }
    if (zo_sq.ok)
        zo_sq.ok = 0;                   /* (the scroll the answer let go: not counted) */
    else
        zo_po(SV_SCR_CT, (ct - 1u) & 0xFFu);
    zo_scroll(0, zo_upper_lines() - 1u, zo_pk(SV_ATTR_P));
    zo_sq.cost += zo_upper_lines() * 5200u;   /* (x1.4 in zb_step: 7,300 a line) */
    return 0;
}
static void zo_newline(uint32_t *y, uint32_t *x)
{
    if (zo_lp_ch()) {                   /* (the printer: the line printed) */
        if (zo_lp_flush(zo_sq.live)) {
            zo_sq_halt(ZQ_PRINTER);
            return;
        }
        *x = 0;
        zo_po(SV_P_POSN, 33u);
        return;
    }
    *x = 0;
    if (zo_lower()) {                   /* (the lower screen: on to the next line, past its last one: scrolled at the next
                                         * character, or here when already past) */
        if (*y >= 24u)
            zo_lower_scroll();
        else
            (*y)++;
        return;
    }
    if (*y >= zo_upper_lines())         /* (already past its last line: scrolled now; scroll? to ask: not yet) */
        (void)zo_upper_scroll();
    else
        (*y)++;                         /* (past the last line: scrolled at the next character, as the original) */
}
static void zo_char_glyph(uint32_t c, uint8_t *g)   /* a character's 8 rows: block graphics, UDGs, CHARS' */
{
    uint32_t r, base;
    if (c >= 0x80u && c <= 0x8Fu) {     /* (block graphics: the four quarters by bits 0-3, built in MEMBOT as the original
                                         * builds them) */
        for (r = 0; r < 8u; r++) {
            uint32_t q = r < 4u ? c : c >> 2;
            g[r] = (uint8_t)(((q & 2u) ? 0xF0u : 0u) | ((q & 1u) ? 0x0Fu : 0u));
            zo_po(SV_MEMBOT + r, g[r]);
        }
        return;
    }
    if (c >= 0x90u && c <= 0xA4u)
        base = zo_pk2(SV_UDG) + (c - 0x90u) * 8u;
    else
        base = zo_pk2(SV_CHARS) + (c < 32u || c > 127u ? 0x3Fu : c) * 8u;
    for (r = 0; r < 8u; r++) {
        uint32_t a = (base + r) & 0xFFFFu;
#if ZX_PAGES >= 12
        if (a < 0x4000u && zx.beta_in)   /* (TR-DOS printing: the Beta's ROM paged in over 48 BASIC's, whose set it is) */
            g[r] = ((zx.p7ffd & 0x10u) ? zx_mem[ZX_ROM1] : zx_mem[0])[a];
        else
#endif
            g[r] = (uint8_t)zo_pk(a);
    }
}
static void zo_put(uint32_t c)          /* a printable character at the position, then on */
{
    uint8_t g[8];
    uint32_t y, x, r;
    if (zo_sq_pass())                   /* (output before the statement's stop: passed over) */
        return;
    if (zo_lp_ch()) {                   /* the printer: into PR_BUFF (a full line printed first), OVER and INVERSE */
        uint32_t col = zo_lp_col(), pf = zo_pk(SV_P_FLAG);
        if (col >= 32u) {
            if (zo_lp_flush(zo_sq.live)) {
                zo_sq_halt(ZQ_PRINTER);
                return;
            }
            col = 0;
        }
        zo_char_glyph(c, g);
        for (r = 0; r < 8u; r++) {
            uint32_t v = g[r], a = 0x5B00u + r * 32u + col;
            if (pf & 4u) v ^= 0xFFu;
            if (pf & 1u) v ^= zo_pk(a);
            zo_po(a, v);
        }
        zo_po2(SV_PR_CC, 0x5B00u + col + 1u);
        zo_po(SV_P_POSN, 32u - col);
        zo_po(SV_FLAGS, c == ' ' ? zo_pk(SV_FLAGS) | 1u : zo_pk(SV_FLAGS) & ~1u);
        zo_sq_piece();
        return;
    }
    if (zm.cap && !zo_lower() && c >= 32u && c < 128u && zm.nres < sizeof zm.res)
        zm.res[zm.nres++] = (uint8_t)c;  /* (the Calculator's value) */
    zo_pos(&y, &x);
    if (x >= 32u)
        zo_newline(&y, &x);
    if (zo_lower() ? y >= 24u : y >= zo_upper_lines()) {   /* (past the last line: scrolled now) */
        if (zo_lower()) zo_lower_scroll();
        else if (zo_upper_scroll()) return;   /* (scroll? first: nothing printed) */
        y = zo_lower() ? 23u : zo_upper_lines() - 1u;
    }
    zo_char_glyph(c, g);
    zo_glyph(y, x, g);
    x++;
    zo_setpos(y, x);
    zo_po(SV_FLAGS, c == ' ' ? zo_pk(SV_FLAGS) | 1u : zo_pk(SV_FLAGS) & ~1u);   /* (a space last: no space before a keyword) */
    zo_sq_piece();
}
static void zo_print_char(uint32_t c);
static void zo_print_str(const char *s) { while (*s) zo_print_char((uint8_t)*s++); }
static void zo_token(uint32_t c)        /* a keyword: the commands and OR AND THEN TO ... with a space before (none after a
                                         * space or at a line's start) and after; the functions a space after; RND INKEY$
                                         * PI and <= >= <> none */
{
    const char *s = ZO_TOKEN[c - 0xA5u];
    uint32_t y, x, cmp = c >= 0xC7u && c <= 0xC9u;
    zo_pos(&y, &x);
    if (c >= 0xC5u && !cmp && x > 0u && !(zo_pk(SV_FLAGS) & 1u))
        zo_put(' ');
    while (*s)
        zo_put((uint8_t)*s++);
    if (c >= 0xA8u && !cmp)
        zo_put(' ');
}
static void zo_ctl_colour(uint32_t ctl, uint32_t c)   /* INK PAPER FLASH BRIGHT INVERSE OVER c, as the original's
                                         * (measured): 8 keeps the cell's (MASK_T), 9 INK / PAPER contrasting (P_FLAG bits 4 / 6) */
{
    uint32_t a = zo_pk(SV_ATTR_T), m = zo_pk(SV_MASK_T), pf = zo_pk(SV_P_FLAG);
    switch (ctl) {
    case 16: case 17: {                 /* INK, PAPER */
        uint32_t sh = ctl == 16u ? 0u : 3u, bits = 7u << sh, p9 = ctl == 16u ? 0x10u : 0x40u;
        if (c < 8u) { a = (a & ~bits) | c << sh; m &= ~bits; pf &= ~p9; }
        else if (c == 8u) { m |= bits; pf &= ~p9; }
        else if (c == 9u) {             /* (the colour itself the other's contrast: 7 on a dark one, 0 on a light) */
            uint32_t other = ctl == 16u ? (a >> 3) & 7u : a & 7u;
            a = (a & ~bits) | ((other & 4u) ? 0u : 7u) << sh;
            m |= bits; pf |= p9;
        }
        break;
    }
    case 18: a = (a & 0x7Fu) | (c & 1u) << 7; m = c == 8u ? m | 0x80u : m & 0x7Fu; break;   /* FLASH */
    case 19: a = (a & 0xBFu) | (c & 1u) << 6; m = c == 8u ? m | 0x40u : m & 0xBFu; break;   /* BRIGHT */
    case 20: pf = (pf & ~4u) | (c & 1u) << 2; break;   /* INVERSE */
    case 21: pf = (pf & ~1u) | (c & 1u); break;        /* OVER */
    default: break;
    }
    zo_po(SV_ATTR_T, a);
    zo_po(SV_MASK_T, m);
    zo_po(SV_P_FLAG, pf);
}
static void zo_print_char(uint32_t c)   /* PRINT-OUT: a character to the current channel's screen */
{
    uint32_t y, x;
    c &= 0xFFu;
    if (zo_sq.ask)                      /* (the output stopped: nothing more from this statement) */
        return;
    if (zo_sq.live) {                   /* (a statement's characters counted; those printed before a stop passed over
                                         * when it runs again, and the pieces of the one cut short) */
        zo_sq.n++;
        if (zo_sq.skip) { zo_sq.skip--; return; }
        zo_sq.pn = 0;
    }
    if (zo_lp_ch()) {                   /* (the printer's channel: 128 BASIC's printer not there, the statement waits;
                                         * no ZX Printer: nothing) */
        if (zo_lp_128()) {
            if (zo_sq.live) zo_sq_halt(ZQ_RS232);
            return;
        }
        if (!zxp.on)
            return;
    }
    {
        uint32_t chp = zo_pk2(SV_CURCHL), out = zo_pk2(chp);
        if (out == ZA_PO_TV_1) {        /* (AT's or TAB's first number) */
            zo_po(SV_TVDATA + 1u, c);
            zo_po2(chp, ZA_PO_TV_2);
            return;
        }
        if (out == ZA_PO_TV_2) {        /* (a control code's last number: done) */
            uint32_t ctl = zo_pk(SV_TVDATA), p1 = zo_pk(SV_TVDATA + 1u);
            zo_po2(chp, ZA_PRINT_OUT);
            if (ctl == 22u || ctl == 23u) {
                zo_pos(&y, &x);
                if (ctl == 22u) {       /* AT y, x */
                    x = c;
                    if (zo_lower()) {   /* (the lower screen, measured: SPOSNL's row 24 - y, DF_CCL on line 24 - DF_SZ + y
                                         * or the last; y past 22: the original's report B, here nothing) */
                        if (p1 > 22u || x > 31u)
                            return;
                        y = zo_upper_lines() + p1;
                        zo_setpos(y > 23u ? 23u : y, x);
                        zo_po(SV_SPOSNL + 1u, 24u - p1);
                        return;
                    }
                    y = p1;
                    if (y > 23u || x > 31u)
                        return;
                    zo_setpos(y, x);
                } else {                /* TAB n: spaces to column n mod 32 (over a line's end when behind) */
                    uint32_t n = (p1 | c << 8) & 31u;
                    if (n == x) return;
                    do { zo_put(' '); zo_pos(&y, &x); } while ((x & 31u) != n && !zo_sq.ask);
                }
                return;
            }
            zo_ctl_colour(ctl, c);
            return;
        }
    }
    if (c >= 0xA5u) {
        zo_token(c);
        return;
    }
    if ((c == 0xA3u || c == 0xA4u) && zo_lp_128()) {   /* (128 BASIC: SPECTRUM, PLAY) */
        const char *s = c == 0xA3u ? "SPECTRUM" : "PLAY";
        uint32_t yy, xx;
        zo_pos(&yy, &xx);
        if (xx > 0u && !(zo_pk(SV_FLAGS) & 1u)) zo_put(' ');
        while (*s) zo_put((uint8_t)*s++);
        zo_put(' ');
        return;
    }
    if (c >= 32u) {
        zo_put(c);
        return;
    }
    zo_pos(&y, &x);
    switch (c) {
    case 6:                             /* the comma: spaces to column 16 or to the next line's start (measured: printed,
                                         * as the original's) */
        {
            uint32_t to = x < 16u ? 16u : 32u;
            do { zo_put(' '); zo_pos(&y, &x); } while (x != to && x != 0u && !zo_sq.ask);
        }
        break;
    case 9:                             /* (PO-RIGHT, as measured: nothing moves; FLAGS bit 0 set) */
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 1u);
        break;
    case 8:                             /* back a column (to the line before at its start) */
        if (x) x--; else if (y) { y--; x = 31; }
        zo_setpos(y, x);
        break;
    case 13:
        if (zo_sq_pass()) break;
        if (zo_lower() && !zo_lp_ch() && zo_pk(SV_SPOSNL + 1u) <= 24u &&
            zo_upper_lines() + (24u - zo_pk(SV_SPOSNL + 1u)) > 23u)
            y = 24u;                    /* (ENTER with SPOSNL's row past the last line: the scroll, as the original's,
                                         * though a character still prints on line 23 there) */
        zo_newline(&y, &x);
        if (zo_sq.ask) break;
        zo_setpos(y, x);
        zo_sq_piece();
        break;
    case 16: case 17: case 18: case 19: case 20: case 21:
        zo_po(SV_TVDATA, c);             /* (TVDATA: the code; the channel's output address waits for its number) */
        zo_po2(zo_pk2(SV_CURCHL), ZA_PO_TV_2);
        break;
    case 22: case 23:
        zo_po(SV_TVDATA, c);
        zo_po2(zo_pk2(SV_CURCHL), ZA_PO_TV_1);
        break;
    default:                            /* (the others: a question mark, as the original prints them) */
        zo_put('?');
        break;
    }
}
static void zo_print_num(uint32_t v)
{
    char b[12];
    uint32_t k = 0;
    do { b[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (k) zo_print_char((uint8_t)b[--k]);
}
/* the current channel: its letter (CURCHL points into the channels' information: two addresses, then the letter) */
static uint32_t zo_channel(void) { return zo_pk(zo_pk2(SV_CURCHL) + 4u); }
static void zo_chan_flags(uint32_t at);
static void zo_chan_open(uint32_t stream)   /* CHAN-OPEN: the stream's channel current (TV_FLAG's lower bit set for K) */
{
    uint32_t off = zo_pk2(SV_STRMS + (stream + 3u) * 2u);
    if (!off)
        return;
    zo_chan_flags(zo_pk2(SV_CHANS) + off - 1u);
}
static void zo_chan_flags(uint32_t at)  /* the channel at at current, its flags set */
{
    uint32_t ch;
    zo_po2(SV_CURCHL, at);
    ch = zo_channel();                  /* (each channel's flags as the original's, measured: K and S then TEMPS) */
    if (ch == 'K') {                    /* (the lower screen: BORDCR's colours, none kept from the screen; a PRINT's
                                         * colour items change them after) */
        zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) | 1u);
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x22u);
        zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) | 0x10u);
        zo_po(SV_ATTR_T, zo_pk(SV_BORDCR));
        zo_po(SV_MASK_T, 0);
        zo_po(SV_P_FLAG, zo_pk(SV_P_FLAG) & 0xAAu);
    } else if (ch == 'S') {
        uint32_t pf = zo_pk(SV_P_FLAG) & 0xAAu;
        zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) & ~1u);
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~2u);
        zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) & ~0x10u);
        zo_po(SV_ATTR_T, zo_pk(SV_ATTR_P));
        zo_po(SV_MASK_T, zo_pk(SV_MASK_P));
        zo_po(SV_P_FLAG, pf | (pf >> 1));
    } else if (ch == 'P') {
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 2u);   /* (FLAGS bit 1: the printer in use) */
        zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) & ~0x10u);
    } else
        zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) & ~0x10u);
}
static void zo_cls(void)                /* CLS: the whole screen cleared in ATTR_P (the lower lines in BORDCR), home */
{
    uint32_t lo = zo_upper_lines();
    zo_cls_lines(0, lo, zo_pk(SV_ATTR_P));
    zo_cls_lines(lo, 24u - lo, zo_pk(SV_BORDCR));
    zo_po(SV_S_POSN, 33); zo_po(SV_S_POSN + 1u, 24);
    zo_po2(SV_DF_CC, 0x4000u);
    zo_po(SV_SPOSNL, 33); zo_po(SV_SPOSNL + 1u, 24);   /* (the lower screen's first line) */
    zo_po2(SV_DF_CCL, zo_cell(lo, 0, 0));
    zo_po(SV_SCR_CT, 1);
    zo_po(SV_ATTR_T, zo_pk(SV_ATTR_P));
    zo_po(SV_MASK_T, zo_pk(SV_MASK_P));
}
static void zo_cls_lower_rows(uint32_t rows)   /* the lower screen cleared, its print position rows from the bottom */
{
    uint32_t lo = zo_upper_lines(), y = rows && rows < 24u - lo ? 24u - rows : lo;
    zo_cls_lines(lo, 24u - lo, zo_pk(SV_BORDCR));
    zo_po(SV_SPOSNL, 33); zo_po(SV_SPOSNL + 1u, (uint8_t)(24u - (y - lo)));
    zo_po2(SV_DF_CCL, zo_cell(y, 0, 0));
}
static void zo_cls_lower(void) { zo_cls_lower_rows(0); }   /* (the print position at its first line) */

/* ------------------------------------------------------------------------------------------------ the keyboard --- */
/* the matrix's 40 keys as KEY-SCAN numbers them (half-row r, bit b: r * 5 + b; CAPS SHIFT 0, SYMBOL SHIFT 36) and what
 * each gives in L mode, with CAPS SHIFT, with SYMBOL SHIFT (the documented key legends) */
static const char ZO_KEY_L[41] = "\0zxcvasdfgqwert1234509876poiuy\rlkjh \0mnb";   /* (0: the shifts) */
static const uint8_t ZO_KEY_SYM[40] = {
    0, ':', 0x60, '?', '/', 0xE2, 0xC3, 0xCD, 0xCC, 0xCB, 0xC7, 0xC9, 0xC8, '<', '>', '!', '@', '#', '$', '%',
    '_', ')', '(', '\'', '&', '"', ';', 0xAC, 0xC5, 0xC6, 13, '=', '+', '-', '^', ' ', 0, '.', ',', '*'};
static const uint8_t ZO_KEY_CAPSDIG[10] = {12, 7, 6, 4, 5, 8, 10, 11, 9, 15};   /* CAPS + 0-9: DELETE, EDIT, CAPS LOCK,
                                         * TRUE VIDEO, INV. VIDEO, the cursor's left, down, up, right, GRAPHICS */
static uint32_t zo_key_scan(uint32_t *caps, uint32_t *sym)   /* one key (not a shift) down: its number, else 0xFF */
{
    uint32_t r, b, key = 0xFFu;
    zx_tape_scan_reads();               /* (the half-rows read, as AUTO PLAY counts the original's reads) */
    *caps = !(zx.keys[0] & 1u);
    *sym = !(zx.keys[7] & 2u);
    for (r = 0; r < 8u; r++)
        for (b = 0; b < 5u; b++) {
            uint32_t k = r * 5u + b;
            if (k == 0u || k == 36u || (zx.keys[r] >> b) & 1u)
                continue;
            key = k;
        }
    return key;
}
/* KEY-SCAN (0x028E) as the original's, measured as a black box (specs/rom.md "KEY-SCAN"): the half-rows from 0xFEFE on,
 * each key's code 0x27 - row - 8 x bit (CAPS 0x27, SYMBOL SHIFT 0x18), at most two keys (a third: back at once, zero
 * reset); after: no key or one, A 0 (zero set: D 0xFF); a shift first: A 0x28 (CAPS) or 0x19 (SYMBOL), zero set; else
 * the second key in D, the first in E, A the second's code compared with 0x18. Its time as measured: 59 T-states and 9
 * fetches a half-row, -2 / +2 a half-row with keys, 27 / 4 a bit looked at, 24 / 5 a key, the end 41 / 6 (none or one
 * key), 53 / 8 (CAPS), 65 / 10 (SYMBOL), 88 / 15 (two keys), 82 / 10 (a third): the call and its RET included. */
static uint32_t zo_parity(uint32_t v)      /* (1: even parity, the flag P/V set) */
{
    v &= 0xFFu; v ^= v >> 4; v ^= v >> 2; v ^= v >> 1;
    return !(v & 1u);
}
static uint32_t zo_add_flags(uint32_t a, uint32_t n)   /* (ADD A,n's flags) */
{
    uint32_t r = a + n, r8 = r & 0xFFu;
    return (r8 & 0xA8u) | (r8 ? 0u : 0x40u) | ((a ^ n ^ r) & 0x10u) | (((~(a ^ n)) & (a ^ r) & 0x80u) ? 0x04u : 0u) | (r >> 8 & 1u);
}
static uint32_t zo_dec_flags(uint32_t v)   /* (DEC's flags on v, the carry not in them) */
{
    uint32_t r = (v - 1u) & 0xFFu;
    return (r & 0xA8u) | (r ? 0u : 0x40u) | ((v & 0x0Fu) == 0u ? 0x10u : 0u) | (v == 0x80u ? 0x04u : 0u) | 0x02u;
}
static uint32_t zo_inc_flags(uint32_t v, uint32_t c)   /* (INC's flags on v, the carry c kept) */
{
    uint32_t r = (v + 1u) & 0xFFu;
    return (r & 0xA8u) | (r ? 0u : 0x40u) | ((v & 0xFu) == 0xFu ? 0x10u : 0u) | (v == 0x7Fu ? 0x04u : 0u) | c;
}
static uint32_t zo_cp_flags(uint32_t a, uint32_t n)    /* (CP n's flags, A a) */
{
    uint32_t r = (a - n) & 0x1FFu;
    return (r & 0x80u) | ((r & 0xFFu) ? 0u : 0x40u) | (n & 0x28u) | (((a ^ n ^ r) & 0x10u)) |
           ((((a ^ n) & (a ^ r)) & 0x80u) ? 0x04u : 0u) | 0x02u | (r & 0x100u ? 1u : 0u);
}
static void zo_ks_regs(z80_t *z, uint32_t *tp, uint32_t *np)   /* KEY-SCAN's registers; its T-states and fetches (the RET
                                         * in them) */
{
    uint32_t r, d = 0xFFu, e = 0xFFu, l = 0x2Fu, b = 0xFEu, h = z->hl.b.h, a = z->af.b.h, t, n;
    uint32_t ends = 0, rowsk = 0, shifts = 0, keys = 0, tt, rt;
    zx_tape_scan_reads();
    for (r = 0; r < 8u; r++) {
        uint32_t row = ~zx.keys[r] & 0x1Fu;
        if (row) {
            rowsk++;
            h = row;
            a = l;
            for (;;) {
                if (d != 0xFFu) {           /* (a third key: back at once, D one up, zero reset) */
                    uint32_t c = a != l;    /* (the carry: the shift that found the second key, in this row) */
                    t = 59u * ends - 2u * rowsk + 27u * shifts + 24u * keys + 82u;
                    n = 9u * ends + 2u * rowsk + 4u * shifts + 5u * keys + 10u;
                    z->af.b.l = (uint8_t)zo_inc_flags(d, c);
                    z->af.b.h = (uint8_t)a;
                    z->de.b.h = (uint8_t)(d + 1u); z->de.b.l = (uint8_t)e;
                    z->hl.b.h = (uint8_t)h; z->hl.b.l = (uint8_t)l;
                    z->bc.b.h = (uint8_t)b; z->bc.b.l = 0xFEu;
                    goto spent;
                }
                for (;;) {
                    uint32_t c;
                    shifts++;
                    a = (a - 8u) & 0xFFu;
                    c = h & 1u;
                    h >>= 1;
                    if (c) break;
                }
                d = e; e = a; keys++;
                if (!h) break;
            }
        }
        ends++;
        l--;
        b = ((b << 1) | (b >> 7)) & 0xFFu;
    }
    z->bc.b.h = (uint8_t)b; z->bc.b.l = 0xFEu;
    z->hl.b.h = (uint8_t)h; z->hl.b.l = (uint8_t)l;
    tt = 59u * ends - 2u * rowsk + 27u * shifts + 24u * keys;
    rt = 9u * ends + 2u * rowsk + 4u * shifts + 5u * keys;
    if (d == 0xFFu) {                      /* (none or one key) */
        z->af.b.h = 0; z->af.b.l = 0x50u; z->de.b.h = (uint8_t)d; z->de.b.l = (uint8_t)e;
        t = tt + 41u; n = rt + 6u;
    } else if (d == 0x27u) {               /* (CAPS first) */
        z->af.b.h = 0x28u; z->af.b.l = 0x6Au; z->de.b.h = (uint8_t)d; z->de.b.l = (uint8_t)e;
        t = tt + 53u; n = rt + 8u;
    } else if (d == 0x18u) {               /* (SYMBOL SHIFT first) */
        z->af.b.h = 0x19u; z->af.b.l = 0x4Au; z->de.b.h = (uint8_t)d; z->de.b.l = (uint8_t)e;
        t = tt + 65u; n = rt + 10u;
    } else {                               /* (two keys: the second in D) */
        z->af.b.h = (uint8_t)e; z->af.b.l = (uint8_t)zo_cp_flags(e, 0x18u);
        z->de.b.h = (uint8_t)e; z->de.b.l = (uint8_t)d;
        t = tt + 88u; n = rt + 15u;
    }
spent:
    *tp = t; *np = n;
}
static void zo_key_scan_z(z80_t *z)
{
    uint32_t t, n;
    zo_ks_regs(z, &t, &n);
    (void)zo_spend(z, t - 8u);             /* (the hand-over's own ED 0F: 8 T-states, 2 fetches) */
    z->r = (uint8_t)(z->r + n - 2u);
}
static uint32_t zo_key_decode(uint32_t k, uint32_t caps, uint32_t sym)
{
    uint32_t c = (uint8_t)ZO_KEY_L[k];
    if (sym)
        return ZO_KEY_SYM[k];
    if (caps && c >= '0' && c <= '9')
        return ZO_KEY_CAPSDIG[c - '0'];
    if (caps && c == ' ')
        return ' ';                     /* (BREAK: the statements' check sees CAPS + SPACE themselves) */
    if (c >= 'a' && c <= 'z' && (caps || (zo_pk(SV_FLAGS2) & 8u)))
        c -= 32u;
    return c;
}
static uint32_t zo_kb_regs(z80_t *z, uint32_t *tp, uint32_t *np, uint32_t sp);
static void zo_kt_regs(z80_t *z, uint32_t *tp, uint32_t *np);
static void zo_kb_side(uint32_t taken)  /* (ZX/FM's own record of the key KEYBOARD took (taken), for its editor: the key's
                                         * number and shifts, as zo_key_scan sees them; no key or shift down: none held) */
{
    uint32_t caps, sym, k = zo_key_scan(&caps, &sym);
    if (k == 0xFFu && caps && sym)
        k = 36;                         /* (both shifts alone: EXTEND MODE) */
    if (k == 0xFFu && !caps && !sym)
        zm.held = 0;
    if (taken && k != 0xFFu) {
        zxos.key = (uint8_t)k;
        zxos.ksym = (uint8_t)sym;
        zxos.kcaps = (uint8_t)caps;
    }
}
static void zo_keyboard(void)           /* KEYBOARD's work alone (its registers and the stack's bytes not kept) */
{
    z80_t tz;
    uint32_t t, n;
    memset(&tz, 0, sizeof tz);
    zo_kb_side(zo_kb_regs(&tz, &t, &n, 0));
}
static uint32_t zo_kb_main_now(void)     /* (the main code K-TEST gives the keys down now; 0xFF: none) */
{
    z80_t tz;
    uint32_t t, n;
    memset(&tz, 0, sizeof tz);
    zo_ks_regs(&tz, &t, &n);
    if (!(tz.af.b.l & Z80_FZ)) return 0xFFu;
    zo_kt_regs(&tz, &t, &n);
    return (tz.af.b.l & Z80_FC) ? tz.af.b.h : 0xFFu;
}

/* --------------------------------------------------------------------------------- the ROM's own addresses --- */
#include "zx/zxfm48_rom.h"            /* zxfm48_rom[16384] and its addresses, ZXA_* (fw/rom/zxfm48.asm) */
typedef char zo_check_t[ZXA_T_LD_RET == ZT_LD_RET && ZXA_T_REPORT == ZT_REPORT && ZXA_T_STMT == ZT_STMT &&
                        ZXA_T_TESTER == ZT_TESTER && ZXA_T_DOS == ZT_DOS && ZXA_T_DOSW == ZT_DOSW &&
                        ZXA_T_ENTRY == ZT_ENTRY && ZXA_T_BURN_RET == ZT_BURN_RET && ZXA_T_LD_RUN == ZT_LD_RUN &&
                        ZXA_PRINT_OUT == ZA_PRINT_OUT && ZXA_STACK_BC == ZA_STACK_BC ? 1 : -1];   /* (the numbers agree) */

#include "zx/zxnum.h"
static void zo_cost(z80_t *z, uint32_t t, uint32_t n);   /* (an entry's time: below) */
static uint32_t zo_szp(uint32_t v);
static void zo_po_attr(z80_t *z, uint32_t aa, uint32_t *tp, uint32_t *np);
static void zo_px_mask(z80_t *z, uint32_t a, uint32_t m, uint32_t *tp, uint32_t *np)   /* PLOT-SUB's tail (measured):
                                         * the byte at a combined with mask m (its 0 bits the pixels: INVERSE, P_FLAG bit
                                         * 2, resets them, OVER, bit 0, XORs them, else set), then PO-ATTR's on a's cell
                                         * (ATTR_T / MASK_T, INK 9 and PAPER 9 the contrast); B m, C P_FLAG, A the
                                         * attribute, F, D MASK_T, E ATTR_T, HL the attribute's address; the P_FLAG paths'
                                         * time and R added to *tp, *np */
{
    uint32_t bit = ~m & 0xFFu, v, pf = zo_pk(SV_P_FLAG), on, t = *tp, n = *np;
    v = zo_pk(a); on = pf & 4u ? 0u : bit;
    v = pf & 1u ? v ^ on : (v & m) | on;
    zo_po(a, v);
    z->bc.b.h = (uint8_t)m; z->bc.b.l = (uint8_t)pf;
    if (pf & 1u) { t += 1u; n -= 1u; }  /* (OVER, INVERSE: their paths' own) */
    if (pf & 4u) { t -= 3u; n -= 2u; }
    zo_po_attr(z, 0x5800u | ((a >> 3) & 0x300u) | (a & 0xFFu), &t, &n);
    *tp = t; *np = n;
}
static void zo_po_attr_de(z80_t *z, uint32_t aa, uint32_t d, uint32_t e, uint32_t *tp, uint32_t *np);
static void zo_po_attr(z80_t *z, uint32_t aa, uint32_t *tp, uint32_t *np)   /* PO-ATTR's part (measured): the attribute
                                         * at aa from ATTR_T through MASK_T */
{
    zo_po_attr_de(z, aa, zo_pk(SV_MASK_T), zo_pk(SV_ATTR_T), tp, np);
}
static void zo_po_attr_de(z80_t *z, uint32_t aa, uint32_t d, uint32_t e, uint32_t *tp, uint32_t *np)   /* the attribute
                                         * at aa from e through the mask d, INK 9 and PAPER 9 the contrast; A it, F, D d,
                                         * E e, HL aa; INK 9's and PAPER 9's time added to *tp, *np */
{
    uint32_t c = ((zo_pk(aa) ^ e) & d) ^ e, f = 0x5Cu, pf = zo_pk(SV_P_FLAG);
    if (pf & 0x40u) {
        c &= 0xC7u;
        if (!(c & 4u)) { c ^= 0x38u; *tp += 24u; *np += 5u; } else { *tp += 22u; *np += 4u; }
    }
    if (pf & 0x10u) {
        c &= 0xF8u;
        if (!(c & 0x20u)) { c ^= 7u; f = zo_szp(c); *tp += 24u; *np += 5u; }
        else { f = 0x10u | (c & 0x28u); *tp += 22u; *np += 4u; }
    }
    zo_po(aa, c);
    z->af.b.h = (uint8_t)c; z->af.b.l = (uint8_t)f;
    z->de.b.h = (uint8_t)d; z->de.b.l = (uint8_t)e; z->hl.w = (uint16_t)aa;
}
static void zo_plot_px(z80_t *z, uint32_t x, uint32_t yb, uint32_t *tp, uint32_t *np)   /* PLOT-SUB's work at a point
                                         * on the screen (yb 0-175): its byte and mask, then the tail; its time (from
                                         * PLOT-SUB's entry, its RET too) and R's count */
{
    uint32_t y = 175u - yb, a = 0x4000u | ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | (x >> 3);
    *tp = 439u + 17u * (x & 7u); *np = 71u + 2u * (x & 7u);
    zo_px_mask(z, a, ~(0x80u >> (x & 7u)) & 0xFFu, tp, np);
}
#include "zx/zxbasic.h"

/* ---------------------------------------------------------------------------------------------- the editor --- */
/* the edit line as typed (tokens and characters), kept here; the lower screen shows it with the cursor's mode letter
 * flashing; at ENTER it is tokenized: a line number first, a program line (ENTER alone after it: deleted), else a
 * command run at once (from E_LINE, PPC -2). The modes: K at a statement's start (letters give the keywords), L, C
 * (CAPS LOCK), E (the keys' functions), G (graphics); MODE, FLAGS bit 3 and FLAGS2 bit 3 say which, as the original's */
static struct {
    uint8_t eb[256];
    uint32_t en, cur;
    uint32_t listed;                    /* the upper screen holds the listing: a command clears it first */
    uint32_t input;                     /* INPUT's typing: L mode, no keywords from single letters */
    int32_t bp_next, bp_end;            /* BEEPER (zo_beep): the next edge's T-state and the end's, from the start of frame
                                         * bp_fr (the end's once the last edge is made) */
    uint32_t bp_fr, bp_left, bp_half;   /* (the edges still to make; a half-cycle's T-states) */
    uint8_t bp_v, bp_r;                 /* (the next edge's value; R at the end) */
    uint8_t bp_cfull;                   /* (C at the end the last value out whole: the loop entered at 0x03D4) */
} ze;
static struct {                         /* 128 BASIC's full screen (below, after the menus) */
    uint8_t on;                         /* 128 BASIC chosen at the menu: its keys there */
    uint8_t col, dirty;                 /* the column the up and down keys keep; the line under the cursor changed */
    uint8_t ry, rows;                   /* the edit line's first row and its rows, as drawn last */
    uint16_t line, top;                 /* the program line under the cursor (0: the line to type), the first listed */
} zf;
static int zf_on(void);
static void zf_draw(void);
static uint32_t zf_enter(void);
static const uint8_t ZE_KMODE[26] = {   /* K mode: A NEW, B BORDER, ... (the keys' keywords) */
    0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
    0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF};
static const uint8_t ZE_EMODE[26] = {   /* E mode: A READ, B BIN, C LPRINT, ... */
    0xE3, 0xC4, 0xE0, 0xE4, 0xB4, 0xBC, 0xBD, 0xBB, 0xAF, 0xB0, 0xB1, 0xC0, 0xA7, 0xA6, 0xBE, 0xAD, 0xB2, 0xBA, 0xE5,
    0xA5,     0xC2, 0xE1, 0xB3, 0xB9, 0xC1, 0xB8};
static const uint8_t ZE_ESYM[26] = {    /* E mode with SYMBOL SHIFT: A ~, B BRIGHT, C PAPER, ... */
    '~', 0xDC, 0xDA, '\\', 0xB7, '{', '}', 0xD8, 0xBF, 0xAE, 0xAA, 0xAB, 0xDD, 0xDE, 0xDF, 0x7F, 0xB5, 0xD6, '|',
    0xD5, ']', 0xDB, 0xB6, 0xD9, '[', 0xD7};

static struct {                         /* TR-DOS's prompt (zxtrd.h): the editor's line its command line */
    uint8_t on, drive;                  /* its drive (0-3: A>-D>) */
    uint8_t boot;                       /* shown by a boot with no "boot": RETURN is 48 BASIC's start */
    const char *msg;                    /* a message over the line (a blank line between), 0 none */
} zt_pr;
static uint32_t ze_mode_here(void)      /* 'K' where a statement starts (outside quotes), else L / C */
{
    uint32_t i = 0, q = 0, k = 1;
    if (ze.input || zb_128()) return 'L';   /* (INPUT, and 128 BASIC: its keywords spelled out) */
    while (i < ze.cur && zb_isdigit(ze.eb[i])) i++;   /* (a line number first) */
    for (; i < ze.cur; i++) {
        uint32_t c = ze.eb[i];
        if (c == '"') q ^= 1u;
        if (q || c == ' ') continue;
        k = c == ':' || c == 0xCBu;
    }
    return k && !q ? 'K' : 'L';
}
static void ze_flags(void)              /* MODE / FLAGS bit 3 / FLAGS2 as the cursor's mode is */
{
    uint32_t m = zo_pk(SV_MODE), k = ze_mode_here() == 'K';
    zo_po(SV_FLAGS, k && !m ? (zo_pk(SV_FLAGS) & ~8u) : (zo_pk(SV_FLAGS) | 8u));
}
static void ze_show(void)               /* the edit line in the lower screen, the cursor's letter flashing (128 BASIC:
                                         * the whole screen, zf_draw) */
{
    uint32_t i, m = zo_pk(SV_MODE), pre = zt_pr.on ? 2u : 0u, rows = (ze.en + pre + 1u) / 32u + 1u, need, cur;
    if (zf_on()) { zf_draw(); return; }
    if (zt_pr.on && zt_pr.msg) rows += 2u;
    need = rows < 2u ? 2u : rows;
    if (need > 20u) need = 20u;
    if (rows > need) rows = need;
    if (need != zo_pk(SV_DF_SZ)) zo_po(SV_DF_SZ, need);
    zo_chan_open(0);
    zo_cls_lower_rows(rows);            /* (from the bottom) */
    if (zt_pr.on) {                     /* (TR-DOS's prompt: its message, a blank line, then the drive's letter and >) */
        if (zt_pr.msg) {
            const char *s;
            for (s = zt_pr.msg; *s; s++) zo_print_char((uint8_t)*s);
            zo_print_char(13);
            zo_print_char(13);
        }
        zo_print_char('A' + zt_pr.drive);
        zo_print_char('>');
    }
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 1u);   /* (no leading space before a keyword at the line's start) */
    cur = m == 1u ? 'E' : m == 2u ? 'G' : ze_mode_here() == 'K' ? 'K' : (zo_pk(SV_FLAGS2) & 8u) ? 'C' : 'L';
    for (i = 0; i <= ze.en; i++) {
        if (i == ze.cur) {
            zo_po(SV_ATTR_T, zo_pk(SV_BORDCR) | 0x80u);
            zo_put(cur);
            zo_po(SV_ATTR_T, zo_pk(SV_BORDCR));
        }
        if (i < ze.en)
            zo_print_char(ze.eb[i]);
    }
    ze_flags();
}
static void ze_insert(uint32_t c)
{
    uint32_t i;
    zf.dirty = 1;
    if (ze.en >= sizeof ze.eb - 1u) return;
    for (i = ze.en; i > ze.cur; i--) ze.eb[i] = ze.eb[i - 1u];
    ze.eb[ze.cur++] = (uint8_t)c;
    ze.en++;
}
static void ze_clear(void) { ze.en = ze.cur = 0; zo_po(SV_MODE, 0); }

static void zb_list_to(uint32_t stream, uint32_t from)   /* the program from line from on to a stream ('>' at E_PPC's
                                         * line): LIST's upper screen, LLIST's printer */
{
    uint32_t found, p = zb_line_at(from, &found), vars = zo_pk2(SV_VARS), cur = zo_pk2(SV_E_PPC);
    zo_chan_open(stream);
    while (p < vars) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u), len = zo_pk2(p + 2u), q = p + 4u, e = q + len, d;
        uint32_t y, x;
        for (d = 1000; d > 1u && ln < d; d /= 10u) zo_print_char(' ');
        zo_print_num(ln);
        zo_print_char(ln == cur ? '>' : ' ');
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 1u);
        while (q < e) {
            uint32_t c = zo_pk(q++);
            if (c == 0x0Du) break;
            if (c == 0x0Eu) { q += 5u; continue; }
            zo_print_char(c);
        }
        zo_print_char(13);
        p = e;
        zo_pos(&y, &x);
        if (zo_sq.ask) break;           /* (the output stopped: the statement runs again) */
        if (!zo_sq.live && y + 1u >= zo_upper_lines() && p < vars) break;   /* (the editor's: a screenful; LIST's
                                         * statement scrolls on, scroll? asking) */
    }
}
static void zb_list(uint32_t from) { zb_list_to(2, from); }
static void zb_eline_set(const uint8_t *t, uint32_t n)   /* E_LINE's text replaced (t ends with ENTER) */
{
    uint32_t e = zo_pk2(SV_E_LINE), old = zo_pk2(SV_WORKSP) - 1u - e, i;
    if (old) zb_reclaim(e, old);
    if (zb_make_room(e, n)) return;
    zo_po2(SV_E_LINE, e);
    for (i = 0; i < n; i++) zo_po(e + i, t[i]);
}
static void ze_relist(void)             /* the program listed with E_PPC's line in sight ('>' at it) */
{
    uint32_t found, p = zb_line_at(0, &found), start = 0, cnt = 0, q, num = zo_pk2(SV_E_PPC);
    zo_cls();
    for (q = p; q < zo_pk2(SV_VARS); q += 4u + zo_pk2(q + 2u)) cnt++;
    if (cnt > 20u) {                    /* (a long program: from some lines before E_PPC's) */
        uint32_t k = 0, idx = 0;
        for (q = p; q < zo_pk2(SV_VARS); q += 4u + zo_pk2(q + 2u), k++)
            if (((uint32_t)zo_pk(q) << 8 | zo_pk(q + 1u)) <= num) idx = k;
        k = 0;
        for (q = p; q < zo_pk2(SV_VARS); q += 4u + zo_pk2(q + 2u), k++)
            if (k + 18u >= idx) { start = (uint32_t)zo_pk(q) << 8 | zo_pk(q + 1u); break; }
    }
    zb_list(start);
    ze.listed = 1;
}
static void ze_edit(void)               /* EDIT: E_PPC's line into the edit line, the cursor at its end */
{
    uint32_t found, p = zb_line_at(zo_pk2(SV_E_PPC), &found), num, e, d;
    char b[8];
    if (p >= zo_pk2(SV_VARS)) return;
    num = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
    e = p + 4u + zo_pk2(p + 2u);
    ze_clear();
    d = 0;
    do { b[d++] = (char)('0' + num % 10u); num /= 10u; } while (num);
    while (d) ze.eb[ze.en++] = (uint8_t)b[--d];
    for (p += 4u; p < e && ze.en < sizeof ze.eb - 2u; p++) {
        uint32_t c = zo_pk(p);
        if (c == 0x0Du) break;
        if (c == 0x0Eu) { p += 5u; continue; }
        ze.eb[ze.en++] = (uint8_t)c;
    }
    ze.cur = ze.en;
}
static void ze_move(int up)             /* the cursor's line (E_PPC) up or down the program, the listing after it */
{
    uint32_t p = zo_pk2(SV_PROG), vars = zo_pk2(SV_VARS), cur = zo_pk2(SV_E_PPC), prev = 0, next = 0, have = 0;
    for (; p < vars; p += 4u + zo_pk2(p + 2u)) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
        if (ln < cur) prev = ln;
        if (ln > cur && !have) { next = ln; have = 1; }
    }
    if (up && prev) zo_po2(SV_E_PPC, prev);
    if (!up && have) zo_po2(SV_E_PPC, next);
    ze_relist();
}
static void zb_start_run(void);
static uint32_t ze_enter(void)          /* ENTER: a program line in, or the command started (ZXA_RUN_LP) */
{
    uint8_t tok[320];
    uint32_t n, i = 0, num = 0;
    if (zm.calc) {                      /* the Calculator (128 BASIC's menu): the line printed, then PRINT's value of it,
                                         * caught to be the next line (zo_report) */
        if (!ze.en)
            return 0;
        if (ze.listed) { zo_cls(); ze.listed = 0; }
        zo_chan_open(2);
        for (i = 0; i < ze.en; i++)
            zo_print_char(ze.eb[i]);
        zo_print_char(13);
        tok[0] = 0xF5u;
        n = zb_tokenize(ze.eb, ze.en, tok + 1, sizeof tok - 1u) + 1u;
        zm.cap = 1;
        zm.nres = 0;
        goto run;
    }
    if (zf_on())
        return zf_enter();
    n = zb_tokenize(ze.eb, ze.en, tok, sizeof tok);
    while (i < n && zb_isdigit(tok[i])) num = num * 10u + (tok[i++] - '0');
    if (i && i + 6u <= n && tok[i] == 0x0Eu) {   /* a program line (1-9999) */
        i += 6u;
        while (i < n && tok[i] == ' ') i++;
        if (num < 1u || num > 9999u) { zb_report(2 + 0 * num); return 0; }
        zb_line_put(num, tok + i, n - i);
        zo_po2(SV_E_PPC, num);
        ze_clear();
        ze_relist();
        ze.listed = 1;
        ze_show();
        return 0;
    }
run:
    zb_eline_set(tok, n);
    ze_clear();
    zo_cls_lower();
    if (ze.listed) { zo_cls(); ze.listed = 0; }
    zo_po2(SV_PPC, 0xFFFEu);
    zo_po(SV_SUBPPC, 1);
    zo_po2(SV_CH_ADD, zo_pk2(SV_E_LINE));
    zb_start_run();
    return ZXA_RUN_LP;
}

/* ------------------------------------------------------------------------------------------- the 128's menus --- */
/* A 128K-class machine on ZX/FM's ROM starts at its menu, as the originals do (specs/rom.md, the 128K-class machines):
 * a window of 14 columns from column 7, row 7, its title on black with four colour stripes, its items on white, the
 * one picked on cyan; the cursor keys (CAPS SHIFT 6 and 7) move it, round from either end, ENTER takes it. The 128K and
 * the Pentagon: Tape Loader, 128 BASIC, Calculator, 48 BASIC, Tape Tester; the +2 the same but the Tape Tester; the
 * +2A and +3 (titled 128 +2A, or 128 +3 with its disk drive): Loader, +3 BASIC, Calculator, 48 BASIC. NEW comes back
 * to it. EDIT in 128 BASIC opens Options over the screen (128 BASIC, Renumber, Exit; the Calculator's: Calculator,
 * Exit), the screen under it put back as it closes; Exit is the menu again, the program kept. The Tape Tester: TESTER
 * (Z80) counts the EAR bit's changes over about a frame, a marker on a bar shows them (no signal at the left mark, the
 * ROM's pilot tone at the middle one), any key goes back. The drawing is ZX/FM's own, in the ROM's character set. */
static const uint8_t ZM_STRIPE[5] = {0x42, 0x72, 0x74, 0x6C, 0x68};   /* (red, yellow, green, cyan as ink / paper) */
static uint32_t zm_len(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static void zm_cell(uint32_t y, uint32_t x, uint32_t c, uint32_t attr, uint32_t frame)   /* frame: 1 left, 2 right,
                                                                                            * 4 bottom line */
{
    uint32_t r;
    for (r = 0; r < 8u; r++) {
        uint32_t v = c > 32u && c < 128u ? zo_pk(0x3D00u + (c - 32u) * 8u + r) : 0u;
        if (frame & 1u) v |= 0x80u;
        if (frame & 2u) v |= 0x01u;
        if ((frame & 4u) && r == 7u) v = 0xFFu;
        zo_po(zo_cell(y, x, r), v);
    }
    zo_po(zo_attr(y, x), attr);
}
static void zm_stripes(uint32_t y, uint32_t x)   /* the stripes from column x, slanted, then a black cell */
{
    uint32_t i, r;
    for (i = 0; i < 5u; i++) {
        for (r = 0; r < 8u; r++) {
            uint32_t lr = (2u << r) - 1u;          /* (the cell's lower right: ink; the upper left in the odd ones) */
            zo_po(zo_cell(y, x + i, r), i & 1u ? lr ^ 0xFFu : lr);
        }
        zo_po(zo_attr(y, x + i), ZM_STRIPE[i]);
    }
    zm_cell(y, x + 5u, ' ', 0x40, 0);
}
static const char *zm_name(uint32_t it)
{
    int p3 = zx.kind == ZXK_PLUS3;
    switch (it) {
    case ZMI_LOADER: return p3 ? "Loader" : "Tape Loader";
    case ZMI_BASIC: return p3 ? "+3 BASIC" : "128 BASIC";
    case ZMI_CALC: return "Calculator";
    case ZMI_48: return "48 BASIC";
    case ZMI_TESTER: return "Tape Tester";
    case ZMI_RENUM: return "Renumber";
    case ZMI_SCREEN: return "Screen";
    default: return "Exit";
    }
}
static void zm_item(uint32_t i)         /* item i's row, picked (cyan) or not */
{
    const char *s = zm_name(zm.item[i]);
    uint32_t x, n = zm_len(s), a = i == zm.sel ? 0x68u : 0x78u;
    for (x = 7; x <= 20u; x++)
        zm_cell(8u + i, x, x >= 8u && x - 8u < n ? (uint8_t)s[x - 8u] : ' ', a, x == 7u ? 1u : x == 20u ? 2u : 0u);
}
static void zm_draw(const char *title)
{
    uint32_t x, i, n = zm_len(title);
    for (x = 7; x < 15u; x++)
        zm_cell(7, x, x - 7u < n ? (uint8_t)title[x - 7u] : ' ', 0x47, 0);
    zm_stripes(7, 15);
    for (i = 0; i < zm.n; i++)
        zm_item(i);
    for (x = 7; x <= 20u; x++)
        zm_cell(8u + zm.n, x, ' ', 0x78, (x == 7u ? 1u : x == 20u ? 2u : 0u) | 4u);
}
static void zm_copyright(void)          /* the start's line at the bottom (the +2A / +3's: its drives under it, as the
                                         * original's) */
{
    int p3 = zx.kind == ZXK_PLUS3 && zb_128();
    zo_chan_open(0);
    zo_cls_lower_rows(p3 ? 2u : 1u);
    zo_print_str("@ ZX/FM v1.0");             /* (the version: fw/VERSION's, tests/zx/run.sh checks) */
    if (p3) {
        zo_print_char(13);
        zo_print_str(zx_fdc.present ? "Drives A: and M: available." : "Drive M: available.");
    }
    zb.shown = 1;
}
static void zm_open_main(void)
{
    uint32_t n = 0;
    zm.item[n++] = ZMI_LOADER;
    zm.item[n++] = ZMI_BASIC;
    zm.item[n++] = ZMI_CALC;
    zm.item[n++] = ZMI_48;
    if (zx.kind == ZXK_128K || zx.kind == ZXK_PENT)
        zm.item[n++] = ZMI_TESTER;
    zm.n = (uint8_t)n;
    zm.sel = 0;
    zm.on = ZM_MAIN;
    zm.calc = 0;
    zm.held = 1;
    zm_draw(zx.kind != ZXK_PLUS3 ? "128" : zx_fdc.present ? "128 +3" : "128 +2A");
}
static void zm_save(int back)           /* the screen under Options' window: kept, or put back */
{
    uint32_t y, x, r, k = 0;
    for (y = 7; y < 7u + ZM_ROWS; y++)
        for (x = 7; x <= 20u; x++) {
            for (r = 0; r < 8u; r++, k++) {
                if (back) zo_po(zo_cell(y, x, r), zm.save[k]);
                else zm.save[k] = zo_pk(zo_cell(y, x, r));
            }
            if (back) zo_po(zo_attr(y, x), zm.save[k]);
            else zm.save[k] = zo_pk(zo_attr(y, x));
            k++;
        }
}
static void zm_open_opt(void)
{
    uint32_t n = 0;
    zm.item[n++] = zm.calc ? ZMI_CALC : ZMI_BASIC;
    if (!zm.calc) {
        zm.item[n++] = ZMI_RENUM;
        zm.item[n++] = ZMI_SCREEN;
    }
    zm.item[n++] = ZMI_EXIT;
    zm.n = (uint8_t)n;
    zm.sel = 0;
    zm.on = ZM_OPT;
    zm.held = 1;
    zm_save(0);
    zm_draw("Options");
}
static void zm_bar(uint32_t y, const char *name)   /* a mode's bar: its name, the stripes at its right */
{
    uint32_t x, n = zm_len(name);
    for (x = 0; x < 26u; x++)
        zm_cell(y, x, x < n ? (uint8_t)name[x] : ' ', x < n ? 0x47u : 0x40u, 0);
    zm_stripes(y, 26);
}
static void zm_open_tester(void)
{
    static const uint8_t MARK[6] = {1, 6, 12, 18, 24, 30};
    uint32_t x, r;
    zm.on = ZM_TEST;
    zo_po(SV_ATTR_P, 0x38);
    zo_chan_open(2);
    zo_cls();
    for (x = 0; x < 32u; x++)
        zo_po(zo_attr(8, x), 0x48);
    for (x = 0; x < 6u; x++)
        for (r = 2; r < 8u; r++)
            zo_po(zo_cell(7, MARK[x], r), 0x7E);
    zm.mark = 1;
    zo_po(zo_attr(8, 1), 0x68);
    zm_bar(21, "Tape Tester");
}
static uint32_t zm_tester(uint32_t count, uint32_t pc)   /* TESTER's count of changes (HL): the marker; a key: back */
{
    uint32_t col = 1u + count / 2u;     /* (the ROM's pilot tone, 2,168 T-states a change: 32-34 a turn, column 17-18) */
    if (col > 31u)
        col = 31u;
    if (zm.on != ZM_TEST)
        return ZXA_MAIN;
    if (col != zm.mark) {
        zo_po(zo_attr(8, zm.mark), 0x48);
        zo_po(zo_attr(8, col), 0x68);
        zm.mark = (uint8_t)col;
    }
    if (zo_pk(SV_FLAGS) & 0x20u) {      /* (a key: the menu) */
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        zo_cls();
        zm_copyright();
        zm_open_main();
        return ZXA_MAIN;
    }
    return pc + 1u;
}
static uint32_t zm_key(z80_t *z, uint32_t c)   /* a key while a menu is up: the new pc, or 0 */
{
    uint32_t old = zm.sel, it;
    if (zm.on == ZM_TEST)
        return 0;
    if (c == 10u || c == 11u) {         /* (the cursor down, up) */
        zm.sel = (uint8_t)((zm.sel + (c == 10u ? 1u : zm.n - 1u)) % zm.n);
        zm_item(old);
        zm_item(zm.sel);
        return 0;
    }
    if (c != 13u)
        return 0;
    it = zm.item[zm.sel];
    if (zm.on == ZM_OPT) {
        zm_save(1);
        zm.on = ZM_OFF;
        if (it == ZMI_EXIT) {
            zm.calc = 0;
            zo_cls();
            zm_copyright();
            zm_open_main();
            return 0;
        }
        if (it == ZMI_SCREEN) {         /* (Screen: the full screen, or the two rows at the foot, in turn) */
            zf.on = (uint8_t)!zf.on;
            zo_cls();
            ze_clear();
            zf.line = 0;
            zf.top = 0;
            ze.listed = 0;
            if (!zf.on) ze_relist();
        }
        if (it == ZMI_RENUM) {
            zb_renumber();
            if (zf_on()) { ze_clear(); zf.line = 0; zf.top = 0; }
            else ze_relist();
        }
        ze_show();
        return 0;
    }
    zm.on = ZM_OFF;
    zb.shown = 0;
    switch (it) {
    case ZMI_LOADER: {                  /* LOAD "" as if typed; the +3 with a disk: its DISK (LOAD "disk") if there,
                                         * else the tape (its default made T), "Insert tape..." under, as the original */
        static const char L[11] = {'L', 'O', 'A', 'D', ' ', '"', 'd', 'i', 's', 'k', '"'};
        static const uint8_t DISK[11] = {'D', 'I', 'S', 'K', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
        zd_file_t f;
        uint32_t i, pc, p3 = zx.kind == ZXK_PLUS3, disk = p3 && zx_fdc.present && !zd_mount() && !zd_open(DISK, &f);
        if (p3 && zx_fdc.present) {     /* (a bootable disk, its first sector's sum 3: that sector at FE00 in RAM 4 7 6 3,
                                         * run at FE10, SP FE00, interrupts off, as the original's (measured)) */
            const uint8_t *bs = zd_sector(0, 1);
            uint32_t sum = 0;
            for (i = 0; bs && i < 512u; i++)
                sum += bs[i];
            if (bs && (sum & 0xFFu) == 3u) {
                z->t = zx_out_xip(z->t, 0x7FFDu, 0x03);
                z->t = zx_out_xip(z->t, 0x1FFDu, 0x07);
                for (i = 0; i < 512u; i++)
                    zo_po(0xFE00u + i, bs[i]);
                z->sp.w = 0xFE00u;
                z->iff1 = z->iff2 = 0;
                return 0xFE10u;
            }
        }
        zm.loader = 1;
        zo_cls();
        ze.listed = 0;
        for (i = 0; i < 11u; i++)
            ze.eb[i] = (uint8_t)L[i];
        ze.en = ze.cur = disk ? 11u : 7u;
        if (!disk) {
            ze.eb[6] = '"';
            if (p3) zd.def = 'T';
        }
        pc = ze_enter();
        if (p3 && !disk) {
            zo_chan_open(0);
            zo_cls_lower_rows(2);
            zo_print_str("Insert tape and press PLAY");
            zo_print_char(13);
            zo_print_str("To cancel - press BREAK twice");
        }
        return pc;
    }
    case ZMI_48:                        /* the paging locked, then the system started again: 48 BASIC */
        z->t = zx_out_xip(z->t, 0x7FFDu, 0x30);
        zo_push(z, ZXA_START);
        return ZXA_INT_RET;
    case ZMI_TESTER:
        zm_open_tester();
        return ZXA_TESTER;
    default:                            /* 128 BASIC (the full screen), the Calculator: the editor */
        zm.calc = (uint8_t)(it == ZMI_CALC);
        memset(&zf, 0, sizeof zf);
        zf.on = (uint8_t)!zm.calc;
        zo_cls();
        ze.listed = 0;
        ze_clear();
        ze_show();
        return 0;
    }
}


/* --------------------------------------------------------------------------------- 128 BASIC's full screen --- */
/* 128 BASIC on ZX/FM's ROM edits on the whole screen, as the original (measured on the reference ROMs): rows 0-20 its
 * area, the program listed there (a line's number in 4 columns, its keywords in capitals) and a line to type after
 * the listing; the cursor a flashing blue block (attribute CF), moved through the listing by the cursor keys (its
 * column kept), a line edited where it stands and stored at ENTER or when the cursor leaves it changed; row 21 the
 * mode's bar ("128 BASIC", "+3 BASIC") with the stripes; the lower screen's two rows for the reports. A command typed
 * runs from where it stands, its output under it (the bar gone meanwhile); the first key after its report draws the
 * area again, the key on a fresh line. Not as the original: no syntax check (a line is stored as typed, as by the
 * editor at the foot), the Calculator edits at the foot. */
static int zf_on(void) { return zf.on && zb_128() && !zm.calc && !zm.on; }
static uint32_t zf_text(uint32_t p, uint8_t *t, uint32_t max)   /* the line at p as listed: its number in 4 columns,
                                                                  * a space, its text (keywords spelled and spaced) */
{
    uint32_t num = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u), e = p + 4u + zo_pk2(p + 2u), n = 0, d, q, quote = 0;
    char b[6];
    for (d = 1000; d > 1u && num < d; d /= 10u)
        t[n++] = ' ';
    d = 0;
    do { b[d++] = (char)('0' + num % 10u); num /= 10u; } while (num);
    while (d)
        t[n++] = (uint8_t)b[--d];
    t[n++] = ' ';
    for (q = p + 4u; q < e && n + 12u < max; q++) {
        uint32_t c = zo_pk(q);
        if (c == 0x0Du) break;
        if (c == 0x0Eu) { q += 5u; continue; }
        if (c == '"') quote ^= 1u;
        if (!quote && (c >= 0xA5u || c == 0xA3u || c == 0xA4u)) {   /* (a keyword, spaced as LIST spaces it) */
            const char *s = c >= 0xA5u ? ZO_TOKEN[c - 0xA5u] : c == 0xA3u ? "SPECTRUM" : "PLAY";
            uint32_t cmp = c >= 0xC7u && c <= 0xC9u, cmd = c >= 0xC5u || c < 0xA5u;
            if (cmd && !cmp && n && t[n - 1u] != ' ') t[n++] = ' ';
            while (*s && n + 2u < max) t[n++] = (uint8_t)*s++;
            if ((c >= 0xA8u || c < 0xA5u) && !cmp) t[n++] = ' ';
            continue;
        }
        t[n++] = (uint8_t)c;
    }
    return n;
}
static void zf_put(uint32_t y, uint32_t x, uint32_t c)   /* a character of the area at y, x (plain, ATTR_P) */
{
    zo_setpos(y, x);
    zo_po(SV_ATTR_T, zo_pk(SV_ATTR_P));
    zo_po(SV_MASK_T, 0);
    zo_put(c);
}
static uint32_t zf_rows(uint32_t n) { return n ? (n + 31u) / 32u : 1u; }
static void zf_draw(void)               /* the area: the listing from zf.top, the line under the cursor from the edit
                                         * line, the cursor; the bar */
{
    uint8_t t[256];
    uint32_t found, p, vars = zo_pk2(SV_VARS), row, n, i, cy, cx, tries, pf = zo_pk(SV_P_FLAG);
    for (tries = 0; tries < 2000u; tries++) {   /* (the top moved down a line till the cursor shows) */
        row = 0; cy = 99;
        for (p = zb_line_at(zf.top, &found); p < vars && row < 21u; p += 4u + zo_pk2(p + 2u)) {
            uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
            if (ln == zf.line) { cy = row + ze.cur / 32u; n = ze.en; }
            else n = zf_text(p, t, sizeof t);
            row += zf_rows(n);
        }
        if (!zf.line && row < 21u) cy = row + ze.cur / 32u;
        if (cy <= 20u) break;
        p = zb_line_at(zf.top, &found);
        if (p >= vars) break;
        p += 4u + zo_pk2(p + 2u);
        if (p >= vars) { zf.top = 10000; continue; }
        zf.top = (uint16_t)((uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u));
    }
    zo_po(SV_P_FLAG, 0);
    zo_chan_open(2);
    zo_cls_lines(0, 21, zo_pk(SV_ATTR_P));
    row = 0; cy = 99; cx = 0;
    for (p = zb_line_at(zf.top, &found); p < vars && row < 21u; p += 4u + zo_pk2(p + 2u)) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
        const uint8_t *s = t;
        if (ln == zf.line) { s = ze.eb; n = ze.en; cy = row + ze.cur / 32u; cx = ze.cur % 32u; zf.ry = (uint8_t)row; }
        else n = zf_text(p, t, sizeof t);
        for (i = 0; i < n && row + i / 32u < 21u; i++)
            zf_put(row + i / 32u, i % 32u, s[i]);
        row += zf_rows(n);
    }
    if (!zf.line && row < 21u) {
        for (i = 0; i < ze.en && row + i / 32u < 21u; i++)
            zf_put(row + i / 32u, i % 32u, ze.eb[i]);
        cy = row + ze.cur / 32u;
        cx = ze.cur % 32u;
        zf.ry = (uint8_t)row;
    }
    zf.rows = (uint8_t)zf_rows(ze.en);
    if (cy <= 20u)
        zo_po(zo_attr(cy, cx), 0xCF);
    zo_po(SV_P_FLAG, pf);
    zm_bar(21, zx.kind == ZXK_PLUS3 ? "+3 BASIC" : "128 BASIC");
}
static void zf_load(uint32_t num, int last_row)   /* line num into the edit line, the cursor at the column kept */
{
    uint32_t found, p = zb_line_at(num, &found), base;
    ze_clear();
    if (!num || !found) { zf.line = 0; return; }
    ze.en = zf_text(p, ze.eb, sizeof ze.eb);
    base = last_row && ze.en ? ((ze.en - 1u) / 32u) * 32u : 0u;
    ze.cur = base + zf.col < ze.en ? base + zf.col : ze.en;
    zf.line = (uint16_t)num;
    zf.dirty = 0;
    if (num < zf.top) zf.top = (uint16_t)num;
}
static uint32_t zf_store(void)          /* the edit line stored if it begins with a line's number (1-9999): that number */
{
    uint8_t tok[320];
    uint32_t n = zb_tokenize(ze.eb, ze.en, tok, sizeof tok), j = 0, num = 0;
    while (j < n && zb_isdigit(tok[j])) num = num * 10u + (tok[j++] - '0');
    if (!j || j + 6u > n || tok[j] != 0x0Eu || num < 1u || num > 9999u)
        return 0;
    j += 6u;
    while (j < n && tok[j] == ' ') j++;
    zb_line_put(num, tok + j, n - j);
    zo_po2(SV_E_PPC, num);
    zf.dirty = 0;
    return num;
}
static uint32_t zf_next(uint32_t num)   /* the first line after num, 0 none */
{
    uint32_t found, p = zb_line_at(num + 1u, &found);
    return p < zo_pk2(SV_VARS) ? (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u) : 0u;
}
static void zf_move(int up)             /* the cursor up or down a row: within its line, else to the line before or after
                                         * (the line left stored when changed) */
{
    uint32_t p, vars = zo_pk2(SV_VARS), prev = 0, target;
    if (up && ze.cur >= 32u) { ze.cur -= 32u; return; }
    if (!up && ze.cur + 32u <= ze.en) { ze.cur += 32u; return; }
    if (zf.dirty && ze.en) zf_store();
    for (p = zo_pk2(SV_PROG); p < vars; p += 4u + zo_pk2(p + 2u)) {
        uint32_t ln = (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u);
        if (!zf.line || ln < zf.line) prev = ln;
    }
    if (up) {
        if (!prev) return;
        zf_load(prev, 1);
        return;
    }
    if (!zf.line) return;
    target = zf_next(zf.line);
    if (target) zf_load(target, 0);
    else { ze_clear(); zf.line = 0; zf.dirty = 0; ze.cur = 0; }
}
static uint32_t zf_enter(void)          /* ENTER: a numbered line stored (the cursor to the line after it), a command run
                                         * from where it stands */
{
    uint8_t tok[320];
    uint32_t n, num, i = 0;
    while (i < ze.en && ze.eb[i] == ' ') i++;
    if (i == ze.en) { ze_show(); return 0; }
    if (zb_isdigit(ze.eb[i])) {
        num = zf_store();
        if (num) {
            uint32_t nx = zf_next(num);
            if (nx) zf_load(nx, 0);
            else { ze_clear(); zf.line = 0; }
            zf.dirty = 0;
            ze_show();
            return 0;
        }
    }
    zo_cls_lines(21, 1, zo_pk(SV_ATTR_P));   /* (the bar gone while it runs, the cursor too) */
    if (zf.ry + ze.cur / 32u <= 20u)
        zo_po(zo_attr(zf.ry + ze.cur / 32u, ze.cur % 32u), zo_pk(SV_ATTR_P));
    zo_chan_open(2);
    zo_setpos(zf.ry + zf.rows < 22u ? zf.ry + zf.rows : 22u, 0);
    n = zb_tokenize(ze.eb, ze.en, tok, sizeof tok);
    zb_eline_set(tok, n);
    ze_clear();
    zf.line = 0;
    zf.dirty = 0;
    zo_chan_open(0);
    zo_cls_lower();
    zo_chan_open(2);
    zo_po2(SV_PPC, 0xFFFEu);
    zo_po(SV_SUBPPC, 1);
    zo_po2(SV_CH_ADD, zo_pk2(SV_E_LINE));
    zb_start_run();
    return ZXA_RUN_LP;
}
static uint32_t ze_key(z80_t *z)        /* the editor's interrupt: a key taken; the new pc for ENTER */
{
    uint32_t c, m;
    (void)z;
    if (!(zo_pk(SV_FLAGS) & 0x20u))
        return 0;
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
    c = zxos.key == 36u ? 14u : zxos.key < 40u ? zo_key_decode(zxos.key, zxos.kcaps, zxos.ksym) : zo_pk(SV_LAST_K);   /* (the
                                         * key decoded as the editor reads keys, its mode its own: LAST_K holds
                                         * KEYBOARD's, by MODE and FLAGS as the original's) */
    m = zo_pk(SV_MODE);
    if (zm.held)                        /* (a key down since the start or a menu came up: no key yet) */
        return 0;
    if (zm.on)
        return zm_key(z, c);
    if (zm.loader && zb.shown && zb_128()) {   /* (a program from Tape Loader stopped: the key is the menu again) */
        zm.loader = 0;
        zb.shown = 0;
        zo_po(SV_ATTR_P, 0x38);
        zo_po(SV_BORDCR, 0x38);
        zo_cls();
        zm_open_main();
        return 0;
    }
    if (zb.shown) {
        zb.shown = 0;
        zo_cls_lower();
        if (zf_on()) { ze_clear(); zf.line = 0; zf.dirty = 0; }   /* (the full screen drawn again: the key on a fresh line) */
    }
    if (m == 1u && zxos.key < 40u && c != 14u) {   /* E mode's digits: with SYMBOL SHIFT DEF FN FN LINE OPEN # CLOSE # MOVE
                                         * ERASE POINT CAT FORMAT; else a colour control in the line: PAPER (with CAPS
                                         * SHIFT INK) 0-7, BRIGHT (FLASH) 0 1 for 8 9 */
        static const char KE[41] = "\0zxcvasdfgqwert1234509876poiuy\rlkjh \0mnb";
        static const uint8_t ESD[10] = {0xD0, 0xCE, 0xA8, 0xCA, 0xD3, 0xD4, 0xD1, 0xD2, 0xA9, 0xCF};
        uint32_t d = (uint8_t)KE[zxos.key];
        if (d >= '0' && d <= '9') {
            d -= '0';
            if (zxos.ksym) ze_insert(ESD[d]);
            else if (d < 8u) { ze_insert(zxos.kcaps ? 16u : 17u); ze_insert(d); }
            else { ze_insert(zxos.kcaps ? 18u : 19u); ze_insert(d - 8u); }
            zo_po(SV_MODE, 0);
            ze_show();
            return 0;
        }
    }
    if (m == 2u && zxos.key < 40u) {    /* G mode: 1-8 the block graphics (CAPS SHIFT: inverted), A-U the user's */
        static const char KG[41] = "\0zxcvasdfgqwert1234509876poiuy\rlkjh \0mnb";
        uint32_t d = (uint8_t)KG[zxos.key];
        if (d >= '1' && d <= '8') {
            uint32_t g = d == '8' ? 0u : d - '0';
            ze_insert(!(zx.keys[0] & 1u) ? 0x8Fu - g : 0x80u + g);
            ze_show();
            return 0;
        }
        if (d >= 'a' && d <= 'u' && !zxos.ksym) { ze_insert(0x90u + (d - 'a')); ze_show(); return 0; }
    }
    switch (c) {
    case 13: return ze_enter();
    case 12: if (ze.cur) { uint32_t i; zf.dirty = 1; ze.cur--; for (i = ze.cur; i + 1u < ze.en; i++) ze.eb[i] = ze.eb[i + 1u]; ze.en--; } break;
    case 8: if (ze.cur) ze.cur--; break;
    case 9: if (ze.cur < ze.en) ze.cur++; break;
    case 6: zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) ^ 8u); break;   /* CAPS LOCK */
    case 14: zo_po(SV_MODE, m == 1u ? 0u : 1u); break;       /* EXTEND MODE */
    case 15: zo_po(SV_MODE, m == 2u ? 0u : 2u); break;       /* GRAPHICS */
    case 7:                             /* EDIT (128 BASIC's: Options) */
        if (ze.input) break;
        if (zb_128()) { zm_open_opt(); return 0; }
        ze_edit();
        break;
    case 10: case 11:                   /* the cursor down, up: the current line (128 BASIC's: its full screen) */
        if (zf_on()) { zf_move(c == 11u); break; }
        if (ze.input || zm.calc) break;
        ze_move(c == 11u);
        if (zb_128()) ze_edit();
        break;
    case 4: case 5: break;              /* (TRUE / INVERSE VIDEO: nothing) */
    default: {
        uint32_t lc = c >= 'A' && c <= 'Z' ? c + 32u : c;
        if (m == 1u) {                  /* E mode: a letter's function (with SYMBOL SHIFT, its second one) */
            static const char KL[41] = "\0zxcvasdfgqwert1234509876poiuy\rlkjh \0mnb";
            uint32_t letter = zxos.key < 40u ? (uint8_t)KL[zxos.key] : 0u;
            if (letter >= 'a' && letter <= 'z')
                ze_insert(zxos.ksym ? ZE_ESYM[letter - 'a'] : ZE_EMODE[letter - 'a']);
            zo_po(SV_MODE, 0);
            break;
        }
        if (m == 2u) break;
        if (lc >= 'a' && lc <= 'z' && ze_mode_here() == 'K') { ze_insert(ZE_KMODE[lc - 'a']); break; }
        if (c >= 32u) ze_insert(c);
        break;
    }
    }
    if (zf_on() && c != 10u && c != 11u)  /* (the column the up and down keys keep) */
        zf.col = (uint8_t)(ze.cur % 32u);
    ze_show();
    return 0;
}


/* -------------------------------------------------------------------------------------------------- INPUT --- */
/* INPUT's items as PRINT's (the prompts: strings, (expressions), AT, TAB, the colours, ; , ') into the lower screen, a
 * place to set each time typed in the edit line under them (a string's between quotes, LINE's without), ENTER takes it */
static struct { zb_lv lv; uint32_t line, np, on; uint8_t prompt[200]; } zi;
static void zi_add(uint32_t c) { if (zi.np < sizeof zi.prompt) zi.prompt[zi.np++] = (uint8_t)c; }
static void zi_show(void)
{
    uint32_t i, rows;
    rows = (zi.np + ze.en + 1u) / 32u + 1u;
    if (rows < 2u) rows = 2u;
    if (rows > 20u) rows = 20u;
    zo_po(SV_DF_SZ, rows);
    zo_chan_open(0);
    zo_cls_lower();
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 1u);
    for (i = 0; i < zi.np; i++) zo_print_char(zi.prompt[i]);
    for (i = 0; i <= ze.en; i++) {
        if (i == ze.cur) {
            zo_po(SV_ATTR_T, zo_pk(SV_BORDCR) | 0x80u);
            zo_put(zo_pk(SV_MODE) == 1u ? 'E' : zo_pk(SV_MODE) == 2u ? 'G' : (zo_pk(SV_FLAGS2) & 8u) ? 'C' : 'L');
            zo_po(SV_ATTR_T, zo_pk(SV_BORDCR));
        }
        if (i < ze.en) zo_print_char(ze.eb[i]);
    }
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 8u);   /* (L mode) */
}
static uint32_t zi_next(void)           /* the items on to the next place (its input started), or the statement's end */
{
    for (;;) {
        uint32_t c = zb_peek_ch();
        if (c == ':' || c == 0x0Du) {   /* (done: the lower screen cleared) */
            zi.on = 0;
            zb.phase = 0;
            zo_po(SV_DF_SZ, 2);
            zo_chan_open(0);
            zo_cls_lower();
            zo_chan_open(2);
            return 0;
        }
        if (c == ';') { zb_next(); continue; }
        if (c == ',') { zb_next(); zi_add(6); continue; }
        if (c == '\'') { zb_next(); zi_add(13); continue; }
        if (c == 0xACu || c == 0xADu || (c >= 0xD9u && c <= 0xDEu)) {   /* AT y,x; TAB n; a colour */
            int32_t a, b = 0;
            zb_next();
            if (zb_int_expr(&a, 0, 255)) return 0;
            if (c == 0xACu && (!zb_eat(',') || zb_int_expr(&b, 0, 255))) { if (!zb.err) zb_report(12); return 0; }
            zi_add(c == 0xACu ? 22u : c == 0xADu ? 23u : 16u + (c - 0xD9u));
            zi_add((uint32_t)a);
            if (c == 0xACu) zi_add((uint32_t)b);
            else if (c == 0xADu) zi_add(0);
            continue;
        }
        if (c == '"' || c == '(') {     /* a prompt */
            zb_val v;
            uint32_t i;
            if (zb_expr(&v, 0)) return 0;
            if (v.str) for (i = 0; i < v.n; i++) zi_add(zb.sp[v.a + i]);
            else { char b[24]; uint32_t m = zxn_fmt(&v.v, b); for (i = 0; i < m; i++) zi_add((uint8_t)b[i]); }
            continue;
        }
        zi.line = 0;
        if (c == 0xCAu) { zb_next(); zi.line = 1; }   /* LINE a$: the text as typed */
        if (zb_lvalue(&zi.lv)) return 0;
        if (zi.line && !zi.lv.str) { zb_report(12); return 0; }
        ze_clear();
        if (zi.lv.str && !zi.line) { ze.eb[0] = '"'; ze.eb[1] = '"'; ze.en = 2; ze.cur = 1; }
        zi.on = 1;
        zb.phase = PH_INPUT;
        zi_show();
        return ZXA_WAIT_LP;
    }
}
static int zt_st_getline(uint32_t s, uint8_t *out, uint32_t max, uint32_t *n);   /* (zxtrd.h) */
static uint32_t zi_start(void)          /* INPUT: its items from CH_ADD; INPUT #n from a TR-DOS stream read (OPEN #n,"name",R):
                                         * a line a value, a string's as it is, a number's evaluated; past the end 8 */
{
    zi.np = 0;
    if (zb_peek_ch() == '#') {
        int32_t s;
        zb_next();
        if (zb_int_expr(&s, 0, 15)) return 0;
        for (;;) {
            uint32_t c = zb_peek_ch(), n = 0;
            uint8_t t[256];
            zb_val v;
            int r;
            if (c == ':' || c == 0x0Du) return 0;
            if (c == ';' || c == ',') { zb_next(); continue; }
            if (c == 0xCAu) zb_next();
            if (zb_lvalue(&zi.lv)) return 0;
            r = zt_st_getline((uint32_t)s, t, sizeof t, &n);
            if (r < 0) { zb_report(24); return 0; }   /* (O: Invalid stream) */
            if (r > 0) { zb_report(8); return 0; }    /* (8: End of file) */
            if (zi.lv.str) {
                v.str = 1; v.a = zb_str_new(t, n); v.n = n;
            } else {
                uint8_t tok[300];
                uint32_t m = zb_tokenize(t, n, tok, sizeof tok), w = zo_pk2(SV_STKEND) + 16u, j, back = zo_pk2(SV_CH_ADD);
                if (w + m + 100u > zo_pk2(SV_RAMTOP)) { zb_report(4); return 0; }
                for (j = 0; j < m; j++) zo_po(w + j, tok[j]);
                zo_po2(SV_CH_ADD, w);
                r = zb_expr(&v, 0) || v.str;
                zo_po2(SV_CH_ADD, back);
                if (r) { if (!zb.err) zb_report(12); return 0; }
            }
            if (zb_assign(&zi.lv, &v)) return 0;
        }
    }
    return zi_next();
}
static uint32_t zi_key(z80_t *z)        /* a frame of INPUT: a key into the edit line; ENTER sets the place, then on */
{
    uint32_t c;
    (void)z;
    if (!(zo_pk(SV_FLAGS) & 0x20u))
        return ZXA_WAIT_LP;
    c = zo_pk(SV_LAST_K);
    if (c != 13u) {                     /* (the editor's keys, in L mode) */
        ze.input = 1;
        ze_key(z);
        ze.input = 0;
        zi_show();
        return ZXA_WAIT_LP;
    }
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
    {
        zb_val v;
        uint32_t back = zo_pk2(SV_CH_ADD), ok = 1;
        if (ze.en && ze.eb[0] == 0xE2u) { zb_report(17); return 0; }   /* (H: STOP in INPUT) */
        if (zi.line) {
            v.str = 1; v.a = zb_str_new(ze.eb, ze.en); v.n = ze.en;
        } else {                        /* (an expression: tokenized above STKEND, evaluated there) */
            uint8_t tok[300];
            uint32_t m = zb_tokenize(ze.eb, ze.en, tok, sizeof tok), w = zo_pk2(SV_STKEND) + 16u, j;
            if (w + m + 100u > zo_pk2(SV_RAMTOP)) { zb_report(4); return 0; }   /* (4: Out of memory) */
            for (j = 0; j < m; j++) zo_po(w + j, tok[j]);
            zo_po2(SV_CH_ADD, w);
            if (zb_expr(&v, 0) || zb_peek_ch() != 0x0Du || v.str != zi.lv.str) ok = 0;
            zo_po2(SV_CH_ADD, back);
        }
        if (!ok) {                      /* (not a value of its kind: typed again) */
            zb.err = 0;
            zb.spn = 0;
            if (zi.lv.str) { ze.eb[0] = '"'; ze.eb[1] = '"'; ze.en = 2; ze.cur = 1; } else ze_clear();
            zi_show();
            return ZXA_WAIT_LP;
        }
        if (zb_assign(&zi.lv, &v)) return 0;
    }
    ze_clear();
    {
        uint32_t pc = zi_next();
        return pc;
    }
}

/* --------------------------------------------------------------------------------------- the statement loop --- */
static void zb_start_run(void)
{
    zb.run = 1;
    zb.phase = 0;
    zb.eol = 0;
    zb.usr_have = zb.usr_n = 0;
    zb.items = 0;
    zb.err = 0;
    zo_po(SV_NSPPC, 0xFF);
    zo_po(SV_ERR_NR, 0xFF);
    zb.stmt = zo_pk2(SV_CH_ADD);
}
static int zb_find_stmt(uint32_t line, uint32_t st)   /* to line's statement st (or the next line's first): 0, or 1 past the end */
{
    uint32_t found, p, n;
    if (!st) st = 1;                    /* (statement 0 is the first: NSPPC 0 from machine code, measured) */
    if (line == 0xFFFEu) {              /* (the command line itself: a loop within it) */
        zo_po2(SV_PPC, 0xFFFEu);
        zo_po2(SV_CH_ADD, zo_pk2(SV_E_LINE));
        for (n = 1; n < st; n++) {
            zb_skip_to(1);
            if (zb_ch() == 0x0Du) return 1;
            zb_next();
        }
        zo_po(SV_SUBPPC, st);
        return 0;
    }
    p = zb_line_run(line, &found);
    if (!p) return 1;
    if (!found) st = 1;
    zo_po2(SV_PPC, (uint32_t)zo_pk(p) << 8 | zo_pk(p + 1u));
    zo_po2(SV_NXTLIN, p + 4u + zo_pk2(p + 2u));
    zo_po2(SV_CH_ADD, p + 4u);
    for (n = 1; n < st; n++) {         /* (THEN starts a statement too, as SUBPPC counts them) */
        zb_skip_to(1);
        if (zb_ch() == 0x0Du) {         /* (fewer statements: the next line) */
            uint32_t nx = zo_pk2(SV_NXTLIN);
            if (zb_prog_end(nx)) return 1;
            zo_po2(SV_PPC, (uint32_t)zo_pk(nx) << 8 | zo_pk(nx + 1u));
            zo_po2(SV_NXTLIN, nx + 4u + zo_pk2(nx + 2u));
            zo_po2(SV_CH_ADD, nx + 4u);
            n = 0; st = 1;
            break;
        }
        zb_next();
    }
    zo_po(SV_SUBPPC, st);
    return 0;
}
static uint32_t zo_raise(z80_t *z, uint32_t code);
static uint32_t zb_line_next(z80_t *z, uint32_t next);
static uint32_t zb_step_next(z80_t *z, uint32_t next)   /* on to the next statement: next, or a report's pc */
{
    if (zb.err == 0 && zo_pk(SV_NSPPC) != 0xFFu) zb.then = 0;   /* (a jump in the THEN part goes) */
    if (!(zx.keys[0] & 1u) && !(zx.keys[7] & 1u))   /* BREAK (CAPS SHIFT + SPACE) between statements */
        return zo_raise(z, 21);
    if (zo_pk(SV_NSPPC) != 0xFFu) {     /* a jump */
        uint32_t l = zo_pk2(SV_NEWPPC), s = zo_pk(SV_NSPPC);
        zo_po(SV_NSPPC, 0xFF);
        if (zb_find_stmt(l, s)) return zo_raise(z, 0);
        return next;
    }
    if (zb.eol) {                       /* (the rest of the line passed over, its statement the line's last) */
        zb.eol = 0;
        zb.then = 0;
    } else if (zb.then) {               /* (IF ... THEN: the rest of the line its statements) */
        zb.then = 0;
        zo_po(SV_SUBPPC, zo_pk(SV_SUBPPC) + 1u);
        return next;
    } else {
        zb_skip_rest();
        if (zb_ch() == ':') {
            zb_next();
            zo_po(SV_SUBPPC, zo_pk(SV_SUBPPC) + 1u);
            return next;
        }
    }
    return zb_line_next(z, next);
}
static uint32_t zb_line_next(z80_t *z, uint32_t next)   /* a line's end: on to the next line, or the end's report */
{
    if (zo_pk2(SV_PPC) == 0xFFFEu) return zo_raise(z, zb.skip_for ? 18u : 0u);   /* (the command's end; I: FOR without
                                         * NEXT when its NEXT never came) */
    {
        uint32_t nx = zo_pk2(SV_NXTLIN);
        if (zb_prog_end(nx)) return zo_raise(z, zb.skip_for ? 18u : 0u);
        zo_po2(SV_PPC, (uint32_t)zo_pk(nx) << 8 | zo_pk(nx + 1u));
        zo_po(SV_SUBPPC, 1);
        zo_po2(SV_NXTLIN, nx + 4u + zo_pk2(nx + 2u));
        zo_po2(SV_CH_ADD, nx + 4u);
    }
    return next;
}
static uint32_t zb_stmt_ret(z80_t *z, uint32_t brk)   /* 0x1B76 (brk: BREAK first, L) / 0x1B7D: machine code going on
                                         * with the program (measured, black box): the statement it ran from left where
                                         * it stands, no replay; a jump set (NSPPC) taken, else the character at CH_ADD:
                                         * ':' the next statement, ENTER the next line, anything else C; SP, IY and the
                                         * interrupt left as the code has them */
{
    uint32_t c;
    zb.run = 1;
    zb.in_usr = 0;
    zb.usr_have = zb.usr_n = 0;
    zb.items = 0;
    zb.phase = 0;
    zb.err = 0;
    zb.then = zb.eol = 0;
    zb.burn = zb.cost = 0;
    zb.oqn = zb.oqi = 0;
    memset(&zo_sq, 0, sizeof zo_sq);
    if (brk && !(zx.keys[0] & 1u) && !(zx.keys[7] & 1u)) return zo_raise(z, 21);
    if (zo_pk(SV_NSPPC) != 0xFFu) {     /* a jump */
        uint32_t l = zo_pk2(SV_NEWPPC), s = zo_pk(SV_NSPPC);
        zo_po(SV_NSPPC, 0xFF);
        if (zb_find_stmt(l, s)) return zo_raise(z, 0);
        return ZXA_RUN_LP;
    }
    c = zb_peek_ch();
    if (c == ':') {
        zb_next();
        zo_po(SV_SUBPPC, zo_pk(SV_SUBPPC) + 1u);
        return ZXA_RUN_LP;
    }
    if (c != 0x0Du) return zo_raise(z, 12);
    return zb_line_next(z, ZXA_RUN_LP);
}
static uint32_t zo_sq_again(void)       /* the statement whose output stopped run again from its start, what it printed
                                         * passed over (whole characters, then the pieces of the one cut short) */
{
    zo_sq.skip = zo_sq.n;
    zo_sq.subskip = zo_sq.sub;
    zo_sq.n = zo_sq.pn = zo_sq.sub = 0;
    zo_sq.again = 1;
    zb.items = 0;
    zo_po2(SV_CH_ADD, zb.stmt);
    return ZXA_RUN_LP;
}
static uint32_t zo_lp_step(z80_t *z)    /* PH_LPRINT: the next row to the printer, its time spent with the interrupt off
                                         * (the original's); BREAK at every row: D; 0 when none is left */
{
    uint8_t row[32];
    uint32_t t, slow, last, c;
    if (!(zx.keys[0] & 1u) && !(zx.keys[7] & 1u)) {
        zo_lp.n = zo_lp.at = zo_lp.copy = zo_lp.run = zo_lp.again = zo_lp.back = 0;
        zb.phase = 0;
        zb.err = 0;
        z->iff1 = z->iff2 = 1;
        return zo_raise(z, 13);
    }
    if (zo_lp.copy) {                   /* (COPY: the screen's row now) */
        uint32_t y = zo_lp.copy - 1u;
        for (c = 0; c < 32u; c++)
            row[c] = (uint8_t)zo_pk(0x4000u + (((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | c));
        slow = y >= 174u;
        last = y == 175u;
        zo_lp.copy = last ? 0u : zo_lp.copy + 1u;
    } else if (zo_lp.at < zo_lp.n) {
        memcpy(row, zo_lp.row[zo_lp.at], 32u);
        last = zo_lp.end[zo_lp.at];
        slow = last || (zo_lp.at + 1u < zo_lp.n && zo_lp.end[zo_lp.at + 1u]);
        zo_lp.at++;
    } else {
        zo_lp.n = zo_lp.at = 0;
        return 0;
    }
    zxp_put((uint32_t)zx.frames * (uint32_t)zx.frame_t + (uint32_t)z->t, row);
    t = !zo_lp.run ? ZXP_RUN_FIRST : slow ? ZXP_RUN_SLOW : ZXP_PASS;
    if (last) t += ZXP_RUN_STOP;
    zo_lp.run = last ? 0u : zo_lp.run + 1u;
    z->iff1 = z->iff2 = 0;
    t = zo_spend(z, t);
    if (t) { zb.burn = t; return ZXA_BURN; }
    return ZXA_RUN_LP;
}
static uint32_t zb_step(z80_t *z, uint32_t next)   /* ZT_STMT: a statement (or its next step); the new pc */
{
    uint32_t pc = 0;
    if (zb.phase == PH_INPUT) {
        pc = zi_key(z);
        if (pc && !zb.err) return pc;
    } else if (zb.phase == PH_PLAY) {
        if (zp_frame(z) && !zb.err) return ZXA_WAIT_LP;
        zb.phase = 0;
    } else if (zb.phase == PH_BEEP) {
        zb.phase = 0;
    } else if (zb.phase == PH_SAVE_GAP) {   /* SAVE at the tape's own speed: the gap after the header, then the data */
        if (zb.wait && --zb.wait)
            return ZXA_WAIT_LP;
        return zb_ld_issue(z, zb.ld_start, zb.ld_len, 0xFF, PH_SAVE_DATA, 0);
    } else if (zb.phase == PH_PAUSE) {
        if (zb.wait != 0xFFFFFFFFu && zb.wait) zb.wait--;
        if (zb.wait && !(zb.ld_kind == 9u ? 0 : (zo_pk(SV_FLAGS) & 0x20u)))
            return ZXA_WAIT_LP;
        zb.phase = 0;
    } else if (zb.phase == PH_SCROLLQ) {   /* scroll?: N, SPACE or STOP report D; another key: on (SCR_CT a screenful,
                                         * the statement run again, what it printed passed over) */
        uint32_t k;
        if (!(zo_pk(SV_FLAGS) & 0x20u))
            return ZXA_WAIT_LP;
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        k = zo_pk(SV_LAST_K);
        zb.phase = 0;
        zo_chan_open(0);
        zo_cls_lower_rows(1);
        zo_chan_open(2);
        if (k == 'n' || k == 'N' || k == ' ' || k == 0xE2u) {
            memset(&zo_sq, 0, sizeof zo_sq);
            return zo_raise(z, 13);
        }
        zo_sq.ok = 1;
        return zo_sq_again();
    } else if (zb.phase == PH_LPRINT) {   /* the printer's rows (zo_lp), then on: the statement again, the report's
                                         * address, or the statement's end */
        pc = zo_lp_step(z);
        if (pc) return pc;
        zb.phase = 0;
        z->iff1 = z->iff2 = 1;
        if (zo_lp.again) { zo_lp.again = 0; return zo_sq_again(); }
        if (zo_lp.back) { pc = zo_lp.back; zo_lp.back = 0; return pc; }
    } else if (zb.phase == PH_LPWAIT) {   /* 128 BASIC's printer, nothing there: waiting till BREAK (L) */
        if ((zx.keys[0] & 1u) || (zx.keys[7] & 1u))
            return ZXA_WAIT_LP;
        zb.phase = 0;
        zb.err = 0;
        return zo_raise(z, 21);
    } else if (zb.phase == PH_DSAVE) {  /* (a disk write going on: zxdos.h) */
        pc = zb_p3_step();
        if (pc && !zb.err) return pc;
    } else if (zb.phase) {
        pc = zb_load_step(z);
        if (pc) return pc;
    } else {
        zb.stmt = zo_pk2(SV_CH_ADD);
        zb.usr_n = 0;
        zb.spn = 0;
        zb.val_ws = 0;
        if (!zo_sq.again && !zb.usr_have)
            zo_sq.n = 0;                /* (a statement's first run: its characters counted from 0) */
        zo_sq.again = 0;
        if (!zb.usr_have) {             /* (a statement: the original's time at least; a replay after USR adds) */
            zb.cost = 4500;
            zb.datadd0 = zo_pk2(SV_DATADD);
        } else
            zo_po2(SV_DATADD, zb.datadd0);   /* (a replay after USR: READ from where the statement began) */
        zo_po2(SV_DEFADD, 0);
        zb_temps();
        if (zb.skip_for) {              /* (a FOR past its limit: statements passed over to its NEXT, that one too) */
            if (zb_peek_ch() == 0xF3u) {
                zb_next();
                zb_skip_sp();
                if (zb_up(zb_ch()) == zb.skip_for) zb.skip_for = 0;
            }
            zb_skip_to(1);
            pc = 0;
        } else {
            zo_sq.live = 1;
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x84u);   /* (FLAGS bit 7: a line running, not its syntax checked, as
                                         * the original's; machine code asks it: 0x2530; bit 2 set as the original
                                         * keeps it, measured) */
            pc = zb_statement(z);
            zo_sq.live = 0;
            zb.cost += zo_sq.cost;
            zo_sq.cost = 0;
            if (zo_sq.ask == ZQ_SCROLL) {   /* (scroll? asked: the lower line says so, a key waited for; SCR_CT a
                                         * screenful already, as the original's) */
                zo_sq.ask = 0;
                zb.err = 0;
                zo_po(SV_SCR_CT, zo_upper_lines());
                zo_chan_open(0);
                zo_cls_lower_rows(1);
                zo_put('s'); zo_put('c'); zo_put('r'); zo_put('o'); zo_put('l'); zo_put('l'); zo_put('?');
                zo_chan_open(2);
                zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
                zb.phase = PH_SCROLLQ;
                return ZXA_WAIT_LP;
            }
            if (zo_sq.ask == ZQ_RS232) {   /* (a printer not there: the statement waits for BREAK) */
                zo_sq.ask = 0;
                zb.err = 0;
                zb.phase = PH_LPWAIT;
                return ZXA_WAIT_LP;
            }
        }
        if (zb.err == 0xFFFFu) {        /* USR: to the machine code, STACK-BC its return; BC its address, as the
                                         * original's (code that finds where it runs reads it) */
            zb.err = 0;
            zb.in_usr = 1;
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x40u);   /* (bit 6: USR's number evaluated, as the original leaves it) */
            {                           /* (the original's stack under the call, measured from a RANDOMIZE, PRINT, LET,
                                         * GO SUB and a command's USR: 1B76, the statement's five words, 10ED, FFFF, 3365,
                                         * then STACK-BC; A the address's low byte, F 54, DE STKEND, HL 2D2B: programs
                                         * decrypt with them; LET's five words are the default's here (DE above STKEND
                                         * by the statement's VAL strings in the work space, as measured), and brackets or an operation before USR
                                         * stack more words on the original) */
                static const uint16_t FR[2][9] = {
                    {0x1B76u, 0x1B52u, 0x1C10u, 0x1C85u, 0x0009u, 0x000Du, 0x10EDu, 0xFFFFu, 0x3365u},
                    {0x1B76u, 0x1FDBu, 0x1FEDu, 0x202Fu, 0x0053u, 0x000Du, 0x10EDu, 0xFFFFu, 0x3365u}};
                static const uint8_t OPC[13] = {'+', '-', '*', '/', '^', '=', '<', '>', 0xC7, 0xC8, 0xC9, 0xC5, 0xC6};
                static const uint16_t OPW[13] = {0x06CFu, 0x06C3u, 0x08C4u, 0x08C5u, 0x0AC6u, 0x05CEu, 0x05CDu, 0x05CCu,
                                                 0x05C9u, 0x05CAu, 0x05CBu, 0x02C7u, 0x03C8u};
                uint32_t s = zb.stmt, k, f, c, w;
                while (zo_pk(s) == ' ') s++;
                f = zo_pk(s) == 0xF5u;  /* (PRINT) */
                s = zo_pk2(SV_CH_ADD);  /* (the fifth word: the character after USR's operand, or the operation
                                         * waiting there as its priority and code: measured for each) */
                while (zo_pk(s) == ' ') s++;
                c = zo_pk(s); w = c;
                for (k = 0; k < 13u; k++) if (OPC[k] == c) w = OPW[k];
                for (k = 0; k < 9u; k++)
                    zo_push(z, k == 5u ? (uint16_t)w : FR[f][k]);
            }
            zo_push(z, ZA_STACK_BC);
            zb.usr_sp = z->sp.w;
            zb.usr_ppc = zo_pk2(SV_PPC);
            z->af.w = (uint16_t)(((zb.ld_start & 0xFFu) << 8) | 0x54u);
            z->hl2.w = 0x2758u;         /* (the other set as the expression's work leaves it, measured: HL' 2758, DE'
                                         * 369B; BC' 1721 after RUN, PRINT or not (another history leaves others: not
                                         * followed)) */
            z->de2.w = 0x369Bu;
            z->bc2.w = 0x1721u;
            z->de.w = (uint16_t)(zo_pk2(SV_STKEND) + zb.val_ws);
            z->hl.w = ZA_STACK_BC;
            z->bc.w = (uint16_t)zb.ld_start;
            return zb.ld_start;
        }
        if (zo_lp.at < zo_lp.n || zo_lp.copy) {   /* (rows for the printer: printed now, before a report too; a
                                         * statement stopped for room runs again after them) */
            zo_lp.again = zo_sq.ask == ZQ_PRINTER;
            zo_sq.ask = 0;
            zo_lp.back = 0;
            zb.phase = PH_LPRINT;
            return zo_lp_step(z);
        }
        if (pc && !zb.err) return pc;
    }
    if (zb.err) {
        uint32_t code = zb.err - 1u;
        zb.err = 0;
        return zo_raise(z, code);
    }
    if (zb.oqn) {                       /* (characters for a program's own channel: through it, then on) */
        zb.phase = PH_OUTQ;
        zb.oqi = 0;
        return zb_oq_next(z);
    }
    zb.items = 0;
    zb.usr_have = 0;
    {                                   /* its time: at once, or in BURN's loop with the interrupt going on */
        uint32_t c = zb.cost + zb.cost * 2u / 5u, r;   /* (x1.4: the measure against the original, specs/rom.md) */
        zb.cost = 0;
        r = zb_step_next(z, next);
        if (c > 7000u && r == next) { zb.burn = c; return ZXA_BURN; }
        c = zo_spend(z, c);
        if (c && r == next) { zb.burn = c; return ZXA_BURN; }   /* (the rest after the frame's interrupt) */
        return r;
    }
}

/* ---------------------------------------------------------------------------------------------- the reports --- */
static uint32_t zo_raise(z80_t *z, uint32_t code)   /* a report: ERR_NR, the machine stack at ERR_SP, its address */
{
    if (zx.rec_real)                     /* (a SAVE at its own speed broken off: not recorded, zxtape.h) */
        zx_tape_save_gone();
    zo_less = 0; zo_rnd_via = 0; zo_burn_ei = 0;
    zo_po(SV_ERR_NR, (code - 1u) & 0xFFu);
    z->sp.w = (uint16_t)zo_pk2(SV_ERR_SP);
    return zo_pop(z);
}
static uint32_t zo_report(z80_t *z)     /* MAIN-4: the report printed in the lower screen, then the editor */
{
    uint32_t code = (zo_pk(SV_ERR_NR) + 1u) & 0xFFu, ppc = zo_pk2(SV_PPC);
    if (zxp.on && !zo_lp_128() && zo_lp_col()) {   /* (the printer's line under way printed first, as the original's;
                                         * then here again) */
        zo_lp.n = zo_lp.at = zo_lp.copy = zo_lp.run = 0;
        (void)zo_lp_flush(1);
        zo_lp.again = 0;
        zo_lp.back = ZXA_MAIN_4;
        zb.phase = PH_LPRINT;
        return zo_lp_step(z);
    }
    {                                   /* (a key held at the report seen, not new: its repeat after REPDEL, as the
                                         * original's, whose report drops the key its interrupt took meanwhile; the
                                         * slots of keys let go while the interrupt was off freed first) */
        uint32_t k = zo_kb_main_now(), s;
        for (s = 0; s < 8u; s += 4u)
            if (zo_pk(SV_KSTATE + s) < 0x80u && zo_pk(SV_KSTATE + s) != k) {
                zo_po(SV_KSTATE + s, 0xFF);
                zo_po(SV_KSTATE + s + 1u, 0);
            }
        zo_keyboard();
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
    }
    if (zxp.on && !zo_lp_128()) {       /* (PR_CC at the buffer's start; P_POSN too after OK and STOP: measured) */
        zo_po2(SV_PR_CC, 0x5B00u);
        if (code == 0u || code == 9u) zo_po(SV_P_POSN, 33u);
    }
    zb.run = 0;
    zb.phase = 0;
    memset(&zo_sq, 0, sizeof zo_sq);
    zb.in_usr = 0;                      /* (a statement cut short leaves nothing behind) */
    zb.usr_have = zb.usr_n = 0;
    zb.oqn = zb.oqi = 0;
    zb.burn = zb.cost = 0;
    zb.then = 0;
    zb.skip_for = 0;
    zi.on = 0;
    zo_po(SV_DF_SZ, 2);
    zo_chan_open(0);
    zo_cls_lower_rows(1);               /* (the bottom line) */
    zo_po(SV_FLAGS, (zo_pk(SV_FLAGS) | 1u) & ~0xA0u);   /* (a key pressed before the report is not taken; bit 7: the
                                         * editor's, syntax) */
    if (code >= 64u)                    /* (+3DOS's errors: their words alone, as the +3's) */
        zo_print_str(code - 64u < 37u ? ZD_MSG[code - 64u] : "?");
    else {
        zo_print_char(code < 10u ? '0' + code : code >= 36u ? 'a' + code - 36u : 'A' + code - 10u);
        zo_print_char(' ');
        zo_print_str(code < 28u ? ZO_REPORT[code] : code >= 36u && code < 51u ? ZO_REPORT128[code - 36u] : "?");
    }
    zo_print_str(", ");
    zo_print_num(ppc >= 0xFFFEu ? 0u : ppc);
    zo_print_char(':');
    zo_print_num(zo_pk(SV_SUBPPC));
    if (code == 9u || code == 21u) {    /* (STOP, L: SUBPPC on to the next statement, CONTINUE from there, or from a jump
                                         * that was to be taken, NSPPC cleared; 0 OK leaves OLDPPC / OSPPC: measured) */
        zo_po(SV_SUBPPC, zo_pk(SV_SUBPPC) + 1u);
        if (zo_pk(SV_NSPPC) != 0xFFu) {
            zo_po2(SV_OLDPPC, zo_pk2(SV_NEWPPC));
            zo_po(SV_OSPPC, zo_pk(SV_NSPPC));
            zo_po(SV_NSPPC, 0xFF);
        } else {
            zo_po2(SV_OLDPPC, ppc);
            zo_po(SV_OSPPC, zo_pk(SV_SUBPPC));
        }
    } else if (code) {
        zo_po2(SV_OLDPPC, ppc);
        zo_po(SV_OSPPC, zo_pk(SV_SUBPPC));
    }
    zo_po(SV_ERR_NR, code < 28u ? (code - 1u) & 0xFFu : code >= 36u && code < 51u ? code - 8u : 0xFFu);   /* (kept while
                                         * the editor waits, as the original's: 48 BASIC's the code - 1, 0 OK 255; 128
                                         * BASIC's a-o 28-42; measured; +3DOS's not measured: 255) */
    zb_eline_set((const uint8_t *)"\r", 1);
    ze_clear();
    if (zm.cap) {                       /* (the Calculator: the value it printed, the next line to go on from) */
        uint32_t i;
        zm.cap = 0;
        for (i = 0; !code && i < zm.nres && i < sizeof ze.eb - 1u; i++)
            ze.eb[i] = zm.res[i];
        ze.en = ze.cur = i;
    }
    zb.shown = 1;
    z->sp.w = (uint16_t)zo_pk2(SV_ERR_SP);   /* (the report's address kept at ERR_SP) */
    zo_po2(z->sp.w, ZXA_MAIN_4);
    z->iff1 = z->iff2 = 1;
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~8u);   /* (K mode) */
    return ZXA_MAIN;
}

/* ------------------------------------------------------------------------------------- the calculator stack --- */
static int zo_stk_push(const zxn *v)
{
    uint32_t e = zo_pk2(SV_STKEND), i;
    if (e + 5u + 80u > zo_pk2(SV_RAMTOP)) return -1;
    for (i = 0; i < 5u; i++) zo_po(e + i, v->b[i]);
    zo_po2(SV_STKEND, e + 5u);
    return 0;
}
static int zo_stk_pop(zxn *v)
{
    uint32_t e = zo_pk2(SV_STKEND), i;
    if (e < zo_pk2(SV_STKBOT) + 5u) { zxn_from_int(0, v); return -1; }
    e -= 5u;
    for (i = 0; i < 5u; i++) v->b[i] = zo_pk(e + i);
    zo_po2(SV_STKEND, e);
    return 0;
}
/* a string on the calculator stack: its start (bytes 1-2) and length (3-4), as STK-STORE leaves A E D C B */
static void zo_str_of(const zxn *v, uint32_t *s, uint32_t *n) { *s = v->b[1] | (uint32_t)v->b[2] << 8; *n = v->b[3] | (uint32_t)v->b[4] << 8; }
static void zo_str_make(zxn *v, uint32_t s, uint32_t n)
{
    v->b[0] = 0; v->b[1] = (uint8_t)s; v->b[2] = (uint8_t)(s >> 8); v->b[3] = (uint8_t)n; v->b[4] = (uint8_t)(n >> 8);
}
static int zo_str_cmp(const zxn *x, const zxn *y)   /* the strings' order by their codes, a shorter one first: -1 0 1 */
{
    uint32_t xs, xn, ys, yn, i;
    zo_str_of(x, &xs, &xn); zo_str_of(y, &ys, &yn);
    for (i = 0; i < xn && i < yn; i++) {
        uint32_t a = zo_pk(xs + i), b = zo_pk(ys + i);
        if (a != b) return a < b ? -1 : 1;
    }
    return xn == yn ? 0 : xn < yn ? -1 : 1;
}
static int zo_str_room(uint32_t n, uint32_t *at)   /* n bytes in the work space (at STKBOT, the stack moved up): 4 */
{
    *at = zo_pk2(SV_STKBOT);
    if (zb_make_room(*at, n)) { zb.err = 0; return 4; }
    return 0;
}
static uint32_t zo_lit_b;               /* (the Z80's B while RST 28's literals run) */
static uint32_t zo_calc(z80_t *z)       /* RST 28: the literals after it, to end-calc (38); the address after */
{
    uint32_t a = zo_pop(z), n, lit = 0xFFFFu, rn = 43u;   /* (rn: R's steps, mod 128, measured: end-calc 41 (+2 the hand-over's), the
                                         * literals below; the others counted 0) */
    zxn x, y, r;
    zo_po(SV_BREG, z->bc.b.h);          /* (BREG: B at the call, fp-calc-2's literal and dec-jr-nz's count) */
    zo_lit_b = z->bc.b.h;               /* (B through the literals: the comparisons read it) */
    for (n = 0; n < 4096u; n++) {
        uint32_t op = lit != 0xFFFFu ? lit : zo_pk(a++);
        int rc = 0;
        lit = 0xFFFFu;
        {
            static const uint8_t K_R[5] = {113, 58, 4, 69, 14};
            if (op >= 0xA0u && op <= 0xA4u) rn += K_R[op - 0xA0u];
            else if (op >= 0xC0u && op <= 0xC5u) rn += 78u;
            else if (op >= 0xE0u && op <= 0xE5u) rn += 75u;
            else if (op == 0x01u) rn += 74u;
            else if (op == 0x02u) rn += 32u;
            else if (op == 0x31u) rn += 54u;
            else if (op == 0x1Bu) rn += 87u;
            else if (op == 0x3Bu) rn += 24u;
        }
        if (op == 0x38u) break;
        if (op == 0x3Bu) { lit = zo_pk(SV_BREG); zo_lit_b = lit; continue; }   /* fp-calc-2: BREG's literal (B it too) */
        if (op >= 0xA0u && op <= 0xA4u) {   /* the constants: 0, 1, 1/2, pi/2, 10 */
            static const uint8_t K[5][5] = {{0, 0, 0, 0, 0}, {0, 0, 1, 0, 0}, {0x80, 0, 0, 0, 0},
                                             {0x81, 0x49, 0x0F, 0xDA, 0xA2}, {0, 0, 10, 0, 0}};
            uint32_t i; for (i = 0; i < 5u; i++) r.b[i] = K[op - 0xA0u][i];
            zo_stk_push(&r);
            continue;
        }
        if (op >= 0xC0u && op <= 0xC5u) {   /* st-mem n: the top into the memory (MEM's 6 numbers), kept */
            uint32_t m = zo_pk2(SV_MEM) + (op - 0xC0u) * 5u, e = zo_pk2(SV_STKEND) - 5u, i;
            for (i = 0; i < 5u; i++) zo_po(m + i, zo_pk(e + i));
            continue;
        }
        if (op >= 0xE0u && op <= 0xE5u) {   /* get-mem n */
            uint32_t m = zo_pk2(SV_MEM) + (op - 0xE0u) * 5u, i;
            for (i = 0; i < 5u; i++) r.b[i] = zo_pk(m + i);
            zo_stk_push(&r);
            continue;
        }
        switch (op) {
        case 0x01: zo_stk_pop(&y); zo_stk_pop(&x); zo_stk_push(&y); zo_stk_push(&x); break;   /* exchange */
        case 0x02: zo_stk_pop(&x); break;                                                    /* delete */
        case 0x03: zo_stk_pop(&y); zo_stk_pop(&x); rc = zxn_sub(&r, &x, &y); zo_stk_push(&r);
            if (!x.b[0] && !y.b[0]) rn += 5u;   /* (two small integers: R's step measured; others not counted) */
            break;
        case 0x04: zo_stk_pop(&y); zo_stk_pop(&x); rc = zxn_mul(&r, &x, &y); zo_stk_push(&r);
            if (!rc && !x.b[0] && !y.b[0] && !r.b[0]) {   /* (small integers, the product too: R 91 steps and 2 a 1 bit of
                                         * the first one's size, measured) */
                uint32_t v = (uint32_t)x.b[2] | (uint32_t)x.b[3] << 8, k = 91u;
                if (x.b[1]) v = (65536u - v) & 0xFFFFu;
                while (v) { k += 2u * (v & 1u); v >>= 1; }
                rn += k;
            }
            break;
        case 0x05: zo_stk_pop(&y); zo_stk_pop(&x); rc = zxn_div(&r, &x, &y); zo_stk_push(&r); break;
        case 0x0F: zo_stk_pop(&y); zo_stk_pop(&x); rc = zxn_add(&r, &x, &y); zo_stk_push(&r);
            if (!x.b[0] && !y.b[0]) rn += 68u;  /* (two small integers: R's step measured; others not counted) */
            break;
        case 0x1B: zo_stk_pop(&x); zxn_neg(&x); zo_stk_push(&x); break;                      /* negate */
        case 0x27: zo_stk_pop(&x); rc = zxn_int(&r, &x); zo_stk_push(&r); break;             /* int */
        case 0x29: case 0x2A: {                                                              /* sgn, abs */
            zxn_u u;
            zo_stk_pop(&x); zxn_unpack(&x, &u);
            if (op == 0x29u) zxn_from_int(!u.m ? 0 : u.s ? -1 : 1, &x); else if (u.s) zxn_neg(&x);
            zo_stk_push(&x);
            break;
        }
        case 0x31: zo_stk_pop(&x); zo_stk_push(&x); zo_stk_push(&x); break;                  /* duplicate */
        case 0x06: zo_stk_pop(&y); zo_stk_pop(&x); rc = zxn_pow(&r, &x, &y); zo_stk_push(&r); break;   /* to-power */
        case 0x1F: case 0x20: zo_stk_pop(&x); rc = zxn_sin_cos(&r, &x, op == 0x20u); zo_stk_push(&r); break;
        case 0x21: zo_stk_pop(&x); rc = zxn_tan(&r, &x); zo_stk_push(&r); break;
        case 0x22: zo_stk_pop(&x); rc = zxn_asn(&r, &x); zo_stk_push(&r); break;
        case 0x23: zo_stk_pop(&x); rc = zxn_acs(&r, &x); zo_stk_push(&r); break;
        case 0x24: zo_stk_pop(&x); rc = zxn_atn(&r, &x); zo_stk_push(&r); break;
        case 0x25: zo_stk_pop(&x); rc = zxn_ln(&r, &x); zo_stk_push(&r); break;
        case 0x26: zo_stk_pop(&x); rc = zxn_exp(&r, &x); zo_stk_push(&r); break;
        case 0x28: zo_stk_pop(&x); rc = zxn_sqrt(&r, &x); zo_stk_push(&r); break;
        case 0x3A: {                    /* truncate (toward zero) */
            zxn_u u;
            zo_stk_pop(&x); zxn_unpack(&x, &u);
            if (u.s) { zxn_neg(&x); zxn_int(&r, &x); zxn_neg(&r); } else zxn_int(&r, &x);
            zo_stk_push(&r);
            break;
        }
        case 0x33: a += (uint32_t)(int8_t)zo_pk(a); break;                                   /* jump */
        case 0x00: {                                                                         /* jump-true */
            zxn_u u; int8_t d = (int8_t)zo_pk(a);
            zo_stk_pop(&x); zxn_unpack(&x, &u);
            a = u.m ? a + (uint32_t)d : a + 1u;
            break;
        }
        case 0x36: case 0x37: {                                                              /* less-0, greater-0 */
            zxn_u u;
            zo_stk_pop(&x); zxn_unpack(&x, &u);
            zxn_from_int(op == 0x36u ? (u.m && u.s) : (u.m && !u.s), &x);
            zo_stk_push(&x);
            break;
        }
        case 0x34: {                    /* stk-data: the compact form (its exponent byte, 1-4 mantissa bytes) */
            uint32_t b0 = zo_pk(a++), len = (b0 >> 6) + 1u, ex = b0 & 0x3Fu, i;
            if (!ex) ex = zo_pk(a++);
            r.b[0] = (uint8_t)(ex + 0x50u);
            for (i = 0; i < 4u; i++) r.b[1u + i] = i < len ? zo_pk(a++) : 0;
            zo_stk_push(&r);
            break;
        }
        case 0x07: case 0x08: {         /* or (x OR y: 1 when y, else x), no-&-no (x AND y: x when y, else 0) */
            zxn_u u;
            zo_stk_pop(&y); zo_stk_pop(&x); zxn_unpack(&y, &u);
            if (op == 0x07u) { if (u.m) zxn_from_int(1, &x); } else if (!u.m) zxn_from_int(0, &x);
            zo_stk_push(&x);
            break;
        }
        case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E:   /* the comparisons: 1 or 0 */
        case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: {
            /* (measured: the literal's own number does not count, B's low four bits do (fp-calc-2 sets B to it): 9-E the
             * numbers' <= >= <> > < =, 1-6 the strings', 0 F the numbers' =, 7 8 the strings'; a number on the strings'
             * way is read as a string's place and length) */
            int c, t;
            uint32_t nb = zo_lit_b & 0x0Fu, str = nb >= 1u && nb <= 8u, k = str ? (nb > 6u ? 6u : nb) : nb >= 9u ? nb - 8u : 6u;
            if (k > 6u) k = 6u;
            zo_stk_pop(&y); zo_stk_pop(&x);
            c = str ? zo_str_cmp(&x, &y) : zxn_cmp(&x, &y);
            if (!str && !c && !x.b[0] && !y.b[0] && x.b[1] != y.b[1])   /* (two small integer forms whose sign bytes differ,
                                         * a string's place read as a number: the difference neither 0, above nor below 0;
                                         * <= >= <> 1, > < = 0: measured) */
                t = k <= 3u;
            else
                t = k == 1u ? c <= 0 : k == 2u ? c >= 0 : k == 3u ? c != 0 : k == 4u ? c > 0 : k == 5u ? c < 0 : c == 0;
            zxn_from_int(t, &r); zo_stk_push(&r);
            break;
        }
        case 0x10: {                    /* str-&-no: the string AND a number: it when the number, else empty */
            zxn_u u;
            uint32_t s, l;
            zo_stk_pop(&y); zo_stk_pop(&x); zxn_unpack(&y, &u); zo_str_of(&x, &s, &l);
            if (!u.m) zo_str_make(&x, s, 0);
            zo_stk_push(&x);
            break;
        }
        case 0x17: {                    /* strs-add: the two strings joined, in the work space */
            uint32_t xs, xl, ys, yl, at, i;
            zo_stk_pop(&y); zo_stk_pop(&x); zo_str_of(&x, &xs, &xl); zo_str_of(&y, &ys, &yl);
            if ((rc = zo_str_room(xl + yl, &at)) != 0) break;
            if (xs >= at) xs += xl + yl;    /* (strings in the moved part moved with it) */
            if (ys >= at) ys += xl + yl;
            for (i = 0; i < xl; i++) zo_po(at + i, zo_pk(xs + i));
            for (i = 0; i < yl; i++) zo_po(at + xl + i, zo_pk(ys + i));
            zo_str_make(&r, at, xl + yl); zo_stk_push(&r);
            break;
        }
        case 0x1C: case 0x1E: {         /* code (the first character's, 0 when empty), len */
            uint32_t s, l;
            zo_stk_pop(&x); zo_str_of(&x, &s, &l);
            zxn_from_int(op == 0x1Eu ? (int32_t)l : l ? zo_pk(s) : 0, &r); zo_stk_push(&r);
            break;
        }
        case 0x2B: case 0x2C: {         /* peek, in: the address or port (report B out of 0-65535) */
            int32_t v;
            zo_stk_pop(&x);
            if (zxn_to_int(&x, &v) || v < 0 || v > 65535) { rc = 11; break; }
            zxn_from_int(op == 0x2Bu ? zo_pk((uint32_t)v) : (int32_t)(zx_in_xip(zx.cpu.t, (uint32_t)v) & 0xFFu), &r);
            zo_stk_push(&r);
            break;
        }
        case 0x2F: {                    /* chr$: a one-character string in the work space (report B past 0-255) */
            int32_t v;
            uint32_t at;
            zo_stk_pop(&x);
            if (zxn_to_int(&x, &v) || v < 0 || v > 255) { rc = 11; break; }
            if ((rc = zo_str_room(1u, &at)) != 0) break;
            zo_po(at, (uint8_t)v);
            zo_str_make(&r, at, 1u); zo_stk_push(&r);
            break;
        }
        case 0x30: {                    /* not: 1 for 0, else 0 */
            zxn_u u;
            zo_stk_pop(&x); zxn_unpack(&x, &u);
            zxn_from_int(!u.m, &r); zo_stk_push(&r);
            break;
        }
        case 0x32: {                    /* n-mod-m: n m -> n MOD m, INT (n / m) */
            zxn q, qi, p;
            zo_stk_pop(&y); zo_stk_pop(&x);
            if ((rc = zxn_div(&q, &x, &y)) != 0) break;
            zxn_int(&qi, &q);
            if ((rc = zxn_mul(&p, &qi, &y)) != 0) break;
            if ((rc = zxn_sub(&r, &x, &p)) != 0) break;
            zo_stk_push(&r); zo_stk_push(&qi);
            break;
        }
        case 0x35: {                    /* dec-jr-nz: BREG down, the jump while it is not 0 */
            uint32_t b = (zo_pk(SV_BREG) - 1u) & 0xFFu;
            zo_po(SV_BREG, b);
            zo_lit_b = b;               /* (B follows the count: the comparisons after it and B at the end read it; measured) */
            a = b ? a + (uint32_t)(int8_t)zo_pk(a) : a + 1u;
            break;
        }
        case 0x3D: {                    /* re-stack: a small integer in the full form */
            zxn_u u;
            zo_stk_pop(&x);
            if (!x.b[0] && (x.b[2] || x.b[3])) {   /* (the small integer form: 0, sign, low, high, 0) */
                int32_t v = (int32_t)(x.b[2] | (uint32_t)x.b[3] << 8);
                if (x.b[1]) v -= 65536;
                zxn_from_int(v, &r);
                zxn_unpack(&r, &u);
                (void)u;
                x = r;
                if (!x.b[0]) {          /* (zxn_from_int keeps small integers small: make the full form) */
                    uint32_t m = (uint32_t)(v < 0 ? -v : v), e = 0x80u + 16u;
                    while (!(m & 0x8000u)) { m <<= 1; e--; }
                    x.b[0] = (uint8_t)e; x.b[1] = (uint8_t)(((m >> 8) & 0x7Fu) | (v < 0 ? 0x80u : 0u)); x.b[2] = (uint8_t)m;
                    x.b[3] = 0; x.b[4] = 0;
                }
            }
            zo_stk_push(&x);
            break;
        }
        default: rc = 0; break;         /* (the rest: series, constants, e-to-fp, get-argt, val, val$, str$, usr, read-in:
                                         * not yet) */
        }
        if (rc) return zo_raise(z, (uint32_t)rc);
    }
    {
        uint32_t e = zo_pk2(SV_STKEND);
        z->de.w = (uint16_t)e;
        z->hl.w = (uint16_t)(e - 5u);
        z->bc.b.h = (uint8_t)zo_lit_b;  /* (B as the literals left it: dec-jr-nz's count; measured) */
        z->bc.b.l = (uint8_t)(e >> 8);  /* (C STKEND's high byte, A 33, F 65 whatever the literals: measured; a
                                         * protection uses the calculator so) */
        z->af.w = 0x3365u;
    }
    zo_cost(z, (rn & 0x7Fu) * 8u, rn & 0x7Fu);   /* (the time about 8 T-states a step: an estimate, not measured) */
    return a;
}

/* ----------------------------------------------------------------------------------------- the hand-overs --- */
static void zxos_init(z80_t *z)         /* the system set up: RAM cleared, the variables, the channels, the editor */
{
    static const uint8_t CH[21] = {0xF4, 0x09, 0xA8, 0x10, 'K', 0xF4, 0x09, 0xC4, 0x15, 'S',
                                   0x81, 0x0F, 0xC4, 0x15, 'R', 0xF4, 0x09, 0xC4, 0x15, 'P', 0x80};
    static const uint8_t ST[14] = {1, 0, 6, 0, 11, 0, 1, 0, 1, 0, 6, 0, 16, 0};   /* streams -3..3 */
    uint32_t top = zx.kind == ZXK_16K ? 0x7FFFu : 0xFFFFu, a, i, prog = SV_CHINFO + 21u, keep = zxos.pending;
    uint32_t ramtop = keep ? zo_pk2(SV_RAMTOP) : top - 168u, udg = keep ? zo_pk2(SV_UDG) : top - 167u;
    zxos.pending = 0;
    zxos.key = 0xFFu;                   /* (no key taken yet) */
    if (keep) top = zo_pk2(SV_P_RAMT);
    {                                   /* (RAM cleared a page at a time: the sound's half waits for it) */
        uint32_t end = (keep ? ramtop : top) + 1u, p;
        for (p = 1; p < 4u && (p << 14) < end; p++)
            memset(zx.wr[p], 0, ((p + 1u) << 14 <= end ? (p + 1u) << 14 : end) - (p << 14));
    }
    (void)a;
    zo_po2(SV_P_RAMT, top);
    zo_po2(SV_UDG, udg);
    if (!keep)
        for (i = 0; i < 168u; i++)      /* (the user's graphics: A-U's glyphs at the start) */
            zo_po(udg + i, zo_pk(0x3C00u + 'A' * 8u + i));
    zo_po2(SV_RAMTOP, ramtop);
    for (i = 0; i < 8u; i++) zo_po(SV_KSTATE + i, i == 0u || i == 4u ? 0xFFu : 0u);
    zo_po(SV_REPDEL, 35); zo_po(SV_REPPER, 5);
    zo_po2(SV_CHARS, 0x3C00u);
    zo_po(SV_RASP, 0x40); zo_po(SV_PIP, 0);
    zo_po(SV_ERR_NR, zb_128() ? 0xFFu : 0u);   /* (48 BASIC's start 0, the 128's menu 255: measured) */
    zo_po2(SV_CHANS, SV_CHINFO);
    for (i = 0; i < 21u; i++) zo_po(SV_CHINFO + i, CH[i]);
    for (i = 0; i < 38u; i++) zo_po(SV_STRMS + i, i < 14u ? ST[i] : 0u);
    zo_po2(SV_PROG, prog); zo_po2(SV_VARS, prog); zo_po(prog, 0x80);
    zo_po2(SV_E_LINE, prog + 1u); zo_po(prog + 1u, 0x0D); zo_po(prog + 2u, 0x80);
    zo_po2(SV_K_CUR, prog + 1u); zo_po2(SV_CH_ADD, prog + 1u);
    zo_po2(SV_WORKSP, prog + 3u); zo_po2(SV_STKBOT, prog + 3u); zo_po2(SV_STKEND, prog + 3u);
    zo_po2(SV_DATADD, prog - 1u);
    zo_po2(SV_MEM, SV_MEMBOT);
    zo_po(SV_ATTR_P, 0x38); zo_po(SV_ATTR_T, 0x38); zo_po(SV_BORDCR, 0x38);
    zo_po(SV_DF_SZ, 2); zo_po(SV_NSPPC, 0xFF);
    zo_po(SV_P_POSN, 33); zo_po2(SV_PR_CC, 0x5B00u);   /* (the printer's buffer empty, as the original's start leaves it) */
    zo_po(SV_FLAGS, 4); zo_po(SV_FLAGS2, 0); zo_po(SV_MODE, 0);   /* (FLAGS bit 2 set: the original's 0C after its start) */
    zo_po2(SV_NMIADD, 0);
    z->t = zx_out_xip(z->t, 0xFEu, 7);
    memset(&zb, 0, sizeof zb);
    memset(&ze, 0, sizeof ze);
    memset(&zf, 0, sizeof zf);
    memset(&zt_pr, 0, sizeof zt_pr);
    zb_clear(z, 0);
    if (!keep) zr_format();             /* (a 128K: its RAM disk empty) */
    z->iy.w = 0x5C3Au;
    z->im = 1;
    z->i = 0x3F;
    z->iff1 = z->iff2 = 1;
    z->af2.w = 0x0044u;                 /* (the alternate registers as the original's start leaves them, measured: programs
                                         * that read them before setting them find these, AF' a loader's EX AF,AF' too) */
    if (zb_128()) { z->bc2.w = 0x0A1Au; z->de2.w = 0x0007u; z->hl2.w = 0xFFFFu; }
    else { z->bc2.w = 0x174Bu; z->de2.w = 0x0006u; z->hl2.w = 0x107Fu; }
    zo_chan_open(2);
    zo_cls();
    zd.def = zx_fdc.present ? 'A' : 'T';   /* (the +2A / +3: LOAD and SAVE on drive A with a disk in, else the tape) */
    zd.mounted = 0;
    zm_copyright();
    memset(&zm, 0, sizeof zm);
    zm.held = 1;
    if (zb_128())                       /* (a 128K-class machine: its menu, at a start and after NEW) */
        zm_open_main();
}
static void zo_cost(z80_t *z, uint32_t t, uint32_t n);
static uint32_t zo_get_char(z80_t *z, uint32_t t, uint32_t n)   /* RST 18 / 20 (measured): the character at CH_ADD, the
                                         * codes below 21 but ENTER passed over (10-15 with a value, 16 17 with two);
                                         * HL and CH_ADD at it, A it, F CP 21's (ENTER: CP 0D's); t, n the time and R of a
                                         * character at once, ENTER 12 / 2 more, a code passed over 148 / 15, 10-15 213 /
                                         * 24, 16 17 214 / 25, 18-20 164 / 18 */
{
    uint32_t a = zo_pk2(SV_CH_ADD), c;
    for (;;) {
        c = zo_pk(a);
        if (c >= 0x21u || c == 0x0Du) break;
        if (c >= 0x18u) { t += 164u; n += 18u; a += 1u; }
        else if (c >= 0x16u) { t += 214u; n += 25u; a += 3u; }
        else if (c >= 0x10u) { t += 213u; n += 24u; a += 2u; }
        else { t += 148u; n += 15u; a += 1u; }
        a &= 0xFFFFu;
    }
    zo_po2(SV_CH_ADD, a);
    z->hl.w = (uint16_t)a;
    z->af.b.h = (uint8_t)c;
    if (c == 0x0Du) { z->af.b.l = 0x4Au; t += 12u; n += 2u; }
    else {
        uint32_t r = (c - 0x21u) & 0xFFu;
        z->af.b.l = (uint8_t)((r & 0x80u) | (r ? 0u : 0x40u) | 0x20u | ((c & 0x0Fu) < 1u ? 0x10u : 0u) | (((c ^ 0x21u) & (c ^ r) & 0x80u) ? 0x04u : 0u) | 0x02u);
    }
    zo_cost(z, t, n);
    return zo_pop(z);
}
#include "zx/zxtrd.h"                   /* (ZX/FM's own TR-DOS: the Beta 128's ROM's hand-overs) */

/* the original's entry points programs call (the census of programs run on the original ROMs: specs/rom.md "Entry
 * points"), each as measured there as a black box: the registers and flags it leaves, the memory it changes, its
 * T-states and fetches (R), the call and its RET included; zo_spend and R take them past the hand-over's own (ED 0F:
 * 8 T-states, 2 fetches) */
static uint32_t zo_in(z80_t *z, uint32_t port) { return zx_in_xip(z->t, port) & 0xFFu; }   /* (a port read as the CPU's) */
static uint8_t zo_by_hook;              /* (the entry came by its address, zxos_hook: no hand-over's own time to count off) */
static uint32_t zo_left;                /* (an entry's time past the frame's end: spent in BURN_RET's loop, the interrupts
                                         * taken there as in the original's routine) */
static uint32_t zo_burn;                /* (BURN_RET's: what is still to spend) */
static void zo_cost(z80_t *z, uint32_t t, uint32_t n)
{
    uint32_t bt = zo_by_hook ? 0u : 8u, bn = zo_by_hook ? 0u : 2u;
    if (zo_less) { uint32_t k = zo_less < t ? zo_less : t; t -= k; zo_less -= k; }
    zo_left = zo_spend(z, t - bt);
    z->r = (uint8_t)(z->r + n - bn);
}
static uint32_t zo_then(z80_t *z, uint32_t pc)   /* an entry's next pc: its time not all spent, BURN_RET's loop first (the
                                         * return address pushed back for it) */
{
    if (!zo_left)
        return pc;
    zo_burn = zo_left;
    zo_left = 0;
    z->sp.w = (uint16_t)(z->sp.w - 2u);
    zo_po2(z->sp.w, pc);
    return ZXA_BURN_RET;
}
static uint32_t zo_szp(uint32_t v) { v &= 0xFFu; return (v & 0xA8u) | (v ? 0u : 0x40u) | (zo_parity(v) ? 0x04u : 0u); }
/* RST 10 through PRINT-OUT as the original's (measured): BC DE HL kept; A the attribute written, F BIT 0,(TV_FLAG)'s
 * (0x5C the upper screen, 0x18 the lower), for a character printed; ENTER and PO-RIGHT A 0; BACKSPACE A the new column;
 * a control code A itself; a keyword with no space after it A 0 and carry set; the T-states and fetches of the plain
 * cases (no scroll, P_FLAG and MASK_T clear) as measured */
static uint8_t zo_after_enter;          /* (the last character RST 10 printed was ENTER) */
static void zo_rst10(z80_t *z, uint32_t operand)
{
    /* (a control's numbers, measured on the original in both screens: R's steps, A and F; their time taken as the
     * characters' about 19 T-states a step, not measured. AT's column: R's step by the row, mod 128) */
    static const uint8_t AT_N[22] = {104, 104, 114, 99, 28, 13, 62, 47, 16, 49, 18, 43, 12, 37, 126, 23, 32, 105, 114, 59, 60, 5};
    /* (TAB's column: R's step by the spaces it prints, mod 128, measured from column 0 in each screen) */
    static const uint8_t TAB_L[32] = {41, 75, 44, 13, 110, 79, 48, 17, 114, 83, 52, 21, 118, 87, 56, 25, 122, 91, 60, 29, 126, 95, 64, 25, 122, 91, 60, 29, 126, 95, 64, 33};
    static const uint8_t TAB_U[32] = {37, 58, 21, 112, 75, 38, 1, 92, 55, 18, 109, 72, 35, 126, 89, 52, 15, 106, 69, 32, 123, 86, 49, 12, 95, 58, 21, 112, 75, 38, 1, 92};
    uint32_t c = z->af.b.h, lo = zo_pk(SV_TV_FLAG) & 1u, f = lo ? 0x18u : 0x5Cu, a = 0, t = 0, n = 0, y, x;
    uint32_t d0 = zo_pk(SV_DF_SZ), d, gt = 0, gn = 0, out0 = zo_pk2(zo_pk2(SV_CURCHL)), ctl = zo_pk(SV_TVDATA);
    uint32_t p1 = zo_pk(SV_TVDATA + 1u), x0, y0, xpre, enter = zo_after_enter;
    zo_pos(&y0, &x0);
    xpre = x0;
    zo_after_enter = !operand && c == 13u;
    zo_last_attr = 0;
    zo_print_char(c);
    {                                   /* (where it went: a line's first character leaves the position at column 1) */
        uint32_t y1, x1;
        zo_pos(&y1, &x1);
        x0 = x1 == 1u ? 0u : 1u;
    }
    if (c == 13u && !operand && zo_lp_ch() && !zo_lp_128()) {   /* (ENTER with FLAGS bit 1 set, whatever the channel: the
                                         * printer's line, as the original's (measured): AF 0018, BC DE HL kept, the
                                         * interrupts off, then enabled; a run of 8 rows on the printer, without one
                                         * 9,534 T-states and nothing changed) */
        z->af.w = 0x0018u;
        z->iff1 = z->iff2 = 0;
        zo_cost(z, zxp.on ? 2787253u : 9534u, zxp.on ? 23u : 101u);
        if (zo_left) zo_burn_ei = 1;
        else z->iff1 = z->iff2 = 1;
        return;
    }
    for (d = d0; d < zo_pk(SV_DF_SZ) && d < 23u; d++) {   /* (the lower screen grown: each line's time as 0x0A9B's and
                                         * 0x0A4F's, measured) */
        gt += d == 2u ? 22165u : 27494u + 6048u * (d - 3u);
        gn += d == 2u ? 10u : 249u + 64u * (d - 3u);
    }
    if (operand) {
        a = c;
        if (out0 == ZA_PO_TV_1) { f = 0x0Cu; n = 19u; }   /* (AT's or TAB's first number) */
        else if (ctl == 0x16u) {        /* (AT's column: the upper screen a constant step, the lower one's by the row) */
            if (lo) { f = 0x18u; n = p1 < 22u ? AT_N[p1] : 13u; }
            else { f = 0x5Cu; n = 88u; }
        }
        else if (ctl == 0x17u) {
            uint32_t k = ((p1 | c << 8) - xpre) & 31u;
            if ((p1 | c << 8) & 31u) { a = zo_last_attr; f = 0x42u; } else { a = 0; f = 0x54u; }
            n = (uint32_t)((lo ? TAB_L[k] : TAB_U[k]) + 126u) & 0x7Fu;   /* (less the hand-over's two, added below) */
        }
        else if (ctl >= 0x10u && ctl <= 0x15u) {   /* (INK PAPER FLASH BRIGHT INVERSE OVER's number) */
            static const uint8_t CA[6] = {0x10, 0x40, 0x80, 0x40, 0x04, 0x01}, CN[6] = {70, 74, 62, 64, 50, 47};
            uint32_t k = ctl - 0x10u;
            a = CA[k]; f = 0x44u; n = CN[k];
            if (k < 2u && c == 8u) n += 3u;
            else if (k < 2u && c == 9u) { n += k ? 8u : 7u; f = 0; }
            else if ((k == 2u || k == 3u) && c == 8u) { n -= 2u; f = k == 2u ? 0x80u : 0; }
            else if (k >= 4u && c) f = 0;
        }
        n += 2u;                        /* (the hand-over's own two) */
        t = n * 19u;
    } else if (c == 13u || c == 9u) { a = 0; t = c == 13u ? (lo ? 1458u : 1272u) : (lo ? 1765u : 1677u); n = c == 13u ? (lo ? 168u : 148u) : (lo ? 105u : 97u); }
    else if (c == 8u) { zo_pos(&y, &x); a = x; t = lo ? 922u : 796u; n = lo ? 105u : 92u; }
    else if (c == 6u) { a = zo_last_attr; f = 0x42u; }
    else if (c >= 16u && c <= 23u) { a = c; t = c >= 22u ? (lo ? 592u : 512u) : (lo ? 580u : 500u); n = c >= 22u ? (lo ? 62u : 54u) : (lo ? 61u : 53u); }
    else if ((c >= 0xA5u && c <= 0xA7u) || (c >= 0xC7u && c <= 0xC9u)) { a = 0; f |= 1u; }
    else {
        a = zo_last_attr;
        if (c == ' ') { t = lo ? 1587u : 1508u; n = lo ? 87u : 81u; }
        else if (c >= 0x80u && c <= 0x8Fu) { t = lo ? 2035u : 1918u; n = lo ? 146u : 136u; }
        else if (c >= 0x90u && c <= 0xA4u) { t = lo ? 1627u : 1545u; n = lo ? 91u : 85u; }
        else if (c >= 0x21u && c <= 0x7Fu) { t = lo ? 1571u : 1498u; n = lo ? 85u : 79u; }
        if (t && !x0) {                 /* (a line's first character, measured: R 54 steps more in the upper screen; 61 in
                                         * the lower one, 71 there after ENTER; the time as the steps') */
            uint32_t e = !lo ? 54u : enter ? 71u : 61u;
            n += e; t += e * 19u;
        }
    }
    z->af.b.h = (uint8_t)a;
    z->af.b.l = (uint8_t)f;
    if (!operand && c >= 0x20u && !zo_lp_ch()) {   /* (a character: the other set's BC the new position, DE its
                                         * attribute, measured) */
        z->bc2.w = (uint16_t)(zo_pk2(lo ? SV_SPOSNL : SV_S_POSN) - (lo ? 0x100u : 0u));
        z->de2.w = (uint16_t)a;
    }
    if (t && !operand) {                /* (temporary colours, measured: OVER 1 a step less, INK 9 four more, PAPER 9
                                         * five; INVERSE, FLASH 8, BRIGHT 8, INK 8 none; the time as the steps') */
        uint32_t pf = zo_pk(SV_P_FLAG);
        if (pf & 0x01u) { n -= 1u; t -= 19u; }
        if (pf & 0x10u) { n += 4u; t += 4u * 19u; }
        if (pf & 0x40u) { n += 5u; t += 5u * 19u; }
    }
    if (t)
        zo_cost(z, t + gt, n + gn);
}
static void zo_cl_all(z80_t *z)         /* CL-ALL (measured): the screen cleared (ATTR_P above, BORDCR below), S open, both
                                         * positions home, TV_FLAG bit 5 set; AF 005C, BC 1821, DE 0, HL 4000 */
{
    zo_cls();
    zo_chan_open(2);
    zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) | 0x20u);
    zo_po2(SV_ECHO_E, 0x1721u); zo_po2(SV_SPOSNL, 0x1721u);
    zo_po2(SV_DF_CCL, 0x4000u | (((16u - 0x17u - zo_pk(SV_DF_SZ)) & 0x18u) << 8) | (((16u - 0x17u - zo_pk(SV_DF_SZ)) & 7u) << 5));
    z->af.w = 0x005Cu; z->bc.w = 0x1821u; z->de.w = 0; z->hl.w = 0x4000u;
}
static void zo_cls_lower_entry(z80_t *z)   /* CLS-LOWER (measured): the lower screen cleared in BORDCR, TV_FLAG bit 5 reset,
                                         * its position at its first line as CL-SET with BC 1721 leaves it (ECHO_E, S_POSNL,
                                         * DF_CCL); AF 0018, BC 1721, DE 0, HL DF_CCL */
{
    uint32_t lo = zo_upper_lines(), line = (16u - 0x17u - 2u) & 0x1Fu;   /* (DF_SZ 2 after it) */
    uint32_t hl = 0x4000u | ((line & 0x18u) << 8) | ((line & 7u) << 5);
    zo_chan_open(0);                    /* (K: the lower screen's channel) */
    zo_cls_lines(lo, 24u - lo, zo_pk(SV_BORDCR));
    zo_po(SV_DF_SZ, 2);
    zo_po(SV_TV_FLAG, (zo_pk(SV_TV_FLAG) & ~0x20u) | 1u);
    zo_po2(SV_ECHO_E, 0x1721u); zo_po2(SV_SPOSNL, 0x1721u); zo_po2(SV_DF_CCL, hl);
    z->af.w = 0x0018u; z->bc.w = 0x1721u; z->de.w = 0; z->hl.w = (uint16_t)hl;
}
/* K-DECODE (measured, every key, shift, mode and FLAGS2's CAPS LOCK): E the key's main code (K-TEST's A), B the shift
 * (FF none, 27 CAPS, 18 SYMBOL), C the mode (0 K / L / C, 1 E, 2 and more G), D bit 3 L (not K): A the key decoded,
 * the keyboard's tables (KEY_*) for E mode, SYMBOL SHIFT and the control codes; each path's flags, registers, T-states */
/* K-TEST (measured): B the shift (D), D 0, A the key's code E; none (E 0x27 on): back, carry reset; SYMBOL SHIFT alone:
 * back, zero reset; else A the main key from KEY_TABLE (0x0205 + E, HL there), carry set */
static uint8_t zo_rk(uint32_t a) { return zxfm48_rom[a & 0x3FFFu]; }   /* (the keyboard's tables in ZX/FM's ROM image:
                                         * the same whatever ROM is paged in, ZX/FM's TR-DOS's too) */
static void zo_kt_regs(z80_t *z, uint32_t *tp, uint32_t *np)
{
    uint32_t e = z->de.b.l, b = z->de.b.h, f;
    z->bc.b.h = (uint8_t)b; z->de.b.h = 0; z->af.b.h = (uint8_t)e;
    f = zo_cp_flags(e, 0x27u);
    if (!(f & 1u)) { z->af.b.l = (uint8_t)f; *tp = 33u; *np = 5u; return; }
    f = zo_cp_flags(e, 0x18u);
    if (e == 0x18u) {                   /* (BIT 7,B: the shift's) */
        uint32_t bf = (b & 0x80u) | (b & 0x28u) | 0x10u | ((b & 0x80u) ? 0u : 0x44u) | (f & 1u);
        if (b & 0x80u) { z->af.b.l = (uint8_t)bf; *tp = 60u; *np = 10u; return; }
        f = bf;
    }
    z->hl.w = (uint16_t)(ZXA_KEY_TABLE + e);
    z->af.b.h = zo_rk(z->hl.w);
    z->af.b.l = (uint8_t)((f & 0xC4u) | (z->af.b.h & 0x28u) | 1u);   /* (SCF) */
    *tp = e == 0x18u ? 96u : 88u; *np = e == 0x18u ? 15u : 12u;
}
static void zo_kd_regs(z80_t *z, uint32_t *tp, uint32_t *np)
{
    uint32_t e = z->de.b.l, b = z->bc.b.h, c = z->bc.b.l, d = z->de.b.h, caps = zo_pk(SV_FLAGS2) & 8u, a, f, t, n, i;
    if (e < 0x30u) {                    /* (ENTER, space, SYMBOL's own code: as they are) */
        z->af.b.l = (uint8_t)zo_cp_flags(e, 0x30u);
        *tp = 41u; *np = 5u;
        return;
    }
    z->bc.b.l = (uint8_t)(c - 1u);
    if (e >= 0x3Au) {                   /* (a letter) */
        i = e - 'A';
        if (c == 0u) {
            z->hl.w = 0x0229u;
            if (b == 0x18u) { a = zo_rk(ZXA_KEY_SYM + i); z->hl.w = (uint16_t)(ZXA_KEY_SYM + i); z->de.b.h = 0; f = 0x44u; t = 97u; n = 13u; }
            else if (!(d & 8u)) { a = (e + 0xA5u) & 0xFFu; f = zo_add_flags(e, 0xA5u); t = 94u; n = 14u; }
            else if (caps) { a = e; f = 0x18u; t = 103u; n = 15u; }
            else if (b == 0x27u) { a = e; f = 0x28u; z->bc.b.h = 0x28u; t = 112u; n = 17u; }
            else { a = e + 0x20u; f = zo_add_flags(e, 0x20u); z->bc.b.h = (uint8_t)(b + 1u); t = 123u; n = 19u; }
        } else if (c == 1u) {
            uint32_t tb = b == 0xFFu ? ZXA_KEY_E_UNSHIFT : ZXA_KEY_E_SHIFT;
            a = zo_rk(tb + i); z->hl.w = (uint16_t)(tb + i); z->de.b.h = 0; z->bc.b.h = (uint8_t)(b + 1u);
            f = b == 0xFFu ? 0x40u : 0x00u; t = b == 0xFFu ? 105u : 110u; n = b == 0xFFu ? 13u : 14u;
        } else { a = (e + 0x4Fu) & 0xFFu; f = zo_add_flags(e, 0x4Fu); t = 56u; n = 8u; }
    } else {                            /* (a digit) */
        i = e - '0';
        if (c == 0u) {
            if (b == 0xFFu) { a = e; f = 0x50u; z->bc.b.h = 0; t = 64u; n = 9u; }
            else if (b == 0x27u) { a = zo_rk(ZXA_KEY_CTL + i); z->hl.w = (uint16_t)(ZXA_KEY_CTL + i); z->de.b.h = 0; f = 0; z->bc.b.h = 0x28u; t = 123u; n = 17u; }
            else {
                a = i == 2u ? 0x40u : i == 0u ? 0x5Fu : e - 0x10u; f = (i == 0u || i == 2u) ? 0x62u : 0x22u;
                z->hl.w = 0x0230u; z->bc.b.h = 0x19u; t = i == 0u ? 133u : i == 2u ? 126u : 122u; n = i == 0u ? 20u : 18u;
            }
        } else if (c == 1u) {
            if (b == 0x18u) { a = zo_rk(ZXA_KEY_E_DIGITS + i); z->hl.w = (uint16_t)(ZXA_KEY_E_DIGITS + i); z->de.b.h = 0; f = 0x44u; t = 121u; n = 16u; }
            else {
                uint32_t sh = b == 0x27u;
                a = i < 8u ? (sh ? 0x18u : 0x10u) + i : i - (sh ? 8u : 6u);
                f = !sh ? 0x50u : i < 8u ? 0x08u : i == 8u ? 0x51u : 0x11u;
                z->hl.w = 0x0254u; z->bc.b.h = (uint8_t)(b + 1u); t = (sh ? 128u : 117u) + (i >= 8u ? 5u : 0u); n = sh ? 19u : 17u;
            }
        } else {
            if (i == 0u || i == 9u) { a = zo_rk(ZXA_KEY_CTL + i); z->hl.w = (uint16_t)(ZXA_KEY_CTL + i); z->de.b.h = 0; f = 0x40u; t = i ? 125u : 139u; n = i ? 15u : 17u; }
            else if (b == 0xFFu) { a = 0x80u | (i & 7u); f = 0x50u; z->hl.w = 0x0230u; z->bc.b.h = 0; t = 128u; n = 17u; }
            else { a = 0x8Fu - (i & 7u); f = zo_szp(a); z->hl.w = 0x0230u; z->bc.b.h = (uint8_t)(b + 1u); t = 139u; n = 19u; }
        }
    }
    z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f;
    *tp = t; *np = n;
}
static uint32_t zo_k_decode(z80_t *z) { uint32_t t, n; zo_kd_regs(z, &t, &n); zo_cost(z, t, n); return zo_pop(z); }
/* KEYBOARD (measured): KEY-SCAN (not a key the keyboard takes: back, its registers); each KSTATE set (0x5C00, 0x5C04) a
 * key holds counted down, freed (0xFF) at 0; K-TEST (no key: back); the key a set holds: its count 5 again, its repeat
 * counted down, at 0 REPPER again and the set's code LAST_K; else a new key into a free set (the second first): its main
 * code, 5, REPDEL, K-DECODE's (MODE, FLAGS) code, LAST_K; FLAGS bit 5 set for a key taken; each path's registers, its time */
#ifndef ZO_KB_TRACE
#define ZO_KB_TRACE(p) ((void)0)
#endif
static uint32_t zo_kb_regs(z80_t *z, uint32_t *tp, uint32_t *np, uint32_t sp)   /* (sp: where its return address is, the
                                         * stack's bytes it leaves below written; 0: none); 1: a new key taken */
{
    uint32_t t, n, T, N, s, a, v;
    zo_ks_regs(z, &t, &n);
    T = 17u + t; N = 1u + n;
    if (sp) zo_po2((sp - 2u) & 0xFFFFu, 0x02C2u);   /* (its calls' return addresses, a push: as the original leaves them) */
    if (!(z->af.b.l & Z80_FZ)) { ZO_KB_TRACE(1); *tp = T + 11u; *np = N + 1u; return 0; }
    if (sp) zo_po2((sp - 2u) & 0xFFFFu, 0x02DBu);
    for (s = 0; s < 8u; s += 4u) {
        a = SV_KSTATE + s;
        if (zo_pk(a) & 0x80u) { T += 30u; N += 4u; continue; }
        v = (zo_pk(a + 1u) - 1u) & 0xFFu;
        zo_po(a + 1u, v);
        if (v) { T += 60u; N += 8u; }
        else { zo_po(a, 0xFFu); T += 65u; N += 9u; }
    }
    z->hl.w = (uint16_t)(SV_KSTATE + 4u);
    zo_kt_regs(z, &t, &n);
    T += 17u + t; N += 1u + n;
    if (!(z->af.b.l & Z80_FC)) { ZO_KB_TRACE(2); *tp = T + 69u; *np = N + 9u; return 0; }
    a = z->af.b.h;
    for (s = 0; s < 8u; s += 4u)
        if (zo_pk(SV_KSTATE + s) == a) {      /* (the key a set holds: its repeat) */
            uint32_t p = SV_KSTATE + s;
            zo_po(p + 1u, 5u);
            v = (zo_pk(p + 2u) - 1u) & 0xFFu;
            zo_po(p + 2u, v);
            z->af.b.l = (uint8_t)zo_dec_flags(v + 1u);   /* (the carry the CP's: none, equal) */
            z->hl.w = (uint16_t)(p + 2u);
            if (s) z->de.w = SV_KSTATE;
            if (v) { ZO_KB_TRACE(s ? 4 : 3); *tp = T + (s ? 164u : 136u); *np = N + (s ? 21u : 17u); return 0; }
            zo_po(p + 2u, zo_pk(SV_REPPER));
            z->af.b.h = zo_pk(p + 3u);
            z->hl.w = (uint16_t)(p + 3u);
            zo_po(SV_LAST_K, z->af.b.h);
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x20u);
            ZO_KB_TRACE(s ? 6 : 5);
            *tp = T + (s ? 249u : 221u); *np = N + (s ? 30u : 26u);
            return 0;
        }
    s = (zo_pk(SV_KSTATE + 4u) & 0x80u) ? 4u : (zo_pk(SV_KSTATE) & 0x80u) ? 0u : 8u;
    if (s == 8u) {                      /* (no set free: the flags of the second set's CP, then the first's bit 7) */
        z->af.b.l = (uint8_t)(0x54u | (z->af.b.h < zo_pk(SV_KSTATE + 4u) ? 1u : 0u));
        z->de.w = (uint16_t)(SV_KSTATE + 4u); z->hl.w = SV_KSTATE;
        ZO_KB_TRACE(7); *tp = T + 161u; *np = N + 23u; return 0;
    }
    a = SV_KSTATE + s;
    zo_po(a, z->af.b.h); zo_po(a + 1u, 5u); zo_po(a + 2u, zo_pk(SV_REPDEL));
    if (sp) { zo_po2((sp - 2u) & 0xFFFFu, a + 3u); zo_po2((sp - 4u) & 0xFFFFu, 0x0306u); }
    z->de.b.l = z->af.b.h; z->de.b.h = zo_pk(SV_FLAGS); z->bc.b.l = zo_pk(SV_MODE);
    zo_kd_regs(z, &t, &n);
    T += t; N += n;
    zo_po(a + 3u, z->af.b.h);
    zo_po(SV_LAST_K, z->af.b.h);
    zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x20u);
    z->hl.w = (uint16_t)(a + 3u);
    ZO_KB_TRACE(s ? 9 : 8);
    *tp = T + (s ? 327u : 343u); *np = N + (s ? 39u : 43u);
    return 1;
}
/* BEEPER (measured): HL the half-cycle, 4 HL + 118 T-states; DE + 1 cycles (DE 0: one); the port's value BORDCR's border
 * with MIC (bit 3) set and EAR (bit 4) turned at each edge, set at the first; the first edge 229 - 16 (L & 3) T-states
 * after the call, the RET 60 after the last; each edge's contention (the ULA's port, OUT's last three T-states) moving
 * what follows; the fetches 26 - 3 (L & 3) - 2 (L >> 2) - H and 21 + (L & 3) + 2 (L >> 2) + H a half-cycle (R's 7 bits);
 * A 0, F 0x44, B H, C the last value, DE 0, HL H, L >> 2, IX 0x03D4 - (L & 3); interrupts off while it runs, on after;
 * BORDCR read 85 T-states in (contended RAM: its delay too).
 * ZX/FM makes each edge at its T-state from BP_RUN's loop, a turn an edge: the turn's 20 T-states (the hand-over, the
 * JR) spent before it, so it comes at the edge (or up to 19 T-states after, its time the same) */
#include "zx/zxload.h"                  /* (LD-BYTES as the original's) */
/* FAST FORWARD (the app's TAPE overlay) with ZX/FM's ROM's loader reading the signal (zxload.h, LD-BYTES called at its
 * start): the block it waits for started again from LD-BYTES with the registers of the call, the tape back to the
 * block's start when inside its pilot; then the trap takes it at once (TAPE LOADS INSTANT by then). Not once its bytes
 * have begun, nor for a program's call into its middle. 1: so; 0: not (zxtape.h's zx_tape_ff for the original's) */
static int zo_ld_ff(void)
{
    z80_t *z = &zx.cpu;
    uint32_t pc = z->pc;
    if (!ZX_OWN_ROM() || pc < ZXA_LD_RUN || pc > ZXA_LD_RUN + 4u || !zx_tape.blocks || zl.data ||
        (zl.at != 0x0556u && zl.at != 0x0557u))
        return 0;
    if ((zx_tape.phase == ZTP_PILOT || zx_tape.phase == ZTP_SYNC1 || zx_tape.phase == ZTP_SYNC2) && zx_tape.block)
        zx_tape_seek(zx_tape.block - 1u);
    zx_tape_stop();
    z->af = zl.af0; z->af2 = zl.af20; z->bc = zl.bc0; z->de = zl.de0; z->hl = zl.hl0; z->ix = zl.ix0;
    z->sp.w = zl.sp0;
    z->pc = 0x0556u;
    return 1;
}

static uint32_t zo_beep_turn(z80_t *z, uint32_t loop);
static uint32_t zo_beeper(z80_t *z)
{
    uint32_t l = z->hl.b.l, h = z->hl.b.h, q = l & 3u, s = l >> 2, half = 21u + q + 2u * s + h;
    int32_t t0 = z->t - (zo_by_hook ? 0 : 8);
    uint8_t r0 = (uint8_t)(z->r - (zo_by_hook ? 0u : 2u));
    ze.bp_r = (uint8_t)((r0 & 0x80u) | ((r0 + 26u - 3u * q - 2u * s - h + 2u * ((uint32_t)z->de.w + 1u) * half) & 0x7Fu));
    ze.bp_half = 4u * z->hl.w + 118u;
    ze.bp_left = 2u * ((uint32_t)z->de.w + 1u);
    ze.bp_next = t0 + 229 - 16 * (int32_t)q;
    if (zx.cont[SV_BORDCR >> 14])       /* (BORDCR read 85 T-states in: its contention moves all after it) */
        ze.bp_next += (int32_t)zx_delay(t0 + 85);
    ze.bp_end = 0;
    ze.bp_fr = zx.frames;
    ze.bp_cfull = 0;
    ze.bp_v = (uint8_t)(((zo_pk(SV_BORDCR) >> 3) & 7u) | 0x18u);
    z->af.w = 0x0044u; z->bc.w = (uint16_t)(h << 8 | (ze.bp_v & 0x0Fu)); z->de.w = 0;
    z->hl.w = (uint16_t)(h << 8 | s); z->ix.w = (uint16_t)(0x03D4u - q);
    z->iff1 = z->iff2 = 0;
    z->t = t0;                          /* (the turn below spends from the call's start) */
    z->r = r0;
    return zo_beep_turn(z, ZXA_BP_RUN + 3u);
}
#define BP_LOOP_T 1079
#define PO_CONT_T 94u                   /* (0x0A8A's own time before the colour items, its RET at 0x0A8D apart: measured;
                                         * R 10) */
#define PO_CONT_R 10u
static uint32_t zo_beep_loop(z80_t *z)  /* 0x03D4: BEEPER's loop entered with the caller's registers (measured): the
                                         * port A XOR 10 at the first edge, bit 4 turned at each; after an edge leaving
                                         * bit 4 clear it ends if DE is 0, else DE down by one; the first edge 1,079 + 16 C
                                         * + 1,024 (B - 1) T-states in (B 0 too), then half-cycles of 118 + 1,024 H + 16 L
                                         * + 4 for each NOP before 03D4 that IX enters at; the end 60 after the last; AF
                                         * 0044, B H, C the last value out, DE 0, HL and IX kept */
{
    uint32_t a = z->af.b.h, b = z->bc.b.h, c = z->bc.b.l, h = z->hl.b.h, l = z->hl.b.l, q, outs, cc, bb;
    int32_t t0 = z->t;
    uint8_t r0 = z->r;
    q = (z->ix.w >= 0x03D1u && z->ix.w <= 0x03D4u) ? 0x03D4u - z->ix.w : 0u;
    cc = c; bb = b;                     /* (0 is 0: B 0 the first edge 1,024 sooner than B 1, measured) */
    outs = (a & 0x10u) ? 2u * (uint32_t)z->de.w + 1u : 2u * ((uint32_t)z->de.w + 1u);
    ze.bp_half = 118u + 1024u * h + 16u * l + 4u * q;
    ze.bp_left = outs;
    ze.bp_next = t0 + BP_LOOP_T + 16 * (int32_t)cc + 1024 * (int32_t)(bb - 1u);
    ze.bp_end = 0;
    ze.bp_fr = zx.frames;
    ze.bp_cfull = 1;
    ze.bp_v = (uint8_t)(a ^ 0x10u);
    ze.bp_r = (uint8_t)((r0 & 0x80u) | ((r0 + 18u + 2u * cc + bb + (outs - 1u) * (21u + 2u * l + h + q) + ((a >> 4) & 1u)) & 0x7Fu));
    z->af.w = 0x0044u; z->bc.b.h = (uint8_t)h; z->de.w = 0;
    z->iff1 = z->iff2 = 0;
    return zo_beep_turn(z, ZXA_BP_RUN + 3u);
}
static uint32_t zo_beep_turn(z80_t *z, uint32_t loop)   /* (loop: the JR's address) */
{
    int32_t r = z->t, ft = (int32_t)zx.frame_t, target;
    while (ze.bp_fr != zx.frames) { ze.bp_next -= ft; ze.bp_end -= ft; ze.bp_fr++; }
    while (ze.bp_left && ze.bp_next <= r + 19 && ze.bp_next < ft) {   /* (the edges due: each its T-state, its contention) */
        int32_t after = zx_out_xip(ze.bp_next - 1, (uint32_t)ze.bp_v << 8 | 0xFEu, ze.bp_v) - 3;
        ze.bp_v ^= 0x10u;
        if (--ze.bp_left)
            ze.bp_next = after + (int32_t)ze.bp_half;
        else
            ze.bp_end = after + 60;
    }
    if (!ze.bp_left && (ze.bp_end - r < 20 || (ze.bp_end >= ft && ze.bp_end - ft < 20))) {   /* (the end: at its T-state) */
        z->t = ze.bp_end > r ? ze.bp_end : r;
        z->r = ze.bp_r;
        z->bc.b.l = (uint8_t)(ze.bp_cfull ? ze.bp_v ^ 0x10u : ze.bp_v & 0x0Fu);
        z->iff1 = z->iff2 = 1;
        return zo_pop(z);
    }
    target = (ze.bp_left ? ze.bp_next : ze.bp_end) - 20;
    if (target > zx.run_end) target = zx.run_end;   /* (at most the run's end: the time a CPU would have there) */
    if (target > ft) target = ft;
    if (target > r) z->t = target;
    return loop;
}
/* the stack's bytes CL-ALL and CLS-LOWER leave below their return address at sp (measured: BC, the return addresses
 * of their calls, the last line's pixel row 7 cleared) */
static void zo_cl_all_stack(z80_t *z, uint32_t sp)
{
    (void)z;
    zo_po2((sp - 2u) & 0xFFFFu, 0x1821u); zo_po2((sp - 4u) & 0xFFFFu, 0x0DF3u);
    zo_po2((sp - 6u) & 0xFFFFu, 0x0E71u); zo_po2((sp - 8u) & 0xFFFFu, 0x4700u);
}
static void zo_cls_lower_stack(z80_t *z, uint32_t sp)
{
    uint32_t line = 24u - (zo_pk(SV_DF_SZ) & 0x1Fu);
    (void)z;
    zo_po2((sp - 2u) & 0xFFFFu, 0x1721u); zo_po2((sp - 4u) & 0xFFFFu, 0x0DF3u);
    zo_po2((sp - 6u) & 0xFFFFu, 0x0E71u);
    zo_po2((sp - 8u) & 0xFFFFu, 0x4700u | ((line & 0x18u) << 8) | ((line & 7u) << 5));
}
static uint32_t zo_skip_over(z80_t *z, uint32_t at)   /* SKIP-OVER (007D; 007F its RET NC on the flags given): A 0x21 on,
                                         * ENTER, below 0x10 or from 0x18: back, the carry as the comparisons leave it;
                                         * 0x10-0x15 one operand, 0x16-0x17 two: HL past them, CH_ADD, carry set */
{
    uint32_t a = z->af.b.h, t = 0, n = 0;
    if (at == 0x007Du) {
        z->af.b.l = (uint8_t)zo_cp_flags(a, 0x21u); t += 7u; n++;
    }
    t += 5u; n++;                       /* (RET NC) */
    if (!(z->af.b.l & 1u)) goto back;
    z->af.b.l = (uint8_t)zo_cp_flags(a, 0x0Du); t += 7u + 5u; n += 2u;
    if (z->af.b.l & 0x40u) goto back;
    z->af.b.l = (uint8_t)zo_cp_flags(a, 0x10u); t += 7u + 5u; n += 2u;
    if (z->af.b.l & 1u) goto back;
    z->af.b.l = (uint8_t)zo_cp_flags(a, 0x18u); t += 7u + 4u + 5u; n += 3u;   /* (CCF: carry turned, H the old carry, 3 and 5
                                         * from A) */
    {
        uint32_t f = z->af.b.l, c = f & 1u;
        z->af.b.l = (uint8_t)((f & 0xC4u) | (c ? 0x10u : 0u) | (a & 0x28u) | (c ^ 1u));
    }
    if (z->af.b.l & 1u) goto back;
    z->hl.w++;
    z->af.b.l = (uint8_t)zo_cp_flags(a, 0x16u); t += 6u + 7u + 12u; n += 3u;
    if (!(z->af.b.l & 1u)) { z->hl.w++; t += 6u - 5u; n++; }   /* (AT, TAB: their second operand; the JR not taken) */
    z->af.b.l = (uint8_t)((z->af.b.l & 0xC4u) | (a & 0x28u) | 1u);   /* (SCF) */
    zo_po2(SV_CH_ADD, z->hl.w);
    t += 4u + 16u + 10u - 5u; n += 3u;  /* (SCF, LD (CH_ADD),HL, RET; the RET NC counted above came out) */
    zo_cost(z, t + 5u, n);
    return zo_pop(z);
back:
    zo_cost(z, t + 6u, n);              /* (the RET taken: 11 T-states, its 5 for not taken counted) */
    return zo_pop(z);
}
/* ------------------------------------------------------------------------ the calculator stack's entries --- */
static uint32_t zo_room_flags(z80_t *z, uint32_t need, uint32_t depth, uint32_t *ok)   /* (TEST-ROOM, measured: STKEND + need
                                         * + 80 below the stack's SP - depth, else no room; F that comparison's subtraction's) */
{
    uint32_t hl = (zo_pk2(SV_STKEND) + need) & 0xFFFFu, a, sp = (z->sp.w - depth) & 0xFFFFu, r, f;
    *ok = 0;
    if (zo_pk2(SV_STKEND) + need > 0xFFFFu) return 0;
    a = hl + 0x50u;
    if (a > 0xFFFFu) return 0;
    r = (a - sp) & 0xFFFFu;
    f = 0x02u | (r & 0x8000u ? 0x80u : 0u) | (r ? 0u : 0x40u) | ((r >> 8) & 0x28u) | (((a & 0xFFFu) < (sp & 0xFFFu)) ? 0x10u : 0u) |
        ((((a ^ sp) & (a ^ r)) & 0x8000u) ? 0x04u : 0u) | (a < sp ? 1u : 0u);
    *ok = a < sp;
    return f;
}
static uint32_t zo_stk_store(z80_t *z, uint32_t t, uint32_t n)   /* STK-STORE (measured): A E D C B on the stack (5 bytes at
                                         * STKEND), HL the new STKEND, F TEST-ROOM's; no room: report 4 */
{
    uint32_t ok, f = zo_room_flags(z, 5u, 10u, &ok), e = zo_pk2(SV_STKEND), sp = z->sp.w;
    zo_po2((sp - 2u) & 0xFFFFu, z->bc.w); zo_po2((sp - 4u) & 0xFFFFu, 0x2ABAu); zo_po2((sp - 6u) & 0xFFFFu, z->de.w);
    zo_po2((sp - 8u) & 0xFFFFu, z->hl.w); zo_po2((sp - 10u) & 0xFFFFu, 0x33B1u);   /* (the stack's bytes: its calls' and pushes') */
    if (!ok) return zo_raise(z, 4);
    zo_po(e, z->af.b.h); zo_po(e + 1u, z->de.b.l); zo_po(e + 2u, z->de.b.h); zo_po(e + 3u, z->bc.b.l); zo_po(e + 4u, z->bc.b.h);
    zo_po2(SV_STKEND, e + 5u);
    z->hl.w = (uint16_t)(e + 5u); z->af.b.l = (uint8_t)f;
    zo_cost(z, t, n);
    return zo_pop(z);
}
/* STACK-BC / STACK-A (measured): the small integer B C (STACK-A: A) onto the calculator stack as 0 0 C B 0; IY 5C3A,
 * AF 3334, BC 005C, DE STKEND, HL the number; the stack's bytes below as left (the original's calls and pushes); no room:
 * report 4 */
static uint32_t zo_stack_bc(z80_t *z, uint32_t c, uint32_t b, uint32_t t, uint32_t n)
{
    uint32_t ok, e = zo_pk2(SV_STKEND), sp = z->sp.w;
    z->iy.w = 0x5C3Au;
    (void)zo_room_flags(z, 5u, 12u, &ok);
    zo_po2((sp - 2u) & 0xFFFFu, 0x2D39u); zo_po2((sp - 4u) & 0xFFFFu, 0x3365u); zo_po2((sp - 6u) & 0xFFFFu, 0x369Bu);
    zo_po2((sp - 8u) & 0xFFFFu, c << 8); zo_po2((sp - 10u) & 0xFFFFu, z->hl.w); zo_po2((sp - 12u) & 0xFFFFu, 0x33B1u);
    if (!ok) return zo_raise(z, 4);
    zo_po(e, 0); zo_po(e + 1u, 0); zo_po(e + 2u, (uint8_t)c); zo_po(e + 3u, (uint8_t)b); zo_po(e + 4u, 0);
    zo_po2(SV_STKEND, e + 5u);
    z->af.w = 0x3334u; z->bc.w = 0x005Cu; z->de.w = (uint16_t)(e + 5u); z->hl.w = (uint16_t)e;
    zo_cost(z, t, n);
    return zo_pop(z);
}
/* FP-TO-BC (measured): the top number taken off, rounded as INT (x + 0.5) (the calculator's: BREG the B it was given;
 * a number in the 5-byte form left rounded where it was, mem-0 the truncated sum when that is negative); a small integer
 * (-65536 to 65535): BC its size, A C, F 0x54 (zero set) or 0xB8 (negative), carry reset; else carry set (BC 0) */
static int zo_fp_bc(z80_t *z, uint32_t *tp, uint32_t *np)
{
    uint32_t e = zo_pk2(SV_STKEND) - 5u, i, small;
    zxn x, r;
    int32_t v = 0;
    zo_po(SV_BREG, z->bc.b.h);
    for (i = 0; i < 5u; i++) x.b[i] = zo_pk(e + i);
    zo_po2(SV_STKEND, e);
    z->de.w = (uint16_t)e; z->hl.w = (uint16_t)(e - 5u);
    if (!x.b[0]) { r = x; *tp = 1273u; *np = 23u; }
    else {                              /* (the calculator's way: its time not the original's) */
        zxn h, s;
        zxn_u u;
        for (i = 0; i < 5u; i++) h.b[i] = i ? 0u : 0x80u;
        zxn_add(&s, &x, &h);
        zxn_unpack(&s, &u);
        {                               /* (INT's working: the next place up its last value, 0 for a positive sum, 1 for a
                                         * whole negative one, else -1; a negative's truncated value in mem-0) */
            static const uint8_t W[3][5] = {{0, 0, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0xFF, 0xFF, 0xFF, 0}};
            uint32_t w = 0;
            if (u.s && u.m) {
                zxn tr = s, m;
                zxn_neg(&tr); zxn_int(&m, &tr); zxn_neg(&m);
                for (i = 0; i < 5u; i++) zo_po(zo_pk2(SV_MEM) + i, m.b[i]);
                w = zxn_cmp(&m, &s) ? 2u : 1u;
            }
            for (i = 0; i < 5u; i++) zo_po(e + 5u + i, W[w][i]);
        }
        zxn_int(&r, &s);
        for (i = 0; i < 5u; i++) zo_po(e + i, r.b[i]);
        *tp = 8200u; *np = 100u;
    }
    small = !r.b[0];
    if (small) v = zxn_small(&r);
    if (!small) { z->bc.w = 0; z->af.w = 0x0055u; return 1; }
    {
        uint32_t m = (uint32_t)(v < 0 ? -v : v) & 0xFFFFu;
        z->bc.w = (uint16_t)m; z->af.b.h = (uint8_t)m; z->af.b.l = v < 0 ? 0xB8u : 0x54u;
    }
    return 0;
}
static int zo_fp_a(z80_t *z, uint32_t *tp, uint32_t *np)   /* FP-TO-A (measured): FP-TO-BC; carry also when B is not 0 */
{
    if (zo_fp_bc(z, tp, np)) { *tp += 73u; *np += 8u; return 1; }
    if (z->bc.b.h) {
        uint32_t f = z->af.b.l;
        z->af.b.l = (uint8_t)((f & 0xC4u) | 1u | ((z->af.b.h | f) & 0x28u));
        *tp += 72u; *np += 9u;
        return 1;
    }
    *tp += 73u; *np += 8u;
    return 0;
}
#define STK_BC_T 210u                  /* (STK-TO-BC's own time besides its two FP-TO-A's, measured; R 17) */
#define STK_BC_R 17u
static uint32_t zo_po_at(z80_t *z, uint32_t b, uint32_t c, uint32_t xt, uint32_t xn)   /* 0x0A9B, the print position
                                         * from line b and column c (measured): the upper screen S_POSN 18 - b / 21 - c,
                                         * DF_CC the cell, F 5C, 486 T-states; the lower ECHO_E and S_POSNL the same,
                                         * DF_CCL the cell on its line b (24 - DF_SZ + b), the lower screen grown a line at
                                         * a time (scrolled) while b is past its last, F 18, 624 T-states and each growth
                                         * from d lines 22,165 (d 2) or 27,494 + 6,048 (d - 3); A and E c, D 0, BC the
                                         * position, HL the cell; xt, xn a caller's own time and R added */
{
    uint32_t y, cell, pos = ((0x18u - b) & 0xFFu) << 8 | ((0x21u - c) & 0xFFu), t, n;
    if (zo_pk(SV_TV_FLAG) & 1u) {
        uint32_t d;
        t = 624u; n = 78u;
        while ((d = zo_pk(SV_DF_SZ)) <= b && d < 23u) {
            zo_lower_scroll();
            t += d == 2u ? 22165u : 27494u + 6048u * (d - 3u);
            n += d == 2u ? 10u : 249u + 64u * (d - 3u);
        }
        y = 24u - zo_pk(SV_DF_SZ) + b;
        cell = ((0x4000u | ((y & 0x18u) << 8) | ((y & 7u) << 5)) + c) & 0xFFFFu;
        zo_po2(SV_ECHO_E, pos); zo_po2(SV_SPOSNL, pos); zo_po2(SV_DF_CCL, cell);
        z->af.b.l = 0x18u;
    } else {
        y = b;
        cell = ((0x4000u | ((y & 0x18u) << 8) | ((y & 7u) << 5)) + c) & 0xFFFFu;
        zo_po2(SV_S_POSN, pos); zo_po2(SV_DF_CC, cell);
        z->af.b.l = 0x5Cu; t = 486u; n = 62u;
    }
    z->af.b.h = (uint8_t)c; z->de.w = (uint16_t)c; z->bc.w = (uint16_t)pos; z->hl.w = (uint16_t)cell;
    zo_cost(z, t + xt, n + xn);
    return zo_pop(z);
}
static uint32_t zo_co_item(z80_t *z)    /* 0x2211, the colour items (measured, black box): A 10 INK, 11 PAPER, 12 FLASH,
                                         * 13 BRIGHT, 14 INVERSE, any other OVER; D the value. INK / PAPER 0-7 into ATTR_T,
                                         * their MASK_T bits and P_FLAG's 9 bit cleared; 8 the MASK_T bits set, the 9 bit
                                         * cleared; 9 both set, the colour the other's contrast (4 or more: 0, else 7);
                                         * FLASH / BRIGHT 0, 1 ATTR_T's bit, MASK_T's cleared; 8 MASK_T's set, ATTR_T's
                                         * cleared; INVERSE / OVER 0, 1 P_FLAG's bit; else report K. A and B the bit, C the
                                         * value's bits, F as the last value written leaves it, HL 5C92 (FLASH, BRIGHT
                                         * 5C91), DE kept */
{
    uint32_t a = z->af.b.h, d = z->de.b.h, at = zo_pk(SV_ATTR_T), mk = zo_pk(SV_MASK_T), pf = zo_pk(SV_P_FLAG);
    uint32_t m, c, last, t, n;
    if (a == 0x10u || a == 0x11u) {
        uint32_t cm = a == 0x10u ? 0x07u : 0x38u, nine = a == 0x10u ? 0x10u : 0x40u;
        if (d > 9u) return zo_raise(z, 20);
        m = nine;
        if (d < 8u) {
            c = a == 0x10u ? d : d << 3;
            at = (at & ~cm) | c; mk &= ~cm; pf &= ~nine;
            t = a == 0x10u ? 327u : 341u; n = a == 0x10u ? 47u : 51u;
        } else if (d == 8u) {
            c = at; mk |= cm; pf &= ~nine;
            t = a == 0x10u ? 345u : 359u; n = a == 0x10u ? 50u : 54u;
        } else {
            uint32_t other = a == 0x10u ? (at >> 3) & 7u : at & 7u, v = other >= 4u ? 0u : 7u;
            c = a == 0x10u ? v : v << 3;
            at = (at & ~cm) | c; mk |= cm; pf |= nine;
            t = (a == 0x10u ? 367u : 381u) - (v ? 1u : 0u); n = (a == 0x10u ? 54u : 58u) + (v ? 1u : 0u);
        }
        last = pf;
        z->hl.w = 0x5C92u;
    } else if (a == 0x12u || a == 0x13u) {
        m = a == 0x12u ? 0x80u : 0x40u;
        if (d > 1u && d != 8u) return zo_raise(z, 20);
        if (d == 8u) {
            c = a == 0x12u ? 0x04u : 0x02u; mk |= m; at &= ~m;
            t = a == 0x12u ? 254u : 260u; n = a == 0x12u ? 37u : 39u;
        } else {
            c = d ? m : 0u; at = (at & ~m) | c; mk &= ~m;
            t = a == 0x12u ? 263u : 269u; n = a == 0x12u ? 39u : 41u;
        }
        last = mk;
        z->hl.w = 0x5C91u;
    } else {
        m = a == 0x14u ? 0x04u : 0x01u;
        if (d > 1u) return zo_raise(z, 20);
        c = d ? m : 0u; pf = (pf & ~m) | c;
        t = a == 0x14u ? 175u : 165u; n = a == 0x14u ? 27u : 24u;
        last = pf;
        z->hl.w = 0x5C92u;
    }
    zo_po(SV_ATTR_T, at); zo_po(SV_MASK_T, mk); zo_po(SV_P_FLAG, pf);
    if (a >= 0x10u && a <= 0x13u)       /* (the word the original leaves under the stack: INK / PAPER 2263, FLASH /
                                         * BRIGHT 228E; measured) */
        zo_po2((z->sp.w - 2u) & 0xFFFFu, a <= 0x11u ? 0x2263u : 0x228Eu);
    z->af.b.h = (uint8_t)m; z->af.b.l = (uint8_t)zo_szp(last);
    z->bc.b.h = (uint8_t)m; z->bc.b.l = (uint8_t)c;
    zo_cost(z, t, n);
    return zo_pop(z);
}
static uint32_t zo_chan_regs(z80_t *z, uint32_t from)   /* CHAN-OPEN's end (measured): the registers and time each
                                         * channel leaves; from 1: entered at 0x1615 with the channel's address in HL, 95
                                         * T-states and R 13 less; from 2: '#' at 0x2074, the expression's time more (about)
                                         * and the carry reset (AND A's flags) */
{
    uint32_t ch = zo_channel(), t, n;
    zo_po2((z->sp.w - 2u) & 0xFFFFu, 0x1627u);   /* (the stack's bytes it leaves: a return address) */
    z->bc.b.l = (uint8_t)ch;
    if (ch == 'K' || ch == 'S') {
        uint32_t a = zo_pk(SV_P_FLAG);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)zo_szp(a);
        z->hl.w = (uint16_t)SV_P_FLAG;
        z->de.w = ch == 'K' ? 0x0006u : 0x0012u;
        t = ch == 'K' ? 533u : 507u; n = ch == 'K' ? 62u : 63u;
    } else if (ch == 'P') {
        z->af.w = 0x5040u; z->hl.w = 0x164Du; z->de.w = 0x001Bu;
        t = 394u; n = 53u;
    } else {                            /* (R and the others; from HL: DE kept) */
        z->af.w = 0x0054u; z->hl.w = 0x1633u;
        if (from != 1u) z->de.w = 0x000Au;
        t = 357u; n = 48u;
    }
    if (from == 1u) { t -= 95u; n -= 13u; }
    if (from == 2u) { t += 4150u; n += 107u; z->af.b.l = (uint8_t)(zo_szp(z->af.b.h) | 0x10u); }
    if (from == 3u) { t += 112u; n += 10u; z->af.b.l = (uint8_t)(zo_szp(z->af.b.h) | 0x10u); }   /* (0x207C: the stream
                                         * from the calculator stack, FIND-INT1's time charged before) */
    zo_cost(z, t, n);
    return zo_pop(z);
}
static uint32_t zo_entry(z80_t *z, uint32_t at)   /* the entry at address at: the new pc */
{
    switch (at) {
    /* CH_ADD's helpers and SKIP-OVER (measured: their flags, 55 / 39 / 33 / 17 / 10 T-states; SKIP-OVER's paths 18-73) */
    case 0x0074: z->hl.w = (uint16_t)(zo_pk2(SV_CH_ADD) + 1u); zo_po2(SV_CH_ADD, z->hl.w);
        z->af.b.h = zo_pk(z->hl.w); zo_cost(z, 55u, 5u); return zo_pop(z);
    case 0x0077: z->hl.w++; zo_po2(SV_CH_ADD, z->hl.w);
        z->af.b.h = zo_pk(z->hl.w); zo_cost(z, 39u, 4u); return zo_pop(z);
    case 0x0078: zo_po2(SV_CH_ADD, z->hl.w);
        z->af.b.h = zo_pk(z->hl.w); zo_cost(z, 33u, 3u); return zo_pop(z);
    case 0x007B: z->af.b.h = zo_pk(z->hl.w); zo_cost(z, 17u, 2u); return zo_pop(z);
    case 0x007D: case 0x007F: return zo_skip_over(z, at);
    case 0x0D6E: {                      /* (CLS-LOWER; the stack's bytes as the original leaves them; its time by the lines
                                         * cleared, DF_SZ: as measured from a call at the frame's 14,000th T-state or so, the
                                         * contention as it fell there) */
        static const uint32_t TL[23] = {20571, 30821, 41011, 50102, 57213, 64265, 71275, 79429, 89320, 99567, 109647, 119413,
                                        128477, 135428, 142624, 150491, 157864, 167887, 178464, 188053, 197846, 206600, 213818};
        uint32_t n = zo_pk(SV_DF_SZ);
        n = n < 2u ? 2u : n > 24u ? 24u : n;
        zo_cls_lower_stack(z, z->sp.w);
        zo_cls_lower_entry(z); zo_cost(z, TL[n - 2u], 15u + 66u * (n - 2u)); return zo_pop(z);
    }
    case 0x0333: return zo_k_decode(z);
    case 0x0CD5: {                      /* (measured: the line above the lower screen (0x5B00 - 32 (DF_SZ + 1)) filled with the
                                         * bottom line's first attribute (0x5AE0), the bottom line with that line's first;
                                         * whatever the registers: A the first, F 0x0C, B DF_SZ + 1, C 0x21, DE the line's
                                         * end, HL 0x5B00; BC and a return address left on the stack; 1,460 T-states) */
        uint32_t v = zo_pk(0x5AE0u), n = zo_pk(SV_DF_SZ), s = (0x5B00u - 0x20u * (n + 1u)) & 0xFFFFu, w = zo_pk(s), i;
        for (i = 0; i < 32u; i++) zo_po(s + i, v);
        for (i = 0; i < 32u; i++) zo_po(0x5AE0u + i, w);
        z->af.b.h = (uint8_t)v; z->af.b.l = 0x0Cu;
        z->bc.b.h = (uint8_t)(n + 1u); z->bc.b.l = 0x21u;
        z->de.w = (uint16_t)(s + 0x20u); z->hl.w = 0x5B00u;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, z->bc.w); zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x0CDFu);
        zo_cost(z, 1460u, 65u);
        return zo_pop(z);
    }
    case 0x0BDB: {                      /* PO-ATTR (measured): the attribute of HL's cell from ATTR_T / MASK_T (D MASK_T, E
                                         * ATTR_T: (old XOR E) AND D XOR E), PAPER 9 (P_FLAG bit 6: the paper cleared, white
                                         * on a dark ink) and INK 9 (bit 4: the ink cleared, white on a dark paper); HL the
                                         * attribute's address, A it; 154 T-states, +22 / +24 each 9 (+24 when it turns) */
        uint32_t hl = z->hl.w, aa = 0x5800u | ((hl >> 3) & 0x300u) | (hl & 0xFFu), pf = zo_pk(SV_P_FLAG);
        uint32_t e = zo_pk(SV_ATTR_T), d = zo_pk(SV_MASK_T), a = ((zo_pk(aa) ^ e) & d) ^ e, t = 154u, n = 21u, f = 0x5Cu;
        if (pf & 0x40u) {
            a &= 0xC7u;
            if (!(a & 4u)) { a ^= 0x38u; t += 24u; n += 5u; } else { t += 22u; n += 4u; }
        }
        if (pf & 0x10u) {
            a &= 0xF8u;
            if (!(a & 0x20u)) { a ^= 7u; f = zo_szp(a); t += 24u; n += 5u; }
            else { f = 0x10u | (a & 0x28u); t += 22u; n += 4u; }
        }
        zo_po(aa, a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f;
        z->de.b.h = (uint8_t)d; z->de.b.l = (uint8_t)e; z->hl.w = (uint16_t)aa;
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x0A90: {                      /* (PRINT-OUT's control code with its number: L the code, H its first number (AT's
                                         * line, TAB's column), A the last; the channel's output address left alone) */
        uint32_t l = z->hl.b.l, h = z->hl.b.h, v = z->af.b.h;
        if (l >= 0x10u && l <= 0x15u) { /* INK PAPER FLASH BRIGHT INVERSE OVER (measured: A and B the code's bit, C the value
                                         * in its place, D the value, F the flags of the variable changed last; report K
                                         * for a value the code does not take) */
            static const uint8_t AB[6] = {0x10, 0x40, 0x80, 0x40, 0x04, 0x01};
            uint32_t k = l - 0x10u, c, f, t, n, at;
            if (k < 2u ? v > 9u : k < 4u ? (v > 1u && v != 8u) : v > 1u)
                return zo_raise(z, 20);
            zo_ctl_colour(l, v);
            at = zo_pk(SV_ATTR_T);
            if (k < 2u) {
                uint32_t sh = k ? 3u : 0u;
                c = v < 8u ? v << sh : v == 8u ? at : at & (7u << sh);
                f = zo_szp(zo_pk(SV_P_FLAG));
                t = k ? (v < 8u ? 366u : v == 8u ? 384u : c ? 405u : 406u) : (v < 8u ? 352u : v == 8u ? 370u : c ? 391u : 392u);
                n = k ? (v < 8u ? 55u : v == 8u ? 58u : c ? 63u : 62u) : (v < 8u ? 51u : v == 8u ? 54u : c ? 59u : 58u);
                z->hl.w = 0x5C92u;
            } else if (k < 4u) {
                c = v == 8u ? (k == 2u ? 4u : 2u) : v << (k == 2u ? 7u : 6u);
                f = zo_szp(zo_pk(SV_MASK_T));
                t = k == 2u ? (v == 8u ? 279u : 288u) : (v == 8u ? 285u : 294u);
                n = k == 2u ? (v == 8u ? 41u : 43u) : (v == 8u ? 43u : 45u);
                z->hl.w = 0x5C91u;
            } else {
                c = v << (k == 4u ? 2u : 0u);
                f = zo_szp(zo_pk(SV_P_FLAG));
                t = k == 4u ? 200u : 190u; n = k == 4u ? 31u : 28u;
                z->hl.w = 0x5C92u;
            }
            z->af.b.h = AB[k]; z->af.b.l = (uint8_t)f;
            z->bc.b.h = AB[k]; z->bc.b.l = (uint8_t)c; z->de.b.h = (uint8_t)v;
            if (k < 4u) zo_po2((z->sp.w - 2u) & 0xFFFFu, k < 2u ? 0x2263u : 0x228Eu);   /* (the stack's bytes: its call's) */
            zo_cost(z, t, n);
            return zo_pop(z);
        }
        if (l == 0x16u && !(zo_pk(SV_FLAGS) & 2u) && !(zo_pk(SV_TV_FLAG) & 1u)) {   /* AT on the upper screen (measured:
                                         * BC and HL the new position, DE the column; 526 T-states) */
            uint32_t hl;
            if (h > 21u || v > 31u) return zo_raise(z, 5);
            hl = 0x4000u | ((h & 0x18u) << 8) | ((h & 7u) << 5) | v;
            zo_po2(SV_S_POSN, (24u - h) << 8 | (33u - v)); zo_po2(SV_DF_CC, hl);
            z->af.b.l = 0x5Cu;
            z->bc.w = (uint16_t)((24u - h) << 8 | (33u - v)); z->de.w = (uint16_t)v; z->hl.w = (uint16_t)hl;
            zo_po2((z->sp.w - 2u) & 0xFFFFu, z->bc.w); zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x0DF3u);   /* (CL-SET's, as there) */
            zo_cost(z, 526u, 69u);
            return zo_pop(z);
        }
        if (l == 0x16u) {               /* (AT on the lower screen or the printer: ZX/FM's own way, the original's place) */
            uint32_t y, x;
            zo_pos(&y, &x);
            y = zo_lower() ? zo_upper_lines() + h : h;
            if (y > 23u || v > 31u) return zo_raise(z, 5);
            zo_setpos(y, v);
            return zo_pop(z);
        }
        if (l >= 0x17u) {               /* TAB: spaces to column H mod 32 (ZX/FM's own way) */
            uint32_t y, x, n2 = h & 31u;
            zo_pos(&y, &x);
            if (n2 != x)
                do { zo_put(' '); zo_pos(&y, &x); } while ((x & 31u) != n2 && !zo_sq.ask);
            return zo_pop(z);
        }
        return zo_raise(z, 20);
    }
    case 0x16B0: case 0x16B3: case 0x16BF: case 0x16C5: {   /* SET-MIN (0x16B3: at HL, not E_LINE; 16 T-states and R 1
                                         * less), SET-WORK, SET-STK (measured): the editing area emptied (a CR, its end
                                         * marker), the work space and the calculator stack after it; MEM MEMBOT; HL STKEND */
        uint32_t w;
        if (at == 0x16B0u || at == 0x16B3u) {
            uint32_t e = at == 0x16B0u ? zo_pk2(SV_E_LINE) : z->hl.w;
            zo_po(e, 0x0D); zo_po2(SV_K_CUR, e); zo_po(e + 1u, 0x80); zo_po2(SV_WORKSP, e + 2u);
        }
        if (at != 0x16C5u) zo_po2(SV_STKBOT, zo_pk2(SV_WORKSP));
        w = zo_pk2(SV_STKBOT);
        zo_po2(SV_STKEND, w); zo_po2(SV_MEM, SV_MEMBOT);
        z->hl.w = (uint16_t)w;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, w);
        zo_cost(z, at == 0x16B0u ? 201u : at == 0x16B3u ? 185u : at == 0x16BFu ? 121u : 89u,
                at == 0x16B0u ? 16u : at == 0x16B3u ? 15u : at == 0x16BFu ? 9u : 7u);
        return zo_pop(z);
    }
    case 0x343C: {                      /* exchange (measured): the 5 bytes at HL and DE swapped; HL DE past them, A DE's last
                                         * byte, B 0, C HL's last; F kept */
        uint32_t i, h = z->hl.w, d = z->de.w, x = 0, y = 0;
        for (i = 0; i < 5u; i++) { x = zo_pk(h + i); y = zo_pk(d + i); zo_po(h + i, y); zo_po(d + i, x); }
        z->af.b.h = (uint8_t)y; z->bc.w = (uint16_t)x;
        z->hl.w = (uint16_t)(h + 5u); z->de.w = (uint16_t)(d + 5u);
        zo_cost(z, 301u, 43u);
        return zo_pop(z);
    }
    case 0x196E: {                      /* LINE-ADDR (measured): BC the line number HL asks for; from PROG, each line's number
                                         * compared, its high byte with B, then its low with C: the first not below it is
                                         * the line (HL), DE the one before; A the byte compared last, F its comparison's;
                                         * a high byte from 0x40 on (VARS' 0x80) ends the program for any line below it */
        uint32_t b = z->hl.b.h, c = z->hl.b.l, hl = zo_pk2(SV_PROG), de = hl, a, f, t = 0, n = 0, k, skipped = 0, sp = z->sp.w;
        z->bc.w = z->hl.w;
        for (k = 0; k < 20000u; k++) {
            a = zo_pk(hl);
            f = zo_cp_flags(a, b);
            if (a == b) {
                a = zo_pk(hl + 1u);
                f = zo_cp_flags(a, c);
                if (!(f & 1u)) { t += 122u; n += 15u; break; }
                t += 273u; n += 35u;
            } else if (f & 1u) { t += 246u; n += 30u; }
            else { t += 95u; n += 10u; break; }
            de = hl;
            hl = (hl + 4u + zo_pk2(hl + 2u)) & 0xFFFFu;
            skipped = 1;
        }
        zo_po2((sp - 2u) & 0xFFFFu, 0x1978u);
        if (skipped) { zo_po2((sp - 4u) & 0xFFFFu, 0x197Du); zo_po2((sp - 6u) & 0xFFFFu, de); }
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f; z->de.w = (uint16_t)de; z->hl.w = (uint16_t)hl;
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x300F: case 0x3014: case 0x30CA: {   /* the calculator's subtraction, addition, multiplication on the numbers at
                                         * HL and DE: the result at HL (bit for bit as the calculator's); HL DE kept; the
                                         * other registers, the second number's bytes as the work leaves them and the time
                                         * not as the original's; report 6 past range */
        zxn a, b, r;
        uint32_t i, hl = z->hl.w, de = z->de.w;
        int rc;
        for (i = 0; i < 5u; i++) { a.b[i] = zo_pk(hl + i); b.b[i] = zo_pk(de + i); }
        rc = at == 0x300Fu ? zxn_sub(&r, &a, &b) : at == 0x3014u ? zxn_add(&r, &a, &b) : zxn_mul(&r, &a, &b);
        if (rc) return zo_raise(z, 6);
        for (i = 0; i < 5u; i++) zo_po(hl + i, r.b[i]);
        zo_cost(z, at == 0x30CAu ? 3000u : 1500u, 0);   /* (about) */
        return zo_pop(z);
    }
    case 0x1A28: {                      /* (a line number at HL printed in 4 places, measured: its two bytes high first, HL on
                                         * one; leading zeros as spaces, the thousands '0' + n / 1000 (past 9 the
                                         * characters after '9'); BC FFF6, DE kept, A F the last character's. Time: 6,816
                                         * T-states and R 35 (the lower screen 6,624 and 5), and per place but the units a
                                         * space 111 / 12, a digit d 27 d / 3 d, a 0 after a digit 102 / 11) */
        uint32_t v = (uint32_t)zo_pk(z->hl.w) << 8 | zo_pk((z->hl.w + 1u) & 0xFFFFu), d[4], k, on = 0, lo = zo_pk(SV_TV_FLAG) & 1u;
        uint32_t t = lo ? 6624u : 6816u, n = lo ? 5u : 35u;
        d[0] = v / 1000u; d[1] = v / 100u % 10u; d[2] = v / 10u % 10u; d[3] = v % 10u;
        for (k = 0; k < 3u; k++) {
            if (!on && !d[k]) { zo_print_char(' '); t += 111u; n += 12u; continue; }
            zo_print_char(0x30u + d[k]);
            if (d[k]) { t += 27u * d[k]; n += 3u * d[k]; } else { t += 102u; n += 11u; }
            on = 1;
        }
        zo_print_char(0x30u + d[3]);
        z->hl.w = (uint16_t)(z->hl.w + 1u); z->bc.w = 0xFFF6u;
        z->af.b.h = zo_last_attr; z->af.b.l = lo ? 0x18u : 0x5Cu;
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x1A1B: {                      /* OUT-NUM-1 (measured): BC (a line's number) printed without padding, its thousands
                                         * as the character '0' + BC / 1000 (past 9 the characters after '9'); BC FFF6
                                         * after; from 32768 on "0" alone, BC kept; DE HL kept, A F the
                                         * last character's; the time about (by the digits) */
        uint32_t v = z->bc.w, d[4], k, on = 0, nd = 0;
        if (v & 0x8000u) {              /* ("0") */
            zo_print_char('0');
            nd = 1;
        } else {
            d[0] = v / 1000u; d[1] = v / 100u % 10u; d[2] = v / 10u % 10u; d[3] = v % 10u;
            for (k = 0; k < 4u; k++)
                if (on || d[k] || k == 3u) { zo_print_char(0x30u + d[k]); on = 1; nd++; }
            z->bc.w = 0xFFF6u;
        }
        z->af.b.h = zo_last_attr; z->af.b.l = (zo_pk(SV_TV_FLAG) & 1u) ? 0x18u : 0x5Cu;
        if (v & 0x8000u) zo_cost(z, 1689u, 96u);
        else {                          /* (fitted on 80 numbers: within 130 T-states) */
            uint32_t t = 2024u + (nd > 3u ? 1620u + 28u * d[0] : 0u) + (nd > 2u ? 1706u + 20u * d[1] : 0u) + (nd > 1u ? 1691u + 20u * d[2] : 0u);
            zo_cost(z, t, 12u);
        }
        return zo_pop(z);
    }
    case 0x2DE3: {                      /* PRINT-FP: the top number off the calculator stack, printed as PRINT prints it
                                         * (measured: 0 BC B 5C, DE STKEND, HL the number's place; else AF 0054, BC 0, DE
                                         * 5C30, HL MEMBOT's 5CA1 + its digits, BREG the digits; MEMBOT's work not kept) */
        zxn v;
        char s[24];
        uint32_t e = zo_pk2(SV_STKEND) - 5u, i, nd = 0, k;
        for (i = 0; i < 5u; i++) v.b[i] = zo_pk(e + i);
        zo_po2(SV_STKEND, e);
        k = zxn_fmt(&v, s);
        for (i = 0; i < k; i++) zo_print_char((uint8_t)s[i]);
        if (k == 1u && s[0] == '0') {
            z->af.b.h = zo_last_attr; z->af.b.l = (zo_pk(SV_TV_FLAG) & 1u) ? 0x18u : 0x5Cu;
            z->bc.b.l = 0x5Cu; z->de.w = (uint16_t)e; z->hl.w = (uint16_t)(e - 5u);
            zo_cost(z, 4789u, 60u);
        } else {                        /* (the E form's registers not measured: the digits before its E) */
            for (i = 0; i < k && s[i] != 'E'; i++) if (s[i] >= '0' && s[i] <= '9') nd++;
            zo_cost(z, 26000u + 1300u * nd, 0);   /* (about: 27,662 one digit, 29,528 three; by the number) */
            z->af.w = 0x0054u; z->bc.w = 0; z->de.w = 0x5C30u; z->hl.w = (uint16_t)(0x5CA1u + nd);
            zo_po(SV_BREG, nd);
        }
        return zo_pop(z);
    }
    case 0x03F8: {                      /* BEEP (the statement's routine): the pitch (top) and the duration off the calculator
                                         * stack, BEEPER with BASIC's BEEP's HL / DE (BEEPER returns to the caller); report B
                                         * out of range */
        zxn dur, pit;
        uint32_t e = zo_pk2(SV_STKEND), i, hl = 0, de = 0;
        int r;
        for (i = 0; i < 5u; i++) { pit.b[i] = zo_pk(e - 5u + i); dur.b[i] = zo_pk(e - 10u + i); }
        zo_po2(SV_STKEND, e - 10u);
        r = zb_beep_hd(dur, pit, &hl, &de);
        if (r == 1) return zo_raise(z, 11);
        z->hl.w = (uint16_t)hl; z->de.w = (uint16_t)de;
        zo_cost(z, ZB_BEEP_CALC, 0);    /* (the original's calculation before BEEPER; none to play: back) */
        if (r) return zo_pop(z);    /* (the original's calculation before BEEPER) */
        return ZXA_BEEPER;
    }
    case 0x0AD9: {                      /* PO-ABLE (measured): A a printable character printed at B C / HL (the screen's line and
                                         * column as the position variables count them, its address), the position kept on
                                         * (S_POSN and DF_CC, the lower screen's, the printer's) as PRINT-OUT leaves it; BC
                                         * HL the new position, D MASK_T, E ATTR_T, A the attribute, F as PO-ATTR's; the
                                         * time by the character's kind, more at the line's first column */
        uint32_t c = z->af.b.h, lo = zo_pk(SV_TV_FLAG) & 1u, pr = zo_pk(SV_FLAGS) & 2u, t, n, f = 0x5Cu, pf = zo_pk(SV_P_FLAG), a;
        int col0 = z->bc.b.l == 0x21u;
        if (pr) { zo_po(SV_P_POSN, z->bc.b.l); zo_po2(SV_PR_CC, z->hl.w); }
        else if (lo) { zo_po2(SV_SPOSNL, z->bc.w); zo_po2(SV_DF_CCL, z->hl.w); }
        else { zo_po2(SV_S_POSN, z->bc.w); zo_po2(SV_DF_CC, z->hl.w); }
        zo_last_attr = 0;
        if (c < 0x20u) zo_put(c);       /* (below a space: its glyph from CHARS, as any character) */
        else zo_print_char(c);
        a = zo_last_attr;
        if (pr) { z->bc.b.l = zo_pk(SV_P_POSN); z->hl.w = (uint16_t)zo_pk2(SV_PR_CC); }
        else if (lo) { z->bc.w = (uint16_t)zo_pk2(SV_SPOSNL); z->hl.w = (uint16_t)zo_pk2(SV_DF_CCL); }
        else { z->bc.w = (uint16_t)zo_pk2(SV_S_POSN); z->hl.w = (uint16_t)zo_pk2(SV_DF_CC); }
        if (pf & 0x10u) f = (a & 0x20u) ? (0x10u | (a & 0x28u)) : zo_szp(a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f;
        z->de.b.h = zo_pk(SV_MASK_T); z->de.b.l = zo_pk(SV_ATTR_T);
        if (c == ' ') { t = 1270u; n = 56u; }
        else if (c >= 0x80u && c <= 0x8Fu) { t = 1667u; n = 111u; }
        else if (c >= 0x90u && c <= 0xA4u) { t = 1307u; n = 60u; }
        else { t = 1260u; n = 54u; }
        if (col0) { t += c == ' ' ? 466u : c >= 0x90u && c <= 0xA4u ? 496u : c >= 0x80u && c <= 0x8Fu ? 473u : 462u; n += 54u; }
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x22E5: {                      /* PLOT-SUB (measured): COORDS C, B; the pixel at C, 175 - B set (INVERSE, P_FLAG bit
                                         * 2: reset; OVER, bit 0: XORed); then PO-ATTR's on its cell; B the pixel's mask
                                         * inverted, C P_FLAG; the stack's word below: 22EC */
        uint32_t yb = z->bc.b.h, x = z->bc.b.l, t, n;
        zo_po(SV_COORDS, x); zo_po(SV_COORDS + 1u, yb);   /* (COORDS first, y past 175 too: then report B, the stack's
                                         * words below 22EC and 24FA, measured) */
        zo_po2((z->sp.w - 2u) & 0xFFFFu, 0x22ECu);
        if (yb > 175u) { zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x24FAu); return zo_raise(z, 11); }
        zo_plot_px(z, x, yb, &t, &n);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x24BA: {                      /* DRAW-LINE (measured, black box): from COORDS, C |dx|, B |dy|, E and D their
                                         * signs (added to x and y); n the longer, m the shorter, a count from n / 2: each
                                         * of n steps adds m, and at n or more takes n off and steps both ways, else along
                                         * the longer only; each point through PLOT-SUB (COORDS, y past 175: B); x past
                                         * 0-255: B before it. After: A and C the count (n / 2 again), B 0, H n, L m, DE
                                         * kept, F as the last point's PO-ATTR leaves it. Time 82 (77 when |dy| is the
                                         * longer) + 156 a step along, 167 a step both ways, + PLOT-SUB's; R 14 (13) + 23 /
                                         * 25 + PLOT-SUB's; n 0: 35 T-states, A 0, F 44, BC 0 */
        uint32_t ax = z->bc.b.l, ay = z->bc.b.h, xm = ax >= ay, n = xm ? ax : ay, m = xm ? ay : ax, acc = n >> 1, i, de = z->de.w;
        int32_t sx = (int8_t)z->de.b.l, sy = (int8_t)z->de.b.h, x = (int32_t)zo_pk(SV_COORDS), y = (int32_t)zo_pk(SV_COORDS + 1u);
        uint32_t tt = xm ? 82u : 77u, nn = xm ? 14u : 13u, t, r;
        if (!n) {
            z->af.w = 0x0044u; z->bc.w = 0;
            zo_cost(z, 35u, 5u);
            return zo_pop(z);
        }
        for (i = 0; i < n; i++) {
            uint32_t d;
            acc += m;
            d = acc >= n;
            if (d) acc -= n;
            tt += d ? 167u : 156u; nn += d ? 25u : 23u;
            if (d || xm) x += sx;
            if (d || !xm) y += sy;
            zo_po2((z->sp.w - 2u) & 0xFFFFu, de);   /* (the stack's words below: DE, the point's call, PLOT-SUB's) */
            if (x < 0 || x > 255) { zo_cost(z, tt, nn); zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x24FAu); return zo_raise(z, 11); }
            zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x24F1u); zo_po2((z->sp.w - 6u) & 0xFFFFu, 0x22ECu);
            zo_po(SV_COORDS, (uint32_t)x); zo_po(SV_COORDS + 1u, (uint32_t)y & 0xFFu);
            if (y < 0 || y > 175) { zo_cost(z, tt, nn); return zo_raise(z, 11); }
            zo_plot_px(z, (uint32_t)x, (uint32_t)y, &t, &r);
            tt += t + (x == 255 ? 10u : 0u); nn += r;   /* (a point at x 255: 10 T-states more, measured) */
        }
        z->af.b.h = (uint8_t)acc;
        z->bc.w = (uint16_t)acc;
        z->hl.w = (uint16_t)(n << 8 | m);
        z->de.w = (uint16_t)de;
        zo_cost(z, tt, nn);
        return zo_pop(z);
    }
    case 0x0E00: {                      /* CL-SCROLL (measured): the B lines over the bottom one each take the line under it
                                         * (pixels and attributes), then the bottom line cleared as CL-LINE with BC 0100
                                         * leaves it (its registers, its stack's bytes) */
        static const uint32_t TA[24] = {20500u, 29651u, 38835u, 47094u, 53621u, 59763u, 65889u, 72468u, 81843u, 91027u, 100435u, 109204u, 117385u, 123824u, 129914u, 135991u, 143497u, 151731u, 161172u, 170323u, 179507u, 187645u, 193880u, 199256u};
        static const uint32_t TB[24] = {20500u, 29682u, 38866u, 47102u, 53629u, 59771u, 65897u, 72468u, 81843u, 91027u, 100435u, 109204u, 117393u, 123832u, 129922u, 135999u, 143497u, 151731u, 161172u, 170354u, 179507u, 187653u, 193888u, 199264u};
        static const uint8_t RA[24] = {107u, 43u, 107u, 43u, 107u, 43u, 107u, 91u, 27u, 91u, 27u, 91u, 27u, 91u, 27u, 11u, 75u, 11u, 75u, 11u, 75u, 11u, 75u, 59u};
        uint32_t b = z->bc.b.h, tv = zo_pk(SV_TV_FLAG) & 1u, a = zo_pk(tv ? SV_BORDCR : SV_ATTR_P), s = (a * 2u) & 0xFFu, y, r, x;
        if (b < 1u || b > 24u) b = b ? 24u : 1u;   /* (B past the screen: not measured, kept on it) */
        for (y = b < 23u ? 23u - b : 0u; y < 23u; y++) {   /* (B lines over the bottom one: B 23 and 24 the whole screen) */
            for (r = 0; r < 8u; r++) {
                uint32_t d = 0x4000u | ((y & 0x18u) << 8) | (r << 8) | ((y & 7u) << 5), q = 0x4000u | (((y + 1u) & 0x18u) << 8) | (r << 8) | (((y + 1u) & 7u) << 5);
                for (x = 0; x < 32u; x++) zo_po(d + x, zo_pk(q + x));
            }
            for (x = 0; x < 32u; x++) zo_po(0x5800u + y * 32u + x, zo_pk(0x5820u + y * 32u + x));
        }
        zo_po2((z->sp.w - 2u) & 0xFFFFu, 0x0100u); zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x0E71u); zo_po2((z->sp.w - 6u) & 0xFFFFu, 0x57E0u);
        zo_cls_lines(23u, 1u, a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)((tv ? 0u : 0x40u) | (s & 0x08u) | ((s & 0x02u) << 4));
        z->bc.w = 0x0121u; z->de.w = 0x5B00u; z->hl.w = 0x5AFFu;
        zo_cost(z, (tv ? TB : TA)[b - 1u], RA[b - 1u] + tv);
        return zo_pop(z);
    }
    case 0x0E44: {                      /* CL-LINE (measured): B lines from the bottom cleared, their attributes ATTR_P, or
                                         * BORDCR when TV_FLAG bit 0 (the lower screen) is set; A the attribute, F its
                                         * LDIR's (Z: bit 0 reset), BC B:21, DE 5B00, HL 5AFF */
        uint32_t b = z->bc.b.h, tv = zo_pk(SV_TV_FLAG) & 1u, a = zo_pk(tv ? SV_BORDCR : SV_ATTR_P), s = (a * 2u) & 0xFFu;
        if (b < 1u || b > 24u) b = b ? 24u : 1u;   /* (B past the screen: not measured, kept on it) */
        zo_po2((z->sp.w - 2u) & 0xFFFFu, z->bc.w); zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x0E71u);
        zo_po2((z->sp.w - 6u) & 0xFFFFu, 0x4700u | (((24u - b) & 0x18u) << 8) | (((24u - b) & 7u) << 5));
        zo_cls_lines(24u - b, b, a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)((tv ? 0u : 0x40u) | (s & 0x08u) | ((s & 0x02u) << 4));
        z->bc.b.l = 0x21u; z->de.w = 0x5B00u; z->hl.w = 0x5AFFu;
        {                               /* (its time by B and the attribute's source, measured at the frame's top border:
                                         * contended screen writes) */
            static const uint32_t TA[24] = {9748u, 18974u, 28137u, 37363u, 45833u, 52096u, 58142u, 64251u, 70927u, 79697u, 89011u, 98067u, 107107u, 115700u, 121727u, 128011u, 134584u, 140567u, 149524u, 158899u, 167731u, 177043u, 185336u, 191573u};
            static const uint32_t TB[24] = {9748u, 18993u, 28137u, 37387u, 45833u, 52104u, 58150u, 64259u, 70935u, 79699u, 89011u, 98067u, 107107u, 115719u, 121727u, 128019u, 134592u, 140575u, 149524u, 158899u, 167731u, 177043u, 185355u, 191592u};
            zo_cost(z, (tv ? TB : TA)[b - 1u], 45u + 64u * (b - 1u) + tv);
        }
        return zo_pop(z);
    }
    case 0x2BF1: {                      /* STK-FETCH (measured): the top 5 bytes off the stack: A E D C B; HL STKEND */
        uint32_t e = zo_pk2(SV_STKEND) - 5u;
        z->af.b.h = zo_pk(e); z->de.b.l = zo_pk(e + 1u); z->de.b.h = zo_pk(e + 2u); z->bc.b.l = zo_pk(e + 3u); z->bc.b.h = zo_pk(e + 4u);
        zo_po2(SV_STKEND, e); z->hl.w = (uint16_t)e;
        zo_cost(z, 107u, 13u);
        return zo_pop(z);
    }
    case 0x35BF: {                      /* STK-PNTRS (measured): HL the top number, DE STKEND; F ADD HL,-5's */
        uint32_t e = zo_pk2(SV_STKEND), r = (e + 0xFFFBu) & 0xFFFFu, f = z->af.b.l;
        z->af.b.l = (uint8_t)((f & 0xC4u) | ((r >> 8) & 0x28u) | (((e & 0xFFFu) + 0xFFBu) > 0xFFFu ? 0x10u : 0u) | (e + 0xFFFBu > 0xFFFFu ? 1u : 0u));
        z->hl.w = (uint16_t)r; z->de.w = (uint16_t)e;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, e);
        zo_cost(z, 68u, 6u);
        return zo_pop(z);
    }
    case 0x2AB6: return zo_stk_store(z, 316u, 33u);
    case 0x2AB2: case 0x2AB1:           /* (FLAGS bit 6 reset first: a number; 2AB1 A 0 before) */
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x40u);
        if (at == 0x2AB1u) z->af.b.h = 0;
        return zo_stk_store(z, at == 0x2AB1u ? 343u : 339u, at == 0x2AB1u ? 36u : 35u);
    case 0x33B4: {                      /* STACK-NUM (measured): the 5 bytes at HL onto the stack (LDIR: BC 0, DE STKEND, HL past
                                         * them; F TEST-ROOM's sign, zero and carry, LDIR's others) */
        uint32_t ok, f = zo_room_flags(z, 5u, 10u, &ok), e = zo_pk2(SV_STKEND), i, last = 0, sp = z->sp.w;
        zo_po2((sp - 2u) & 0xFFFFu, 0x33BBu); zo_po2((sp - 4u) & 0xFFFFu, 0x33C3u); zo_po2((sp - 6u) & 0xFFFFu, e);
        zo_po2((sp - 8u) & 0xFFFFu, z->hl.w); zo_po2((sp - 10u) & 0xFFFFu, 0x33B1u);
        if (!ok) return zo_raise(z, 4);
        for (i = 0; i < 5u; i++) { last = zo_pk(z->hl.w + i); zo_po(e + i, last); }
        last = (last + z->af.b.h) & 0xFFu;
        zo_po2(SV_STKEND, e + 5u);
        z->af.b.l = (uint8_t)((f & 0xC1u) | (last & 0x08u) | ((last << 4) & 0x20u));
        z->bc.w = 0; z->de.w = (uint16_t)(e + 5u); z->hl.w = (uint16_t)(z->hl.w + 5u);
        zo_cost(z, 365u, 35u);
        return zo_pop(z);
    }
    case 0x34E9: {                      /* TEST-ZERO (measured): the number at HL's first 4 bytes ORed; zero: carry set */
        uint32_t v = zo_pk(z->hl.w) | zo_pk(z->hl.w + 1u) | zo_pk(z->hl.w + 2u) | zo_pk(z->hl.w + 3u), f = zo_szp(v);
        zo_po2((z->sp.w - 2u) & 0xFFFFu, z->hl.w); zo_po2((z->sp.w - 4u) & 0xFFFFu, z->bc.w);
        if (!v) { z->af.b.l = (uint8_t)((f & 0xC4u) | 1u | ((z->af.b.h | f) & 0x28u)); zo_cost(z, 115u, 16u); }
        else { z->af.b.l = (uint8_t)f; zo_cost(z, 107u, 14u); }
        return zo_pop(z);
    }
    case 0x2DA2: case 0x2DD5: case 0x1E94: case 0x1E99: {   /* FP-TO-BC, FP-TO-A, FIND-INT1, FIND-INT2 (measured): report B
                                         * when the number is negative or too big for FIND-INT's */
        uint32_t t, n;
        int c = at == 0x2DA2u || at == 0x1E99u ? zo_fp_bc(z, &t, &n) : zo_fp_a(z, &t, &n);
        if (at == 0x1E94u || at == 0x1E99u) {
            if (c || !(z->af.b.l & 0x40u)) return zo_raise(z, 11);
            t += at == 0x1E94u ? 47u : 35u; n += at == 0x1E94u ? 4u : 3u;
        }
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x1655: {                      /* MAKE-ROOM (measured): BC bytes made at HL (what was there on up moved up); the
                                         * pointers past HL - 1 follow; HL the byte before, DE the room's last, BC 0 */
        uint32_t a = z->hl.w, n = z->bc.w, ok, f = zo_room_flags(z, n, 4u, &ok), e = zo_pk2(SV_STKEND), i, last = 0, k = 0;
        if (!ok) return zo_raise(z, 4);
        for (i = 0; i < 14u; i++) {
            uint32_t sv = 0x5C4Bu + 2u * i, p = zo_pk2(sv);
            if (p > a) { zo_po2(sv, (p + n) & 0xFFFFu); k++; }
        }
        (void)f;
        {                               /* (from STKEND down to HL, to the new STKEND down: HL at STKEND itself moves no
                                         * pointer, so nothing) */
            uint32_t d = zo_pk2(SV_STKEND), off = (d - e) & 0xFFFFu;
            for (i = e + 1u; i-- > a; ) { last = zo_pk(i); zo_po((i + off) & 0xFFFFu, last); }
            last = (last + z->af.b.h) & 0xFFu;
            z->af.b.l = (uint8_t)((last & 0x08u) | ((last << 4) & 0x20u) | (e == a ? 0x40u : 0u) | (((e - a) & 0x8000u) ? 0x80u : 0u) |
                                  (e < a ? 1u : 0u));   /* (S Z C: POINTERS' last comparison, STKEND's with HL) */
            z->hl.w = (uint16_t)(a - 1u); z->de.w = (uint16_t)(a + off - 1u); z->bc.w = 0;
        }
        zo_cost(z, 1996u + 21u * (e - a + 1u) + 61u * k, 87u + 2u * (e - a + 1u) + 9u * k);   /* (measured, uncontended: a byte
                                         * moved 21, a pointer moved 61) */
        return zo_pop(z);
    }
    case 0x19E5: case 0x19E8: {         /* RECLAIM-1 (DE to HL) and RECLAIM-2 (BC bytes at HL) (measured): taken out, what
                                         * was above moved down, the pointers past them follow */
        uint32_t a = at == 0x19E5u ? z->de.w : z->hl.w, n = at == 0x19E5u ? (uint32_t)(z->hl.w - z->de.w) & 0xFFFFu : z->bc.w;
        uint32_t e = zo_pk2(SV_STKEND), i, last = 0, k = 0;
        for (i = 0; i < 14u; i++) {
            uint32_t sv = 0x5C4Bu + 2u * i, p = zo_pk2(sv);
            if (p > a) { zo_po2(sv, (p - n) & 0xFFFFu); k++; }
        }
        for (i = a; i <= e; i++) { last = zo_pk((i + n) & 0xFFFFu); zo_po(i, last); }   /* (to STKEND's own byte) */
        z->af.b.h = (uint8_t)~n;
        last = (last + z->af.b.h) & 0xFFu;
        z->af.b.l = (uint8_t)((last & 0x08u) | ((last << 4) & 0x20u));
        z->hl.w = (uint16_t)a; z->de.w = (uint16_t)(e + 1u); z->bc.w = 0;
        zo_cost(z, (at == 0x19E5u ? 2002u : 1933u) + 21u * (e - a + 1u) + 61u * k, (at == 0x19E5u ? 94u : 85u) + 2u * (e - a + 1u) + 9u * k);
        return zo_pop(z);
    }
    case 0x1F3D: return ZXA_PS_RUN;     /* PAUSE (BC frames; 0 till a key) and its end: ZX/FM's ROM's own loop */
    case 0x1F4F: return ZXA_PS_END;
    case 0x0C0A:                        /* PO-MSG: a table in RAM through ZX/FM's ROM's own loop; the original's tables (DE
                                         * 0x0095 the keywords, 0x09A1 the tape's messages, 0x1391 the reports, 0x1536 the
                                         * start's line) printed from ZX/FM's own texts; registers as measured (time not) */
        if (z->de.w == 0x0095u || z->de.w == 0x09A1u || z->de.w == 0x1391u || z->de.w == 0x1536u) {
            static const char *const TAPE[5] = {"Start tape, then press any key.", "\rProgram: ", "\rNumber array: ",
                                                "\rCharacter array: ", "\rBytes: "};
            uint32_t a = z->af.b.h, c = 0, f;
            const char *s = 0;
            if (z->de.w == 0x0095u) s = a < 91u ? ZO_TOKEN[a] : 0;
            else if (z->de.w == 0x1391u) s = a < 28u ? ZO_REPORT[a] : 0;
            else if (z->de.w == 0x09A1u) s = a < 5u ? TAPE[a] : 0;
            else s = a == 0u ? ", " : a == 1u ? "@ ZX/FM v1.0" : 0;
            for (; s && *s; s++) { c = (uint8_t)*s; zo_print_char(c); }
            z->bc.w = (uint16_t)zo_pk2((zo_pk(SV_TV_FLAG) & 1u) ? SV_SPOSNL : SV_S_POSN);
            if (c == '$' || c >= 0x41u) { a = 0; f = zo_cp_flags(0x80u, 0x82u); }
            else { a = (c * 2u) & 0xFFu; f = zo_cp_flags(a, 0x82u); }
            z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f;
            z->de.w = z->hl.b.l;
            return zo_pop(z);
        }
        return ZXA_PM_RUN;
    case 0x22B0: case 0x22B1: case 0x22B2: {   /* (PIXEL-ADD's inside, measured: 22B0 B the line A; 22B1 carry reset
                                         * first; 22B2 with the carry given: HL the byte from A's top bits, the carry, B's
                                         * low six, C / 8; A C AND 7) */
        uint32_t a = z->af.b.h, b = z->bc.b.h, c = z->bc.b.l, cy = z->af.b.l & 1u, h;
        if (at == 0x22B0u) b = a;
        if (at != 0x22B2u) cy = 0;
        h = 0x40u | cy << 5 | ((a >> 3) & 0x18u) | (b & 7u);
        z->bc.b.h = (uint8_t)b;
        z->hl.w = (uint16_t)(h << 8 | ((b >> 3) & 7u) << 5 | c >> 3);
        z->af.b.h = (uint8_t)(c & 7u); z->af.b.l = (uint8_t)(zo_szp(c & 7u) | 0x10u);
        zo_cost(z, at == 0x22B0u ? 111u : at == 0x22B1u ? 107u : 103u, at == 0x22B0u ? 24u : at == 0x22B1u ? 23u : 22u);
        return zo_pop(z);
    }
    case 0x2294: case 0x2297: {         /* (BORDER's: 2294 FIND-INT1 first; a colour over 7: report K; then BORDER-1) */
        if (at == 0x2294u) {
            uint32_t t, n;
            if (zo_fp_a(z, &t, &n) || !(z->af.b.l & 0x40u)) return zo_raise(z, 11);
            zo_cost(z, t + 64u, n + 5u);
        }
        if (z->af.b.h >= 8u) return zo_raise(z, 20);
        z->af.b.l = (uint8_t)zo_cp_flags(z->af.b.h, 8u);
        zo_cost(z, 14u, 2u);
        return 0x229Bu;
    }
    case 0x30A9: {                      /* HL=HL*DE (measured): 16 steps of the multiplier's bits from its top, HL doubled and
                                         * DE added at a 1; an overflow stops it with carry set; each instruction's flags */
        uint32_t d = z->de.w, hl = 0, i, f = z->af.b.l, t = 36u, n = 5u, c = z->hl.b.l, a = z->hl.b.h;
        for (i = 0; i < 16u; i++) {
            uint32_t s = hl * 2u, co, bit;
            f = (f & 0xC4u) | ((s >> 8) & 0x28u) | ((hl & 0x800u) ? 0x10u : 0u) | (s >> 16);   /* (ADD HL,HL) */
            hl = s & 0xFFFFu; t += 11u; n += 1u;
            if (s > 0xFFFFu) { t += 12u; n += 1u; break; }                                    /* (JR C: out) */
            t += 7u; n += 1u;
            co = c >> 7; c = (c << 1) & 0xFFu; f = zo_szp(c) | co;                              /* (RL C) */
            bit = a >> 7; a = ((a << 1) | co) & 0xFFu; f = (f & 0xC4u) | (a & 0x28u) | bit;     /* (RLA) */
            t += 12u; n += 3u;
            if (bit) {
                s = hl + d;
                f = (f & 0xC4u) | ((s >> 8) & 0x28u) | (((hl & 0xFFFu) + (d & 0xFFFu)) > 0xFFFu ? 0x10u : 0u) | (s >> 16);
                hl = s & 0xFFFFu; t += 7u + 11u; n += 2u;                                        /* (JR NC on, ADD HL,DE) */
                if (s > 0xFFFFu) { t += 12u; n += 1u; break; }
                t += 7u; n += 1u;
            } else { t += 12u; n += 1u; }
            t += i == 15u ? 8u : 13u; n += 1u;                                                   /* (DJNZ) */
        }
        z->hl.w = (uint16_t)hl; z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)f;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, z->bc.w);   /* (BC kept on the stack meanwhile) */
        zo_cost(z, t + 20u, n + 2u);
        return zo_pop(z);
    }
    case 0x22DF:                        /* PLOT with BC its point (measured): PLOT-SUB, then TEMPS (the stack's word below
                                         * 22E2, as a CALL leaves it; 17 + 10 T-states) */
        zo_cost(z, 17u, 1u);
        zo_push(z, 0x22E2u);
        return 0x22E5u;
    case 0x0CD2:                        /* (measured: the whole screen scrolled as CL-SCROLL with B 23 does it, then 0CD5's
                                         * work; the time the two's own) */
        z->bc.b.h = 0x17u;
        zo_cost(z, 0u, 2u);
        zo_push(z, 0x0CD5u);
        return 0x0E00u;
    case 0x3008:                        /* (programs' CALL 3008, measured: every flag but the carry reset, nothing else
                                         * changed, memory not read; 34 T-states) */
        z->af.b.l &= 1u;
        zo_cost(z, 34u, 5u);
        return zo_pop(z);
    case 0x2477: {                      /* DRAW x,y with the two numbers on the calculator stack (measured): y off the top,
                                         * then x, each as FP-TO-A (past 255: B), their signs into D and E; DRAW-LINE from
                                         * COORDS, then TEMPS; BREG |y|; 205 T-states and R 19 besides, 11 and 2 more for
                                         * each number below 0 */
        uint32_t t1, n1, t2, n2, ay, sy, sx;
        if (zo_fp_a(z, &t1, &n1)) return zo_raise(z, 11);
        ay = z->af.b.h; sy = z->af.b.l & 0x40u ? 0x01u : 0xFFu;
        if (zo_fp_a(z, &t2, &n2)) return zo_raise(z, 11);
        zo_po(SV_BREG, ay);
        sx = z->af.b.l & 0x40u ? 0x01u : 0xFFu;
        z->bc.w = (uint16_t)(ay << 8 | z->af.b.h);
        z->de.w = (uint16_t)(sy << 8 | sx);
        zo_cost(z, t1 + t2 + 205u + (sx == 0xFFu ? 11u : 0u) + (sy == 0xFFu ? 11u : 0u),
                n1 + n2 + 19u + (sx == 0xFFu ? 2u : 0u) + (sy == 0xFFu ? 2u : 0u));
        zo_push(z, 0x22E2u);            /* (DRAW-LINE's RET to TEMPS through 22E2's jump) */
        return 0x24BAu;
    }
    case 0x22F0: {                      /* PLOT-SUB's tail (measured): A rotated right B times (0: 256) the mask, the byte at
                                         * HL combined with it, PO-ATTR on HL's cell; 238 T-states + 17 a turn, R 36 + 2 */
        uint32_t b = z->bc.b.h ? z->bc.b.h : 256u, m = z->af.b.h, t = 238u + 17u * b, n = 36u + 2u * b;
        m = ((m >> (b & 7u)) | (m << (8u - (b & 7u)))) & 0xFFu;
        zo_px_mask(z, z->hl.w, m, &t, &n);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x19B8: {                      /* NEXT-ONE (measured): HL a program line or a variable, DE the next one, BC its
                                         * size, HL kept (and below the stack); a line 4 + its length, a string or an
                                         * array 3 + its length, a one-letter number 6, a FOR variable 19, a long name's
                                         * number its name and 5; A the first byte (lines, strings, arrays), the second
                                         * (one-letter numbers, FOR), the one after the name; F as ADD HL,BC leaves it,
                                         * S and V as next - HL leaves them for lines, strings and arrays (else 0) */
        uint32_t h = z->hl.w, b0 = zo_pk(h), k = b0 & 0xE0u, n, a, t, r, s, full = 0;
        if (b0 < 0x40u) { n = 4u + zo_pk2(h + 2u); a = b0; t = 148u; r = 20u; full = 1; }
        else if (k == 0x40u || k == 0x80u || k == 0xC0u) { n = 3u + zo_pk2(h + 1u); a = b0; t = 157u; r = 22u; full = 1; }
        else if (k == 0x60u) { n = 6u; a = zo_pk(h + 1u); t = 192u; r = 26u; }
        else if (k == 0xE0u) { n = 19u; a = zo_pk(h + 1u); t = 194u; r = 27u; }
        else {                          /* (a long name: its bytes to the one with bit 7 set) */
            uint32_t i = 1;
            while (!(zo_pk(h + i) & 0x80u) && i < 0x10000u) i++;
            n = i + 6u; a = zo_pk(h + i + 1u); t = 196u + 29u * i; r = 27u + 4u * i;
        }
        n &= 0xFFFFu;
        s = h + n;
        z->af.b.l = (uint8_t)(((s >> 8) & 0x28u) | (((h & 0xFFFu) + (n & 0xFFFu)) > 0xFFFu ? 0x10u : 0u) | (s > 0xFFFFu ? 1u : 0u) |
                              (full ? ((n >> 8) & 0x80u) | ((((s ^ h) & (s ^ n)) & 0x8000u) ? 4u : 0u) : 0u));
        z->af.b.h = (uint8_t)a;
        z->bc.w = (uint16_t)n; z->de.w = (uint16_t)s;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, h);
        zo_cost(z, t, r);
        return zo_pop(z);
    }
    case 0x2307: {                      /* STK-TO-BC (measured): y off the calculator stack, then x, each as FP-TO-A (past
                                         * 255: B); B |y|, C |x|, D and E their signs (1 or FF), BREG |y|, A and F as
                                         * x's leaves them */
        uint32_t t1, n1, t2, n2, ay, sy, sx;
        if (zo_fp_a(z, &t1, &n1)) return zo_raise(z, 11);
        ay = z->af.b.h; sy = z->af.b.l & 0x40u ? 0x01u : 0xFFu;
        if (zo_fp_a(z, &t2, &n2)) return zo_raise(z, 11);
        zo_po(SV_BREG, ay);
        sx = z->af.b.l & 0x40u ? 0x01u : 0xFFu;
        z->bc.w = (uint16_t)(ay << 8 | z->af.b.h);
        z->de.w = (uint16_t)(sy << 8 | sx);
        {                               /* (the stack's words below, as the original leaves them) */
            uint32_t s = z->sp.w;
            zo_po2((s - 2u) & 0xFFFFu, ay << 8 | sy); zo_po2((s - 4u) & 0xFFFFu, 0x230Fu); zo_po2((s - 6u) & 0xFFFFu, 0x2317u);
            zo_po2((s - 8u) & 0xFFFFu, z->af.w); zo_po2((s - 10u) & 0xFFFFu, z->hl.w); zo_po2((s - 12u) & 0xFFFFu, zo_pk2(SV_STKEND));
            zo_po2((s - 14u) & 0xFFFFu, 0x2DB7u);
        }
        zo_cost(z, t1 + t2 + STK_BC_T + (sx == 0xFFu ? 11u : 0u) + (sy == 0xFFu ? 8u : 0u),
                n1 + n2 + STK_BC_R + (sx == 0xFFu ? 2u : 0u) + (sy == 0xFFu ? 2u : 0u));
        return zo_pop(z);
    }
    case 0x107F:                        /* (where ERR_SP points while the original's editor or INPUT runs, so in a snapshot
                                         * taken then; measured: a report there sounds the rasp, BEEPER with HL 1A90 and DE
                                         * RASP, and editing goes on): ERR_NR FF, the rasp, then ZX/FM's editor, its own
                                         * report address at ERR_SP from now on */
        zo_po(SV_ERR_NR, 0xFF);
        z->sp.w = (uint16_t)zo_pk2(SV_ERR_SP);
        zo_po2(z->sp.w, ZXA_MAIN_4);
        z->hl.w = 0x1A90u; z->de.w = (uint16_t)zo_pk(SV_RASP);
        zo_push(z, ZXA_MAIN);
        return ZXA_BEEPER;
    case 0x28B2: {                      /* LOOK-VARS (measured on whole programs): the name at CH_ADD (letters and digits,
                                         * then '$', then '(' not passed); CH_ADD after it; C its first letter's 5 bits,
                                         * + 60 a number of one letter, 20 of more, 40 a string, an array nothing more (a
                                         * string array 40); FLAGS bit 6 set for a number; A the character at CH_ADD. Found
                                         * (running, not checking syntax): HL the variable's first byte (a longer name's:
                                         * the next), DE the name's
                                         * start, carry reset; else HL the start, DE the start + 1, carry set. F as the
                                         * kind leaves it; B not as the original's (0); not a letter: report C */
        uint8_t nm[32];
        uint32_t n = 0, start, str = 0, arr, hdr = 0, cc, f;
        zb_peek_ch();
        start = zo_pk2(SV_CH_ADD);
        if (!zb_isalpha(zb_ch())) return zo_raise(z, 12);
        while (zb_isalpha(zb_ch()) || (n && zb_isdigit(zb_ch())) || (n && zb_ch() == ' ')) {
            if (zb_ch() != ' ' && n < 31u) nm[n++] = (uint8_t)zb_ch();
            zb_next();
        }
        if (zb_ch() == '$') { str = 1; zb_next(); }
        arr = zb_ch() == '(';
        cc = (zb_up(nm[0]) - 'A' + 1u) | (str ? 0x40u : arr ? 0u : n == 1u ? 0x60u : 0x20u);
        zo_po(SV_FLAGS, str ? zo_pk(SV_FLAGS) & ~0x40u : zo_pk(SV_FLAGS) | 0x40u);
        if (zo_pk(SV_FLAGS) & 0x80u) {
            if (arr) hdr = zb_arr_find(nm[0], (int)str);
            else if (!zb_var_find(nm, n, (int)str, &hdr)) hdr = 0;
        }
        if (hdr) {
            uint32_t t = zo_pk(hdr) & 0xE0u;
            f = t == 0xE0u ? 0x18u : t == 0x40u ? 0x74u : (t == 0x80u || t == 0xC0u) ? 0x5Cu : 0x10u;
            z->hl.w = (uint16_t)(hdr + (t == 0xA0u ? 1u : 0u)); z->de.w = (uint16_t)start;   /* (a longer name's: one on) */
        } else {
            f = arr ? 0x75u : 0x31u;
            z->hl.w = (uint16_t)start; z->de.w = (uint16_t)(start + 1u);
        }
        z->af.w = (uint16_t)(zb_ch() << 8 | f);
        z->bc.w = (uint16_t)cc;
        zo_cost(z, 1000u, 40u);         /* (about) */
        return zo_pop(z);
    }
    case 0x24FB: {                      /* SCANNING (measured, run mode): the expression at CH_ADD (ZX/FM's own evaluator);
                                         * a number onto the calculator stack, FLAGS bit 6 set; a string: its place and
                                         * length (the next character, DE, BC as 5 bytes), FLAGS bit 6 reset: a literal's
                                         * own place in the text, else its bytes made room for at STKBOT (the work space)
                                         * and copied there; CH_ADD at the character after; A, C that character, B 0, DE
                                         * 0078, HL CH_ADD, F 4A after ENTER, else 22 and the character's bit 7. Syntax
                                         * checking only passes over the expression */
        uint32_t c, start = zo_pk2(SV_CH_ADD);
        if (zo_pk(SV_FLAGS) & 0x80u) {
            zb_val v;
            zb.spn = 0;
            zb.err = 0;
            if (zb_expr(&v, 0)) {
                uint32_t code = zb.err && zb.err != 0xFFFFu ? zb.err - 1u : 12u;
                zb.err = 0;
                return zo_raise(z, code);
            }
            c = zb_peek_ch();
            if (!v.str) {
                if (zo_stk_push(&v.v)) return zo_raise(z, 4);
                zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x40u);
            } else {
                uint32_t at, i;
                zxn e;
                if (zo_pk(start) == '"' && zo_pk(start + v.n + 1u) == '"' && zo_pk2(SV_CH_ADD) == start + v.n + 2u)
                    at = start + 1u;    /* (a literal alone: its place in the text) */
                else {
                    at = zo_pk2(SV_STKBOT);
                    if (zb_make_room(at, v.n)) { zb.err = 0; return zo_raise(z, 4); }
                    for (i = 0; i < v.n; i++) zo_po(at + i, zb.sp[v.a + i]);
                }
                e.b[0] = (uint8_t)c; e.b[1] = (uint8_t)at; e.b[2] = (uint8_t)(at >> 8); e.b[3] = (uint8_t)v.n; e.b[4] = (uint8_t)(v.n >> 8);
                if (zo_stk_push(&e)) return zo_raise(z, 4);
                zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x40u);
            }
        } else {
            zb_skip_expr();
            c = zb_peek_ch();
            zo_po(SV_FLAGS, zo_pk(start) == '"' ? zo_pk(SV_FLAGS) & ~0x40u : zo_pk(SV_FLAGS) | 0x40u);
        }
        z->af.w = (uint16_t)(c << 8 | (c == 0x0Du ? 0x4Au : 0x22u | (c & 0x80u)));
        z->bc.w = (uint16_t)c; z->de.w = 0x0078u;
        z->hl.w = (uint16_t)zo_pk2(SV_CH_ADD);
        zo_cost(z, 2270u, 35u);         /* (a number alone; the original's 1,937-7,745 by the expression) */
        return zo_pop(z);
    }
    case 0x1C82: {                      /* EXPT-1NUM (measured, run mode): the numeric expression at CH_ADD evaluated (ZX/FM's
                                         * own evaluator), its value onto the calculator stack, FLAGS bit 6 set, CH_ADD at
                                         * the character after it; A and C that character, B 0, F 18, DE 0078, HL CH_ADD;
                                         * a string: report C. Syntax checking (FLAGS bit 7 reset) only passes over the
                                         * expression (the original also writes numbers' hidden forms into the text: not) */
        uint32_t c;
        if (zo_pk(SV_FLAGS) & 0x80u) {
            zxn v;
            zb.spn = 0;
            zb.err = 0;
            if (zb_num_expr(&v)) {
                uint32_t code = zb.err && zb.err != 0xFFFFu ? zb.err - 1u : 12u;
                zb.err = 0;
                return zo_raise(z, code);
            }
            if (zo_stk_push(&v)) return zo_raise(z, 4);
        } else
            zb_skip_expr();
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x40u);
        c = zb_peek_ch();
        z->af.w = (uint16_t)(c << 8 | 0x18u); z->bc.w = (uint16_t)c; z->de.w = 0x0078u;
        z->hl.w = (uint16_t)zo_pk2(SV_CH_ADD);
        zo_cost(z, 3000u, 60u);         /* (about: the original's 2,300-6,800 by the expression) */
        return zo_pop(z);
    }
    case 0x1C7A: {                      /* (two numeric expressions at CH_ADD with a comma between, measured in run mode: both
                                         * onto the calculator stack, FLAGS bit 6 set, CH_ADD after the second; A and C
                                         * that character, B 0, F 18, DE 002C, HL CH_ADD; no comma: report C, X_PTR at the
                                         * character found. Syntax checking only passes over them) */
        uint32_t c, k;
        for (k = 0; k < 2u; k++) {
            if (k && !zb_eat(',')) { zo_po2(SV_X_PTR, zo_pk2(SV_CH_ADD)); return zo_raise(z, 12); }
            if (zo_pk(SV_FLAGS) & 0x80u) {
                zxn v;
                zb.spn = 0;
                zb.err = 0;
                if (zb_num_expr(&v)) {
                    uint32_t code = zb.err && zb.err != 0xFFFFu ? zb.err - 1u : 12u;
                    zb.err = 0;
                    return zo_raise(z, code);
                }
                if (zo_stk_push(&v)) return zo_raise(z, 4);
            } else
                zb_skip_expr();
        }
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x40u);
        c = zb_peek_ch();
        z->af.w = (uint16_t)(c << 8 | 0x18u); z->bc.w = (uint16_t)c; z->de.w = 0x002Cu;
        z->hl.w = (uint16_t)zo_pk2(SV_CH_ADD);
        zo_cost(z, 6000u, 60u);         /* (about: the original's 4,900-17,900 by the expressions) */
        return zo_pop(z);
    }
    case 0x0A8A: {                      /* (PRINT-OUT's control parameters, programs' channels jump here: DE the channel's
                                         * output address from now on; TVDATA the control, A its parameter: INK to OVER
                                         * through the colour items (0x2211, D the value), AT and TAB printed) */
        uint32_t code = zo_pk(SV_TVDATA), a = z->af.b.h;
        zo_po2(zo_pk2(SV_CURCHL), z->de.w);
        if (code >= 0x10u && code <= 0x15u) {
            z->de.b.h = (uint8_t)a; z->af.b.h = (uint8_t)code;
            z->hl.w = (uint16_t)zo_pk2(SV_TVDATA);
            if (code >= 0x14u) {        /* (INVERSE, OVER: the colour items CALLed, back through 0x0A8D's RET) */
                zo_cost(z, PO_CONT_T, PO_CONT_R);
                zo_push(z, 0x0A8Du);
            } else
                zo_cost(z, PO_CONT_T + 10u, PO_CONT_R + 1u);   /* (INK to BRIGHT: jumped to) */
            return 0x2211u;
        }
        if (code == 0x16u && zo_pk(SV_TVDATA + 1u) < 22u && a < 32u)   /* (AT in range: 0x0A9B's work, the lower screen
                                         * grown as the original's; 119 T-states and R 14 more, measured) */
            return zo_po_at(z, zo_pk(SV_TVDATA + 1u), a, 119u, 14u);
        zo_print_char(code); zo_print_char(zo_pk(SV_TVDATA + 1u)); zo_print_char(a);
        {                               /* (the registers after: the print position in BC; AT: A the value, F 18, DE
                                         * the value, HL the screen's address; TAB: D 0, E kept; measured) */
            uint32_t low = zo_pk(SV_TV_FLAG) & 1u;
            z->bc.w = (uint16_t)zo_pk2(low ? SV_SPOSNL : SV_S_POSN);
            if (code == 0x16u) {
                z->af.w = (uint16_t)(a << 8 | 0x18u); z->de.w = (uint16_t)a;
                z->hl.w = (uint16_t)zo_pk2(low ? SV_DF_CCL : SV_DF_CC);
            } else
                z->de.b.h = 0;
        }
        return zo_pop(z);
    }
    case 0x03D4: return zo_beep_loop(z);   /* (BEEPER's loop entered with the caller's registers) */
    case 0x36AF: {                      /* (the calculator's INT called directly, measured: the top number made the integer
                                         * at or below it; BREG B, then A 33 F 65, C 5C, DE STKEND, HL the number; its
                                         * time 1,812 to 10,863 T-states by the number: about; the bytes it leaves above
                                         * STKEND not) */
        zxn x, r;
        zo_po(SV_BREG, z->bc.b.h);
        if (zo_stk_pop(&x)) return zo_raise(z, 4);
        zxn_int(&r, &x);
        zo_stk_push(&r);
        z->af.w = 0x3365u; z->bc.b.l = 0x5Cu;
        z->de.w = (uint16_t)zo_pk2(SV_STKEND); z->hl.w = (uint16_t)(z->de.w - 5u);
        zo_cost(z, 1828u, 86u);         /* (an integer's own time) */
        return zo_pop(z);
    }
    case 0x1634:                        /* (the K channel's flags, measured: TV_FLAG bit 0 set, FLAGS bit 5 reset, FLAGS2
                                         * bit 4 set; then TEMPS; 114 T-states and R 10 before it) */
        zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) | 1u);
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        zo_po(SV_FLAGS2, zo_pk(SV_FLAGS2) | 0x10u);
        zo_cost(z, 114u, 10u);
        return 0x0D4Du;
    case 0x1E67:                        /* (GO TO from the calculator stack, measured: FIND-INT2, then 0x1E6A) */
        zo_cost(z, 17u, 1u);
        zo_push(z, 0x1E6Au);
        return 0x1E99u;
    case 0x1E6A: case 0x1E6C: {         /* (GO TO's line in BC (0x1E6C: already in HL, BC kept; 8 T-states and R 2 less),
                                         * measured: past 61439 report B; else NEWPPC it, NSPPC 0, HL it, D 0, A H with
                                         * CP F0's flags; run mode or not) */
        uint32_t v = at == 0x1E6Au ? z->bc.w : z->hl.w, h = v >> 8, r = (h - 0xF0u) & 0xFFu;
        if (h >= 0xF0u) return zo_raise(z, 11);
        z->hl.w = (uint16_t)v; z->de.b.h = 0;
        zo_po2(SV_NEWPPC, v); zo_po(SV_NSPPC, 0);
        z->af.b.h = (uint8_t)h;
        z->af.b.l = (uint8_t)((r & 0x80u) | (r ? 0u : 0x40u) | 0x20u | (((h ^ 0xF0u) & (h ^ r) & 0x80u) ? 4u : 0u) | 3u);
        zo_cost(z, at == 0x1E6Au ? 78u : 70u, at == 0x1E6Au ? 10u : 8u);
        return zo_pop(z);
    }
    case 0x0ADC: {                      /* (the print position stored, measured: the printer (FLAGS bit 1) P_POSN C and PR_CC
                                         * HL, F 18, 77 T-states; the lower screen ECHO_E and S_POSNL BC, DF_CCL HL, F 18,
                                         * 125; the upper S_POSN BC, DF_CC HL, F 5C, 100; the carry kept) */
        uint32_t cy = z->af.b.l & 1u;
        if (zo_pk(SV_FLAGS) & 2u) {
            zo_po(SV_P_POSN, z->bc.b.l); zo_po2(SV_PR_CC, z->hl.w);
            z->af.b.l = (uint8_t)(0x18u | cy); zo_cost(z, 77u, 7u);
        } else if (zo_pk(SV_TV_FLAG) & 1u) {
            zo_po2(SV_ECHO_E, z->bc.w); zo_po2(SV_SPOSNL, z->bc.w); zo_po2(SV_DF_CCL, z->hl.w);
            z->af.b.l = (uint8_t)(0x18u | cy); zo_cost(z, 125u, 12u);
        } else {
            zo_po2(SV_S_POSN, z->bc.w); zo_po2(SV_DF_CC, z->hl.w);
            z->af.b.l = (uint8_t)(0x5Cu | cy); zo_cost(z, 100u, 10u);
        }
        return zo_pop(z);
    }
    case 0x2538: {                      /* (SCREEN$ of line C, column B, no range checked, measured: CHARS' 96 characters
                                         * from 32 tried against the cell's 8 rows, each plain or inverse by its first row;
                                         * found: a 1-character string made at STKBOT (WORKSP kept) and stacked, A it, BC
                                         * 1, DE the string; else an empty string at the cell stacked, its first byte the
                                         * cell's first + 1, A that, BC 0, DE the cell; HL STKEND, F 23. Time: each
                                         * character tried 134 T-states and R 14, its rows matched past the first 40 / 6
                                         * then 48 / 7 each, inverse 10 / 3; found 3,308 / 123 more, not found 445 / 52) */
        uint32_t line = z->bc.b.l, cell = ((0x4000u | ((line & 0x18u) << 8) | ((line & 7u) << 5)) + z->bc.b.h) & 0xFFFFu;
        uint32_t chars = (zo_pk2(SV_CHARS) + 256u) & 0xFFFFu, ch, t = 0, n = 0, e;
        for (ch = 0; ch < 96u; ch++) {
            uint32_t f = (chars + ch * 8u) & 0xFFFFu, x = zo_pk(cell) ^ zo_pk(f), inv, k;
            if (x != 0u && x != 0xFFu) { t += 134u; n += 14u; continue; }
            inv = x ? 0xFFu : 0u;
            for (k = 1; k < 8u; k++)
                if ((zo_pk((cell + k * 256u) & 0xFFFFu) ^ inv) != zo_pk((f + k) & 0xFFFFu)) break;
            if (inv) { t += 10u; n += 3u; }
            if (k == 8u) break;
            t += 134u + 40u + 48u * (k - 1u); n += 14u + 6u + 7u * (k - 1u);
        }
        e = zo_pk2(SV_STKEND);
        if (ch < 96u) {
            uint32_t at = zo_pk2(SV_STKBOT), ws = zo_pk2(SV_WORKSP);
            if (zb_make_room(at, 1u)) { zb.err = 0; return zo_raise(z, 4); }
            zo_po2(SV_WORKSP, ws);
            zo_po(at, ch + 32u);
            e = zo_pk2(SV_STKEND);
            zo_po(e, ch + 32u); zo_po2(e + 1u, at); zo_po2(e + 3u, 1u);
            z->af.b.h = (uint8_t)(ch + 32u); z->bc.w = 1u; z->de.w = (uint16_t)at;
            t += 3308u; n += 123u;
        } else {
            uint32_t a = (zo_pk(cell) + 1u) & 0xFFu;
            zo_po(e, a); zo_po2(e + 1u, cell); zo_po2(e + 3u, 0);
            z->af.b.h = (uint8_t)a; z->bc.w = 0; z->de.w = (uint16_t)cell;
            t += 445u; n += 52u;
        }
        zo_po2(SV_STKEND, e + 5u);
        z->af.b.l = 0x23u; z->hl.w = (uint16_t)(e + 5u);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x35D0: {                      /* (a 1-character string of A, measured: a byte made at STKBOT holding A, the string
                                         * (A, its address, 1) stacked, FLAGS bit 6 reset; BC 1, DE STKEND, HL the byte, F
                                         * 23; no room: report 4; 2,859 T-states) */
        uint32_t at = zo_pk2(SV_STKBOT), ws = zo_pk2(SV_WORKSP), e;
        if (zb_make_room(at, 1u)) { zb.err = 0; return zo_raise(z, 4); }
        zo_po2(SV_WORKSP, ws);          /* (WORKSP kept: the room is the work space's end) */
        zo_po(at, z->af.b.h);
        e = zo_pk2(SV_STKEND);
        zo_po(e, z->af.b.h); zo_po2(e + 1u, at); zo_po2(e + 3u, 1u);
        zo_po2(SV_STKEND, e + 5u);
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x40u);
        z->af.b.l = 0x23u; z->bc.w = 1u; z->de.w = (uint16_t)(e + 5u); z->hl.w = (uint16_t)at;
        zo_cost(z, 2859u, 49u);
        return zo_pop(z);
    }
    case 0x0DFE:                        /* (CL-SCROLL of the whole screen, measured: B 17 then 0x0E00; with contention its
                                         * time 0x0E00's own, which 0x0E00's table gives) */
        z->bc.b.h = 0x17u;
        zo_cost(z, 0, 1u);
        return 0x0E00u;
    case 0x1615:                        /* (CHAN-OPEN past the stream: HL the channel, made current, its flags) */
        zo_chan_flags(z->hl.w);
        return zo_chan_regs(z, 1);
    case 0x1FF8:                        /* (ENTER printed on the current channel, measured: RST 10 with A 0D, BC DE HL kept) */
        z->af.b.h = 0x0Du;
        zo_cost(z, 28u, 3u);
        return 0x0010u;
    case 0x1642:                        /* (the S channel's flags, measured: TV_FLAG bit 0 reset, FLAGS and FLAGS2 kept; then
                                         * TEMPS; 56 T-states and R 5 before it) */
        zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) & ~1u);
        zo_cost(z, 56u, 5u);
        return 0x0D4Du;
    case 0x0EDF: {                      /* (the printer's buffer cleared, measured: 5B00-5BFF zeros, PR_CC's low byte 00 (its
                                         * high byte kept), then CL-SET with BC 0021 on the current channel; 6,728
                                         * T-states and R 9 before it without contention) */
        uint32_t a;
        for (a = 0x5B00u; a < 0x5C00u; a++) zo_po(a, 0);
        zo_po(SV_PR_CC, 0);
        z->bc.w = 0x0021u;
        zo_cost(z, 6728u, 9u);
        return 0x0DD9u;
    }
    case 0x0D34:                        /* (jumped to by an adventure engine's quit, measured: whatever the registers, the
                                         * stack, DF_SZ and TV_FLAG, the machine starts again, its start's first OUT 439
                                         * T-states later than from 0000; R not seen) */
        zo_cost(z, 439u, 60u);
        return 0x0000u;
    case 0x2DA5: {                      /* (FP-TO-BC entered past its start, measured: FP-TO-BC's registers; its time and
                                         * MEMBOT's bytes for numbers below 0 not as the original's) */
        uint32_t t, n;
        (void)zo_fp_bc(z, &t, &n);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x335B: return zo_calc(z);     /* (the calculator's entry: CALLed, or RET to, with the literals after) */
    case 0x22E2:                        /* (on to TEMPS) */
        zo_cost(z, 10u, 1u);
        return 0x0D4Du;
    case 0x1B76: return zb_stmt_ret(z, 1);   /* (STMT-RET: machine code going on with the program) */
    case 0x1B7D: return zb_stmt_ret(z, 0);
    case 0x1EB7: {                      /* CLEAR's work with BC its number (measured, black box): BC past P_RAMT or under
                                         * STKEND + 100 report M; else the variables gone, RESTORE, RAMTOP BC (3E there, 00
                                         * under it), ERR_SP and SP BC - 3 (the word there the one under the return address), CLS, COORDS 0; A 0, F as
                                         * P_RAMT - BC leaves them (SBC HL,BC), BC the word under the return address on the
                                         * caller's stack (its error address: it goes under the new stack too), DE BC - 1,
                                         * HL the return address; 210,825 T-states */
        uint32_t b = z->bc.w, top = zo_pk2(SV_P_RAMT), r = (top - b) & 0xFFFFu, ret, hl0;
        if (b > top || b < zo_pk2(SV_STKEND) + 100u) return zo_raise(z, 22);
        ret = zo_pop(z);
        hl0 = zo_pk2(z->sp.w);
        zb_clear_vars();
        zo_po2(SV_RAMTOP, b);
        zo_po(b, 0x3E); zo_po((b - 1u) & 0xFFFFu, 0);
        zo_po2((b - 3u) & 0xFFFFu, hl0);  /* (the error's address, from the caller's stack) */
        zo_po2(SV_ERR_SP, (b - 3u) & 0xFFFFu);
        z->sp.w = (uint16_t)(b - 3u);
        zo_po2(SV_DATADD, zo_pk2(SV_PROG) - 1u);
        zo_cl_all(z);                   /* (CLS as 0x0D6B's: CL-ALL, then CLS-LOWER's state) */
        zo_cls_lower_entry(z);
        zo_po2(SV_COORDS, 0);
        z->af.b.h = 0;
        z->af.b.l = (uint8_t)(((r >> 8) & 0xA8u) | (r ? 0u : 0x40u) | 0x02u | (((top & 0xFFFu) < (b & 0xFFFu)) ? 0x10u : 0u) |
                              ((((top ^ b) & (top ^ r)) & 0x8000u) ? 0x04u : 0u));
        z->bc.w = (uint16_t)hl0; z->de.w = (uint16_t)(b - 1u); z->hl.w = (uint16_t)ret;
        zo_cost(z, 210825u, 87u);
        return ret;
    }
    case 0x2211: return zo_co_item(z);  /* (the colour items: zo_co_item) */
    case 0x2220: {                      /* (OVER's end, measured: D past 1 report K; P_FLAG bit 0 A's bit 0; B 01, C A, A 01,
                                         * F the new P_FLAG's S Z P, HL 5C92; 112 T-states) */
        uint32_t a = z->af.b.h, pf;
        if (z->de.b.h > 1u) return zo_raise(z, 20);
        pf = (zo_pk(SV_P_FLAG) & ~1u) | (a & 1u);
        zo_po(SV_P_FLAG, pf);
        z->bc.w = (uint16_t)(0x0100u | a); z->af.b.h = 1; z->af.b.l = (uint8_t)zo_szp(pf); z->hl.w = 0x5C92u;
        zo_cost(z, 112u, 16u);
        return zo_pop(z);
    }
    case 0x2207: {                      /* (a colour item from the calculator stack, measured: TVDATA A, FIND-INT1 (BREG
                                         * kept), D the value, then 0x2211's work with A the control; BC and HL as FIND-INT1
                                         * leaves them) */
        uint32_t code = z->af.b.h, t, n, bc, hl, r;
        zo_po(SV_TVDATA, code);
        if (zo_fp_a(z, &t, &n) || !(z->af.b.l & 0x40u)) return zo_raise(z, 11);
        zo_cost(z, t + 929u, n + 98u);  /* (FIND-INT1's and this entry's own, measured; then 0x2211's) */
        z->de.b.h = z->af.b.h; z->de.b.l = (uint8_t)zo_pk2(SV_STKEND);
        bc = z->af.b.h; hl = (zo_pk2(SV_STKEND) - 5u) & 0xFFFFu;
        z->af.b.h = (uint8_t)code;
        r = zo_co_item(z);
        if (zo_pk(SV_ERR_NR) == 0xFFu) { z->bc.w = (uint16_t)bc; z->hl.w = (uint16_t)hl; }
        return r;
    }
    case 0x19FB: {                      /* (the line number at E_LINE's start, measured: BC it (0 for none, BREG then B),
                                         * CH_ADD past its digits; past 9999 report C, X_PTR there; MEMBOT's mem-0 it,
                                         * mem-1 it less its last digit, mem-2 10, as the original's calculator leaves
                                         * them; A C, DE MEMBOT, HL STKEND, F as measured; its time about) */
        uint32_t p = zo_pk2(SV_E_LINE), v = 0, n = 0, prev = 0, d, i, b;
        while ((d = zo_pk(p)) >= '0' && d <= '9') { prev = v; v = v * 10u + (d - '0'); n++; p++; if (v > 99999u) v = 99999u; }
        zo_po2(SV_CH_ADD, p);
        if (!n) { zo_po(SV_BREG, z->bc.b.h); v = 0; }
        else {
            uint32_t m[3] = {v, prev * 10u, 10u};
            for (i = 0; i < 3u; i++) {
                uint32_t a = SV_MEMBOT + 5u * i;
                zo_po(a, 0); zo_po(a + 1u, 0); zo_po2(a + 2u, m[i] & 0xFFFFu); zo_po(a + 4u, 0);
            }
            if (v > 9999u) { zo_po2(SV_X_PTR, p); zo_cost(z, 3056u + 7380u * n, 90u); return zo_raise(z, 12); }
        }
        b = (v >> 8) & 0xFFu;
        z->bc.w = (uint16_t)v; z->af.b.h = (uint8_t)v;
        z->af.b.l = (uint8_t)(0x44u | ((b + 0x18u) & 0x28u) | ((b & 0x0Fu) + 8u > 0x0Fu ? 0x10u : 0u));
        z->de.w = (uint16_t)SV_MEMBOT; z->hl.w = (uint16_t)zo_pk2(SV_STKEND);
        zo_cost(z, 3056u + 7380u * n, 93u);
        return zo_pop(z);
    }
    case 0x0A9B: return zo_po_at(z, z->bc.b.h, z->bc.b.l, 0, 0);   /* (the print position from BC: zo_po_at) */
    case 0x20A0: {                      /* (measured: DF_CC the cell at S_POSN, SCR_CT 19 - its line, then CLS-LOWER; 672
                                         * T-states and R 55 before it, with contention: CLS-LOWER's own time a table measured
                                         * with it) */
        uint32_t x = 33u - zo_pk(SV_S_POSN), y = 24u - zo_pk(SV_S_POSN + 1u);
        zo_po2(SV_DF_CC, ((0x4000u | ((y & 0x18u) << 8) | ((y & 7u) << 5)) + x) & 0xFFFFu);
        zo_po(SV_SCR_CT, (0x19u - zo_pk(SV_S_POSN + 1u)) & 0xFFu);
        zo_cost(z, 672u, 55u);
        return 0x0D6Eu;
    }
    case 0x0D94:                        /* (the lower screen's position to its last line, measured: TV_FLAG bit 0 set, then
                                         * CL-SET with BC 1721; 708 T-states and R 83 before it, nothing seen done there) */
        zo_po(SV_TV_FLAG, zo_pk(SV_TV_FLAG) | 1u);
        z->bc.w = 0x1721u;
        zo_cost(z, 708u, 83u);
        return 0x0DD9u;
    case 0x15F2:                        /* (RST 10's body past 0x0010's JP: RST 10's work, 10 T-states and R 1 less) */
        zo_less = 10u;
        z->r = (uint8_t)((z->r & 0x80u) | ((z->r - 1u) & 0x7Fu));
        return 0x0010u;
    case 0x2D2E:                        /* (STACK-BC's LD IY's last byte, 5C, run as LD E,H: then 0x2D2F) */
        z->de.b.l = z->hl.b.h;
        zo_cost(z, 4u, 1u);
        return 0x2D2Fu;
    case 0x2D2F: {                      /* (STACK-BC past its IY: measured, 14 T-states and R 2 less, IY kept) */
        uint32_t iy = z->iy.w, r = zo_stack_bc(z, z->bc.b.l, z->bc.b.h, 775u, 85u);
        z->iy.w = (uint16_t)iy;
        return r;
    }
    case 0x0D9F: case 0x0DCF:           /* (a channel's addresses at HL, measured: DE its output; 0x0D9F also 10A8 its input
                                         * and then CL-SET with BC 1721, 125 T-states and R 17 before; 0x0DCF CL-SET with BC
                                         * 1821, 49 and 6) */
        zo_po(z->hl.w, z->de.b.l); zo_po((z->hl.w + 1u) & 0xFFFFu, z->de.b.h);
        if (at == 0x0D9Fu) { zo_po2((z->hl.w + 2u) & 0xFFFFu, 0x10A8u); z->bc.w = 0x1721u; zo_cost(z, 125u, 17u); }
        else { z->bc.w = 0x1821u; zo_cost(z, 49u, 6u); }
        return 0x0DD9u;
    case 0x0A4F: {                      /* (ENTER's own step with BC the position, measured: BC stored as the channel's
                                         * position, ENTER printed as RST 10's (the lower screen grown when needed); BC
                                         * the new position, DE 0, HL its cell, A 0, F 5C / 18; 841 / 947 T-states, a
                                         * growth 22,165 more) */
        uint32_t lo = zo_pk(SV_TV_FLAG) & 1u, d = zo_pk(SV_DF_SZ);
        zo_po2(lo ? SV_SPOSNL : SV_S_POSN, z->bc.w);
        zo_print_char(0x0Du);
        z->bc.w = (uint16_t)zo_pk2(lo ? SV_SPOSNL : SV_S_POSN);
        z->hl.w = (uint16_t)zo_pk2(lo ? SV_DF_CCL : SV_DF_CC);
        z->de.w = 0; z->af.w = lo ? 0x0018u : 0x005Cu;
        zo_cost(z, (lo ? 947u : 841u) + (zo_pk(SV_DF_SZ) != d ? 22165u : 0u), (lo ? 114u : 102u) + (zo_pk(SV_DF_SZ) != d ? 10u : 0u));
        return zo_pop(z);
    }
    case 0x0BE8: {                      /* (PO-ATTR's part with D the mask and E the colour given, measured: 100 T-states,
                                         * INK 9 / PAPER 9 more) */
        uint32_t t = 100u, n = 12u;
        zo_po_attr_de(z, z->hl.w, z->de.b.h, z->de.b.l, &t, &n);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x0BE4: {                      /* (PO-ATTR's part with HL the attribute, measured: 120 T-states, INK 9 / PAPER 9
                                         * more) */
        uint32_t t = 120u, n = 14u;
        zo_po_attr(z, z->hl.w, &t, &n);
        zo_cost(z, t, n);
        return zo_pop(z);
    }
    case 0x0B38: {                      /* (a block graphic's pattern, measured: MEMBOT's 8 bytes from B's low 4 bits, rows
                                         * 0-3 bit 0 0F and bit 1 F0, rows 4-7 bits 2 and 3; A the lower half's byte, F 42,
                                         * B (B >> 4) | (B AND 1) << 4, C 0, HL past them; 375 T-states) */
        uint32_t b = z->bc.b.h, up = (b & 1u ? 0x0Fu : 0u) | (b & 2u ? 0xF0u : 0u), lo = (b & 4u ? 0x0Fu : 0u) | (b & 8u ? 0xF0u : 0u), i;
        for (i = 0; i < 4u; i++) { zo_po(SV_MEMBOT + i, up); zo_po(SV_MEMBOT + 4u + i, lo); }
        z->af.w = (uint16_t)(lo << 8 | 0x42u);
        z->bc.w = (uint16_t)(((b >> 4) | ((b & 1u) << 4)) << 8);
        z->hl.w = (uint16_t)(SV_MEMBOT + 8u);
        zo_cost(z, 375u, 58u);
        return zo_pop(z);
    }
    case 0x2074: {                      /* ('#' at CH_ADD, after 0x2070's CP, measured in run mode: the expression after it
                                         * through ZX/FM's evaluator, FIND-INT1 (report B), the stream opened (report O);
                                         * CHAN-OPEN's registers, the carry reset; syntax checking passes over it) */
        zb_next();
        if (zo_pk(SV_FLAGS) & 0x80u) {
            zxn v;
            uint32_t t, n, s;
            zb.spn = 0;
            zb.err = 0;
            if (zb_num_expr(&v)) {
                uint32_t code = zb.err && zb.err != 0xFFFFu ? zb.err - 1u : 12u;
                zb.err = 0;
                return zo_raise(z, code);
            }
            if (zo_stk_push(&v)) return zo_raise(z, 4);
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) | 0x40u);
            s = zo_pk(SV_BREG);
            if (zo_fp_a(z, &t, &n) || !(z->af.b.l & 0x40u)) return zo_raise(z, 11);
            zo_po(SV_BREG, s);              /* (BREG kept, as the original's) */
            s = z->af.b.h;
            if (s + 3u > 18u || !zo_pk2(SV_STRMS + (s + 3u) * 2u)) return zo_raise(z, 24);
            zo_chan_open(s);
            return zo_chan_regs(z, 2);
        }
        zb_skip_expr();
        z->af.b.l = (uint8_t)(zo_szp(z->af.b.h) | 0x10u);
        zo_cost(z, 3000u, 60u);
        return zo_pop(z);
    }
    case 0x1E4F:                        /* (RANDOMIZE from the calculator stack, measured: FIND-INT2, then 0x1E52) */
        zo_cost(z, 17u, 1u);
        zo_rnd_via = 1;
        zo_push(z, 0x1E52u);
        return 0x1E99u;
    case 0x1E56:                        /* (SEED and BC FRAMES, measured: 50 T-states, flags kept) */
        z->bc.w = (uint16_t)zo_pk2(SV_FRAMES);
        zo_po2(SV_SEED, z->bc.w);
        zo_cost(z, 50u, 5u);
        return zo_pop(z);
    case 0x1E52: {                      /* (RANDOMIZE's end, measured: SEED BC, FRAMES when BC is 0; A B OR C) */
        uint32_t v = z->bc.b.h | z->bc.b.l;
        z->af.b.h = (uint8_t)v; z->af.b.l = (uint8_t)zo_szp(v);
        if (!v) z->bc.w = (uint16_t)zo_pk2(SV_FRAMES);
        zo_po2(SV_SEED, z->bc.w);
        zo_cost(z, v ? 50u : zo_rnd_via ? 65u : 70u, v ? 6u : 8u);
        zo_rnd_via = 0;
        return zo_pop(z);
    }
    case 0x0B03: {                      /* PO-FETCH (measured): the position by the channel: the printer (FLAGS bit 1): C
                                         * P_POSN, HL PR_CC (77 T-states); the upper screen: BC S_POSN, HL DF_CC (94); the
                                         * lower (TV_FLAG bit 0): BC S_POSNL, HL DF_CCL (134); F the bit test's, carry kept */
        uint32_t cy = z->af.b.l & 1u;
        if (zo_pk(SV_FLAGS) & 2u) {
            z->bc.b.l = zo_pk(SV_P_POSN); z->hl.w = (uint16_t)zo_pk2(SV_PR_CC);
            z->af.b.l = (uint8_t)(0x18u | cy); zo_cost(z, 77u, 7u);
        } else if (zo_pk(SV_TV_FLAG) & 1u) {
            z->bc.w = (uint16_t)zo_pk2(SV_SPOSNL); z->hl.w = (uint16_t)zo_pk2(SV_DF_CCL);
            z->af.b.l = (uint8_t)(0x18u | cy); zo_cost(z, 134u, 13u);
        } else {
            z->bc.w = (uint16_t)zo_pk2(SV_S_POSN); z->hl.w = (uint16_t)zo_pk2(SV_DF_CC);
            z->af.b.l = (uint8_t)(0x5Cu | cy); zo_cost(z, 94u, 9u);
        }
        return zo_pop(z);
    }
    case 0x0A7D: case 0x0A80: {         /* (PRINT-OUT's: TVDATA's code (0x0A7D: A), the current channel's output address
                                         * DE; HL that address's high byte's (measured: 59 / 46 T-states)) */
        uint32_t ch = zo_pk2(SV_CURCHL);
        if (at == 0x0A7Du) zo_po(SV_TVDATA, z->af.b.h);
        zo_po2(ch, z->de.w);
        z->hl.w = (uint16_t)(ch + 1u);
        if (at == 0x0A7Du) zo_cost(z, 59u, 6u); else zo_cost(z, 46u, 5u);
        return zo_pop(z);
    }
    case 0x02BF: { uint32_t t, n; zo_kb_side(zo_kb_regs(z, &t, &n, z->sp.w)); zo_cost(z, t, n); return zo_pop(z); }
    case 0x03B5: return zo_beeper(z);
    case 0x0556:                        /* (LD-BYTES: INSTANT the tape's own trap; else as the original's, zxload.h) */
        if (!zx.tape_real && zx_tape.len) { z->iff1 = z->iff2 = 0; return zx_tape_trap(z, at); }
        return zl_start(z, zo_by_hook, at);
    case 0x053F: case 0x0557: case 0x0559: case 0x0561: case 0x0562: case 0x0569: case 0x056A: case 0x056B:
    case 0x056C: case 0x0580: case 0x058F: case 0x05A3: case 0x05A9: case 0x05E3: case 0x05E7:
        return zl_start(z, zo_by_hook, at);   /* (LD-BYTES's points programs enter it at: zxload.h) */
    case 0x031E: { uint32_t t, n; zo_kt_regs(z, &t, &n); zo_cost(z, t, n); return zo_pop(z); }
    case 0x0D4D: {                      /* TEMPS: the temporary colours from the permanent ones (the upper screen: ATTR_P,
                                         * MASK_P, P_FLAG's even bits from its odd ones) or BORDCR's (the lower: P_FLAG's
                                         * even bits cleared); A the new P_FLAG, HL its address; 134 / 146 T-states */
        uint32_t pf = zo_pk(SV_P_FLAG) & 0xAAu, a;
        if (zo_pk(SV_TV_FLAG) & 1u) {
            zo_po(SV_ATTR_T, zo_pk(SV_BORDCR));
            zo_po(SV_MASK_T, 0);
            a = pf;
            zo_cost(z, 146u, 16u);
        } else {
            zo_po(SV_ATTR_T, zo_pk(SV_ATTR_P));
            zo_po(SV_MASK_T, zo_pk(SV_MASK_P));
            a = pf | (pf >> 1);
            zo_cost(z, 134u, 15u);
        }
        zo_po(SV_P_FLAG, a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)zo_szp(a);
        z->hl.w = (uint16_t)SV_P_FLAG;
        return zo_pop(z);
    }
    case 0x1CAD: {                      /* the temporary colours made permanent: ATTR_P, MASK_P, P_FLAG's odd bits from its
                                         * even ones; A the new P_FLAG, HL its address; 91 T-states */
        uint32_t pf = zo_pk(SV_P_FLAG) & 0x55u, a = pf | (pf << 1);
        zo_po(SV_ATTR_P, zo_pk(SV_ATTR_T));
        zo_po(SV_MASK_P, zo_pk(SV_MASK_T));
        zo_po(SV_P_FLAG, a);
        z->af.b.h = (uint8_t)a; z->af.b.l = (uint8_t)zo_szp(a);
        z->hl.w = (uint16_t)SV_P_FLAG;
        zo_cost(z, 91u, 10u);
        return zo_pop(z);
    }
    case 0x0DD9: {                      /* CL-SET: B the line (24 the top), C the column (33 the first): DF_CC and S_POSN (the
                                         * lower screen's DF_CCL, S_POSNL and ECHO_E); HL the cell, A and E 33 - C */
        uint32_t lo = zo_pk(SV_TV_FLAG) & 1u, b = z->bc.b.h, c = z->bc.b.l, line, a = (0x21u - c) & 0xFFu, hl;
        if (zo_pk(SV_FLAGS) & 2u) {         /* (the printer in use, measured: P_POSN C, PR_CC 5B00 + 33 - C, whatever B and
                                         * TV_FLAG; 162 T-states) */
            hl = (0x5B00u + a) & 0xFFFFu;
            zo_po(SV_P_POSN, (uint8_t)c); zo_po2(SV_PR_CC, hl);
            z->af.b.h = (uint8_t)a; z->af.b.l = 0x18u; z->de.w = (uint16_t)a; z->hl.w = (uint16_t)hl;
            zo_cost(z, 162u, 17u);
            return zo_pop(z);
        }
        line = lo ? 16u - b - zo_pk(SV_DF_SZ) : 24u - b;   /* (the lower screen: 16 - B - DF_SZ, as measured) */
        hl = (0x4000u | ((line & 0x18u) << 8) | ((line & 7u) << 5)) + a;
        zo_po2((z->sp.w - 2u) & 0xFFFFu, z->bc.w);   /* (the stack's bytes it leaves: BC, a return address) */
        zo_po2((z->sp.w - 4u) & 0xFFFFu, 0x0DF3u);
        if (lo) {
            zo_po2(SV_ECHO_E, z->bc.w); zo_po2(SV_DF_CCL, hl); zo_po2(SV_SPOSNL, z->bc.w);
            z->af.b.l = 0x18u; zo_cost(z, 374u, 46u);
        } else {
            zo_po2(SV_DF_CC, hl); zo_po2(SV_S_POSN, z->bc.w);
            z->af.b.l = 0x5Cu; zo_cost(z, 328u, 41u);
        }
        z->af.b.h = (uint8_t)a; z->de.w = (uint16_t)a; z->hl.w = (uint16_t)hl;
        return zo_pop(z);
    }
    case 0x0E9E: {                      /* CL-ADDR past its subtraction: A the line from the top: HL its first byte, D the
                                         * line, E 0, A H (OR's flags); 59 T-states */
        uint32_t a = z->af.b.h, hl = 0x4000u | ((a & 0x18u) << 8) | ((a & 7u) << 5);
        z->de.w = (uint16_t)(a << 8);
        z->hl.w = (uint16_t)hl;
        z->af.b.h = (uint8_t)(hl >> 8); z->af.b.l = (uint8_t)zo_szp(hl >> 8);
        zo_cost(z, 59u, 11u);
        return zo_pop(z);
    }
    case 0x22CE: {                      /* (POINT with the point in BC, measured: B y, C x; y past 175 report B; else the
                                         * pixel's bit stacked through STACK-A; 993 + 17 (x AND 7) T-states, R 124 + 2 a
                                         * step, without contention) */
        uint32_t x = z->bc.b.l, yb = z->bc.b.h, y = 175u - yb, a;
        if (yb > 175u) { zo_cost(z, 100u, 20u); return zo_raise(z, 11); }
        a = 0x4000u | ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | (x >> 3);
        return zo_stack_bc(z, (zo_pk(a) >> (7u - (x & 7u))) & 1u, 0, 993u + 17u * (x & 7u), 124u + 2u * (x & 7u));
    }
    case 0x24B7: {                      /* (STK-TO-BC, then DRAW-LINE: measured as the two in a row, 39 T-states less than
                                         * the two entered one after the other, 36 for y below 0) */
        uint32_t e = (zo_pk2(SV_STKEND) - 5u) & 0xFFFFu, neg = zo_pk(e) ? (zo_pk(e + 1u) & 0x80u) : zo_pk(e + 1u) == 0xFFu;
        zo_cost(z, 17u, 1u);
        zo_less = neg ? 36u : 39u;
        zo_push(z, 0x24BAu);
        return 0x2307u;
    }
    case 0x22DC: {                      /* (STK-TO-BC, then PLOT at BC: measured as the two in a row, 39 T-states less than
                                         * the two entered one after the other, 36 for y below 0, as 0x24B7) */
        uint32_t e = (zo_pk2(SV_STKEND) - 5u) & 0xFFFFu, neg = zo_pk(e) ? (zo_pk(e + 1u) & 0x80u) : zo_pk(e + 1u) == 0xFFu;
        zo_cost(z, 17u, 1u);
        zo_less = neg ? 36u : 39u;
        zo_push(z, 0x22DFu);
        return 0x2307u;
    }
    case 0x207C: {                      /* (a stream off the calculator stack opened, measured: FIND-INT1 (report B), the
                                         * stream (not open: report O), then CHAN-OPEN's work and registers) */
        uint32_t t, n, s;
        if (zo_fp_a(z, &t, &n) || !(z->af.b.l & 0x40u)) return zo_raise(z, 11);
        s = z->af.b.h;
        if (s + 3u > 18u || !zo_pk2(SV_STRMS + (s + 3u) * 2u)) return zo_raise(z, 24);
        zo_cost(z, t, n);
        zo_chan_open(s);
        return zo_chan_regs(z, 3);
    }
    case 0x2D34: {                      /* (STACK-BC's end, measured: A E D C B stacked as they are, then STACK-BC's
                                         * registers: AF 3334, C 5C, B and BREG B, DE STKEND, HL the number; 755 T-states)
                                         * */
        uint32_t ok, e = zo_pk2(SV_STKEND), b = z->bc.b.h;
        (void)zo_room_flags(z, 5u, 12u, &ok);
        if (!ok) return zo_raise(z, 4);
        zo_po(e, z->af.b.h); zo_po(e + 1u, z->de.b.l); zo_po(e + 2u, z->de.b.h); zo_po(e + 3u, z->bc.b.l); zo_po(e + 4u, b);
        zo_po2(SV_STKEND, e + 5u); zo_po(SV_BREG, b);
        z->af.w = 0x3334u; z->bc.w = (uint16_t)(b << 8 | 0x5Cu); z->de.w = (uint16_t)(e + 5u); z->hl.w = (uint16_t)e;
        zo_cost(z, 755u, 80u);
        return zo_pop(z);
    }
    case 0x2314: {                      /* (STK-TO-BC's second half, measured: FP-TO-A off the stack (past 255: report B), C
                                         * 01 for a number not below 0, else FF; B 0; A and F FP-TO-A's) */
        uint32_t t, n;
        if (zo_fp_a(z, &t, &n)) return zo_raise(z, 11);
        z->bc.w = (uint16_t)(z->af.b.l & 0x40u ? 0x01u : 0xFFu);
        zo_cost(z, t + (z->bc.b.l == 1u ? 45u : 56u), n + (z->bc.b.l == 1u ? 4u : 6u));
        return zo_pop(z);
    }
    case 0x15EF:                        /* (a digit printed, measured: E 30, A + 30 through RST 10; the time RST 10's own) */
        z->de.b.l = 0x30u; z->af.b.h = (uint8_t)(z->af.b.h + 0x30u);
        zo_cost(z, 0, 1u);
        return 0x0010u;
    case 0x0DD6:                        /* (CL-SET with BC 1821, the channel's home: measured, 10 T-states and R 1 before) */
        z->bc.w = 0x1821u;
        zo_cost(z, 10u, 1u);
        return 0x0DD9u;
    case 0x0E9F: {                      /* (CL-ADDR past 0x0E9E's first step, measured: the line's thirds from D, its rows
                                         * from A; HL the first byte, A H with OR's flags, DE kept; 55 T-states) */
        uint32_t a = z->af.b.h, hl = 0x4000u | ((z->de.b.h & 0x18u) << 8) | ((a & 7u) << 5);
        z->hl.w = (uint16_t)hl;
        z->af.b.h = (uint8_t)(hl >> 8); z->af.b.l = (uint8_t)zo_szp(hl >> 8);
        zo_cost(z, 55u, 10u);
        return zo_pop(z);
    }
    case 0x0E9B: {                      /* CL-ADDR from B (measured): the line 24 - B from the top: HL its first byte, D the
                                         * line, E kept, A H (OR's flags); 70 T-states */
        uint32_t a = (24u - z->bc.b.h) & 0xFFu, hl = 0x4000u | ((a & 0x18u) << 8) | ((a & 7u) << 5);
        z->de.b.h = (uint8_t)a;
        z->hl.w = (uint16_t)hl;
        z->af.b.h = (uint8_t)(hl >> 8); z->af.b.l = (uint8_t)zo_szp(hl >> 8);
        zo_cost(z, 70u, 13u);
        return zo_pop(z);
    }
    case 0x0E88: {                      /* (measured, whatever A, F, D and E): HL and BC (C bits 0-2) x 2000 + B x 20; A
                                         * (H rotated right three times, less 1) OR 50, D it, E L; F S Z P/V A's, bit 5
                                         * C's bit 0, bits 3 and 4 B's bits 6 and 7, carry C's bit 3; 116 T-states */
        uint32_t b = z->bc.b.h, c = z->bc.b.l, h = z->hl.b.h, hl = ((c & 7u) << 13) | (b << 5);
        uint32_t a = ((((h >> 3) | (h << 5)) - 1u) | 0x50u) & 0xFFu;
        z->de.b.h = (uint8_t)a; z->de.b.l = z->hl.b.l;
        z->bc.w = z->hl.w = (uint16_t)hl;
        z->af.b.h = (uint8_t)a;
        z->af.b.l = (uint8_t)((a & 0x80u) | (zo_parity(a) ? 4u : 0u) | ((c & 1u) << 5) | ((b >> 3) & 0x18u) | ((c >> 3) & 1u));
        zo_cost(z, 116u, 18u);
        return zo_pop(z);
    }
    case 0x229B: {                      /* BORDER's end: OUT (FE),A; BORDCR the colour rotated left three times, its ink
                                         * flipped (XOR 7) on a dark paper (bit 5 clear); the flags of that test or of the
                                         * XOR; 66 / 68 T-states */
        uint32_t a = z->af.b.h, r = ((a << 3) | (a >> 5)) & 0xFFu, c = (a >> 5) & 1u;
        int32_t at = z->t - (zo_by_hook ? 0 : 8) + 7;   /* (the OUT's port cycle: its write 8 T-states in, its contention
                                         * added) */
        uint32_t d = (uint32_t)(zx_out_xip(at, 0xFEu | (a << 8), (uint8_t)a) - at - 4);
        if (zx.cont[SV_BORDCR >> 14])   /* (BORDCR written 13 T-states before the end, after the OUT's contention: its
                                         * own) */
            d += zx_delay(at - 7 + ((r & 0x20u) ? 53 : 55) + (int32_t)d);
        if (r & 0x20u) {
            z->af.b.l = (uint8_t)(0x10u | (r & 0x28u) | c);
            zo_cost(z, 66u + d, 9u);
        } else {
            r ^= 7u;
            z->af.b.l = (uint8_t)((r & 0xA8u) | (r ? 0u : 0x40u) | (zo_parity(r) ? 0x04u : 0u));
            zo_cost(z, 68u + d, 10u);
        }
        z->af.b.h = (uint8_t)r;
        zo_po(SV_BORDCR, r);
        return zo_pop(z);
    }
    case 0x1F54: {                      /* BREAK-KEY: port 7FFE (SPACE) into A through RRA, carry set (not down): back;
                                         * else FEFE (CAPS SHIFT) the same: carry reset, both down; S Z P/V kept */
        uint32_t v = zo_in(z, 0x7FFEu), c = z->af.b.l & 1u, a = ((v >> 1) | (c << 7)) & 0xFFu;
        c = v & 1u;
        if (c) zo_cost(z, 33u, 4u);
        else {
            v = zo_in(z, 0xFEFEu);
            a = (v >> 1) & 0x7Fu;
            c = v & 1u;
            zo_cost(z, 59u, 8u);
        }
        z->af.b.h = (uint8_t)a;
        z->af.b.l = (uint8_t)((z->af.b.l & 0xC4u) | (a & 0x28u) | c);
        return zo_pop(z);
    }
    }
    return zo_raise(z, 0);              /* (none: not reached, the ROM has a hand-over only where one is here) */
}
/* the entries served at their addresses (zx48.h's M1 hook, whatever bytes lie there): zo_entry has each */
static const uint16_t ZO_HOOKS[] = {0x0074, 0x0077, 0x0078, 0x007B, 0x007D, 0x007F, 0x02BF, 0x031E, 0x0333, 0x03B5, 0x0A7D, 0x0A80, 0x0A90, 0x0B03, 0x0BDB, 0x0CD5, 0x16B0, 0x16BF, 0x16C5, 0x1E52, 0x1E94, 0x1E99, 0x2AB1, 0x2AB2, 0x2AB6,
    0x03F8, 0x0AD9, 0x196E, 0x1A1B, 0x343C, 0x2DE3, 0x300F, 0x3014, 0x30CA, 0x0C0A, 0x0E00, 0x0E44, 0x22E5, 0x2BF1, 0x2DA2, 0x2DD5, 0x33B4, 0x34E9, 0x35BF, 0x22B0, 0x22B1, 0x22B2, 0x2294, 0x2297, 0x30A9, 0x1F3D, 0x1F4F, 0x1655, 0x19E5, 0x19E8, 0x053F, 0x0556, 0x0557, 0x0559, 0x0561, 0x0562, 0x0569, 0x056A,
                                    0x056B, 0x056C, 0x0580, 0x058F, 0x05A3, 0x05A9, 0x05E3, 0x05E7, 0x0D4D, 0x0D6E, 0x0DD9, 0x0E9E, 0x1CAD, 0x1F54,
                                     0x229B, 0x2211, 0x1EB7, 0x1B76, 0x1B7D, 0x22DF, 0x22E2, 0x3008, 0x0CD2, 0x24BA, 0x2477, 0x22F0, 0x335B, 0x19B8, 0x2307, 0x2DA5, 0x1634, 0x107F, 0x36AF, 0x03D4, 0x0A8A, 0x1C82, 0x24FB, 0x28B2, 0x0D34, 0x0EDF, 0x0E9B, 0x24B7, 0x22CE, 0x1C7A, 0x1642, 0x1FF8, 0x1615, 0x1E67, 0x1E6A, 0x0DFE, 0x35D0, 0x0ADC, 0x1E4F, 0x1E56, 0x2074, 0x0B38, 0x0BE4, 0x2D2F, 0x0D94, 0x19FB, 0x2207, 0x20A0, 0x0A9B, 0x2538, 0x0DD6, 0x0E9F, 0x15EF, 0x2314, 0x2D34, 0x207C, 0x1A28, 0x2D2E, 0x15F2, 0x0BE8, 0x0A4F, 0x1E6C, 0x0D9F, 0x0DCF, 0x16B3, 0x2220, 0x0E88, 0x22DC};
static void zxos_hooks_fill(void)
{
    uint32_t i;
    for (i = 0; i < 512u; i++) zx_hookmap[i] = 0;
    for (i = 0; i < sizeof ZO_HOOKS / sizeof ZO_HOOKS[0]; i++)
        zx_hookmap[ZO_HOOKS[i] >> 5] |= 1u << (ZO_HOOKS[i] & 31u);
}
static uint32_t zxos_hook(z80_t *z, uint32_t pc)
{
    uint32_t r;
    zo_by_hook = 1;
    zo_left = 0;
    r = zo_entry(z, pc);
    zo_by_hook = 0;
    return zo_then(z, r);
}
static uint32_t zxos_trap_n(z80_t *z, uint32_t pc);
static uint32_t zxos_trap(z80_t *z, uint32_t pc)   /* routine n (the byte at pc): the new pc */
{
    zo_left = 0;
    return zo_then(z, zxos_trap_n(z, pc));
}
static uint32_t zxos_trap_n(z80_t *z, uint32_t pc)
{
    uint32_t n = zo_pk(pc);
    if (n >= ZT_TRD_BOOT && n <= ZT_TRD_W)
        return zt_trap(z, n, pc);
    switch (n) {
    case ZT_INIT: zxos_init(z); return ZXA_MAIN;
    case ZT_ERROR: { uint32_t ra = zo_pop(z); return zo_raise(z, (zo_pk(ra) + 1u) & 0xFFu); }
    case ZT_PRINT_A: {
        uint32_t out = zo_pk2(zo_pk2(SV_CURCHL));
        if (out == ZA_PRINT_OUT || out == ZA_PO_TV_1 || out == ZA_PO_TV_2) { zo_rst10(z, out != ZA_PRINT_OUT); return zo_pop(z); }
        zo_chan_swap(z);                /* (a channel of the program's own, as the original's (measured): its routine on the
                                         * other register set, HL its address, DE CURCHL + 1, the words 2758 and 15FE above
                                         * the caller's return (programs read them), A to it; its RET to 15FE: CHAN_RET's
                                         * POP HL, EXX, RET) */
        z->hl.w = (uint16_t)out;
        z->de.w = (uint16_t)(zo_pk2(SV_CURCHL) + 1u);
        zo_push(z, 0x2758u);
        zo_push(z, ZXA_CHAN_RET);
        return out;
    }
    case ZT_GET_CHAR: return zo_get_char(z, 69u, 6u);
    case ZT_NEXT_CHAR: zo_po2(SV_CH_ADD, zo_pk2(SV_CH_ADD) + 1u); return zo_get_char(z, 130u, 11u);
    case ZT_FP_CALC: return zo_calc(z);
    case ZT_BC_SPACES: {                /* BC-SPACES (measured): BC bytes made at STKBOT, the calculator stack moved up,
                                         * WORKSP kept; the room's last byte a copy of the one below it, the others as they
                                         * were; DE its first, HL its last, F LDDR's (bits 3 and 5 from A + that byte);
                                         * 2,380 T-states and 21 a stacked byte, R 6 and 2 */
        uint32_t at = zo_pk2(SV_STKBOT), cnt = z->bc.w, ws = zo_pk2(SV_WORKSP), n = zo_pk2(SV_STKEND) - at;
        uint32_t b = zo_pk((at - 1u) & 0xFFFFu), s = (z->af.b.h + b) & 0xFFu;
        if (zb_make_room(at, cnt)) { zb.err = 0; return zo_raise(z, 4); }
        zo_po2(SV_WORKSP, ws);
        zo_po((at + cnt - 1u) & 0xFFFFu, b);
        z->de.w = (uint16_t)at;
        z->hl.w = (uint16_t)(at + cnt - 1u);
        z->af.b.l = (uint8_t)((s & 0x08u) | ((s & 0x02u) << 4));
        zo_cost(z, 2380u + 21u * n, 6u + 2u * n);
        return zo_pop(z);
    }
    case ZT_KEYBOARD: {                 /* the interrupt's KEYBOARD (MASK_INT's): as the original's, with its CALL's return
                                         * address (0x004D) and what KEYBOARD leaves below it on the stack; the time and the
                                         * fetches of the original's interrupt (measured: 173 T-states and 17 fetches with
                                         * KEYBOARD's, FRAMES' carries more), less this routine's own (before the hand-over,
                                         * its ED 0F in: 85 / 109 / 129 T-states, 9 / 12 / 16 fetches by FRAMES' carries;
                                         * after: 54, 6) */
        static const uint8_t OT[3] = {85, 109, 129}, ON[3] = {9, 12, 16}, XT[3] = {0, 0, 18}, XN[3] = {0, 0, 2};
        uint32_t t, n, c = zo_pk(SV_FRAMES) ? 0u : zo_pk(SV_FRAMES + 1u) ? 1u : 2u, sp = (z->sp.w - 2u) & 0xFFFFu;
        if (pc != ZXA_KEY_INT + 2u) {   /* (another ROM's interrupt, ZX/FM's TR-DOS's: KEYBOARD's work alone, the
                                         * registers kept) */
            zo_keyboard();
            return pc + 1u;
        }
        zo_po2(sp, 0x004Du);
        zo_kb_side(zo_kb_regs(z, &t, &n, sp));
        (void)zo_spend(z, 173u + XT[c] + t - OT[c] - 54u);
        z->r = (uint8_t)(z->r + 17u + XN[c] + n - ON[c] - 6u);
        return pc + 1u;
    }
    case ZT_KEY_SCAN: zo_key_scan_z(z); return zo_pop(z);   /* (the original's registers and time: zo_key_scan_z) */
    case ZT_PRINT_OUT: zo_print_char(z->af.b.h); return zo_pop(z);
    case ZT_KEY_INPUT:                  /* a key pressed: carry, A its code; else carry and zero reset */
        if (zo_pk(SV_FLAGS) & 0x20u) {
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
            z->af.b.h = zo_pk(SV_LAST_K);
            z->af.b.l = (uint8_t)((z->af.b.l | Z80_FC) & ~Z80_FZ);
        } else
            z->af.b.l = (uint8_t)(z->af.b.l & ~(Z80_FC | Z80_FZ));
        return zo_pop(z);
    case ZT_REPORT_J: return zo_raise(z, 19);
    case ZT_CLS:                        /* CLS: CL-ALL, then CLS-LOWER (measured: their registers; their time spans frames,
                                         * spent up to the frame's end; the stack's bytes they leave) */
        zo_cl_all_stack(z, (z->sp.w - 2u) & 0xFFFFu);
        zo_cls_lower_stack(z, z->sp.w);
        zo_cl_all(z);
        zo_cls_lower_entry(z);
        zo_cost(z, 208550u, 7u);
        return zo_pop(z);
    case ZT_CL_ALL:
        zo_cl_all_stack(z, z->sp.w);
        zo_cl_all(z);
        zo_cost(z, 193593u, 119u);
        return zo_pop(z);
    case ZT_CHAN_OPEN: {                /* CHAN-OPEN as the original's (measured): the channel's flags, K and S through
                                         * TEMPS; the registers and time each channel leaves */
        uint32_t idx = (z->af.b.h + 3u) & 0xFFu;
        if (idx > 18u || !zo_pk2(SV_STRMS + idx * 2u)) return zo_raise(z, 24);
        zo_chan_open((uint32_t)idx - 3u);
        return zo_chan_regs(z, 0);
    }
    case ZT_EDITOR: { uint32_t r = ze_key(z); return r ? r : pc + 1u; }
    case ZT_LDJP: {                     /* LOAD entered at its header search (0x075A), as loaders and menus jump there
                                         * (measured): IX the header wanted (its kind, its name, FF first any), each header
                                         * read put at IX + 17 till one matches, nothing printed; then its block to HL, the
                                         * header's length, and back to the address on the stack; BREAK D, a failed block
                                         * R */
        uint32_t ix = z->ix.w, i;
        zb.ld_kind = zo_pk(ix);
        zb.ld_name = zo_pk((ix + 1u) & 0xFFFFu) != 0xFFu;
        for (i = 0; i < 10u; i++) zb.ld_want[i] = zo_pk((ix + 1u + i) & 0xFFFFu);
        zb.ld_len = zb.ld_kind == 3u ? zo_pk2((ix + 11u) & 0xFFFFu) : 0u;
        zb.ld_start = zb.ld_kind == 3u ? zo_pk2((ix + 13u) & 0xFFFFu) : 0u;
        zb.ld_arr = 0; zb.ld_how = 0;
        zb.ld_mc = 1;
        zb.ld_hl = z->hl.w;
        zb.ld_ix = ix;
        zb.phase = PH_LD_HDR;
        return zb_load_step(z);
    }
    case ZT_TRDOUT:                     /* a character to TR-DOS's stream (OPEN #n,"name",W) */
        zt_st_put(z->af.b.h);
        return zo_pop(z);
    case ZT_EDCALL:                     /* the editor CALLed by a program (0x0F2C): E_LINE's line taken, edited a key a
                                         * frame (INPUT's way: L mode), at ENTER written back to E_LINE with its ENTER and
                                         * back to the caller */
        if (pc == ZXA_ED_CALL + 2u) {
            uint32_t e = zo_pk2(SV_E_LINE), k;
            ze_clear();
            for (k = 0; k < sizeof ze.eb && zo_pk(e + k) != 0x0Du && e + k < zo_pk2(SV_WORKSP); k++)
                ze.eb[ze.en++] = zo_pk(e + k);
            ze.cur = ze.en;
            k = zo_pk2(SV_K_CUR);       /* (the cursor where K_CUR is, as the original edits there) */
            if (k >= e && k - e < ze.en) ze.cur = k - e;
            ze.input = 1; ze_show(); ze.input = 0;
            return ZXA_ED_CLP;
        }
        if (!(zo_pk(SV_FLAGS) & 0x20u))
            return pc + 1u;
        if (zo_pk(SV_LAST_K) != 13u) {
            ze.input = 1;
            (void)ze_key(z);
            ze_show();
            ze.input = 0;
            return pc + 1u;
        }
        zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
        {
            uint8_t t[sizeof ze.eb + 1u];
            uint32_t k;
            for (k = 0; k < ze.en; k++) t[k] = ze.eb[k];
            t[k++] = 0x0Du;
            zb_eline_set(t, k);
        }
        ze_clear();
        return zo_pop(z);
    case ZT_STMT: return zb_step(z, pc + 1u);
    case ZT_STACK_BC:
        if (zb.run && zb.in_usr && (z->sp.w == (uint16_t)(zb.usr_sp + 2u) ||
                                    (zo_pk2(z->sp.w) == 0x3365u && zo_pk2((z->sp.w + 2u) & 0xFFFFu) == 0x2758u))) {
                                        /* USR's return (its RET to the 0x2D2B pushed, not a CALL to STACK-BC; or a RET
                                         * through a stack the program made of the original's words under 2D2B, 3365 and
                                         * 2758, its own stack kept: a loader seen so): its result kept, the statement run
                                         * again */
            if (z->sp.w != (uint16_t)(zb.usr_sp + 2u))
                z->sp.w = (uint16_t)(z->sp.w + 4u);
            zb.in_usr = 0;
            zb.usr_res[zb.usr_have++] = z->bc.w;   /* (room: zb_usr refuses a call past it) */
            if (zo_pk2(SV_PPC) != zb.usr_ppc && !zb_find_stmt(zo_pk2(SV_PPC), zo_pk(SV_SUBPPC)))
                zb.stmt = zo_pk2(SV_CH_ADD);   /* (the program set PPC and SUBPPC, as a loader does that makes its own
                                         * command line (OUT USR a + USR b ... in E_LINE, CH_ADD past the first USR, PPC
                                         * FFFE): that statement run from its start, this USR's result its first USR's,
                                         * as the original reads on from CH_ADD) */
            zo_po2(SV_CH_ADD, zb.stmt);
            z->iy.w = 0x5C3Au;
            return ZXA_RUN_LP;
        } else return zo_stack_bc(z, z->bc.b.l, z->bc.b.h, 789u, 87u);   /* (a CALL to STACK-BC) */
    case ZT_LD_BYTES:                   /* (the tape's trap did not take it: no tape, or TAPE LOADS REAL) */
        if (!zx.tape_real && zx_tape.len) { z->iff1 = z->iff2 = 0; return zx_tape_trap(z, pc); }
        return zl_start(z, 0, 0x0556u); /* (REAL, or no tape: as the original's, zxload.h) */
    case ZT_LD_RET:
        z->t = zx_out_xip(z->t, 0xFEu, (uint8_t)((zo_pk(SV_BORDCR) >> 3) & 7u));
        if (!(z->af.b.l & Z80_FC) && !(zx.keys[0] & 1u) && !(zx.keys[7] & 1u))
            return zo_raise(z, 13);     /* (D: BREAK - CONT repeats) */
        return pc + 1u;
    case ZT_SA_BYTES:                   /* REC: the block to the recording (zxtape.h); else taken as saved */
        if (zx.tape_real) {              /* (TAPE LOADS REAL: at the tape's own speed, SA_REAL; REC takes the block where
                                         * it returns to: zxtape.h; noted here when the M1 hook did not, as on a 128K
                                         * whose ROM 0 is paged: its 48 BASIC is ZX/FM's too) */
            if (zx.rec_on && !zx.rec_real)
                zx_tape_save_note(z);
            return ZXA_SA_REAL;
        }
        if (zx.rec_on && zx_tape_save_trap(z))
            return ZXA_SA_BYTES;        /* (it marks time there till the recording has it) */
        z->ix.w = (uint16_t)(z->ix.w + z->de.w + 1u);   /* (as SA-BYTES ends: IX one past the block, DE FFFF, A 0, F 51:
                                         * measured) */
        z->de.w = 0xFFFFu;
        z->af.w = 0x0051u;
        z->iff1 = z->iff2 = 0;
        return ZXA_LD_RET;
    case ZT_PIXEL_ADD: {                /* B the line from the bottom (0-175; above: report B), C the column: HL the byte, A
                                         * the bit (C AND 7, AND's flags), B the line from the top; 132 T-states, 27 fetches
                                         * (measured on the original) */
        uint32_t y, x = z->bc.b.l, a;
        if (z->bc.b.h > 175u) return zo_raise(z, 11);
        y = 175u - z->bc.b.h;
        z->bc.b.h = (uint8_t)y;
        z->hl.w = (uint16_t)(0x4000u | ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | (x >> 3));
        a = x & 7u;
        z->af.b.h = (uint8_t)a;
        z->af.b.l = (uint8_t)(0x10u | (a ? 0u : 0x40u) | (a & 0x28u) | (zo_parity(a) ? 0x04u : 0u));
        (void)zo_spend(z, 132u - 8u);
        z->r = (uint8_t)(z->r + 27u - 2u);
        return zo_pop(z);
    }
    case ZT_PLOT_SUB: {                 /* the pixel at C, B (OVER and INVERSE as P_FLAG), COORDS, its attribute */
        uint32_t yb = z->bc.b.h, x = z->bc.b.l, y, a, bit, v, pf = zo_pk(SV_P_FLAG);
        if (yb > 175u) return zo_raise(z, 11);
        y = 175u - yb;
        a = 0x4000u | ((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2) | (x >> 3);
        bit = 0x80u >> (x & 7u);
        v = zo_pk(a);
        if (pf & 1u) v ^= bit; else if (pf & 4u) v &= ~bit; else v |= bit;
        zo_po(a, v);
        zo_po(SV_COORDS, x); zo_po(SV_COORDS + 1u, yb);
        {
            uint32_t at = 0x5800u + (y >> 3) * 32u + (x >> 3), m = zo_pk(SV_MASK_T);
            zo_po(at, (zo_pk(at) & m) | (zo_pk(SV_ATTR_T) & ~m));
        }
        return zo_pop(z);
    }
    case ZT_WAIT_KEY:
        if (zo_pk(SV_FLAGS) & 0x20u) {
            zo_po(SV_FLAGS, zo_pk(SV_FLAGS) & ~0x20u);
            z->af.b.h = zo_pk(SV_LAST_K);
            return zo_pop(z);
        }
        z->iff1 = z->iff2 = 1;
        return ZXA_WK_LP;
    case ZT_BEEP: return zo_entry(z, ZXA_BEEPER);   /* (BEEPER's bytes: a build without the address hooks) */
    case ZT_BEEP_RUN: return zo_beep_turn(z, pc + 1u);
    case ZT_LD_RUN: return zl_turn(z);
    case ZT_STACK_A: return zo_stack_bc(z, z->af.b.h, 0, 800u, 89u);
    case ZT_FP_TO_BC: {                 /* the top number into BC (rounded): carry over 65535, zero reset if negative */
        zxn v;
        int32_t iv;
        zo_stk_pop(&v);
        if (zxn_to_int(&v, &iv) || iv > 65535 || iv < -65535) { z->af.b.l |= Z80_FC; return zo_pop(z); }
        z->af.b.l = (uint8_t)(z->af.b.l & ~Z80_FC);
        z->af.b.l = (uint8_t)(iv < 0 ? (z->af.b.l & ~Z80_FZ) : (z->af.b.l | Z80_FZ));
        z->bc.w = (uint16_t)(iv < 0 ? -iv : iv);
        z->af.b.h = z->bc.b.l;
        return zo_pop(z);
    }
    case ZT_ENTRY: return zo_entry(z, pc - 2u);
    case ZT_BURN_RET: {                 /* (an entry's time still to spend: up to the frame's end a turn; this loop's own
                                         * 20 T-states and 3 fetches a turn counted off) */
        uint32_t room = z->t < zx.frame_t ? (uint32_t)(zx.frame_t - z->t) : 0u;
        if (zo_burn <= room + 8u) {     /* (the last turn: its hand-over's 8 T-states and 2 fetches, then the RET) */
            (void)zo_spend(z, zo_burn > 8u ? zo_burn - 8u : 0u);
            z->r = (uint8_t)(z->r - 2u);
            zo_burn = 0;
            if (zo_burn_ei) { z->iff1 = z->iff2 = 1; zo_burn_ei = 0; }
            return zo_pop(z);
        }
        zo_burn = zo_spend(z, zo_burn - 20u);   /* (a turn: up to the frame's end, the hand-over and the JR's 20 off) */
        z->r = (uint8_t)(z->r - 3u);
        return pc + 1u;                 /* (JR: round again, an interrupt maybe first) */
    }
    case ZT_REPORT: return zo_report(z);
    case ZT_OUT_RET: return zb_oq_next(z);
    case ZT_TESTER: return zm_tester(z->hl.w, pc);
#if ZX_PAGES >= 12
    case ZT_DOS: case ZT_DOSW: {        /* +3DOS's calls (ROM 2's jump table: zxdos.h); DOSW, a call waiting for room */
        uint32_t r = n == ZT_DOSW ? zd_wait(z) : pc >= 0x0102u && pc < 0x01A0u ? zd_call(z, (pc - 0x0102u) / 3u) : 0u;
        if (r == 2u)
            r = zd_call(z, zd_pend.k);
        if (r == 1u)
            return ZXA_DOSW;
        return r ? r : zo_pop(z);       /* (DOS BOOT: its own pc) */
    }
#endif   /* (a character through a program's own channel done: the next) */
    case ZT_BURN:                       /* (a statement's time, 6,000 T-states a turn) */
        {                               /* (each turn up to the frame's end at most: the interrupt goes on) */
            uint32_t step = zb.burn > 6000u ? 6000u : zb.burn;
            zb.burn -= step - zo_spend(z, step);
        }
        return zb.burn ? pc + 1u : ZXA_RUN_LP;
    case ZT_UNKNOWN:                    /* an address of the ROM ZX/FM's has no routine at (its free space): back to the
                                         * caller, as a routine that did nothing; the address kept for the measure */
        zxos.unknown = (uint16_t)(pc - 2u);
        zxos.unknown_n++;
        return zo_pop(z);
    default: return pc + 1u;
    }
}
/* the image finished in a page: its character set (zxfm_rom_font, ' ' to 0x7F, 768 bytes) at 0x3D00, and its free space
 * below 0x3800 (runs of two or more 0xFF) as ED 0F ED 0F ...: a jump into it, at either byte, comes to a hand-over n =
 * 0xED, ZT_UNKNOWN (so ZX/FM's code never holds two 0xFF bytes in a row there). 0x3800-0x3CFF stays 0xFF, as programs
 * rely on (an IM 2 table with I 0x38-0x3B reads 0xFFFF) */
static void zxos_finish(uint8_t *p, const uint8_t *font768)
{
    uint32_t i = 0, j;
    memcpy(p + 0x3D00, font768, 768);
    while (i < 0x3800u) {
        if (p[i] != 0xFFu || p[i + 1u] != 0xFFu) { i++; continue; }
        for (j = i; j < 0x3800u && p[j] == 0xFFu; j++)
            ;
        if (j < 0x3800u && (j & 0xFFu) == 0xFFu) {   /* (a run before an IM 2 vector word at xxFF: ended with 0F, so no
                                         * ED is left to make an instruction of the vector's byte) */
            uint32_t k;
            for (k = i; k < j; k++) p[k] = (j - 1u - k) & 1u ? 0xEDu : 0x0Fu;
        } else {
            uint32_t k;
            for (k = i; k < j; k++) p[k] = (k - i) & 1u ? 0x0Fu : 0xEDu;
        }
        i = j;
    }
}
/* every ROM page holding ZX/FM's ROM finished (after a reset with zxfm48_rom in the machine's ROM slots) */
static void zxos_font(const uint8_t *font768)
{
    static const uint8_t PAGES[4] = {0, ZX_PAGES > 9 ? 9 : 0, ZX_PAGES > 10 ? 10 : 0, ZX_PAGES > 11 ? 11 : 0};
    uint32_t i, k;
    for (i = 0; i < 4u; i++) {
        uint8_t *p = zx_mem[PAGES[i]];
        if (p[4] == 0xEDu && p[5] == 0x0Fu && p[6] == 0x01u) {
            zxos_finish(p, font768);
            for (k = 0; i == 2u && PAGES[i] && k < 53u; k++) {   /* (ROM 2, the +3's +3DOS: its jump table from 0100h, a
                                                                  * hand-over at each entry: zxdos.h's zd_call) */
                p[0x100u + 3u * k] = 0xEDu;
                p[0x101u + 3u * k] = 0x0Fu;
                p[0x102u + 3u * k] = ZT_DOS;
            }
        }
    }
}
/* ZX/FM's 48K ROM into a page: the image, then its character set (zxfm_rom_font, ' ' to 0x7F) at 0x3D00 */
static void zxos_rom_make(uint8_t *page, const uint8_t *font768)
{
    memcpy(page, zxfm48_rom, 16384);
    zxos_finish(page, font768);
}
