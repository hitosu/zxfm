/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxmap.h: the input maps (specs/maps.md): what each of the FM-1's inputs does, written as text, read into tables, and
 * the engine that turns the inputs, as they go down and up, into the Spectrum's keys, the joysticks and the firmware's
 * functions.
 *   zxm_reset()                 no maps
 *   zxm_parse(text, n)          maps read in (a name read again replaces that map); the errors kept (zxm.err)
 *   zxm_link()                  the names resolved: a map whose parent is missing or makes a loop falls back to BASE
 *   zxm_use(i)                  the top map (its PAGES: the pages the note keys turn through); the first page
 *   zxm_poll(in, now, out)      the inputs now (notes, buttons, the knobs' clicks; plat_ms): out the keys held, the
 *                               joysticks, the functions fired
 *   zxm_release()               every input let go
 *   zxm_hush(notes, buttons)    the same, those held now doing nothing till let go (the menu or an overlay had them)
 *   zxm_label(in, out)          what input in does now in two characters (the keys' picture)
 * GLO is not an input of the maps: it always opens the menu. Needs zxkeys.h. */
#define ZXM_NOTES 27u
#define ZXM_BUTTONS 14u
#define ZXM_KNOBS 7u
#define ZXM_IN_BUTTON 27u                /* inputs: the note keys 0-26, the buttons 27-40 (their matrix ids), the knobs */
#define ZXM_IN_KNOB 41u
#define ZXM_INPUTS 48u
#define ZXM_MAPS 32u
#define ZXM_LINES 400u
#define ZXM_NAME 24u
#define ZXM_PAGES 8u
#define ZXM_HOLD_MS 500u                 /* a hold; a long hold; a double tap's second; a combo's partner */
#define ZXM_LONG_MS 2000u
#define ZXM_DOUBLE_MS 250u
#define ZXM_COMBO_MS 50u
#define ZXM_TAP_MS 60u                   /* a tap's key held this long (3 frames) */
#define ZXM_STEP_DOWN 40u                /* KNOB STEP: a click's key down this long (two of the computer's keyboard scans) */
#define ZXM_STEP_UP 100u                 /* then up this long, so the computer takes the next click as a new press (both
                                          * ROMs measured: 85 ms up at least) */
#define ZXM_STEP_QUICK 150u              /* clicks this close together are quick (REPEAT counts them) */
#define ZXM_STEP_QUEUE 16u               /* clicks waiting their turn at most */
#define ZXM_NONE 0xFFu
#define ZXM_MACROS 16u
#define ZXM_STEPS 256u
#define ZXM_TEXT 2048u

enum { ZXA_NONE, ZXA_KEY, ZXA_JOY, ZXA_FN, ZXA_PAGE, ZXA_LAYER, ZXA_MACRO, ZXA_MOUSE };   /* an action's kind */
enum { ZXJ_KEMPSTON, ZXJ_SINCLAIR1, ZXJ_SINCLAIR2, ZXJ_CURSOR, ZXJ_QAOP, ZXJ_N, ZXJ_CHOSEN = 0xFF };
enum {                                   /* the functions */
    ZXFN_NONE, ZXFN_MENU, ZXFN_TAPE, ZXFN_REC, ZXFN_FAST, ZXFN_SAVE, ZXFN_LOAD, ZXFN_SAVE_SLOTS, ZXFN_LOAD_SLOTS, ZXFN_SLOT_UP,
    ZXFN_SLOT_DOWN, ZXFN_PAUSE, ZXFN_RESET, ZXFN_NMI, ZXFN_MUTE, ZXFN_AUTOLOAD, ZXFN_PAGE, ZXFN_MACRO, ZXFN_PAN_LEFT,
    ZXFN_PAN_RIGHT, ZXFN_N
};
static const char *const ZXFN_NAME[ZXFN_N] = {
    "NONE", "MENU", "TAPE", "REC", "FAST", "SAVE", "LOAD", "SAVE-SLOTS", "LOAD-SLOTS", "SLOT+", "SLOT-", "PAUSE",
    "RESET", "NMI", "MUTE", "AUTOLOAD", "PAGE", "MACRO", "PAN-", "PAN+"};
enum { ZXMK_NONE, ZXMK_PRESS, ZXMK_TAP, ZXMK_TOGGLE, ZXMK_REPEAT, ZXMK_KNOB, ZXMK_COMBO, ZXMK_DUAL, ZXMK_ONESHOT,
       ZXMK_MOUSE };
enum { ZXKN_PULSE, ZXKN_LEVER, ZXKN_MOTION, ZXKN_STEP };

typedef struct {
    uint8_t t;                           /* ZXA_* */
    uint8_t a, b, c;                     /* KEY: up to 3 keys (key + 1; 0 none); JOY: the type (ZXJ_*), the direction
                                          * (Kempston's bit: 1 right, 2 left, 4 down, 8 up, 16 fire); FN: ZXFN_*; PAGE:
                                          * the map (ZXM_NONE - 1: the next, ZXM_NONE - 2: the one before); LAYER: the map */
} zxm_act_t;
typedef struct {
    uint8_t in, in2;                     /* the input; a COMBO's second */
    uint8_t kind;                        /* ZXMK_* */
    uint8_t mode;                        /* REPEAT: its rate (presses a second); KNOB: ZXKN_* */
    uint16_t ms;                         /* KNOB PULSE / MOTION: how long a click holds; STEP: REPEAT's count (0 none);
                                          * MOUSE: a click's step (signed) */
    zxm_act_t a[4];                      /* PRESS: the press, HOLD, LONG; TAP: the tap, HOLD, LONG, DOUBLE; KNOB: left,
                                          * right; DUAL: the tap, held with another input; others: a[0] */
} zxm_line_t;
enum { ZXST_KEY, ZXST_TYPE, ZXST_WAIT, ZXST_JOY, ZXST_DO };   /* a macro's step */
typedef struct {
    zxm_act_t act;                       /* KEY's keys, JOY's direction, DO's function or page */
    uint8_t kind;                        /* ZXST_* */
    uint16_t n;                          /* KEY, JOY: frames held; WAIT: frames; TYPE: its characters */
    uint16_t off;                        /* TYPE: its text in zxm.text */
} zxm_step_t;
typedef struct {
    char name[ZXM_NAME];
    uint8_t defined;
    uint8_t src;                         /* (zxm.src while it was defined: the library's file it came from) */
    uint16_t first, n;                   /* its steps in zxm.step */
} zxm_macro_t;
typedef struct {
    char name[ZXM_NAME];
    char title[32];                      /* (its name when it has none) */
    uint8_t defined, parent, joy;        /* joy: a line of it uses the chosen joystick (its title says which) */
    uint8_t amx;                         /* MOUSE AMX: its mouse (and its children's) an AMX, not a Kempston */
    uint8_t lib;                         /* read from the library (zxm.lib set while reading): MAP's choices */
    uint8_t src;                         /* (zxm.src while it was read: the library's file it came from) */
    uint16_t first, n;                   /* its lines in zxm.line */
    uint8_t pages[ZXM_PAGES], npages;
} zxm_map_t;

static struct {
    zxm_map_t map[ZXM_MAPS];
    uint32_t nmap;
    zxm_line_t line[ZXM_LINES];
    uint32_t nline;
    zxm_macro_t macro[ZXM_MACROS];
    uint32_t nmacro;
    zxm_step_t step[ZXM_STEPS];
    uint32_t nstep;
    char text[ZXM_TEXT];
    uint32_t ntext;
    uint32_t lib, src;                   /* the text being read is the library's; its file */
    uint32_t err;                        /* errors read; the first's line and words */
    uint32_t err_line;
    const char *err_what;
    uint32_t p_err, p_line, p_map;       /* the last zxm_parse's: its errors, the first's line and words, its first map */
    const char *p_what;
    uint32_t top, page;                  /* the top map; its page now (an index into its pages) */
    /* the inputs now */
    const zxm_line_t *l[ZXM_INPUTS];     /* the line an input acts by (taken at its press) */
    uint32_t t0[ZXM_INPUTS];             /* its press (plat_ms | 1) */
    uint32_t t1[ZXM_INPUTS];             /* a pulse's end, a double tap's wait, a combo's wait (plat_ms | 1; 0 none) */
    uint32_t t2[ZXM_INPUTS];             /* a knob's second pulse's end */
    uint8_t st[ZXM_INPUTS];              /* ZXS_* */
    uint8_t latch[ZXM_INPUTS];           /* TOGGLE latched; a LEVER's side (1 left, 2 right) */
    uint8_t shift[ZXM_INPUTS];           /* a ONESHOT's key (key + 1) given to the input pressed after it */
    uint8_t oneshot;                     /* (key + 1) waiting for the next key */
    uint8_t layers[ZXM_INPUTS];          /* the layer an input holds (map + 1) */
    uint32_t klast[ZXM_KNOBS];           /* KNOB STEP: the last click (plat_ms | 1); */
    uint8_t kquick[ZXM_KNOBS];           /* the quick clicks in a row so far; */
    uint8_t kq[ZXM_KNOBS];               /* the clicks waiting; */
    uint8_t khold[ZXM_KNOBS];            /* REPEAT reached: the key held while the clicks keep coming */
    uint32_t down;                       /* the inputs down (notes, buttons) at the last poll: bits 0-26, 27-40 */
    uint64_t down64;
} zxm;

static inline int zxm_up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int zxm_eq(const char *a, uint32_t n, const char *b)   /* a word (n characters) is b, any case */
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (!b[i] || zxm_up((unsigned char)a[i]) != zxm_up((unsigned char)b[i]))
            return 0;
    return b[n] == 0;
}

/* ------------------------------------------------------------- the names --- */
static const char *const ZXM_BUTTON[ZXM_BUTTONS] = {"OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME",
                                                     "SAVE", "ARP", "SEQ", "PLAY", "REC"};
static const char *const ZXM_KNOB[ZXM_KNOBS] = {"SELECT", "ALG", "K1", "K2", "K3", "K4", "PRESETS"};
static const char *const ZXM_NOTE[ZXM_NOTES] = {"F3", "F#3", "G3", "G#3", "A3", "A#3", "B3", "C4", "C#4", "D4", "D#4",
                                                 "E4", "F4", "F#4", "G4", "G#4", "A4", "A#4", "B4", "C5", "C#5", "D5",
                                                 "D#5", "E5", "F5", "F#5", "G5"};
static void zxm_in_name(uint32_t in, char *out)   /* 01-27, a button's or a knob's name */
{
    const char *s = 0;
    if (in < ZXM_NOTES) {
        out[0] = (char)('0' + (in + 1u) / 10u);
        out[1] = (char)('0' + (in + 1u) % 10u);
        out[2] = 0;
        return;
    }
    s = in < ZXM_IN_KNOB ? ZXM_BUTTON[in - ZXM_IN_BUTTON] : in < ZXM_INPUTS ? ZXM_KNOB[in - ZXM_IN_KNOB] : "?";
    while ((*out++ = *s++) != 0)
        ;
}
static uint32_t zxm_in_of(const char *w, uint32_t n)   /* a word's input, or ZXM_NONE */
{
    uint32_t i;
    if (n == 2u && w[0] >= '0' && w[0] <= '9' && w[1] >= '0' && w[1] <= '9') {
        i = (uint32_t)(w[0] - '0') * 10u + (uint32_t)(w[1] - '0');
        return i >= 1u && i <= ZXM_NOTES ? i - 1u : ZXM_NONE;
    }
    for (i = 0; i < ZXM_NOTES; i++)
        if (zxm_eq(w, n, ZXM_NOTE[i]))
            return i;
    for (i = 0; i < ZXM_BUTTONS; i++)
        if (zxm_eq(w, n, ZXM_BUTTON[i]))
            return ZXM_IN_BUTTON + i;
    for (i = 0; i < ZXM_KNOBS; i++)
        if (zxm_eq(w, n, ZXM_KNOB[i]))
            return ZXM_IN_KNOB + i;
    return ZXM_NONE;
}
/* a key's word: one of zxkeys.h's names (CS, SS, SYMBOL its others), or a name for CAPS SHIFT with a key */
static const struct { const char *name; uint8_t k1, k2; } ZXM_KEYW[] = {
    {"CS", ZK_CAPS, ZXM_NONE}, {"SS", ZK_SYM, ZXM_NONE}, {"SYMBOL", ZK_SYM, ZXM_NONE},
    {"LEFT", ZK_CAPS, ZK_5}, {"DOWN", ZK_CAPS, ZK_6}, {"UP", ZK_CAPS, ZK_7}, {"RIGHT", ZK_CAPS, ZK_8},
    {"DELETE", ZK_CAPS, ZK_0}, {"BREAK", ZK_CAPS, ZK_SPACE}, {"EDIT", ZK_CAPS, ZK_1}, {"CAPSLOCK", ZK_CAPS, ZK_2},
    {"TRUEVIDEO", ZK_CAPS, ZK_3}, {"INVVIDEO", ZK_CAPS, ZK_4}, {"GRAPH", ZK_CAPS, ZK_9}, {"EXTEND", ZK_CAPS, ZK_SYM}};
static int zxm_keys_of(const char *w, uint32_t n, zxm_act_t *a)   /* KEY's word: keys joined by + (3 at most) */
{
    uint32_t s = 0, k = 0;
    uint8_t got[3];
    while (s < n) {
        uint32_t e = s, j, found = 0;
        while (e < n && w[e] != '+')
            e++;
        for (j = 0; j < ZK_COUNT && !found; j++)
            if (zxm_eq(w + s, e - s, ZK_NAME[j])) {
                if (k >= 3u)
                    return -1;
                got[k++] = (uint8_t)j;
                found = 1;
            }
        for (j = 0; j < sizeof ZXM_KEYW / sizeof ZXM_KEYW[0] && !found; j++)
            if (zxm_eq(w + s, e - s, ZXM_KEYW[j].name)) {
                if (k + (ZXM_KEYW[j].k2 != ZXM_NONE ? 2u : 1u) > 3u)
                    return -1;
                got[k++] = ZXM_KEYW[j].k1;
                if (ZXM_KEYW[j].k2 != ZXM_NONE)
                    got[k++] = ZXM_KEYW[j].k2;
                found = 1;
            }
        if (!found || e == s)
            return -1;
        s = e + 1u;
    }
    if (!k)
        return -1;
    a->t = ZXA_KEY;
    a->a = (uint8_t)(got[0] + 1u);
    a->b = (uint8_t)(k > 1u ? got[1] + 1u : 0u);
    a->c = (uint8_t)(k > 2u ? got[2] + 1u : 0u);
    return 0;
}
static uint32_t zxm_dir_of(const char *w, uint32_t n)   /* a joystick's direction: Kempston's bit, or 0 */
{
    return zxm_eq(w, n, "RIGHT") ? 1u : zxm_eq(w, n, "LEFT") ? 2u : zxm_eq(w, n, "DOWN") ? 4u :
           zxm_eq(w, n, "UP") ? 8u : zxm_eq(w, n, "FIRE") ? 16u : 0u;
}
static const char *const ZXJ_NAME[ZXJ_N] = {"KEMPSTON", "SINCLAIR1", "SINCLAIR2", "CURSOR", "QAOP"};

/* ----------------------------------------------------------------- reading --- */
static uint32_t zxm_map_of(const char *w, uint32_t n)   /* the map of that name (made, not yet defined, when new) */
{
    uint32_t i;
    if (!n || n >= ZXM_NAME)
        return ZXM_NONE;
    for (i = 0; i < zxm.nmap; i++)
        if (zxm_eq(w, n, zxm.map[i].name))
            return i;
    if (zxm.nmap >= ZXM_MAPS)
        return ZXM_NONE;
    {
        zxm_map_t *m = &zxm.map[zxm.nmap];
        memset(m, 0, sizeof *m);
        for (i = 0; i < n; i++)
            m->name[i] = (char)zxm_up((unsigned char)w[i]);
        m->name[n] = 0;
        m->parent = ZXM_NONE;
    }
    return zxm.nmap++;
}
static uint32_t zxm_macro_of(const char *w, uint32_t n)   /* the macro of that name (made, not yet defined, when new) */
{
    uint32_t i;
    if (!n || n >= ZXM_NAME)
        return ZXM_NONE;
    for (i = 0; i < zxm.nmacro; i++)
        if (zxm_eq(w, n, zxm.macro[i].name))
            return i;
    if (zxm.nmacro >= ZXM_MACROS)
        return ZXM_NONE;
    memset(&zxm.macro[zxm.nmacro], 0, sizeof zxm.macro[0]);
    for (i = 0; i < n; i++)
        zxm.macro[zxm.nmacro].name[i] = (char)zxm_up((unsigned char)w[i]);
    return zxm.nmacro++;
}
static void zxm_reset(void)
{
    memset(&zxm, 0, sizeof zxm);
    zxm.top = ZXM_NONE;
}
static void zxm_error(uint32_t line, const char *what)
{
    if (!zxm.err++) {
        zxm.err_line = line;
        zxm.err_what = what;
    }
    if (!zxm.p_err++) {
        zxm.p_line = line;
        zxm.p_what = what;
    }
}
typedef struct { const char *w[16]; uint32_t n[16]; uint32_t k; } zxm_words_t;
static void zxm_split(const char *s, uint32_t n, zxm_words_t *t)   /* a line's words ("..." one word, the quotes off) */
{
    uint32_t i = 0;
    t->k = 0;
    while (i < n && t->k < 16u) {
        uint32_t e;
        while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r'))
            i++;
        if (i >= n)
            break;
        if (s[i] == '"') {
            for (e = i + 1u; e < n && s[e] != '"'; e++)
                ;
            t->w[t->k] = s + i + 1u;
            t->n[t->k++] = e - i - 1u;
            i = e + 1u;
            continue;
        }
        for (e = i; e < n && s[e] != ' ' && s[e] != '\t' && s[e] != '\r'; e++)
            ;
        t->w[t->k] = s + i;
        t->n[t->k++] = e - i;
        i = e;
    }
}
/* an action from word *i on: 0, or -1 (*i past it) */
static int zxm_action(const zxm_words_t *t, uint32_t *i, zxm_act_t *a, zxm_map_t *m)
{
    const char *w;
    uint32_t n, j;
    memset(a, 0, sizeof *a);
    if (*i >= t->k)
        return -1;
    w = t->w[*i];
    n = t->n[*i];
    if (zxm_eq(w, n, "KEY")) {
        if (*i + 1u >= t->k || zxm_keys_of(t->w[*i + 1u], t->n[*i + 1u], a))
            return -1;
        *i += 2u;
        return 0;
    }
    if (zxm_eq(w, n, "JOY") || zxm_eq(w, n, "KEMPSTON") || zxm_eq(w, n, "SINCLAIR1") || zxm_eq(w, n, "SINCLAIR2") ||
        zxm_eq(w, n, "CURSOR") || zxm_eq(w, n, "QAOP")) {
        uint32_t d = *i + 1u < t->k ? zxm_dir_of(t->w[*i + 1u], t->n[*i + 1u]) : 0u;
        if (!d)
            return -1;
        a->t = ZXA_JOY;
        a->a = ZXJ_CHOSEN;
        for (j = 0; j < ZXJ_N; j++)
            if (zxm_eq(w, n, ZXJ_NAME[j]))
                a->a = (uint8_t)j;
        if (a->a == ZXJ_CHOSEN)
            m->joy = 1;
        a->b = (uint8_t)d;
        *i += 2u;
        return 0;
    }
    if (zxm_eq(w, n, "PAGE+") || zxm_eq(w, n, "PAGE-")) {
        a->t = ZXA_PAGE;
        a->a = (uint8_t)(w[4] == '+' ? ZXM_NONE - 1u : ZXM_NONE - 2u);
        *i += 1u;
        return 0;
    }
    if (zxm_eq(w, n, "PAGE") || zxm_eq(w, n, "LAYER")) {
        uint32_t k;
        if (*i + 1u >= t->k)
            return -1;
        if (w[0] == 'P' || w[0] == 'p') {
            if (zxm_eq(t->w[*i + 1u], t->n[*i + 1u], "+") || zxm_eq(t->w[*i + 1u], t->n[*i + 1u], "-")) {
                a->t = ZXA_PAGE;
                a->a = (uint8_t)(t->w[*i + 1u][0] == '+' ? ZXM_NONE - 1u : ZXM_NONE - 2u);
                *i += 2u;
                return 0;
            }
        }
        k = zxm_map_of(t->w[*i + 1u], t->n[*i + 1u]);
        if (k == ZXM_NONE)
            return -1;
        a->t = (uint8_t)(w[0] == 'P' || w[0] == 'p' ? ZXA_PAGE : ZXA_LAYER);
        a->a = (uint8_t)k;
        *i += 2u;
        return 0;
    }
    if (zxm_eq(w, n, "MOUSE")) {          /* a mouse's button */
        uint32_t b = *i + 1u < t->k ? (zxm_eq(t->w[*i + 1u], t->n[*i + 1u], "LEFT") ? 2u :
                                       zxm_eq(t->w[*i + 1u], t->n[*i + 1u], "RIGHT") ? 1u :
                                       zxm_eq(t->w[*i + 1u], t->n[*i + 1u], "MIDDLE") ? 4u : 0u) : 0u;
        if (!b)
            return -1;
        a->t = ZXA_MOUSE;
        a->a = (uint8_t)b;
        *i += 2u;
        return 0;
    }
    if (zxm_eq(w, n, "MACRO")) {
        uint32_t k;
        if (*i + 1u >= t->k || (k = zxm_macro_of(t->w[*i + 1u], t->n[*i + 1u])) == ZXM_NONE)
            return -1;
        a->t = ZXA_MACRO;
        a->a = (uint8_t)k;
        *i += 2u;
        return 0;
    }
    if (zxm_eq(w, n, "NONE")) {
        *i += 1u;
        return 0;
    }
    for (j = 1; j < ZXFN_N; j++)
        if (j != ZXFN_PAGE && zxm_eq(w, n, ZXFN_NAME[j])) {
            a->t = ZXA_FN;
            a->a = (uint8_t)j;
            *i += 1u;
            return 0;
        }
    return -1;
}
static int zxm_num(const char *w, uint32_t n, uint32_t *v)
{
    uint32_t i, x = 0;
    if (!n || n > 5u)
        return -1;
    for (i = 0; i < n; i++) {
        if (w[i] < '0' || w[i] > '9')
            return -1;
        x = x * 10u + (uint32_t)(w[i] - '0');
    }
    *v = x;
    return 0;
}
/* a line of a map: its input(s), its kind, its actions; 0, or the error's words */
static const char *zxm_line(const zxm_words_t *t, zxm_map_t *m, zxm_line_t *l)
{
    uint32_t i = 1, plus, v;
    const char *w = t->w[0];
    uint32_t n = t->n[0];
    memset(l, 0, sizeof *l);
    l->in2 = ZXM_NONE;
    for (plus = 0; plus < n && w[plus] != '+'; plus++)
        ;
    if (plus < n && plus > 0u && plus + 1u < n) {   /* (two inputs: a COMBO's) */
        l->in = (uint8_t)zxm_in_of(w, plus);
        l->in2 = (uint8_t)zxm_in_of(w + plus + 1u, n - plus - 1u);
        if (l->in == ZXM_NONE || l->in2 == ZXM_NONE || l->in == l->in2)
            return "NOT AN INPUT";
        if (l->in >= ZXM_IN_KNOB || l->in2 >= ZXM_IN_KNOB)
            return "COMBO: KEYS AND BUTTONS";
    } else if ((l->in = (uint8_t)zxm_in_of(w, n)) == ZXM_NONE)
        return "NOT AN INPUT";
    if (l->in == ZXM_IN_BUTTON + 7u || l->in2 == ZXM_IN_BUTTON + 7u)
        return "GLO IS THE MENU'S";
    if (i >= t->k)
        return "NOTHING TO DO";
    w = t->w[i];
    n = t->n[i];
    if (l->in2 != ZXM_NONE) {
        if (!zxm_eq(w, n, "COMBO"))
            return "TWO INPUTS: COMBO";
        l->kind = ZXMK_COMBO;
        i++;
        return zxm_action(t, &i, &l->a[0], m) || i != t->k ? "COMBO: ONE ACTION" : 0;
    }
    if (zxm_eq(w, n, "NONE") && t->k == 2u) {
        l->kind = ZXMK_NONE;
        return 0;
    }
    if (l->in >= ZXM_IN_KNOB && zxm_eq(w, n, "MOUSE")) {   /* MOUSE X n / MOUSE Y n: a click moves it n */
        int32_t sg = 1;
        const char *nw;
        uint32_t nn;
        if (t->k != 4u || (!zxm_eq(t->w[2], t->n[2], "X") && !zxm_eq(t->w[2], t->n[2], "Y")))
            return "MOUSE: X OR Y, A STEP";
        nw = t->w[3];
        nn = t->n[3];
        if (nn && nw[0] == '-') {
            sg = -1;
            nw++;
            nn--;
        }
        if (zxm_num(nw, nn, &v) || !v || v > 64u)
            return "MOUSE: A STEP 1-64";
        l->kind = ZXMK_MOUSE;
        l->mode = (uint8_t)(zxm_eq(t->w[2], t->n[2], "Y") ? 1u : 0u);
        l->ms = (uint16_t)(int16_t)(sg * (int32_t)v);
        return 0;
    }
    if (l->in >= ZXM_IN_KNOB && !zxm_eq(w, n, "KNOB"))
        return "A KNOB: KNOB OR MOUSE";
    if (zxm_eq(w, n, "TOGGLE") || zxm_eq(w, n, "ONESHOT") || zxm_eq(w, n, "REPEAT")) {
        l->kind = (uint8_t)(zxm_eq(w, n, "TOGGLE") ? ZXMK_TOGGLE : zxm_eq(w, n, "ONESHOT") ? ZXMK_ONESHOT : ZXMK_REPEAT);
        i++;
        l->mode = 10;
        if (l->kind == ZXMK_REPEAT && i < t->k && !zxm_num(t->w[i], t->n[i], &v)) {
            if (!v || v > 50u)
                return "REPEAT: 1-50 A SECOND";
            l->mode = (uint8_t)v;
            i++;
        }
        if (zxm_action(t, &i, &l->a[0], m) || i != t->k)
            return "ONE ACTION";
        if (l->kind == ZXMK_ONESHOT && (l->a[0].t != ZXA_KEY || l->a[0].b))
            return "ONESHOT: ONE KEY";
        return 0;
    }
    if (zxm_eq(w, n, "KNOB")) {
        if (l->in < ZXM_IN_KNOB)
            return "KNOB: A KNOB'S";
        l->kind = ZXMK_KNOB;
        l->mode = ZXKN_PULSE;
        l->ms = 100;
        i++;
        if (zxm_action(t, &i, &l->a[0], m) || zxm_action(t, &i, &l->a[1], m))
            return "KNOB: LEFT, RIGHT";
        if (i < t->k) {
            w = t->w[i];
            n = t->n[i];
            l->mode = (uint8_t)(zxm_eq(w, n, "PULSE") ? ZXKN_PULSE : zxm_eq(w, n, "LEVER") ? ZXKN_LEVER :
                                zxm_eq(w, n, "MOTION") ? ZXKN_MOTION : zxm_eq(w, n, "STEP") ? ZXKN_STEP : 9u);
            if (l->mode == 9u)
                return "KNOB: PULSE, LEVER, MOTION OR STEP";
            if (l->mode == ZXKN_MOTION)
                l->ms = 150;
            i++;
            if (l->mode == ZXKN_STEP) {  /* (STEP [REPEAT n]: n quick clicks in a row, the key held) */
                l->ms = 0;
                if (i < t->k) {
                    if (!zxm_eq(t->w[i], t->n[i], "REPEAT") || i + 1u >= t->k ||
                        zxm_num(t->w[i + 1u], t->n[i + 1u], &v) || v < 2u || v > 99u)
                        return "KNOB STEP: REPEAT 2-99";
                    l->ms = (uint16_t)v;
                    i += 2u;
                }
            } else if (l->mode != ZXKN_LEVER && i < t->k) {
                if (zxm_num(t->w[i], t->n[i], &v) || !v || v > 5000u)
                    return "KNOB: MS 1-5000";
                l->ms = (uint16_t)v;
                i++;
            }
        }
        return i == t->k ? 0 : "KNOB: TOO MANY WORDS";
    }
    if (l->in >= ZXM_IN_KNOB)
        return "A KNOB: KNOB";
    if (zxm_eq(w, n, "DUAL")) {
        l->kind = ZXMK_DUAL;
        i++;
        return zxm_action(t, &i, &l->a[0], m) || zxm_action(t, &i, &l->a[1], m) || i != t->k ? "DUAL: TAP, HELD" : 0;
    }
    /* PRESS a [HOLD b] [LONG c]; TAP a [HOLD b] [LONG c] [DOUBLE d]; HOLD b ...; LONG c (a TAP without its tap) */
    l->kind = ZXMK_PRESS;
    if (zxm_eq(w, n, "TAP") || zxm_eq(w, n, "HOLD") || zxm_eq(w, n, "LONG") || zxm_eq(w, n, "DOUBLE"))
        l->kind = ZXMK_TAP;
    if (zxm_eq(w, n, "PRESS") || zxm_eq(w, n, "TAP"))
        i++;
    if (i >= t->k)
        return "NOT AN ACTION";
    if (!zxm_eq(t->w[i], t->n[i], "HOLD") && !zxm_eq(t->w[i], t->n[i], "LONG") && !zxm_eq(t->w[i], t->n[i], "DOUBLE"))
        if (zxm_action(t, &i, &l->a[0], m))
            return "NOT AN ACTION";
    while (i < t->k) {
        uint32_t s;
        w = t->w[i];
        n = t->n[i];
        s = zxm_eq(w, n, "HOLD") ? 1u : zxm_eq(w, n, "LONG") ? 2u : zxm_eq(w, n, "DOUBLE") ? 3u : 0u;
        if (!s || (s == 3u && l->kind != ZXMK_TAP) || l->a[s].t)
            return "HOLD, LONG OR DOUBLE (TAP'S)";
        i++;
        if (zxm_action(t, &i, &l->a[s], m) || !l->a[s].t)
            return "NOT AN ACTION";
    }
    return 0;
}
/* a macro's step: KEY keys [frames], TYPE text (the rest of the line as it is), WAIT frames, a joystick's direction
 * [frames], or a function or a page (DO's); raw: the line as written; 0, or the error's words */
static const char *zxm_step_of(const zxm_words_t *t, const char *raw, uint32_t rn, zxm_map_t *m, zxm_step_t *st)
{
    uint32_t i = 0, v;
    memset(st, 0, sizeof *st);
    if (zxm_eq(t->w[0], t->n[0], "TYPE")) {   /* (the text after TYPE and a space, kept as written: quotes too) */
        const char *p = t->w[0] + t->n[0];
        uint32_t k = (uint32_t)(p - raw), j;
        if (k < rn && (raw[k] == ' ' || raw[k] == '\t'))
            k++;
        while (rn > k && (raw[rn - 1u] == '\r' || raw[rn - 1u] == ' '))
            rn--;
        if (rn <= k)
            return "TYPE: A TEXT";
        if (zxm.ntext + (rn - k) > ZXM_TEXT)
            return "TOO MUCH TEXT";
        st->kind = ZXST_TYPE;
        st->off = (uint16_t)zxm.ntext;
        st->n = (uint16_t)(rn - k);
        for (j = k; j < rn; j++)
            zxm.text[zxm.ntext++] = raw[j];
        return 0;
    }
    if (zxm_eq(t->w[0], t->n[0], "WAIT")) {
        if (t->k != 2u || zxm_num(t->w[1], t->n[1], &v) || !v || v > 3000u)
            return "WAIT: 1-3000 FRAMES";
        st->kind = ZXST_WAIT;
        st->n = (uint16_t)v;
        return 0;
    }
    if (zxm_action(t, &i, &st->act, m))
        return "NOT A STEP";
    st->kind = st->act.t == ZXA_KEY ? ZXST_KEY : st->act.t == ZXA_JOY ? ZXST_JOY : ZXST_DO;
    if (st->act.t == ZXA_LAYER || st->act.t == ZXA_MACRO || st->act.t == ZXA_NONE || st->act.t == ZXA_MOUSE)
        return "NOT A STEP";
    st->n = 2;
    if (i < t->k && (st->kind == ZXST_KEY || st->kind == ZXST_JOY)) {
        if (zxm_num(t->w[i], t->n[i], &v) || !v || v > 3000u)
            return "FRAMES: 1-3000";
        st->n = (uint16_t)v;
        i++;
    }
    return i == t->k ? 0 : "TOO MANY WORDS";
}
/* maps from text (lines; "#" at a line's start a comment) */
static uint32_t zxm_parse(const char *s, uint32_t n)
{
    uint32_t at = 0, ln = 0, cur = ZXM_NONE, curm = ZXM_NONE, errs = zxm.err;
    zxm_map_t scratch;
    zxm.p_err = 0;
    zxm.p_map = ZXM_NONE;
    while (at < n) {
        uint32_t e = at;
        zxm_words_t t;
        while (e < n && s[e] != '\n')
            e++;
        ln++;
        zxm_split(s + at, e - at, &t);
        if (t.k && t.w[0][0] != '#') {
            const char *w = t.w[0];
            uint32_t wn = t.n[0], i;
            if (zxm_eq(w, wn, "MACRO") && t.k > 1u) {   /* (a macro: its steps follow) */
                const char *r = t.w[1];
                uint32_t rn = (uint32_t)(s + e - r);
                while (rn && (r[rn - 1u] == ' ' || r[rn - 1u] == '\r' || r[rn - 1u] == '\t' || r[rn - 1u] == '"'))
                    rn--;
                curm = zxm_macro_of(r, rn);
                cur = ZXM_NONE;
                if (curm == ZXM_NONE)
                    zxm_error(ln, "TOO MANY MACROS");
                else {
                    zxm.macro[curm].defined = 1;
                    zxm.macro[curm].src = (uint8_t)zxm.src;
                    zxm.macro[curm].first = (uint16_t)zxm.nstep;
                    zxm.macro[curm].n = 0;
                }
            } else if (curm != ZXM_NONE && !zxm_eq(w, wn, "MAP")) {   /* a step */
                zxm_step_t st;
                const char *why;
                memset(&scratch, 0, sizeof scratch);
                why = zxm.nstep >= ZXM_STEPS ? "TOO MANY STEPS" : zxm_step_of(&t, s + at, e - at, &scratch, &st);
                if (why)
                    zxm_error(ln, why);
                else if (zxm.macro[curm].first + zxm.macro[curm].n != zxm.nstep)
                    zxm_error(ln, "A MACRO'S STEPS TOGETHER");
                else {
                    zxm.step[zxm.nstep++] = st;
                    zxm.macro[curm].n++;
                }
            } else if (zxm_eq(w, wn, "MAP") || zxm_eq(w, wn, "PARENT") || zxm_eq(w, wn, "TITLE")) {
                curm = ZXM_NONE;
                const char *r = t.k > 1u ? t.w[1] : 0;   /* (the rest of the line) */
                uint32_t rn = t.k > 1u ? (uint32_t)(s + e - r) : 0u;
                while (rn && (r[rn - 1u] == ' ' || r[rn - 1u] == '\r' || r[rn - 1u] == '\t' || r[rn - 1u] == '"'))
                    rn--;
                if (!rn)
                    zxm_error(ln, "A NAME");
                else if (zxm_eq(w, wn, "MAP")) {
                    cur = zxm_map_of(r, rn);
                    if (cur == ZXM_NONE)
                        zxm_error(ln, "TOO MANY MAPS");
                    else {
                        zxm_map_t *m = &zxm.map[cur];
                        m->defined = 1;
                        m->lib = (uint8_t)(zxm.lib != 0);
                        m->src = (uint8_t)zxm.src;
                        m->parent = ZXM_NONE;
                        if (zxm.p_map == ZXM_NONE)
                            zxm.p_map = cur;
                        m->title[0] = 0;
                        m->joy = 0;
                        m->amx = 0;
                        m->first = (uint16_t)zxm.nline;
                        m->n = 0;
                        m->npages = 0;
                    }
                } else if (cur == ZXM_NONE)
                    zxm_error(ln, "MAP FIRST");
                else if (zxm_eq(w, wn, "PARENT")) {
                    zxm.map[cur].parent = (uint8_t)zxm_map_of(r, rn);
                } else {
                    for (i = 0; i < rn && i < sizeof zxm.map[cur].title - 1u; i++)
                        zxm.map[cur].title[i] = (char)zxm_up((unsigned char)r[i]);
                    zxm.map[cur].title[i] = 0;
                }
            } else if (cur == ZXM_NONE)
                zxm_error(ln, "MAP FIRST");
            else if (zxm_eq(w, wn, "MOUSE") && t.k == 2u && (zxm_eq(t.w[1], t.n[1], "AMX") ||
                                                              zxm_eq(t.w[1], t.n[1], "KEMPSTON"))) {
                zxm.map[cur].amx = (uint8_t)zxm_eq(t.w[1], t.n[1], "AMX");   /* MOUSE AMX: its mouse an AMX */
            } else if (zxm_eq(w, wn, "PAGES")) {
                zxm_map_t *m = &zxm.map[cur];
                for (i = 1; i < t.k && m->npages < ZXM_PAGES; i++) {
                    uint32_t k = zxm_map_of(t.w[i], t.n[i]);
                    if (k == ZXM_NONE)
                        zxm_error(ln, "TOO MANY MAPS");
                    else
                        m->pages[m->npages++] = (uint8_t)k;
                }
                m = &zxm.map[cur];
                if (i < t.k)
                    zxm_error(ln, "8 PAGES AT MOST");
            } else if (zxm.nline >= ZXM_LINES)
                zxm_error(ln, "TOO MANY LINES");
            else {
                zxm_line_t l;
                const char *why = zxm_line(&t, &zxm.map[cur], &l);
                if (why)
                    zxm_error(ln, why);
                else if (zxm.map[cur].first + zxm.map[cur].n != zxm.nline)
                    zxm_error(ln, "A MAP'S LINES TOGETHER");
                else {
                    zxm.line[zxm.nline++] = l;
                    zxm.map[cur].n++;
                }
            }
        }
        at = e + 1u;
    }
    return zxm.err - errs;
}
static uint32_t zxm_find(const char *name)   /* a defined map's index, or ZXM_NONE */
{
    uint32_t i, n = (uint32_t)strlen(name);
    for (i = 0; i < zxm.nmap; i++)
        if (zxm.map[i].defined && zxm_eq(name, n, zxm.map[i].name))
            return i;
    return ZXM_NONE;
}
/* the names resolved: an undefined parent or a loop: BASE instead (BASE itself none); undefined pages dropped */
static uint32_t zxm_link(void)
{
    uint32_t i, base = zxm_find("BASE"), errs = zxm.err;
    for (i = 0; i < zxm.nmap; i++) {
        zxm_map_t *m = &zxm.map[i];
        uint32_t k, p, steps;
        if (!m->defined)
            continue;
        if (m->parent != ZXM_NONE && !zxm.map[m->parent].defined) {
            zxm_error(0, "A PARENT NOT FOUND");
            m->parent = (uint8_t)(i == base ? ZXM_NONE : base);
        }
        for (p = m->parent, steps = 0; p != ZXM_NONE && steps <= ZXM_MAPS; p = zxm.map[p].parent)
            steps++;
        if (steps > ZXM_MAPS) {
            zxm_error(0, "PARENTS IN A LOOP");
            m->parent = (uint8_t)(i == base ? ZXM_NONE : base);
        }
        for (k = p = 0; k < m->npages; k++)
            if (zxm.map[m->pages[k]].defined)
                m->pages[p++] = m->pages[k];
            else
                zxm_error(0, "A PAGE NOT FOUND");
        m->npages = (uint8_t)p;
    }
    for (i = 0; i < zxm.nstep; i++) {    /* (a macro's step naming a page never written: nothing) */
        zxm_act_t *a = &zxm.step[i].act;
        if (a->t == ZXA_PAGE && a->a < ZXM_MAPS && !zxm.map[a->a].defined) {
            zxm_error(0, "A MAP NOT FOUND");
            a->t = ZXA_NONE;
        }
    }
    for (i = 0; i < zxm.nline; i++) {    /* (a page or a layer named but never written: nothing) */
        uint32_t s;
        for (s = 0; s < 4u; s++) {
            zxm_act_t *a = &zxm.line[i].a[s];
            if ((a->t == ZXA_LAYER || (a->t == ZXA_PAGE && a->a < ZXM_MAPS)) && !zxm.map[a->a].defined) {
                zxm_error(0, "A MAP NOT FOUND");
                a->t = ZXA_NONE;
            }
            if (a->t == ZXA_MACRO && !zxm.macro[a->a].defined) {
                zxm_error(0, "A MACRO NOT FOUND");
                a->t = ZXA_NONE;
            }
        }
    }
    return zxm.err - errs;
}
static int zxm_usable(uint32_t m)        /* a map that can be the one in use: it or a parent of it has the pages (else its
                                          * buttons and pages would be none: BASE's page maps, a map with no parent) */
{
    uint32_t steps = 0;
    while (m < zxm.nmap && steps++ <= ZXM_MAPS) {
        if (zxm.map[m].npages)
            return 1;
        m = zxm.map[m].parent;
    }
    return 0;
}
static int zxm_has_mouse(uint32_t m)     /* a line of map m (or its parents') moves the mouse or presses its buttons */
{
    uint32_t steps = 0, i, s;
    while (m < zxm.nmap && steps++ <= ZXM_MAPS) {
        for (i = zxm.map[m].first; i < (uint32_t)zxm.map[m].first + zxm.map[m].n; i++) {
            if (zxm.line[i].kind == ZXMK_MOUSE)
                return 1;
            for (s = 0; s < 4u; s++)
                if (zxm.line[i].a[s].t == ZXA_MOUSE)
                    return 1;
        }
        m = zxm.map[m].parent;
    }
    return 0;
}
static void zxm_use(uint32_t top)
{
    zxm.top = top < zxm.nmap && zxm.map[top].defined ? top : zxm_find("BASE");
    zxm.page = 0;
}
static const zxm_map_t *zxm_pages(void)  /* the map whose PAGES the top map uses (its own, else its parents'), or 0 */
{
    uint32_t m = zxm.top, steps = 0;
    while (m < zxm.nmap && steps++ <= ZXM_MAPS) {
        if (zxm.map[m].npages)
            return &zxm.map[m];
        m = zxm.map[m].parent;
    }
    return 0;
}
static int zxm_mouse_used(void)          /* the map in use (its parents, its pages) has the mouse: its ports answer */
{
    const zxm_map_t *pg = zxm_pages();
    uint32_t k;
    if (zxm_has_mouse(zxm.top))
        return 1;
    for (k = 0; pg && k < pg->npages; k++)
        if (zxm_has_mouse(pg->pages[k]))
            return 1;
    return 0;
}
static int zxm_mouse_amx(void)           /* the map in use or a parent says MOUSE AMX (its mouse an AMX, not a Kempston) */
{
    uint32_t m = zxm.top, steps = 0;
    while (m < zxm.nmap && steps++ <= ZXM_MAPS) {
        if (zxm.map[m].amx)
            return 1;
        m = zxm.map[m].parent;
    }
    return 0;
}
static uint32_t zxm_page_map(void)       /* the page's map now, or ZXM_NONE */
{
    const zxm_map_t *m = zxm_pages();
    return m && zxm.page < m->npages ? m->pages[zxm.page] : ZXM_NONE;
}

/* -------------------------------------------------------------- the engine --- */
enum { ZXS_UP, ZXS_ON, ZXS_WAIT, ZXS_HELD, ZXS_LONG, ZXS_DONE, ZXS_DOUBLE, ZXS_DOUBLE2, ZXS_COMBO, ZXS_COMBO_WAIT,
       ZXS_DUAL_HELD, ZXS_TAPPED };
/* map m's own line for input in (a COMBO's with combo): the line, or 0; *none: NONE found (the input does nothing) */
static const zxm_line_t *zxm_in_one(uint32_t m, uint32_t in, int combo, int *none)
{
    const zxm_map_t *p = &zxm.map[m];
    uint32_t i;
    for (i = p->first; i < (uint32_t)p->first + p->n; i++) {
        const zxm_line_t *l = &zxm.line[i];
        if (combo ? (l->kind == ZXMK_COMBO && (l->in == in || l->in2 == in)) : (l->in == in && l->kind != ZXMK_COMBO)) {
            if (l->kind == ZXMK_NONE) {
                *none = 1;
                return 0;
            }
            return l;
        }
    }
    return 0;
}
static const zxm_line_t *zxm_in_map(uint32_t m, uint32_t in, int combo, int *none)   /* (its parents after it) */
{
    uint32_t steps = 0;
    const zxm_line_t *l;
    while (m < zxm.nmap && steps++ <= ZXM_MAPS) {
        if ((l = zxm_in_one(m, in, combo, none)) != 0 || *none)
            return l;
        m = zxm.map[m].parent;
    }
    return 0;
}
static const zxm_line_t *zxm_lookup(uint32_t in, int combo)
{
    uint32_t i;
    int none = 0;
    const zxm_line_t *l;
    for (i = ZXM_INPUTS; i-- > 0; )      /* the layers held (any order: the highest input's first) */
        if (zxm.layers[i] && (l = zxm_in_map(zxm.layers[i] - 1u, in, combo, &none)) != 0)
            return l;
        else if (none)
            return 0;
    {                                    /* the top map's own lines and its parents' up to the one with the pages (a
                                          * program's map over the page); then the page; then that one and its parents */
        const zxm_map_t *pg = zxm_pages();
        uint32_t m = zxm.top, steps = 0;
        while (m < zxm.nmap && &zxm.map[m] != pg && steps++ <= ZXM_MAPS) {
            if ((l = zxm_in_one(m, in, combo, &none)) != 0 || none)
                return l;
            m = zxm.map[m].parent;
        }
        if ((l = zxm_in_map(zxm_page_map(), in, combo, &none)) != 0 || none)
            return l;
        return m < zxm.nmap ? zxm_in_map(m, in, combo, &none) : 0;
    }
}

/* the maps an input's line is looked for in, in order (as zxm_lookup: the layers held, the map in use up to the one
 * with the pages, the page, then that one): their indexes into ms (32 at most) */
static uint32_t zxm_order(uint8_t *ms)
{
    const zxm_map_t *pg = zxm_pages();
    uint32_t n = 0, i, m, p, steps;
    for (i = ZXM_INPUTS; i-- > 0; )
        for (m = zxm.layers[i] ? zxm.layers[i] - 1u : ZXM_NONE, steps = 0; m < zxm.nmap && steps++ <= 8u && n < 32u;
             m = zxm.map[m].parent)
            ms[n++] = (uint8_t)m;
    for (m = zxm.top, steps = 0; m < zxm.nmap && &zxm.map[m] != pg && steps++ <= ZXM_MAPS && n < 32u; m = zxm.map[m].parent)
        ms[n++] = (uint8_t)m;
    for (p = zxm_page_map(), steps = 0; p < zxm.nmap && steps++ <= ZXM_MAPS && n < 32u; p = zxm.map[p].parent)
        ms[n++] = (uint8_t)p;
    for (steps = 0; m < zxm.nmap && steps++ <= ZXM_MAPS && n < 32u; m = zxm.map[m].parent)
        ms[n++] = (uint8_t)m;
    return n;
}
/* a COMBO line with input in whose other input is down (in seen) and waiting for it; else the first with in; else 0 */
static const zxm_line_t *zxm_combo(uint32_t in, uint64_t seen)
{
    uint8_t ms[32];
    uint32_t n = zxm_order(ms), k, j;
    const zxm_line_t *any = 0;
    for (k = 0; k < n; k++) {
        const zxm_map_t *p = &zxm.map[ms[k]];
        for (j = p->first; j < (uint32_t)p->first + p->n; j++) {
            const zxm_line_t *l = &zxm.line[j];
            uint32_t q;
            if (l->kind != ZXMK_COMBO || (l->in != in && l->in2 != in))
                continue;
            q = l->in == in ? l->in2 : l->in;
            if (q < ZXM_IN_KNOB && (seen >> q & 1u) && zxm.st[q] == ZXS_COMBO_WAIT)
                return l;
            if (!any)
                any = l;
        }
    }
    return any;
}

typedef struct {
    zx_keys_t keys;
    uint8_t joy[ZXJ_N];                  /* each type's directions (Kempston's bits) */
    uint8_t chosen;                      /* the chosen joystick's */
    uint8_t ev[8], arg[8], nev;          /* the functions fired (ZXFN_*; ZXFN_PAGE: the page changed; ZXFN_MACRO: arg
                                          * the macro, run once, or stopped when it runs) */
    uint8_t mac_hold;                    /* a macro a REPEAT holds (macro + 1; 0 none): run again and again while held */
    int16_t mouse_dx, mouse_dy;          /* the mouse moved by the knobs (counts) */
    uint8_t mouse_b;                     /* its buttons held (bit 0 right, 1 left) */
    uint8_t long_in;                     /* an input held toward its LONG (ZXM_NONE none): its action, how long */
    const zxm_act_t *long_act;
    uint32_t long_ms;
    uint8_t freeze;                      /* a tap of SAVE or LOAD not yet told from a hold: the machine stands */
} zxm_out_t;
typedef struct { uint32_t notes, buttons; int32_t knob[ZXM_KNOBS]; } zxm_in_t;

static void zxm_fire(const zxm_act_t *a, zxm_out_t *o)   /* a function's, a page's, a macro's action (once) */
{
    if (a->t == ZXA_FN && o->nev < 8u)
        o->ev[o->nev++] = a->a;
    if (a->t == ZXA_MACRO && o->nev < 8u) {
        o->arg[o->nev] = a->a;
        o->ev[o->nev++] = ZXFN_MACRO;
    }
    if (a->t == ZXA_PAGE) {
        const zxm_map_t *m = zxm_pages();
        uint32_t k;
        if (!m)
            return;
        if (a->a == ZXM_NONE - 1u)
            zxm.page = (zxm.page + 1u) % m->npages;
        else if (a->a == ZXM_NONE - 2u)
            zxm.page = (zxm.page + m->npages - 1u) % m->npages;
        else
            for (k = 0; k < m->npages; k++)
                if (m->pages[k] == a->a)
                    zxm.page = k;
        if (o->nev < 8u)
            o->ev[o->nev++] = ZXFN_PAGE;
    }
}
static void zxm_hold(const zxm_act_t *a, zxm_out_t *o, uint32_t shift)   /* a key's or a joystick's action, held now */
{
    if (a->t == ZXA_KEY) {
        if (a->a) zxk_set(&o->keys, a->a - 1u, 1);
        if (a->b) zxk_set(&o->keys, a->b - 1u, 1);
        if (a->c) zxk_set(&o->keys, a->c - 1u, 1);
        if (shift) zxk_set(&o->keys, shift - 1u, 1);
    } else if (a->t == ZXA_JOY) {
        if (a->a == ZXJ_CHOSEN)
            o->chosen |= a->b;
        else if (a->a < ZXJ_N)
            o->joy[a->a] |= a->b;
    } else if (a->t == ZXA_MOUSE)
        o->mouse_b |= a->a;
}
static int zxm_snapfn(const zxm_act_t *a)
{
    return a->t == ZXA_FN && (a->a == ZXFN_SAVE || a->a == ZXFN_LOAD || a->a == ZXFN_SAVE_SLOTS || a->a == ZXFN_LOAD_SLOTS);
}
static void zxm_start(uint32_t in, const zxm_act_t *a, zxm_out_t *o)   /* an action begins: fired, or held from now */
{
    zxm_fire(a, o);
    if (a->t == ZXA_LAYER)
        zxm.layers[in] = (uint8_t)(a->a + 1u);
    if (a->t == ZXA_KEY && zxm.oneshot && !zxm.shift[in]) {   /* (a ONESHOT's key goes with this one) */
        zxm.shift[in] = zxm.oneshot;
        zxm.oneshot = 0;
    }
}
static void zxm_press(uint32_t in, uint32_t now, zxm_out_t *o)   /* in went down, its line taken */
{
    const zxm_line_t *l = zxm_lookup(in, 0), *was_l = zxm.l[in];
    uint32_t was = zxm.st[in];
    zxm.l[in] = l;
    zxm.t0[in] = now | 1u;
    zxm.t1[in] = 0;
    zxm.st[in] = ZXS_DONE;
    if (!l)
        return;
    switch (l->kind) {
    case ZXMK_PRESS:
        zxm.st[in] = ZXS_ON;
        zxm_start(in, &l->a[0], o);
        break;
    case ZXMK_TAP:                       /* (a second press while a DOUBLE waits for it: the DOUBLE) */
        zxm.st[in] = (uint8_t)(was == ZXS_DOUBLE && was_l == l ? ZXS_DOUBLE : ZXS_WAIT);
        break;
    case ZXMK_TOGGLE:
        zxm.st[in] = ZXS_ON;
        zxm.latch[in] = (uint8_t)!zxm.latch[in];
        if (zxm.latch[in] || l->a[0].t == ZXA_FN || l->a[0].t == ZXA_PAGE)
            zxm_start(in, &l->a[0], o);
        else
            zxm.layers[in] = 0;          /* (a layer latched: let go now) */
        break;
    case ZXMK_REPEAT:
        zxm.st[in] = ZXS_ON;
        zxm.t2[in] = 0;                  /* (a function's firings counted from the press) */
        if (l->a[0].t != ZXA_MACRO)      /* (a macro: run while held, below) */
            zxm_start(in, &l->a[0], o);
        break;
    case ZXMK_DUAL:
        zxm.st[in] = ZXS_WAIT;
        break;
    case ZXMK_ONESHOT:
        zxm.oneshot = l->a[0].a;
        break;
    default:
        break;
    }
}
static void zxm_release(void)
{
    uint32_t i;
    for (i = 0; i < ZXM_INPUTS; i++) {
        zxm.st[i] = ZXS_UP;
        zxm.l[i] = 0;
        zxm.t1[i] = zxm.t2[i] = 0;
        zxm.shift[i] = 0;
        zxm.latch[i] = 0;
        zxm.layers[i] = 0;
    }
    zxm.oneshot = 0;
    zxm.down64 = 0;
}
static void zxm_hush(uint32_t notes, uint32_t buttons)   /* every input let go; those held now do nothing till let go */
{
    zxm_release();
    zxm.down64 = (uint64_t)(notes & ((1u << ZXM_NOTES) - 1u)) |
                 (uint64_t)(buttons & ~(1u << 7) & ((1u << ZXM_BUTTONS) - 1u)) << ZXM_IN_BUTTON;
}
static inline int zxm_past(uint32_t now, uint32_t t, uint32_t ms) { return t && (int32_t)(now - t) >= (int32_t)ms; }

/* KNOB STEP: a click a press of its key (ZXM_STEP_DOWN down, ZXM_STEP_UP up), the clicks queued; REPEAT n: the n-th
 * quick click in a row (each within ZXM_STEP_QUICK of the last) and those after it no more presses of their own: the
 * n-th's press (after those waiting) goes on as a hold till ZXM_STEP_QUICK after the last click, the computer's own
 * repeat. A click the other way drops what the
 * first way had waiting. Functions fire a click. Returns 1 when idle (nothing down, waiting or queued). latch: the way
 * (1 left, 2 right); t1: the key down till (a press) or 1 (held); t2: the gap's end */
static int zxm_step(uint32_t k, uint32_t i, const zxm_line_t *l, int32_t n, uint32_t now, zxm_out_t *o)
{
    const zxm_act_t *a;
    while (n) {
        uint32_t side = n < 0 ? 1u : 2u;
        a = &l->a[side - 1u];
        n += n < 0 ? 1 : -1;
        if (a->t != ZXA_KEY && a->t != ZXA_JOY) {
            zxm_fire(a, o);
            continue;
        }
        if (zxm.latch[k] != side) {      /* (the other way: the first's queue and hold dropped, its key let go) */
            if (zxm.latch[k] && zxm.t1[k])
                zxm.t2[k] = (now + ZXM_STEP_UP) | 1u;
            zxm.t1[k] = 0;
            zxm.latch[k] = (uint8_t)side;
            zxm.kq[i] = zxm.khold[i] = zxm.kquick[i] = 0;
        }
        zxm.kquick[i] = (uint8_t)(zxm.klast[i] && !zxm_past(now, zxm.klast[i], ZXM_STEP_QUICK) && zxm.kquick[i] < 99u ?
                                  zxm.kquick[i] + 1u : 1u);
        zxm.klast[i] = now | 1u;
        if (l->ms && zxm.kquick[i] >= l->ms) {
            if (!zxm.khold[i] && zxm.kq[i] < ZXM_STEP_QUEUE)
                zxm.kq[i]++;             /* (the n-th itself a press: the hold goes on from it) */
            zxm.khold[i] = 1;
        } else if (!zxm.khold[i] && zxm.kq[i] < ZXM_STEP_QUEUE)
            zxm.kq[i]++;
    }
    if (!zxm.latch[k])
        return 1;
    a = &l->a[zxm.latch[k] - 1u];
    if (zxm.khold[i] && zxm_past(now, zxm.klast[i], ZXM_STEP_QUICK))
        zxm.khold[i] = 0;                /* (the clicks stopped: the hold ends) */
    if (zxm.t1[k]) {                     /* (down: a press till its time; the last press waiting goes on as the hold) */
        if (zxm.t1[k] == 1u ? zxm.khold[i] != 0 :
            (int32_t)(zxm.t1[k] - now) > 0 || (zxm.khold[i] && !zxm.kq[i])) {
            if (zxm.t1[k] != 1u && (int32_t)(zxm.t1[k] - now) <= 0)
                zxm.t1[k] = 1u;
            zxm_hold(a, o, 0);
            return 0;
        }
        zxm.t1[k] = 0;
        zxm.t2[k] = (now + ZXM_STEP_UP) | 1u;
    }
    if (zxm.t2[k] && (int32_t)(zxm.t2[k] - now) > 0)
        return 0;                        /* (up: the gap the computer needs) */
    zxm.t2[k] = 0;
    if (zxm.kq[i] || zxm.khold[i]) {     /* (the next press waiting, else the hold) */
        if (zxm.kq[i]) {
            zxm.kq[i]--;
            zxm.t1[k] = (now + ZXM_STEP_DOWN) | 1u;
            if (zxm.t1[k] == 1u) zxm.t1[k] = 3u;
        } else
            zxm.t1[k] = 1u;
        zxm_hold(a, o, 0);
        return 0;
    }
    zxm.latch[k] = 0;
    return 1;
}

static void zxm_poll(const zxm_in_t *in, uint32_t now, zxm_out_t *o)
{
    uint64_t down = (uint64_t)(in->notes & ((1u << ZXM_NOTES) - 1u)) |
                    (uint64_t)(in->buttons & ~(1u << 7) & ((1u << ZXM_BUTTONS) - 1u)) << ZXM_IN_BUTTON;
    uint64_t went = down & ~zxm.down64;
    uint32_t i;
    memset(o, 0, sizeof *o);
    o->long_in = ZXM_NONE;
    /* presses: a combo's first waits for its partner; another input pressed makes a DUAL waiting its held action (seen:
     * those down before, and those pressed in this pass before this one) */
    {
    uint64_t seen = zxm.down64;
    for (i = 0; i < ZXM_IN_KNOB; i++)
        if (went >> i & 1u) {
            uint32_t j;
            for (j = 0; j < ZXM_IN_KNOB; j++)
                if (j != i && (seen >> j & 1u) && zxm.l[j] && zxm.l[j]->kind == ZXMK_DUAL && zxm.st[j] == ZXS_WAIT) {
                    zxm.st[j] = ZXS_DUAL_HELD;
                    zxm_start(j, &zxm.l[j]->a[1], o);
                }
            {
                const zxm_line_t *c = zxm.st[i] == ZXS_DOUBLE ? 0 : zxm_combo(i, seen);   /* (a DOUBLE's second tap:
                                                                         * its own, at once) */
                uint32_t p = c ? (c->in == i ? c->in2 : c->in) : ZXM_NONE;
                if (c && p < ZXM_IN_KNOB && (seen >> p & 1u) && zxm.st[p] == ZXS_COMBO_WAIT) {
                    zxm.st[i] = zxm.st[p] = ZXS_COMBO;   /* (both together: the combo's action) */
                    zxm.l[i] = zxm.l[p] = c;
                    zxm.t0[i] = now | 1u;
                    zxm_start(i, &c->a[0], o);
                } else if (c) {
                    zxm.st[i] = ZXS_COMBO_WAIT;
                    zxm.t0[i] = zxm.t1[i] = now | 1u;
                    zxm.l[i] = 0;
                } else
                    zxm_press(i, now, o);
            }
            seen |= (uint64_t)1u << i;
        }
    }
    zxm.down64 = down;
    for (i = 0; i < ZXM_IN_KNOB; i++) {
        const zxm_line_t *l = zxm.l[i];
        uint32_t st = zxm.st[i], held = (uint32_t)(down >> i & 1u);
        if (st == ZXS_COMBO_WAIT) {      /* (its partner did not come: its own line, late; let go meanwhile: a tap) */
            if (!held || zxm_past(now, zxm.t1[i], ZXM_COMBO_MS)) {
                uint32_t t0 = zxm.t0[i];
                zxm_press(i, now, o);
                zxm.t0[i] = t0;
                l = zxm.l[i];
                st = zxm.st[i];
                if (!held && l && (l->kind == ZXMK_PRESS || l->kind == ZXMK_REPEAT)) {
                    zxm.st[i] = ZXS_TAPPED;
                    zxm.t1[i] = now | 1u;
                    st = ZXS_TAPPED;
                }
            } else
                continue;
        }
        if (st == ZXS_TAPPED && l && l->kind != ZXMK_TAP && l->kind != ZXMK_DUAL) {   /* (a combo's input tapped alone) */
            if (zxm_past(now, zxm.t1[i], ZXM_TAP_MS) || held)
                zxm.st[i] = held ? ZXS_DONE : ZXS_UP;
            else
                zxm_hold(&l->a[0], o, zxm.shift[i]);
            continue;
        }
        if (!l) {
            if (!held)
                zxm.st[i] = ZXS_UP;
            continue;
        }
        if (st == ZXS_COMBO) {
            uint32_t p = l->in == i ? l->in2 : l->in;
            if (!held || !(down >> p & 1u)) {   /* (one let go: the combo ends; the other does nothing more) */
                zxm.st[i] = held ? ZXS_DONE : ZXS_UP;
                zxm.st[p] = (down >> p & 1u) ? ZXS_DONE : ZXS_UP;
                zxm.layers[i] = zxm.layers[p] = 0;
                continue;
            }
            if (l->in == i)
                zxm_hold(&l->a[0], o, 0);
            continue;
        }
        switch (l->kind) {
        case ZXMK_PRESS:
            if (held) {
                if (st == ZXS_ON && l->a[1].t && zxm_past(now, zxm.t0[i], ZXM_HOLD_MS)) {
                    zxm.st[i] = st = ZXS_HELD;
                    zxm_start(i, &l->a[1], o);
                }
                if ((st == ZXS_ON || st == ZXS_HELD) && l->a[2].t && zxm_past(now, zxm.t0[i], ZXM_LONG_MS)) {
                    zxm.st[i] = st = ZXS_LONG;
                    zxm_start(i, &l->a[2], o);
                }
                zxm_hold(&l->a[0], o, zxm.shift[i]);
                if (st == ZXS_HELD || st == ZXS_LONG)
                    zxm_hold(&l->a[1], o, 0);
                if (st == ZXS_LONG)
                    zxm_hold(&l->a[2], o, 0);
                if (l->a[2].t && st != ZXS_LONG) {
                    o->long_in = (uint8_t)i;
                    o->long_act = &l->a[2];
                    o->long_ms = now - zxm.t0[i];
                }
            }
            break;
        case ZXMK_TAP:
            if (held) {
                if (st == ZXS_DOUBLE) {  /* (a second press in time: the DOUBLE's action) */
                    zxm.st[i] = st = ZXS_DOUBLE2;
                    zxm.t0[i] = now | 1u;
                    zxm_start(i, &l->a[3], o);
                }
                if (st == ZXS_WAIT && zxm_past(now, zxm.t0[i], ZXM_HOLD_MS) && l->a[1].t) {
                    zxm.st[i] = st = ZXS_HELD;
                    zxm_start(i, &l->a[1], o);
                }
                if ((st == ZXS_WAIT || st == ZXS_HELD) && l->a[2].t && zxm_past(now, zxm.t0[i], ZXM_LONG_MS)) {
                    zxm.st[i] = st = ZXS_LONG;
                    zxm_start(i, &l->a[2], o);
                }
                if (st == ZXS_WAIT && (zxm_snapfn(&l->a[0]) || zxm_snapfn(&l->a[1])))
                    o->freeze = 1;
                if (st == ZXS_HELD)
                    zxm_hold(&l->a[1], o, 0);
                if (st == ZXS_LONG)
                    zxm_hold(&l->a[2], o, 0);
                if (st == ZXS_DOUBLE2)
                    zxm_hold(&l->a[3], o, 0);
                if (l->a[2].t && (st == ZXS_WAIT || st == ZXS_HELD)) {
                    o->long_in = (uint8_t)i;
                    o->long_act = &l->a[2];
                    o->long_ms = now - zxm.t0[i];
                }
            } else if (st == ZXS_WAIT) { /* (let go before the hold: a tap; with a DOUBLE, it waits for a second) */
                if (l->a[3].t) {
                    zxm.st[i] = ZXS_DOUBLE;
                    zxm.t1[i] = now | 1u;
                } else {
                    zxm.st[i] = ZXS_TAPPED;
                    zxm.t1[i] = now | 1u;
                    zxm_start(i, &l->a[0], o);
                }
            } else if (st == ZXS_DOUBLE && zxm_past(now, zxm.t1[i], ZXM_DOUBLE_MS)) {
                zxm.st[i] = ZXS_TAPPED;
                zxm.t1[i] = now | 1u;
                zxm_start(i, &l->a[0], o);
            }
            if (zxm.st[i] == ZXS_TAPPED) {   /* (a tap's key: held a moment) */
                if (zxm_past(now, zxm.t1[i], ZXM_TAP_MS) || held) {
                    zxm.st[i] = held ? ZXS_DONE : ZXS_UP;
                    zxm.shift[i] = 0;
                } else
                    zxm_hold(&l->a[0], o, zxm.shift[i]);
            }
            break;
        case ZXMK_TOGGLE:
            if (zxm.latch[i])
                zxm_hold(&l->a[0], o, zxm.shift[i]);
            break;
        case ZXMK_REPEAT:
            if (held && l->a[0].t == ZXA_MACRO)
                o->mac_hold = (uint8_t)(l->a[0].a + 1u);
            else if (held && (l->a[0].t == ZXA_FN || l->a[0].t == ZXA_PAGE)) {   /* (a function: fired at the rate) */
                uint32_t k = (now - zxm.t0[i]) / (1000u / l->mode);
                if (k != zxm.t2[i]) {
                    zxm.t2[i] = k;
                    zxm_fire(&l->a[0], o);
                }
            } else if (held) {
                uint32_t per = 1000u / l->mode, ph = (now - zxm.t0[i]) % per;
                if (ph < per / 2u)
                    zxm_hold(&l->a[0], o, zxm.shift[i]);
            }
            break;
        case ZXMK_DUAL:
            if (held && st == ZXS_WAIT && zxm_past(now, zxm.t0[i], ZXM_HOLD_MS)) {
                zxm.st[i] = st = ZXS_DUAL_HELD;
                zxm_start(i, &l->a[1], o);
            }
            if (held && st == ZXS_DUAL_HELD)
                zxm_hold(&l->a[1], o, 0);
            else if (!held && st == ZXS_WAIT) {
                zxm.st[i] = ZXS_TAPPED;
                zxm.t1[i] = now | 1u;
                zxm_start(i, &l->a[0], o);
            }
            if (zxm.st[i] == ZXS_TAPPED) {
                if (zxm_past(now, zxm.t1[i], ZXM_TAP_MS) || held)
                    zxm.st[i] = held ? ZXS_DONE : ZXS_UP;
                else
                    zxm_hold(&l->a[0], o, 0);
            }
            break;
        default:
            break;
        }
        if (!held) {                     /* (let go: what it held ends, but a tap's moment and a toggle's latch) */
            if (zxm.st[i] != ZXS_TAPPED && zxm.st[i] != ZXS_DOUBLE)
                zxm.st[i] = ZXS_UP;
            if (!(l->kind == ZXMK_TOGGLE && zxm.latch[i]))
                zxm.layers[i] = 0;
            if (zxm.st[i] == ZXS_UP)
                zxm.shift[i] = 0;
        }
    }
    for (i = 0; i < ZXM_KNOBS; i++) {    /* the knobs: their clicks */
        uint32_t k = ZXM_IN_KNOB + i;
        int32_t n = in->knob[i];
        const zxm_line_t *l = zxm.l[k];
        if (n && !l) {
            l = zxm_lookup(k, 0);
            zxm.l[k] = l;
        }
        if (l && l->kind == ZXMK_MOUSE) {   /* (the mouse moved: a step a click) */
            int32_t d = n * (int32_t)(int16_t)l->ms;
            if (l->mode)
                o->mouse_dy = (int16_t)(o->mouse_dy + d);
            else
                o->mouse_dx = (int16_t)(o->mouse_dx + d);
            zxm.l[k] = 0;
            continue;
        }
        if (!l || l->kind != ZXMK_KNOB) {
            zxm.l[k] = 0;
            continue;
        }
        if (l->mode == ZXKN_STEP) {
            if (zxm_step(k, i, l, n, now, o))
                zxm.l[k] = 0;            /* (idle: the next click looks its line up again) */
            continue;
        }
        while (n) {
            const zxm_act_t *a = &l->a[n < 0 ? 0 : 1];
            if (a->t == ZXA_KEY || a->t == ZXA_JOY) {
                if (l->mode == ZXKN_LEVER) {
                    uint32_t side = n < 0 ? 1u : 2u;
                    zxm.latch[k] = (uint8_t)(zxm.latch[k] && zxm.latch[k] != side ? 0u : side);
                } else {
                    uint32_t *t = n < 0 ? &zxm.t1[k] : &zxm.t2[k];
                    uint32_t from = *t && (int32_t)(*t - now) > 0 && l->mode == ZXKN_PULSE ? *t : now;
                    *t = (from + l->ms) | 1u;
                    if (n < 0) zxm.t2[k] = 0; else zxm.t1[k] = 0;
                }
            } else
                zxm_fire(a, o);
            n += n < 0 ? 1 : -1;
        }
        if (l->mode == ZXKN_LEVER) {
            if (zxm.latch[k])
                zxm_hold(&l->a[zxm.latch[k] - 1u], o, 0);
        } else {
            if (zxm.t1[k] && (int32_t)(zxm.t1[k] - now) > 0)
                zxm_hold(&l->a[0], o, 0);
            else
                zxm.t1[k] = 0;
            if (zxm.t2[k] && (int32_t)(zxm.t2[k] - now) > 0)
                zxm_hold(&l->a[1], o, 0);
            else
                zxm.t2[k] = 0;
        }
        if (!zxm.latch[k] && !zxm.t1[k] && !zxm.t2[k])
            zxm.l[k] = 0;                /* (idle: the next click looks its line up again) */
    }
}

/* what input in does now (on the page now, the layers held), in two characters at most: a key's name ("CS", "EN",
 * "SP", "<" for the cursor's left, "DL", "BK"), a joystick's direction (< > ^ v, F), a function's first letters */
static void zxm_label(uint32_t in, char *out)
{
    static const char *const SHORT[ZK_COUNT] = {
        "CS", "Z", "X", "C", "V", "A", "S", "D", "F", "G", "Q", "W", "E", "R", "T", "1", "2", "3", "4", "5",
        "0", "9", "8", "7", "6", "P", "O", "I", "U", "Y", "EN", "L", "K", "J", "H", "SP", "SS", "M", "N", "B"};
    const zxm_line_t *l = zxm_lookup(in, 0);
    const zxm_act_t *a = l ? &l->a[l->kind == ZXMK_TAP && !l->a[0].t ? 1 : 0] : 0;
    const char *s = "";
    out[0] = 0;
    if (!a || !a->t)
        return;
    if (a->t == ZXA_KEY) {
        if (a->a == ZK_CAPS + 1u && a->b && !a->c) {
            uint32_t k = a->b - 1u;
            s = k == ZK_5 ? "<" : k == ZK_6 ? "v" : k == ZK_7 ? "^" : k == ZK_8 ? ">" : k == ZK_0 ? "DL" :
                k == ZK_SPACE ? "BK" : SHORT[k];
        } else
            s = SHORT[a->a - 1u];
    } else if (a->t == ZXA_JOY) {
        uint32_t b = a->b;
        s = b & 1u ? ">" : b & 2u ? "<" : b & 4u ? "v" : b & 8u ? "^" : "F";
    } else if (a->t == ZXA_FN)
        s = ZXFN_NAME[a->a];
    else if (a->t == ZXA_PAGE)
        s = a->a == ZXM_NONE - 1u ? "P+" : a->a == ZXM_NONE - 2u ? "P-" : "PG";
    else if (a->t == ZXA_LAYER)
        s = "LY";
    else if (a->t == ZXA_MACRO)
        s = "MC";
    else if (a->t == ZXA_MOUSE)
        s = a->a & 2u ? "ML" : "MR";
    out[0] = s[0];
    out[1] = s[0] ? s[1] : 0;
    out[2] = 0;
}
/* a line's words as a map has them (its input left out): "TAP SAVE HOLD SAVE-SLOTS", "KEY LEFT"; n the room */
static void zxm_act_text(const zxm_act_t *a, char *o, uint32_t *k, uint32_t n)
{
    const char *s = "";
    uint32_t j;
#define ZXM_PUT(str) do { const char *p_ = (str); while (*p_ && *k + 1u < n) o[(*k)++] = *p_++; } while (0)
    if (a->t == ZXA_KEY) {
        ZXM_PUT("KEY ");
        if (a->a == ZK_CAPS + 1u && a->b && !a->c)
            for (j = 0; j < sizeof ZXM_KEYW / sizeof ZXM_KEYW[0]; j++)
                if (ZXM_KEYW[j].k1 == ZK_CAPS && ZXM_KEYW[j].k2 == a->b - 1u) {
                    ZXM_PUT(ZXM_KEYW[j].name);
                    return;
                }
        ZXM_PUT(ZK_NAME[a->a - 1u]);
        if (a->b) { ZXM_PUT("+"); ZXM_PUT(ZK_NAME[a->b - 1u]); }
        if (a->c) { ZXM_PUT("+"); ZXM_PUT(ZK_NAME[a->c - 1u]); }
        return;
    }
    if (a->t == ZXA_JOY) {
        ZXM_PUT(a->a < ZXJ_N ? ZXJ_NAME[a->a] : "JOY");
        s = a->b & 1u ? " RIGHT" : a->b & 2u ? " LEFT" : a->b & 4u ? " DOWN" : a->b & 8u ? " UP" : " FIRE";
    } else if (a->t == ZXA_FN)
        s = ZXFN_NAME[a->a];
    else if (a->t == ZXA_PAGE) {
        if (a->a >= ZXM_MAPS)
            s = a->a == ZXM_NONE - 1u ? "PAGE+" : "PAGE-";
        else {
            ZXM_PUT("PAGE ");
            s = zxm.map[a->a].name;
        }
    } else if (a->t == ZXA_LAYER) {
        ZXM_PUT("LAYER ");
        s = zxm.map[a->a].name;
    } else if (a->t == ZXA_MOUSE) {
        s = a->a & 4u ? "MOUSE MIDDLE" : a->a & 2u ? "MOUSE LEFT" : "MOUSE RIGHT";
    } else if (a->t == ZXA_MACRO) {      /* (a name with a space in quotes) */
        ZXM_PUT("MACRO ");
        for (j = 0; zxm.macro[a->a].name[j] && zxm.macro[a->a].name[j] != ' '; j++)
            ;
        if (zxm.macro[a->a].name[j]) {
            ZXM_PUT("\"");
            ZXM_PUT(zxm.macro[a->a].name);
            s = "\"";
        } else
            s = zxm.macro[a->a].name;
    } else
        s = "NONE";
    ZXM_PUT(s);
#undef ZXM_PUT
}
static void zxm_line_text(const zxm_line_t *l, char *o, uint32_t n)
{
    static const char *const KIND[] = {"NONE", "", "TAP ", "TOGGLE ", "REPEAT ", "KNOB ", "COMBO ", "DUAL ", "ONESHOT "};
    static const char *const CL[4] = {"", " HOLD ", " LONG ", " DOUBLE "};
    uint32_t k = 0, s;
    const char *p;
    o[0] = 0;
    if (!l || n < 2u)
        return;
    if (l->kind == ZXMK_MOUSE) {         /* MOUSE X 2, MOUSE Y -3 */
        int32_t v = (int16_t)l->ms;
        uint32_t a = (uint32_t)(v < 0 ? -v : v);
        for (p = l->mode ? "MOUSE Y " : "MOUSE X "; *p && k + 1u < n; )
            o[k++] = *p++;
        if (v < 0 && k + 1u < n)
            o[k++] = '-';
        if (a >= 10u && k + 1u < n)
            o[k++] = (char)('0' + a / 10u);
        if (k + 1u < n)
            o[k++] = (char)('0' + a % 10u);
        o[k] = 0;
        return;
    }
    for (p = KIND[l->kind < 9u ? l->kind : 0u]; *p && k + 1u < n; )
        o[k++] = *p++;
    if (l->kind == ZXMK_REPEAT) {
        char d[4];
        uint32_t v = l->mode, m = 0;
        if (v >= 10u) d[m++] = (char)('0' + v / 10u);
        d[m++] = (char)('0' + v % 10u);
        d[m++] = ' ';
        d[m] = 0;
        for (p = d; *p && k + 1u < n; ) o[k++] = *p++;
    }
    if (l->kind == ZXMK_NONE) {
        o[k] = 0;
        return;
    }
    for (s = 0; s < 4u; s++) {
        if (s && !l->a[s].t)
            continue;
        if (s && (l->kind == ZXMK_KNOB || l->kind == ZXMK_DUAL)) {
            if (k + 1u < n) o[k++] = ' ';
        } else if (s || (l->kind == ZXMK_TAP && !l->a[0].t)) {
            if (!s) {                    /* (a TAP without its tap: HOLD / LONG first; "TAP " taken back) */
                k = 0;
                continue;
            }
            for (p = k ? CL[s] : CL[s] + 1; *p && k + 1u < n; ) o[k++] = *p++;
        }
        zxm_act_text(&l->a[s], o, &k, n);
        if (l->kind != ZXMK_PRESS && l->kind != ZXMK_TAP && l->kind != ZXMK_KNOB && l->kind != ZXMK_DUAL)
            break;
        if ((l->kind == ZXMK_KNOB || l->kind == ZXMK_DUAL) && s == 1u)
            break;
    }
    if (l->kind == ZXMK_KNOB && (l->mode != ZXKN_PULSE || l->ms != 100u)) {   /* (its mode, its time: not the default) */
        char d[16];
        uint32_t m = 0, v = l->ms, div;
        for (p = l->mode == ZXKN_LEVER ? " LEVER" : l->mode == ZXKN_MOTION ? " MOTION " :
                 l->mode == ZXKN_STEP ? (v ? " STEP REPEAT " : " STEP") : " PULSE "; *p; )
            d[m++] = *p++;
        if (l->mode != ZXKN_LEVER && (l->mode != ZXKN_STEP || v))
            for (div = 1000u; div; div /= 10u)
                if (v >= div || div == 1u)
                    d[m++] = (char)('0' + v / div % 10u);
        d[m] = 0;
        for (p = d; *p && k + 1u < n; )
            o[k++] = *p++;
    }
    o[k] = 0;
}
static uint32_t zxm_line_map(const zxm_line_t *l)   /* the map a line is in, or ZXM_NONE */
{
    uint32_t i, x = l ? (uint32_t)(l - zxm.line) : 0u;
    for (i = 0; l && i < zxm.nmap; i++)
        if (zxm.map[i].defined && x >= zxm.map[i].first && x < (uint32_t)zxm.map[i].first + zxm.map[i].n)
            return i;
    return ZXM_NONE;
}
/* an action's words (the toast of a LONG: "HOLD HOME: RESET") */

/* ---------------------------------------------------------- macros recorded --- */
/* RECORD (specs/maps.md, macros recorded on the FM-1): the keys the machine gets, as runs (the keys, the frame each run
 * began), made into a macro's steps as text, KEY and WAIT; MY MACROS.ZXMAP edited as text: its map's part (up to its
 * first MACRO line: MAP, PARENT, a line a key given), then its MACRO blocks. Pure: tests/zx map_host runs it. */
#define ZXM_REC_RUNS 240u
#define ZXM_REC_STEPS 120u
#define ZXM_MINE "MY MACROS"
static struct {
    uint64_t keys[ZXM_REC_RUNS];
    uint32_t f0[ZXM_REC_RUNS];
    uint32_t n, steps, most, keyed, kend;   /* runs; the steps they make (the text's) and the most allowed; a key yet; where
                                         * the last key run ended */
} zxm_rec;
static uint64_t zxm_keys64(const zx_keys_t *k)
{
    uint64_t v = 0;
    uint32_t i;
    for (i = 0; i < ZK_COUNT; i++)
        if (k->down[i / 5u] >> (i % 5u) & 1u)
            v |= 1ull << i;
    return v;
}
static void zxm_rec_begin(uint32_t f, uint32_t most)   /* most: the steps allowed (ZXM_REC_STEPS at most) */
{
    zxm_rec.n = 1;
    zxm_rec.keys[0] = 0;
    zxm_rec.f0[0] = f;
    zxm_rec.steps = zxm_rec.keyed = 0;
    zxm_rec.most = most < ZXM_REC_STEPS ? most : ZXM_REC_STEPS;
    zxm_rec.kend = f;
}
static int zxm_rec_take(uint64_t keys, uint32_t f)   /* each pass while it records: 1 when full (its steps as the text
                                         * will make them, or its runs): that change not taken */
{
    if (keys == zxm_rec.keys[zxm_rec.n - 1u])
        return 0;
    if (zxm_rec.keys[zxm_rec.n - 1u])
        zxm_rec.kend = f;                /* (a key run ends here) */
    if (keys) {                          /* (a KEY step, the pause before it its WAITs) */
        uint32_t need = 1u, p = f - zxm_rec.kend;
        if (zxm_rec.keyed && p > 2u)
            need += (p - 2u + 2999u) / 3000u;
        if (zxm_rec.steps + need > zxm_rec.most)
            return 1;
        zxm_rec.steps += need;
        zxm_rec.keyed = 1;
    }
    if (zxm_rec.n >= ZXM_REC_RUNS)
        return 1;
    zxm_rec.keys[zxm_rec.n] = keys;
    zxm_rec.f0[zxm_rec.n] = f;
    zxm_rec.n++;
    return 0;
}
static uint32_t zxm_put(char *o, uint32_t at, uint32_t max, const char *s)
{
    while (*s && at + 1u < max)
        o[at++] = *s++;
    return at;
}
static uint32_t zxm_putn(char *o, uint32_t at, uint32_t max, uint32_t v)
{
    char d[12];
    uint32_t k = 0;
    do {
        d[k++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (k && at + 1u < max)
        o[at++] = d[--k];
    return at;
}
/* the macro's text ("MACRO name", a step a line) into o (max bytes with its end), the frames up to f_end; its length, 0
 * when no key was held; *steps its steps (most: ZXM_REC_STEPS) */
static uint32_t zxm_rec_text(uint32_t f_end, const char *name, uint32_t most, char *o, uint32_t max, uint32_t *steps)
{
    uint32_t i, at, st = 0, keyed = 0, pause = 0;
    if (most > ZXM_REC_STEPS)
        most = ZXM_REC_STEPS;
    at = zxm_put(o, 0, max, "MACRO ");
    at = zxm_put(o, at, max, name);
    at = zxm_put(o, at, max, "\n");
    for (i = 0; i < zxm_rec.n; i++) {
        uint32_t end = i + 1u < zxm_rec.n ? zxm_rec.f0[i + 1u] : f_end, d = end > zxm_rec.f0[i] ? end - zxm_rec.f0[i] : 0u;
        uint64_t k = zxm_rec.keys[i];
        uint32_t j, nk = 0;
        if (!k) {
            if (keyed)
                pause += d;              /* (before the first key: left out) */
            continue;
        }
        if (keyed && pause > 2u) {       /* (a pause: the KEY's own 2 frames let go in it) */
            uint32_t w = pause - 2u;
            while (w && st < most) {
                uint32_t c = w > 3000u ? 3000u : w;
                at = zxm_put(o, at, max, "WAIT ");
                at = zxm_putn(o, at, max, c);
                at = zxm_put(o, at, max, "\n");
                w -= c;
                st++;
            }
        }
        pause = 0;
        if (st >= most)
            break;
        at = zxm_put(o, at, max, "KEY ");
        for (j = 0; j < 2u && nk < 3u; j++)   /* (the shifts first) */
            if (k >> (j ? ZK_SYM : ZK_CAPS) & 1u) {
                if (nk++)
                    at = zxm_put(o, at, max, "+");
                at = zxm_put(o, at, max, ZK_NAME[j ? ZK_SYM : ZK_CAPS]);
            }
        for (j = 0; j < ZK_COUNT && nk < 3u; j++)
            if (j != ZK_CAPS && j != ZK_SYM && (k >> j & 1u)) {
                if (nk++)
                    at = zxm_put(o, at, max, "+");
                at = zxm_put(o, at, max, ZK_NAME[j]);
            }
        at = zxm_put(o, at, max, " ");
        at = zxm_putn(o, at, max, d ? (d > 3000u ? 3000u : d) : 1u);
        at = zxm_put(o, at, max, "\n");
        st++;
        keyed = 1;
    }
    o[at < max ? at : max - 1u] = 0;
    *steps = st;
    return keyed ? at : 0u;
}
/* MY MACROS.ZXMAP's text t (n bytes, room for max): a line's end (past its newline); a line begins with word w */
static uint32_t zxm_fl_end(const char *t, uint32_t n, uint32_t at)
{
    while (at < n && t[at] != '\n')
        at++;
    return at < n ? at + 1u : n;
}
static int zxm_fl_word(const char *t, uint32_t n, uint32_t at, const char *w)
{
    uint32_t i;
    while (at < n && (t[at] == ' ' || t[at] == '\t'))
        at++;
    for (i = 0; w[i]; i++)
        if (at + i >= n || zxm_up((unsigned char)t[at + i]) != zxm_up((unsigned char)w[i]))
            return 0;
    return at + i >= n || t[at + i] == ' ' || t[at + i] == '\t' || t[at + i] == '\r' || t[at + i] == '\n';
}
static int zxm_fl_has(const char *t, uint32_t a, uint32_t b, const char *s)   /* the text a..b holds s (any case) */
{
    uint32_t i, j;
    for (i = a; i < b; i++) {
        for (j = 0; s[j] && i + j < b && zxm_up((unsigned char)t[i + j]) == zxm_up((unsigned char)s[j]); j++)
            ;
        if (!s[j])
            return 1;
    }
    return 0;
}
static int zxm_fl_named(const char *t, uint32_t n, uint32_t at, const char *name)   /* the line is "MACRO name" */
{
    uint32_t e = zxm_fl_end(t, n, at), i;
    while (at < e && (t[at] == ' ' || t[at] == '\t'))
        at++;
    at += 5u;                            /* (MACRO) */
    while (at < e && (t[at] == ' ' || t[at] == '\t' || t[at] == '"'))
        at++;
    while (e > at && (t[e - 1u] == '\n' || t[e - 1u] == '\r' || t[e - 1u] == ' ' || t[e - 1u] == '"'))
        e--;
    for (i = 0; name[i]; i++)
        if (at + i >= e || zxm_up((unsigned char)t[at + i]) != zxm_up((unsigned char)name[i]))
            return 0;
    return at + i == e;
}
static uint32_t zxm_fl_macros(const char *t, uint32_t n)   /* where the MACRO blocks begin (n: none) */
{
    uint32_t at;
    for (at = 0; at < n; at = zxm_fl_end(t, n, at))
        if (zxm_fl_word(t, n, at, "MACRO"))
            return at;
    return n;
}
static uint32_t zxm_fl_cut(char *t, uint32_t n, uint32_t a, uint32_t b)
{
    memmove(t + a, t + b, n - b);
    return n - (b - a);
}
static uint32_t zxm_fl_insert(char *t, uint32_t n, uint32_t max, uint32_t at, const char *s)   /* n unchanged: no room */
{
    uint32_t k = (uint32_t)strlen(s);
    if (n + k > max)
        return n;
    memmove(t + at + k, t + at, n - at);
    memcpy(t + at, s, k);
    return n + k;
}
static uint32_t zxm_fl_new(char *t, uint32_t max, const char *parent)   /* the file begun: its map's head */
{
    uint32_t at = zxm_put(t, 0, max, "# macros recorded on the FM-1 (GLO > KEYS > MACROS) and their keys\nMAP " ZXM_MINE "\nPARENT ");
    at = zxm_put(t, at, max, parent);
    return zxm_put(t, at, max, "\n");
}
static uint32_t zxm_fl_add(char *t, uint32_t n, uint32_t max, const char *macro)   /* a macro's text added at the end */
{
    if (n && t[n - 1u] != '\n')
        n = zxm_fl_insert(t, n, max, n, "\n");
    return zxm_fl_insert(t, n, max, n, macro);
}
static uint32_t zxm_fl_unkey(char *t, uint32_t n, const char *in, const char *name)   /* the map's lines for that input
                                          * (in: 0 none) or that macro (name: 0 none) out */
{
    uint32_t at = 0, end = zxm_fl_macros(t, n);
    char q[ZXM_NAME + 10];
    if (name) {
        uint32_t k = zxm_put(q, 0, sizeof q, "MACRO \"");
        k = zxm_put(q, k, sizeof q, name);
        k = zxm_put(q, k, sizeof q, "\"");
        q[k] = 0;
    }
    while (at < end) {
        uint32_t e = zxm_fl_end(t, n, at);
        if (!zxm_fl_word(t, n, at, "MAP") && !zxm_fl_word(t, n, at, "PARENT") && !zxm_fl_word(t, n, at, "#") &&
            ((in && zxm_fl_word(t, n, at, in)) || (name && zxm_fl_has(t, at, e, q)))) {
            n = zxm_fl_cut(t, n, at, e);
            end -= e - at;
        } else
            at = e;
    }
    return n;
}
static uint32_t zxm_fl_key(char *t, uint32_t n, uint32_t max, const char *in, const char *name)   /* a key given: its
                                          * line at the map's part's end, the input's and the macro's lines before out */
{
    char l[ZXM_NAME + 24];
    uint32_t k;
    n = zxm_fl_unkey(t, n, in, name);
    k = zxm_put(l, 0, sizeof l, in);
    k = zxm_put(l, k, sizeof l, " MACRO \"");
    k = zxm_put(l, k, sizeof l, name);
    k = zxm_put(l, k, sizeof l, "\"\n");
    l[k] = 0;
    return zxm_fl_insert(t, n, max, zxm_fl_macros(t, n), l);
}
static uint32_t zxm_fl_drop(char *t, uint32_t n, const char *name)   /* a macro out: its block, its key's line */
{
    uint32_t at;
    n = zxm_fl_unkey(t, n, 0, name);
    for (at = zxm_fl_macros(t, n); at < n; at = zxm_fl_end(t, n, at))
        if (zxm_fl_word(t, n, at, "MACRO") && zxm_fl_named(t, n, at, name)) {
            uint32_t e = zxm_fl_end(t, n, at);
            while (e < n && !zxm_fl_word(t, n, e, "MACRO") && !zxm_fl_word(t, n, e, "MAP"))
                e = zxm_fl_end(t, n, e);
            return zxm_fl_cut(t, n, at, e);
        }
    return n;
}
static int zxm_fl_key_of(const char *t, uint32_t n, const char *name, char *in, uint32_t max)   /* the input a macro is
                                          * on (its line's first word): 1, or 0 none */
{
    uint32_t at = 0, end = zxm_fl_macros(t, n), k;
    char q[ZXM_NAME + 10];
    k = zxm_put(q, 0, sizeof q, "MACRO \"");
    k = zxm_put(q, k, sizeof q, name);
    k = zxm_put(q, k, sizeof q, "\"");
    q[k] = 0;
    for (; at < end; at = zxm_fl_end(t, n, at)) {
        uint32_t e = zxm_fl_end(t, n, at), i = at;
        if (zxm_fl_word(t, n, at, "MAP") || zxm_fl_word(t, n, at, "PARENT") || !zxm_fl_has(t, at, e, q))
            continue;
        while (i < e && (t[i] == ' ' || t[i] == '\t'))
            i++;
        for (k = 0; i < e && t[i] != ' ' && t[i] != '\t' && k + 1u < max; i++)
            in[k++] = t[i];
        in[k] = 0;
        return k > 0;
    }
    return 0;
}
static const char *zxm_act_name(const zxm_act_t *a)
{
    return a->t == ZXA_FN ? ZXFN_NAME[a->a] : a->t == ZXA_KEY ? ZK_NAME[a->a - 1u] : a->t == ZXA_PAGE ? "PAGE" :
           a->t == ZXA_LAYER ? zxm.map[a->a].name : a->t == ZXA_MACRO ? zxm.macro[a->a].name :
           a->t == ZXA_MOUSE ? "MOUSE" : "";
}
