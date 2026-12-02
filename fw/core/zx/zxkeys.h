/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxkeys.h: the Spectrum's keyboard and TYPE.
 * The keyboard: 40 keys, a key's number its half-row * 5 + its bit (the ULA reads half-row r on address line 8 + r;
 * bit 0 the key nearest the edge). zx_keys_t holds which are down; zx_keys_rows makes the ULA's rows of it (0 = down).
 * TYPE: text typed into the machine in its own time, a key held ZXT_HOLD frames and let go ZXT_GAP frames, as the
 * 48K's editor reads it: the editor's mode is read before each key (its system variables), so a keyword at the start
 * of a statement (K mode) is its key (PRINT: P), THEN or TO their SYMBOL SHIFT keys, BEEP or CODE through E mode
 * (CAPS SHIFT + SYMBOL SHIFT first), and the rest character by character; a string's contents as they are (capitals
 * with CAPS SHIFT), "\n" ENTER. Words are not keywords inside quotes. With the 128K's own editor (128 BASIC, the menu:
 * its paging not locked) the text is typed as it is, letter by letter: that editor makes the keywords itself.
 * "\x01" waits ZXT_WAIT frames (no key): a menu has time to come up.
 *   zxt_start(text)    TYPE begins (the text copied, ZXT_MAX bytes at most)
 *   zxt_frame(keys)    once a frame: the keys TYPE holds now, into keys; 0 when it has finished
 * Needs zx48.h (the machine's memory, for the editor's mode). */
enum {
    ZK_CAPS = 0, ZK_Z, ZK_X, ZK_C, ZK_V,
    ZK_A, ZK_S, ZK_D, ZK_F, ZK_G,
    ZK_Q, ZK_W, ZK_E, ZK_R, ZK_T,
    ZK_1, ZK_2, ZK_3, ZK_4, ZK_5,
    ZK_0, ZK_9, ZK_8, ZK_7, ZK_6,
    ZK_P, ZK_O, ZK_I, ZK_U, ZK_Y,
    ZK_ENTER, ZK_L, ZK_K, ZK_J, ZK_H,
    ZK_SPACE, ZK_SYM, ZK_M, ZK_N, ZK_B,
    ZK_COUNT
};
static const char *const ZK_NAME[ZK_COUNT] = {
    "CAPS", "Z", "X", "C", "V", "A", "S", "D", "F", "G", "Q", "W", "E", "R", "T", "1", "2", "3", "4", "5",
    "0", "9", "8", "7", "6", "P", "O", "I", "U", "Y", "ENTER", "L", "K", "J", "H", "SPACE", "SYM", "M", "N", "B"};

typedef struct { uint8_t down[8]; } zx_keys_t;  /* bit b of down[r]: key r * 5 + b is down */

static inline void zxk_set(zx_keys_t *k, uint32_t key, int down)
{
    if (key >= ZK_COUNT)
        return;
    if (down)
        k->down[key / 5u] |= (uint8_t)(1u << (key % 5u));
    else
        k->down[key / 5u] &= (uint8_t)~(1u << (key % 5u));
}
static inline void zxk_clear(zx_keys_t *k) { uint32_t r; for (r = 0; r < 8u; r++) k->down[r] = 0; }
static inline void zxk_or(zx_keys_t *k, const zx_keys_t *o) { uint32_t r; for (r = 0; r < 8u; r++) k->down[r] |= o->down[r]; }
static inline void zxk_rows(const zx_keys_t *k, uint8_t *rows)   /* the ULA's rows: 0 = down */
{
    uint32_t r;
    for (r = 0; r < 8u; r++)
        rows[r] = (uint8_t)(~k->down[r] & 0x1Fu);
}

/* a letter's or a digit's key */
static int zxk_of(uint32_t c)
{
    static const uint8_t LET[26] = {ZK_A, ZK_B, ZK_C, ZK_D, ZK_E, ZK_F, ZK_G, ZK_H, ZK_I, ZK_J, ZK_K, ZK_L, ZK_M,
                                    ZK_N, ZK_O, ZK_P, ZK_Q, ZK_R, ZK_S, ZK_T, ZK_U, ZK_V, ZK_W, ZK_X, ZK_Y, ZK_Z};
    static const uint8_t DIG[10] = {ZK_0, ZK_1, ZK_2, ZK_3, ZK_4, ZK_5, ZK_6, ZK_7, ZK_8, ZK_9};
    if (c >= 'a' && c <= 'z')
        return LET[c - 'a'];
    if (c >= 'A' && c <= 'Z')
        return LET[c - 'A'];
    if (c >= '0' && c <= '9')
        return DIG[c - '0'];
    return -1;
}

/* the 48K's keywords and how they are typed: K a statement's key in K mode, S with SYMBOL SHIFT (any mode),
 * E in E mode, ES in E mode with SYMBOL SHIFT */
enum { ZT_K, ZT_S, ZT_E, ZT_ES };
typedef struct { const char *word; uint8_t how, key; } zxt_kw_t;
static const zxt_kw_t ZXT_KW[] = {
    /* K mode: the statements on the letter keys */
    {"NEW", ZT_K, ZK_A}, {"BORDER", ZT_K, ZK_B}, {"CONTINUE", ZT_K, ZK_C}, {"DIM", ZT_K, ZK_D}, {"REM", ZT_K, ZK_E},
    {"FOR", ZT_K, ZK_F}, {"GO TO", ZT_K, ZK_G}, {"GO SUB", ZT_K, ZK_H}, {"INPUT", ZT_K, ZK_I}, {"LOAD", ZT_K, ZK_J},
    {"LIST", ZT_K, ZK_K}, {"LET", ZT_K, ZK_L}, {"PAUSE", ZT_K, ZK_M}, {"NEXT", ZT_K, ZK_N}, {"POKE", ZT_K, ZK_O},
    {"PRINT", ZT_K, ZK_P}, {"PLOT", ZT_K, ZK_Q}, {"RUN", ZT_K, ZK_R}, {"SAVE", ZT_K, ZK_S},
    {"RANDOMIZE", ZT_K, ZK_T}, {"IF", ZT_K, ZK_U}, {"CLS", ZT_K, ZK_V}, {"DRAW", ZT_K, ZK_W}, {"CLEAR", ZT_K, ZK_X},
    {"RETURN", ZT_K, ZK_Y}, {"COPY", ZT_K, ZK_Z},
    /* SYMBOL SHIFT: the words in red on the keys */
    {"STOP", ZT_S, ZK_A}, {"STEP", ZT_S, ZK_D}, {">=", ZT_S, ZK_E}, {"TO", ZT_S, ZK_F}, {"THEN", ZT_S, ZK_G},
    {"AT", ZT_S, ZK_I}, {"<=", ZT_S, ZK_Q}, {"NOT", ZT_S, ZK_S}, {"OR", ZT_S, ZK_U}, {"<>", ZT_S, ZK_W},
    {"AND", ZT_S, ZK_Y},
    /* E mode: the words in green above the keys */
    {"READ", ZT_E, ZK_A}, {"BIN", ZT_E, ZK_B}, {"LPRINT", ZT_E, ZK_C}, {"DATA", ZT_E, ZK_D}, {"TAN", ZT_E, ZK_E},
    {"SGN", ZT_E, ZK_F}, {"ABS", ZT_E, ZK_G}, {"SQR", ZT_E, ZK_H}, {"CODE", ZT_E, ZK_I}, {"VAL", ZT_E, ZK_J},
    {"LEN", ZT_E, ZK_K}, {"USR", ZT_E, ZK_L}, {"PI", ZT_E, ZK_M}, {"INKEY$", ZT_E, ZK_N}, {"PEEK", ZT_E, ZK_O},
    {"TAB", ZT_E, ZK_P}, {"SIN", ZT_E, ZK_Q}, {"INT", ZT_E, ZK_R}, {"RESTORE", ZT_E, ZK_S}, {"RND", ZT_E, ZK_T},
    {"CHR$", ZT_E, ZK_U}, {"LLIST", ZT_E, ZK_V}, {"COS", ZT_E, ZK_W}, {"EXP", ZT_E, ZK_X}, {"STR$", ZT_E, ZK_Y},
    {"LN", ZT_E, ZK_Z},
    /* E mode with SYMBOL SHIFT: the words in red under the keys */
    {"ASN", ZT_ES, ZK_Q}, {"ACS", ZT_ES, ZK_W}, {"ATN", ZT_ES, ZK_E}, {"VERIFY", ZT_ES, ZK_R}, {"MERGE", ZT_ES, ZK_T},
    {"IN", ZT_ES, ZK_I}, {"OUT", ZT_ES, ZK_O}, {"CIRCLE", ZT_ES, ZK_H}, {"VAL$", ZT_ES, ZK_J},
    {"SCREEN$", ZT_ES, ZK_K}, {"ATTR", ZT_ES, ZK_L}, {"BEEP", ZT_ES, ZK_Z}, {"INK", ZT_ES, ZK_X},
    {"PAPER", ZT_ES, ZK_C}, {"FLASH", ZT_ES, ZK_V}, {"BRIGHT", ZT_ES, ZK_B}, {"OVER", ZT_ES, ZK_N},
    {"INVERSE", ZT_ES, ZK_M}, {"DEF FN", ZT_ES, ZK_1}, {"FN", ZT_ES, ZK_2}, {"LINE", ZT_ES, ZK_3},
    {"OPEN #", ZT_ES, ZK_4}, {"CLOSE #", ZT_ES, ZK_5}, {"MOVE", ZT_ES, ZK_6}, {"ERASE", ZT_ES, ZK_7},
    {"POINT", ZT_ES, ZK_8}, {"CAT", ZT_ES, ZK_9}, {"FORMAT", ZT_ES, ZK_0},
};
#define ZXT_NKW (sizeof ZXT_KW / sizeof ZXT_KW[0])

/* SYMBOL SHIFT's characters */
static int zxt_sym(uint32_t c)
{
    switch (c) {
    case '"': return ZK_P; case ':': return ZK_Z; case ';': return ZK_O; case ',': return ZK_N; case '.': return ZK_M;
    case '/': return ZK_V; case '*': return ZK_B; case '+': return ZK_K; case '-': return ZK_J; case '=': return ZK_L;
    case '<': return ZK_R; case '>': return ZK_T; case '?': return ZK_C; case '!': return ZK_1; case '@': return ZK_2;
    case '#': return ZK_3; case '$': return ZK_4; case '%': return ZK_5; case '&': return ZK_6; case '\'': return ZK_7;
    case '(': return ZK_8; case ')': return ZK_9; case '_': return ZK_0; case '^': return ZK_H;
    default: return -1;
    }
}

#ifndef ZXT_MAX
#define ZXT_MAX 2048u
#endif
#ifndef ZXT_HOLD
#define ZXT_HOLD 2u                     /* frames a key is held, then let go */
#endif
#define ZXT_GAP 2u
#define ZXT_SAME 5u                     /* more frames let go before the same key again: the 48K's keyboard routine
                                         * takes a key let go for less as still held */
/* after ENTER the editor takes the line (a syntax check, the program's own room): the next key waits for its K mode,
 * these frames at least and at most */
#define ZXT_ENTER_MIN 5u
#define ZXT_ENTER_MAX 100u
#define ZXT_WAIT 10u                    /* "\x01": frames waited */
#ifndef ZXT_TAKEN
#define ZXT_TAKEN 25u                   /* the 48K's editor: frames the next key waits at most while FLAGS bit 5 says the
                                         * last one is not taken yet (a long line's every key reprints it: slower) */
#endif
#ifndef ZXT_ENTER_128
#define ZXT_ENTER_128 60u               /* after ENTER in the 128K's editor: the next key sooner is lost (measured) */
#endif
#ifndef ZXT_TAKEN_FIRST
#define ZXT_TAKEN_FIRST 150u            /* the same wait for a TYPE's first key and the first after ENTER: over a report the
                                         * 128K's editor clears the screen and draws it again before it takes that key
                                         * (24 frames with nothing listed, measured on the PC; longer over a listing) */
#endif
typedef struct {
    char text[ZXT_MAX];
    uint32_t n, pos;
    uint32_t quote;                     /* inside a string */
    uint32_t phase, frames, taken;             /* 0 choose the next key; 1 holding; 2 letting go; 3 waiting to press the
                                         * same key again */
    uint32_t first, after_first;        /* the next key is the first (of the TYPE, or after ENTER); the last one was */
    zx_keys_t last;                     /* the keys held last */
    uint32_t after_enter;               /* the last key was ENTER: wait for the editor (phase 4) */
    zx_keys_t keys;                     /* what is held now */
    int32_t then_key;                   /* the key after E mode's CAPS SHIFT + SYMBOL SHIFT (-1 none) */
    uint32_t then_sym;
    uint32_t active;
} zx_type_t;
static zx_type_t zxt;

static void zxt_start(const char *s, uint32_t n)
{
    uint32_t i;
    if (n > ZXT_MAX)
        n = ZXT_MAX;
    for (i = 0; i < n; i++)
        zxt.text[i] = s[i];
    zxt.n = n;
    zxt.pos = 0;
    zxt.quote = 0;
    zxt.phase = 0;
    zxt.frames = 0;
    zxt.then_key = -1;
    zxk_clear(&zxt.keys);
    zxk_clear(&zxt.last);
    zxt.after_enter = 0;
    zxt.first = 1;
    zxt.after_first = 0;
    zxt.active = n > 0;
}

/* the editor's mode: the 48K's 'K', 'L', 'C' or 'E' (its system variables MODE 23617, FLAGS 23611, FLAGS2 23658); 'T'
 * the 128K's own editor (letters as they are): a 128K whose paging is not locked (48 BASIC, chosen from its menu, locks
 * it; the ROM paged in at a frame's end says nothing: the 128K's routines swap 48 BASIC's in and out all the time) */
static uint32_t zxt_mode(void)
{
    if (zx.model == ZX_128K && !(zx.p7ffd & 0x20u) && !zx.bas48)   /* (ZX/FM's own ROM on a 128K: its BASIC is 128
                                         * BASIC's, keywords spelled out too; the Beta's boot: 48 BASIC's, unlocked) */
        return 'T';
    uint8_t mode = zx.rd[1][0x5C41u - 0x4000u], flags = zx.rd[1][0x5C3Bu - 0x4000u], flags2 = zx.rd[1][0x5C6Au - 0x4000u];
    if (mode == 1u)
        return 'E';
    if (!(flags & 0x08u))               /* FLAGS bit 3: reset in K mode */
        return 'K';
    return (flags2 & 0x08u) ? 'C' : 'L';
}

static int zxt_word_at(uint32_t at, const char *w)   /* the text has word w at at (letters case-blind), a whole word */
{
    uint32_t i;
    for (i = 0; w[i]; i++) {
        uint32_t c = at + i < zxt.n ? (uint8_t)zxt.text[at + i] : 0u;
        if (c >= 'a' && c <= 'z')
            c -= 32u;
        if (c != (uint8_t)w[i])
            return 0;
    }
    if (w[i - 1] >= 'A' && w[i - 1] <= 'Z' && at + i < zxt.n) {
        uint32_t c = (uint8_t)zxt.text[at + i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '$')
            return 0;                   /* (a longer word: INPUT is not IN) */
    }
    return (int)i;
}

/* the next key (and its shifts) to hold, from the text at pos; 0 when the text is done */
static int zxt_choose(void)
{
    uint32_t mode, c, i;
    zxk_clear(&zxt.keys);
    if (zxt.then_key >= 0) {            /* E mode's own key, after CAPS SHIFT + SYMBOL SHIFT */
        zxk_set(&zxt.keys, (uint32_t)zxt.then_key, 1);
        if (zxt.then_sym)
            zxk_set(&zxt.keys, ZK_SYM, 1);
        zxt.then_key = -1;
        return 1;
    }
    mode = zxt_mode();
    while (zxt.pos < zxt.n) {
        c = (uint8_t)zxt.text[zxt.pos];
        if (c == '\r' || ((mode == 'K') && c == ' ' && !zxt.quote)) {
            zxt.pos++;                  /* (spaces before a statement: the editor puts its own) */
            continue;
        }
        break;
    }
    if (zxt.pos >= zxt.n)
        return 0;
    c = (uint8_t)zxt.text[zxt.pos];
    if (c == 1u) {                      /* a wait */
        zxt.pos++;
        return 2;
    }
    if (!zxt.quote && c != '"' && mode != 'T') {
        for (i = 0; i < ZXT_NKW; i++) {
            const zxt_kw_t *k = &ZXT_KW[i];
            int len;
            if (k->how == ZT_K && mode != 'K')
                continue;
            len = zxt_word_at(zxt.pos, k->word);
            if (!len)
                continue;
            zxt.pos += (uint32_t)len;
            if (zxt.pos < zxt.n && zxt.text[zxt.pos] == ' ')
                zxt.pos++;              /* (the space after a keyword: the editor's own) */
            if (k->how == ZT_K) {
                zxk_set(&zxt.keys, k->key, 1);
            } else if (k->how == ZT_S) {
                zxk_set(&zxt.keys, k->key, 1);
                zxk_set(&zxt.keys, ZK_SYM, 1);
            } else {                    /* E mode first: CAPS SHIFT + SYMBOL SHIFT, then the key */
                zxk_set(&zxt.keys, ZK_CAPS, 1);
                zxk_set(&zxt.keys, ZK_SYM, 1);
                zxt.then_key = k->key;
                zxt.then_sym = k->how == ZT_ES;
            }
            return 1;
        }
    }
    zxt.pos++;
    if (c == '"')
        zxt.quote = !zxt.quote;
    if (c == '\n') {
        zxk_set(&zxt.keys, ZK_ENTER, 1);
        zxt.quote = 0;
        zxt.after_enter = 1;
    } else if (c == ' ') {
        zxk_set(&zxt.keys, ZK_SPACE, 1);
    } else if (zxk_of(c) >= 0) {
        zxk_set(&zxt.keys, (uint32_t)zxk_of(c), 1);
        if (c >= 'A' && c <= 'Z' && zxt.quote)
            zxk_set(&zxt.keys, ZK_CAPS, 1);   /* (a capital in a string; outside, variables are the same either way) */
    } else if (zxt_sym(c) >= 0) {
        zxk_set(&zxt.keys, (uint32_t)zxt_sym(c), 1);
        zxk_set(&zxt.keys, ZK_SYM, 1);
    }                                   /* (anything else: skipped, a frame lost) */
    return 1;
}

static int zxt_same_key(void)           /* a key (not a shift) held last is among the keys to hold now */
{
    uint32_t r;
    for (r = 0; r < 8u; r++) {
        uint8_t shifts = (uint8_t)(r == ZK_CAPS / 5u ? 1u << (ZK_CAPS % 5u) : r == ZK_SYM / 5u ? 1u << (ZK_SYM % 5u) : 0u);
        if (zxt.keys.down[r] & zxt.last.down[r] & (uint8_t)~shifts)
            return 1;
    }
    return 0;
}

static int zxt_frame(zx_keys_t *out)
{
    if (!zxt.active)
        return 0;
    if (zxt.phase == 4) {               /* (after ENTER: until the editor is back in K mode; the 128K's: a wait) */
        uint32_t m = zxt_mode();
        ++zxt.frames;
        if (zxt.frames < ZXT_ENTER_MIN || (m == 'T' && zxt.frames < ZXT_ENTER_128) ||
            (m != 'K' && m != 'T' && zxt.frames < ZXT_ENTER_MAX))
            return 1;
        zxt.phase = 0;
        zxt.first = 1;
    }
    if (zxt.phase == 5) {               /* (a wait in the text) */
        if (++zxt.frames < ZXT_WAIT)
            return 1;
        zxt.phase = 0;
    }
    if (zxt.phase == 0 && (zx.rd[1][0x5C3Bu - 0x4000u] & 0x20u) &&
        zxt.taken < (zxt.after_first ? ZXT_TAKEN_FIRST : ZXT_TAKEN)) {
        zxt.taken++;                    /* (the editor has not taken the last key: another now would overwrite it) */
        return 1;
    }
    if (zxt.phase == 0) {
        int r = zxt_choose();
        zxt.taken = 0;
        zxt.after_first = r == 1 && zxt.first;
        if (r == 1)
            zxt.first = 0;
        if (!r) {
            zxt.active = 0;
            zxk_clear(&zxt.keys);
            return 0;
        }
        if (r == 2) {
            zxt.phase = 5;
            zxt.frames = 0;
            zxk_clear(&zxt.keys);
            return 1;
        }
        zxt.phase = zxt_same_key() ? 3 : 1;
        zxt.frames = 0;
        zxt.last = zxt.keys;
    }
    if (zxt.phase == 3) {               /* (the same key again: let go longer first) */
        if (++zxt.frames < ZXT_SAME)
            return 1;
        zxt.phase = 1;
        zxt.frames = 0;
    }
    if (zxt.phase == 1 && ++zxt.frames >= ZXT_HOLD) {
        zxt.phase = 2;
        zxt.frames = 0;
    } else if (zxt.phase == 2) {
        zxk_clear(&zxt.keys);
        if (++zxt.frames >= ZXT_GAP) {
            zxt.phase = zxt.after_enter ? 4 : 0;
            zxt.frames = 0;
            zxt.after_enter = 0;
        }
    }
    zxk_or(out, &zxt.keys);
    return 1;
}
