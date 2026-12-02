/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxtape.h: a tape, a .tap (each block a 16-bit length, then the flag byte, the data and the checksum) or a .tzx (its
 * blocks by their IDs), kept where it is (the caller's buffer), read two ways:
 *   INSTANT  the live instance (zx48.h, ZX_LIVE) calls zx_tape_trap when 48 BASIC's LD-BYTES (0x0556) is about to run
 *            (zx.tape_on), and the trap does what the routine would have done with the tape's next block that holds
 *            data (a .tap's block; a .tzx's standard, turbo or pure data block), at once:
 *              A the flag byte wanted (0x00 a header, 0xFF data), DE the length, IX where, carry set LOAD (reset
 *              VERIFY); carry set when the block was the one wanted and whole (IX past it, DE 0), reset when not (the
 *              caller looks at the next block, as LOAD does); then on through the routine's own end (SA/LD-RET,
 *              0x053F: the border as it was, interrupts on, BREAK seen) to its caller;
 *   REAL     the blocks as the cassette's signal on EAR in, pulse by pulse at its T-state (the standard timings, a turbo
 *            block's own, pure tones, pulse sequences, pure data, direct recordings, pauses, loops), what a custom
 *            loader reads: zx_tape_ear brings the signal up to the T-state of each read of the ULA's port. AUTO PLAY:
 *            the signal starts when a loader polls the port: ZXT_DETECT times in a row a read from the same instruction
 *            as the read before, within 1,000 T-states of it, with B one more or one less (a loader's edge loop counts
 *            in B; a loop waiting for a key does not); it stops where it is after ZXT_MISS reads in a row that are not
 *            so (a program reading its keys), or ZXT_IDLE frames without a loader's read; a tape's "stop" block stops
 *            it too, and so does its end when the signal was started by hand. Unread for more than a frame, a pilot, a tone or a pause waits (the next change comes at
 *            the next frame's start), as a cassette paused; a block's data plays on (zx_tape_frame). The timings are the 48K's T-states (3.5 MHz), scaled to the model's
 *            clock.
 * zx.tape_real 1 leaves the ROM's loader to the signal too (every block REAL; 0, the default: INSTANT for it). The tape
 * is a loop: asked for a block after its last, it starts again from its first (a program that loads an early file after a late one finds it, as a
 * cassette wound back by hand); a program asking for a block the tape does not hold looks for it round and round, as
 * the ROM does on a real tape, until BREAK.
 *   zx_tape_insert(d, n)   the tape, from its start: 0, or -1 neither a .tap nor a .tzx (or no block with data)
 *   zx_tape_rewind()       back to the first block, the signal stopped
 *   zx_tape_play(on)       the signal started (or stopped) by hand, where the tape stands: it runs then till stopped so
 *                          (or a stop block, or the tape's end), whoever reads it
 *   zx_tape_frame()        at each frame's end (the live runner): AUTO PLAY, the signal's T-state moved with the frame's
 * Needs zx48.h with ZX_LIVE. */
#ifndef ZXT_DETECT
#define ZXT_DETECT 8u                   /* a loader's reads in a row that start the signal */
#endif
#ifndef ZXT_MISS
#define ZXT_MISS 32u                    /* reads in a row not a loader's that stop it (the ROM's loader misses one an edge
                                         * pair at most: its B taken back between bits) */
#endif
#ifndef ZXT_IDLE
#define ZXT_IDLE 250u                   /* frames (5 s) without a loader's reads that stop it (the ROM's loader waits ~1 s
                                         * unread once it hears the leader: the tape must not stop there) */
#endif

enum { ZTP_NEXT, ZTP_PILOT, ZTP_SYNC1, ZTP_SYNC2, ZTP_DATA, ZTP_PAUSE, ZTP_PAUSE2, ZTP_TONE, ZTP_PULSES, ZTP_DIRECT,
       ZTP_GPILOT, ZTP_GDATA };

/* a .tzx's block 19 (generalized data) read: its pilot's and its data's symbol tables (a symbol: its first pulse's
 * level rule (bits 0-1: 0 an edge, 1 no edge, 2 low, 3 high), then its pulses' lengths, a 0 ending it early), the
 * pilot's stream (a symbol and its repeats, 3 bytes each), the data's (NB bits a symbol, NB the bits ASD needs,
 * the highest first) */
typedef struct {
    const uint8_t *pdef, *pstrm, *ddef, *dstrm;
    uint32_t pause, totp, npp, asp, totd, npd, asd, nb;
} zxt_g19_t;

typedef struct {
    const uint8_t *data;
    uint32_t len;
    uint8_t tzx;                        /* a .tzx (else a .tap) */
    uint32_t pos;                       /* the next block's place (a .tzx: its ID's) */
    uint32_t block, blocks;             /* the blocks with data begun (the state line's); how many the tape has */
    uint32_t loaded;                    /* blocks handed over by INSTANT since inserted */
    /* REAL: the block being played and where in it */
    uint8_t phase, level, half, used;
    int32_t edge_t;                     /* the T-state (the frame's) the signal changes next */
    const uint8_t *bp;                  /* its data */
    uint32_t bn, bi, bit;               /* its length; the byte and the bit (0 the highest) played */
    uint32_t count;                     /* pilot pulses, a tone's or a sequence's pulses left */
    const uint8_t *seq;                 /* a pulse sequence's lengths */
    zxt_g19_t g;                        /* a block 19 played: its tables; the symbol played, its pulse, its repeats left,
                                         * the stream's place */
    const uint8_t *g_sym;
    uint32_t g_np, g_pi, g_rep, g_k;
    uint32_t p_pilot, p_sync1, p_sync2, p_zero, p_one, pause_ms, t_sample;
    uint32_t loop_pos, loop_n;          /* a .tzx's loop: its first block, the times left */
    uint32_t cur;                       /* the place of the block with data the signal plays (INSTANT takes it again) */
    uint32_t det_pc, det_b, det_n, det_miss;   /* the loader detection: the last read's PC and B, the loader's reads in
                                                * a row, the others in a row */
    int32_t det_t;                      /* (its T-state, the frame's) */
    uint8_t det_seen;                   /* a loader's read this frame */
    uint8_t manual;                     /* started by hand: no idle stop */
    uint32_t idle;                      /* frames without, while playing */
} zx_tape_t;
static zx_tape_t zx_tape;

static uint32_t zxt_le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t zxt_le24(const uint8_t *p) { return zxt_le16(p) | (uint32_t)p[2] << 16; }
static uint32_t zxt_le32(const uint8_t *p) { return zxt_le24(p) | (uint32_t)p[3] << 24; }

/* a .tzx's block at i: its length (its ID's byte too); 0 when it is not one this knows, or runs past the end */
static uint32_t zx_tzx_size(const uint8_t *d, uint32_t n, uint32_t i)
{
    uint32_t s, left = n - i;
    const uint8_t *b = d + i;
    if (i >= n)
        return 0;
#define ZXT_NEED(k) do { if (left < (k)) return 0; } while (0)
    switch (b[0]) {
    case 0x10: ZXT_NEED(5u); s = 5u + zxt_le16(b + 3); break;
    case 0x11: ZXT_NEED(19u); s = 19u + zxt_le24(b + 16); break;
    case 0x12: s = 5u; break;
    case 0x13: ZXT_NEED(2u); s = 2u + 2u * b[1]; break;
    case 0x14: ZXT_NEED(11u); s = 11u + zxt_le24(b + 8); break;
    case 0x15: ZXT_NEED(9u); s = 9u + zxt_le24(b + 6); break;
    case 0x16: case 0x17: case 0x18: case 0x19: ZXT_NEED(5u); s = 5u + zxt_le32(b + 1); break;
    case 0x34: s = 9u; break;
    case 0x40: ZXT_NEED(5u); s = 5u + zxt_le24(b + 2); break;
    case 0x20: case 0x23: case 0x24: s = 3u; break;
    case 0x21: case 0x30: ZXT_NEED(2u); s = 2u + b[1]; break;
    case 0x22: case 0x25: case 0x27: s = 1u; break;
    case 0x26: ZXT_NEED(3u); s = 3u + 2u * zxt_le16(b + 1); break;
    case 0x28: case 0x32: ZXT_NEED(3u); s = 3u + zxt_le16(b + 1); break;
    case 0x2A: s = 5u; break;
    case 0x2B: s = 6u; break;
    case 0x31: ZXT_NEED(3u); s = 3u + b[2]; break;
    case 0x33: ZXT_NEED(2u); s = 2u + 3u * b[1]; break;
    case 0x35: ZXT_NEED(21u); s = 21u + zxt_le32(b + 17); break;
    case 0x5A: s = 10u; break;
    default: return 0;
    }
#undef ZXT_NEED
    return s <= left ? s : 0;
}

/* block 19 at b (size bytes with its ID): 1 and *g, or 0 when its tables run past it */
static int zxt_g19(const uint8_t *b, uint32_t size, zxt_g19_t *g)
{
    uint64_t at = 19u;
    if (size < 19u)
        return 0;
    g->pause = zxt_le16(b + 5);
    g->totp = zxt_le32(b + 7); g->npp = b[11]; g->asp = b[12] ? b[12] : 256u;
    g->totd = zxt_le32(b + 13); g->npd = b[17]; g->asd = b[18] ? b[18] : 256u;
    for (g->nb = 0; (1u << g->nb) < g->asd; g->nb++)
        ;
    g->pdef = b + at;
    if (g->totp)
        at += (uint64_t)g->asp * (1u + 2u * g->npp);
    g->pstrm = b + (at <= size ? at : size);
    at += 3u * (uint64_t)g->totp;
    g->ddef = b + (at <= size ? at : size);
    if (g->totd)
        at += (uint64_t)g->asd * (1u + 2u * g->npd);
    g->dstrm = b + (at <= size ? at : size);
    at += ((uint64_t)g->totd * g->nb + 7u) / 8u;
    return at <= size;
}
/* a block 19's data as the ROM's loader would read it, when it is bytes as they stand: two data symbols, the second's
 * pulses longer than the first's (a 1), whole bytes: its stream itself (INSTANT takes it as a block 10's); else 0 */
static const uint8_t *zxt_g19_bytes(const uint8_t *b, uint32_t size, uint32_t *n)
{
    zxt_g19_t g;
    uint32_t i, l0 = 0, l1 = 0;
    if (!zxt_g19(b, size, &g) || g.asd != 2u || !g.totd || g.totd % 8u)
        return 0;
    for (i = 0; i < g.npd; i++) {
        l0 += zxt_le16(g.ddef + 1u + 2u * i);
        l1 += zxt_le16(g.ddef + 1u + 2u * g.npd + 1u + 2u * i);
    }
    if (l1 <= l0)
        return 0;
    *n = g.totd / 8u;
    return g.dstrm;
}

/* a tape (d, len; tzx: a .tzx) block at i: its data when it holds some the ROM's loader can take (a .tap's block; a
 * .tzx's 10, 11 or 14, or 19 when its data are bytes as they stand), else 0; its length into *size (0: none, the
 * tape's end or a broken block) */
static const uint8_t *zxt_data_at(const uint8_t *d, uint32_t len, uint32_t tzx, uint32_t i, uint32_t *n, uint32_t *size)
{
    const uint8_t *b = d + i;
    *size = 0;
    if (!tzx) {
        uint32_t l;
        if (i + 2u > len)
            return 0;
        l = zxt_le16(b);
        if (i + 2u + l > len)
            return 0;
        *size = 2u + l;
        *n = l;
        return b + 2;
    }
    *size = zx_tzx_size(d, len, i);
    if (!*size)
        return 0;
    switch (b[0]) {
    case 0x10: *n = zxt_le16(b + 3); return b + 5;
    case 0x11: *n = zxt_le24(b + 16); return b + 19;
    case 0x14: *n = zxt_le24(b + 8); return b + 11;
    case 0x19: return zxt_g19_bytes(b, *size, n);
    default: return 0;
    }
}
static const uint8_t *zx_tape_data_at(uint32_t i, uint32_t *n, uint32_t *size)   /* (the tape inserted) */
{
    return zxt_data_at(zx_tape.data, zx_tape.len, zx_tape.tzx, i, n, size);
}
static uint32_t zxt_is_tzx(const uint8_t *d, uint32_t n)
{
    static const uint8_t SIG[8] = {'Z', 'X', 'T', 'a', 'p', 'e', '!', 0x1A};
    return n >= 10u && !memcmp(d, SIG, 8);
}

/* A tape's blocks with data, as the signal counts them (a .tap's; a .tzx's 10, 11, 14 and 15), for a list (the TAPE
 * overlay), any tape (the one inserted or not):
 *   zx_tape_list(d, n, at, max)     how many; the places of the first max into at
 *   zx_tape_label(d, n, i, out)     the block at i in a line of 31 at most: a header's "Program: name" (Numbers, Chars,
 *                                   Bytes), "data 6912", "turbo 1234", "pure data 1234", "recording 1234"
 *   zx_tape_seek(k)                 the tape inserted put at its block k (from 0): the next the ROM's loader or the
 *                                   signal takes, the signal stopped */
/* a .tap or a .tzx whole: every block within it, one with data at least (zx_tape_insert's check; nothing changed) */
static inline int zx_tape_valid(const uint8_t *d, uint32_t n)
{
    uint32_t tzx = zxt_is_tzx(d, n), i, k = 0, size, dn;
    for (i = tzx ? 10u : 0u; i < n; i += size) {
        if (zxt_data_at(d, n, tzx, i, &dn, &size) || (tzx && size && d[i] == 0x15))
            k++;
        if (!size)
            break;
    }
    return i == n && k > 0u;
}
static uint32_t zx_tape_list(const uint8_t *d, uint32_t n, uint32_t *at, uint32_t max)
{
    uint32_t tzx = zxt_is_tzx(d, n), i, k = 0, size, dn;
    for (i = tzx ? 10u : 0u; i < n; i += size) {
        if (zxt_data_at(d, n, tzx, i, &dn, &size) || (tzx && size && d[i] == 0x15)) {
            if (k < max)
                at[k] = i;
            k++;
        }
        if (!size)
            break;
    }
    return k;
}
static void zx_tape_label(const uint8_t *d, uint32_t n, uint32_t i, char *out)
{
    static const char *const TYPE[4] = {"Program: ", "Numbers: ", "Chars: ", "Bytes: "};
    uint32_t tzx = zxt_is_tzx(d, n), dn = 0, size, k = 0, v, p, j;
    const uint8_t *b = zxt_data_at(d, n, tzx, i, &dn, &size);
    const char *s = "data ";
    char num[12];
    if (b && dn == 19u && b[0] == 0u && b[1] < 4u) {   /* a header: its kind and name (trailing spaces off) */
        for (s = TYPE[b[1]]; *s; )
            out[k++] = *s++;
        for (j = 10; j > 0 && b[1u + j] == ' '; j--)
            ;
        for (v = 0; v < j; v++)
            out[k++] = b[2u + v] >= 32u && b[2u + v] < 127u ? (char)b[2u + v] : '?';
        out[k] = 0;
        return;
    }
    if (tzx && size)
        s = d[i] == 0x11 ? "turbo " : d[i] == 0x14 ? "pure data " : d[i] == 0x15 ? "recording " : "data ";
    if (tzx && size && d[i] == 0x15)
        dn = zxt_le24(d + i + 6u);
    else if (dn >= 2u && (!tzx || d[i] != 0x14))
        dn -= 2u;                       /* (its flag and checksum off: the bytes it loads) */
    while (*s)
        out[k++] = *s++;
    p = 0;
    do {
        num[p++] = (char)('0' + dn % 10u);
        dn /= 10u;
    } while (dn && p < sizeof num);
    while (p)
        out[k++] = num[--p];
    out[k] = 0;
}

/* BASIC's lines at p (len bytes: a number high byte first, a length, the text) use 128 BASIC's own words, PLAY (0xA4) or
 * SPECTRUM (0xA3), outside strings, REMs and numbers' five bytes */
static int zxt_lines128(const uint8_t *p, uint32_t len)
{
    uint32_t q, k, end, quote;
    for (q = 0; q + 4u <= len && p[q] < 0x40u; q = end) {
        end = q + 4u + ((uint32_t)p[q + 2u] | (uint32_t)p[q + 3u] << 8);
        if (end > len)
            end = len;
        for (k = q + 4u, quote = 0; k < end; k++) {
            if (p[k] == 0x22u)
                quote ^= 1u;
            else if (quote)
                continue;
            else if (p[k] == 0x0Eu)
                k += 5u;                    /* (a number's five bytes) */
            else if (p[k] == 0xEAu)
                break;                      /* (REM: the rest of the line is its text) */
            else if (p[k] == 0xA3u || p[k] == 0xA4u)
                return 1;
        }
    }
    return 0;
}
/* a tape's BASIC uses 128 BASIC's words: a program's (its header, then its data: the lines, its variables left out), or
 * one inside a Bytes block loaded over the system variables (a memory image: its lines from PROG to VARS, 23635 and
 * 23627): 1, else 0. 48 BASIC stops at them with C Nonsense in BASIC, as the original 48K does: the app says THIS TAPE
 * NEEDS A 128K instead (any tape: the one inserted or not) */
static int zx_tape_basic128(const uint8_t *d, uint32_t n)
{
    uint32_t tzx = zxt_is_tzx(d, n), i, size, dn, kind = 0, prog = 0, start = 0, len, pr, va;
    const uint8_t *b, *p;
    for (i = tzx ? 10u : 0u; i < n; i += size) {
        b = zxt_data_at(d, n, tzx, i, &dn, &size);
        if (b && dn == 19u && b[0] == 0u && (b[1] == 0u || b[1] == 3u)) {   /* (a header: a program's, or bytes') */
            kind = b[1] == 0u ? 1u : 2u;
            start = zxt_le16(b + 14);
            prog = zxt_le16(b + 16);
        } else if (b && kind && dn >= 2u && b[0] == 0xFFu) {   /* (its data) */
            p = b + 1;
            len = dn - 2u;
            if (kind == 1u && zxt_lines128(p, len < prog ? len : prog))
                return 1;
            if (kind == 2u && start <= 23627u && start + len >= 23637u) {
                pr = zxt_le16(p + (23635u - start));
                va = zxt_le16(p + (23627u - start));
                if (pr >= start && pr < va && va <= start + len && zxt_lines128(p + (pr - start), va - pr))
                    return 1;
            }
            kind = 0;
        } else if (b) {
            kind = 0;
        }
        if (!size)
            break;
    }
    return 0;
}

/* where the tape stands: the block (from 0) its signal plays (its leader, its data: *pct how far into it, 0-99), or else
 * the next it plays (*pct 255: between blocks, as INSTANT leaves it); the TAPE overlay's > and its percentage */
static uint32_t zx_tape_here(uint32_t *pct)
{
    uint32_t ph = zx_tape.phase, p = 255u, k = zx_tape.block;
    if ((ph == ZTP_PILOT || ph == ZTP_SYNC1 || ph == ZTP_SYNC2 || ph == ZTP_DATA || ph == ZTP_DIRECT) && k) {
        p = (ph == ZTP_DATA || ph == ZTP_DIRECT) && zx_tape.bn ? zx_tape.bi * 100u / zx_tape.bn : 0u;   /* (24 bits at
                                         * most: no 64-bit sum) */
        if (p > 99u)
            p = 99u;
        k--;                            /* (counted when it began) */
    } else if (ph == ZTP_TONE || ph == ZTP_PULSES) {
        p = 0;                          /* (a .tzx's lead-in of the next) */
    }
    if (pct)
        *pct = p;
    return k;
}

static uint32_t zx_tape_first(void) { return zx_tape.tzx ? 10u : 0u; }

static void zx_tape_rewind(void)
{
    zx_tape.level = 0;                  /* (the signal's polarity the same each time the tape starts) */
    zx_tape.pos = zx_tape_first();
    zx_tape.block = 0;
    zx_tape.phase = ZTP_NEXT;
    zx_tape.loop_n = 0;
    zx_tape.idle = 0;
    zx.tape_play = 0;
    zx.ear_in = 1;
    zx_tape.manual = 0;
    zx.tape_on = zx_tape.blocks > 0 && !zx.tape_real;
}

static int zx_tape_insert(const uint8_t *d, uint32_t n)
{
    uint32_t i, k = 0, size, dn;
    zx.tape_on = 0;
    zx.tape_play = 0;
    zx_tape.data = d;
    zx_tape.len = n;
    zx_tape.tzx = (uint8_t)zxt_is_tzx(d, n);
    zx_tape.loaded = 0;
    for (i = zx_tape_first(); i < n; i += size) {   /* every block whole, those with data counted */
        if (zx_tape_data_at(i, &dn, &size) || (zx_tape.tzx && size && d[i] == 0x15))
            k++;                        /* (the blocks with data, as the signal counts them: 10, 11, 14, 15) */
        if (!size)
            break;
    }
    zx_tape.blocks = i == n ? k : 0u;
    zx_tape_rewind();
    return zx_tape.blocks ? 0 : -1;
}

static void zx_tape_seek(uint32_t k)
{
    zx_tape_rewind();
    if (k && k < zx_tape.blocks) {
        uint32_t i, c = 0, size, dn, tzx = zx_tape.tzx;
        const uint8_t *d = zx_tape.data;
        for (i = zx_tape_first(); i < zx_tape.len; i += size) {
            if (zxt_data_at(d, zx_tape.len, tzx, i, &dn, &size) || (tzx && size && d[i] == 0x15)) {
                if (c == k)
                    break;
                c++;
            }
            if (!size)
                break;
        }
        if (c == k && i < zx_tape.len) {
            zx_tape.pos = i;
            zx_tape.block = k;
        }
    }
}

/* ------------------------------------------------------------- INSTANT --- */
static uint32_t zx_tape_trap(z80_t *z, uint32_t pc)
{
    const uint8_t *b = 0;
    uint32_t l = 0, want, n, ix, i, ok, x, verify, size, tries;
    (void)pc;
    if (zx_tape.phase == ZTP_PILOT || zx_tape.phase == ZTP_SYNC1 || zx_tape.phase == ZTP_SYNC2 ||
        zx_tape.phase == ZTP_DATA || zx_tape.phase == ZTP_GPILOT || zx_tape.phase == ZTP_GDATA)
                                        /* (the signal was inside a block with data: that block is the one the ROM gets) */
        zx_tape.pos = zx_tape.cur;
    for (tries = 0; tries < 2u && !b; tries++) {   /* the next block with data, round to the start once */
        while (zx_tape.pos < zx_tape.len) {
            b = zx_tape_data_at(zx_tape.pos, &l, &size);
            if (!size) {
                zx_tape.pos = zx_tape.len;
                break;
            }
            if (!b && zx_tape.tzx && zx_tape.data[zx_tape.pos] == 0x15)
                zx_tape.block++;        /* (a direct recording: counted as the signal counts it, though INSTANT passes it) */
            zx_tape.pos += size;
            if (b)
                break;
        }
        if (!b) {
            zx_tape.pos = zx_tape_first();
            zx_tape.block = 0;
        }
    }
    zx_tape.phase = ZTP_NEXT;           /* (the signal goes on after this block) */
    zx.tape_play = 0;
    zx.ear_in = 1;
    zx_tape.manual = 0;
    ok = 0;
    if (b) {
        zx_tape.block++;
        want = z->af.b.h;
        verify = !(z->af.b.l & Z80_FC);
        n = z->de.w;
        ix = z->ix.w;
        if (l >= 2u && b[0] == want) {
            x = 0;
            for (i = 0; i < l; i++)
                x ^= b[i];
            ok = x == 0 && l - 2u == n;     /* the checksum, and the length the caller asked for */
            if (verify) {
                for (i = 0; i < n && i + 1u < l - 1u; i++) {   /* (as much as the block holds, as the ROM would) */
                    uint32_t a = (ix + i) & 0xFFFFu;
                    if (zx.rd[a >> 14][a & 0x3FFFu] != b[1u + i])
                        ok = 0;
                }
            } else {
                uint32_t m = n < l - 2u ? n : l - 2u;   /* (as much as the block holds, as the ROM would) */
                for (i = 0; i < m; ) {  /* (a page's stretch at a time: a 48 KB block in one half, the sound waiting) */
                    uint32_t a = (ix + i) & 0xFFFFu, k = 0x4000u - (a & 0x3FFFu);
                    if (k > m - i)
                        k = m - i;
                    memcpy(zx.wr[a >> 14] + (a & 0x3FFFu), b + 1u + i, k);
                    i += k;
                }
            }
            if (ok) {
                z->ix.w = (uint16_t)(ix + n);
                z->de.w = 0;
                zx_tape.loaded++;
            }
        }
    }
    z->af.b.l = (uint8_t)(ok ? (z->af.b.l | Z80_FC) : (z->af.b.l & ~Z80_FC));
    return 0x053Fu;                     /* SA/LD-RET: the routine's own end, then its caller */
}

/* ---------------------------------------------------------------- REAL --- */
static uint32_t zxt_scale(uint32_t t)   /* 3.5 MHz T-states into the model's */
{
    return zx.cpu_hz == 3500000u ? t : (uint32_t)(((uint64_t)t * zx.cpu_hz) / 3500000u);
}

/* the next block into the signal's state (a .tzx's blocks without a signal acted on: pauses, stops, loops); 0 at a
 * stop (the signal stops there) */
static int zxt_load_next(void)
{
    uint32_t i, size, k;
    const uint8_t *b;
    for (k = 0; k < 4096u; k++) {       /* (a tape of nothing but blocks without a signal: no endless loop) */
        if (zx_tape.pos >= zx_tape.len) {
            zx_tape.pos = zx_tape_first();
            zx_tape.block = 0;
            if (zx_tape.manual || zx.tape_heard)   /* (started by hand, or heard (REAL+SOUND): its end stops it, as a
                                         * cassette's, at its start again; a loader still asking starts it again) */
                return 0;
        }
        i = zx_tape.pos;
        b = zx_tape.data + i;
        zx_tape.used = 8;
        zx_tape.p_pilot = 2168u; zx_tape.p_sync1 = 667u; zx_tape.p_sync2 = 735u;
        zx_tape.p_zero = 855u; zx_tape.p_one = 1710u;
        if (!zx_tape.tzx) {
            zx_tape.bp = zx_tape_data_at(i, &zx_tape.bn, &size);
            if (!zx_tape.bp)
                return 0;
            zx_tape.cur = i;
            zx_tape.pos += size;
            zx_tape.pause_ms = 1000u;
            zx_tape.count = zx_tape.bn && zx_tape.bp[0] < 0x80u ? 8063u : 3223u;
            zx_tape.phase = ZTP_PILOT;
            zx_tape.block++;
            return 1;
        }
        size = zx_tzx_size(zx_tape.data, zx_tape.len, i);
        if (!size) {
            zx_tape.pos = zx_tape.len;
            continue;
        }
        zx_tape.pos += size;
        if (b[0] == 0x10 || b[0] == 0x11 || b[0] == 0x14 || b[0] == 0x15 || b[0] == 0x19)
            zx_tape.cur = i;
        switch (b[0]) {
        case 0x10:
            zx_tape.pause_ms = zxt_le16(b + 1);
            zx_tape.bn = zxt_le16(b + 3);
            zx_tape.bp = b + 5;
            zx_tape.count = zx_tape.bn && zx_tape.bp[0] < 0x80u ? 8063u : 3223u;
            zx_tape.phase = ZTP_PILOT;
            zx_tape.block++;
            return 1;
        case 0x11:
            zx_tape.p_pilot = zxt_le16(b + 1); zx_tape.p_sync1 = zxt_le16(b + 3); zx_tape.p_sync2 = zxt_le16(b + 5);
            zx_tape.p_zero = zxt_le16(b + 7); zx_tape.p_one = zxt_le16(b + 9); zx_tape.count = zxt_le16(b + 11);
            zx_tape.used = b[13] && b[13] < 8u ? b[13] : 8u;
            zx_tape.pause_ms = zxt_le16(b + 14);
            zx_tape.bn = zxt_le24(b + 16);
            zx_tape.bp = b + 19;
            zx_tape.phase = ZTP_PILOT;
            zx_tape.block++;
            return 1;
        case 0x12:
            zx_tape.p_pilot = zxt_le16(b + 1);
            zx_tape.count = zxt_le16(b + 3);
            zx_tape.phase = ZTP_TONE;
            return 1;
        case 0x13:
            zx_tape.count = b[1];
            zx_tape.seq = b + 2;
            zx_tape.phase = ZTP_PULSES;
            return 1;
        case 0x14:
            zx_tape.p_zero = zxt_le16(b + 1); zx_tape.p_one = zxt_le16(b + 3);
            zx_tape.used = b[5] && b[5] < 8u ? b[5] : 8u;
            zx_tape.pause_ms = zxt_le16(b + 6);
            zx_tape.bn = zxt_le24(b + 8);
            zx_tape.bp = b + 11;
            zx_tape.bi = 0; zx_tape.bit = 0; zx_tape.half = 0;
            zx_tape.phase = ZTP_DATA;
            zx_tape.block++;
            return 1;
        case 0x15:
            zx_tape.t_sample = zxt_le16(b + 1);
            zx_tape.pause_ms = zxt_le16(b + 3);
            zx_tape.used = b[5] && b[5] < 8u ? b[5] : 8u;
            zx_tape.bn = zxt_le24(b + 6);
            zx_tape.bp = b + 9;
            zx_tape.bi = 0; zx_tape.bit = 0;
            zx_tape.phase = ZTP_DIRECT;
            zx_tape.block++;
            return 1;
        case 0x19:                      /* generalized data: its pilot's symbols, then its data's, then its pause */
            if (!zxt_g19(b, size, &zx_tape.g))
                break;
            zx_tape.pause_ms = zx_tape.g.pause;
            zx_tape.g_sym = 0;
            zx_tape.g_k = 0;
            zx_tape.g_rep = 0;
            zx_tape.phase = ZTP_GPILOT;
            zx_tape.block++;
            return 1;
        case 0x20:                      /* a pause; 0: stop the tape */
            zx_tape.pause_ms = zxt_le16(b + 1);
            if (!zx_tape.pause_ms)
                return 0;
            zx_tape.phase = ZTP_PAUSE;
            return 1;
        case 0x24:
            zx_tape.loop_pos = zx_tape.pos;
            zx_tape.loop_n = zxt_le16(b + 1);
            break;
        case 0x25:
            if (zx_tape.loop_n > 1u) {
                zx_tape.loop_n--;
                zx_tape.pos = zx_tape.loop_pos;
            }
            break;
        case 0x2A:                      /* stop the tape on a 48K */
            if (zx.model == ZX_48K)
                return 0;
            break;
        case 0x2B:
            zx_tape.level = b[5] ? 1u : 0u;
            break;
        default:                        /* (no signal: groups, texts, information, jumps and calls not followed) */
            break;
        }
    }
    return 0;
}

/* a block 19's symbol being played: its next pulse's length (the level set for it), 0 when it has no more */
static uint32_t zxt_gpulse(void)
{
    uint32_t len;
    if (!zx_tape.g_sym || zx_tape.g_pi >= zx_tape.g_np)
        return 0;
    len = zxt_le16(zx_tape.g_sym + 1u + 2u * zx_tape.g_pi);
    if (!len)
        return 0;
    if (zx_tape.g_pi++)
        zx_tape.level ^= 1u;
    else
        switch (zx_tape.g_sym[0] & 3u) {
        case 0: zx_tape.level ^= 1u; break;
        case 1: break;
        case 2: zx_tape.level = 0; break;
        default: zx_tape.level = 1; break;
        }
    return len;
}

/* the next stretch of the signal: its length in 3.5 MHz T-states, the level during it set in zx_tape.level (most
 * pulses flip it); 0 the signal stops (a stop, a tape with nothing to play) */
static uint32_t zxt_step(void)
{
    uint32_t guard;
    for (guard = 0; guard < 4096u; guard++) {   /* (blocks that make no signal, round and round: the signal stops) */
        switch (zx_tape.phase) {
        case ZTP_NEXT:
            if (!zxt_load_next())
                return 0;
            continue;
        case ZTP_PILOT:
            if (zx_tape.count) {
                zx_tape.count--;
                zx_tape.level ^= 1u;
                return zx_tape.p_pilot;
            }
            zx_tape.phase = ZTP_SYNC1;
            continue;
        case ZTP_SYNC1:
            zx_tape.phase = ZTP_SYNC2;
            if (zx_tape.p_sync1) {
                zx_tape.level ^= 1u;
                return zx_tape.p_sync1;
            }
            continue;
        case ZTP_SYNC2:
            zx_tape.phase = ZTP_DATA;
            zx_tape.bi = 0; zx_tape.bit = 0; zx_tape.half = 0;
            if (zx_tape.p_sync2) {
                zx_tape.level ^= 1u;
                return zx_tape.p_sync2;
            }
            continue;
        case ZTP_DATA: {
            uint32_t bits;
            if (zx_tape.bi >= zx_tape.bn) {
                zx_tape.phase = ZTP_PAUSE;
                continue;
            }
            bits = zx_tape.bi + 1u == zx_tape.bn ? zx_tape.used : 8u;
            if (zx_tape.bit >= bits) {
                zx_tape.bi++;
                zx_tape.bit = 0;
                continue;
            }
            zx_tape.level ^= 1u;
            if (zx_tape.half) {         /* (a bit: two pulses alike) */
                zx_tape.half = 0;
                return (zx_tape.bp[zx_tape.bi] >> (7u - zx_tape.bit++) & 1u) ? zx_tape.p_one : zx_tape.p_zero;
            }
            zx_tape.half = 1;
            return (zx_tape.bp[zx_tape.bi] >> (7u - zx_tape.bit) & 1u) ? zx_tape.p_one : zx_tape.p_zero;
        }
        case ZTP_PAUSE:                 /* the edge that ends the last pulse, 1 ms, then low for the rest of the pause */
            if (!zx_tape.pause_ms) {
                zx_tape.phase = ZTP_NEXT;
                continue;
            }
            zx_tape.phase = ZTP_PAUSE2;
            zx_tape.level ^= 1u;
            return 3500u;
        case ZTP_PAUSE2:
            zx_tape.phase = ZTP_NEXT;
            zx_tape.level = 0;
            if (zx_tape.pause_ms > 1u)
                return (zx_tape.pause_ms - 1u) * 3500u;
            continue;
        case ZTP_GPILOT: {              /* (a block 19's pilot: each symbol of its stream, repeated) */
            uint32_t len = zxt_gpulse();
            const uint8_t *e;
            if (len)
                return len;
            if (zx_tape.g_rep) {
                zx_tape.g_rep--;
                zx_tape.g_pi = 0;
                continue;
            }
            if (zx_tape.g_k < zx_tape.g.totp) {
                e = zx_tape.g.pstrm + 3u * zx_tape.g_k++;
                zx_tape.g_sym = zx_tape.g.pdef + (e[0] % zx_tape.g.asp) * (1u + 2u * zx_tape.g.npp);
                zx_tape.g_np = zx_tape.g.npp;
                zx_tape.g_pi = 0;
                zx_tape.g_rep = zxt_le16(e + 1);
                if (!zx_tape.g_rep)
                    zx_tape.g_sym = 0;
                else
                    zx_tape.g_rep--;
                continue;
            }
            zx_tape.g_sym = 0;
            zx_tape.g_k = 0;
            zx_tape.phase = ZTP_GDATA;
            continue;
        }
        case ZTP_GDATA: {               /* (its data: NB bits a symbol, the highest first) */
            uint32_t len = zxt_gpulse(), s = 0, j, at;
            if (len)
                return len;
            if (zx_tape.g_k < zx_tape.g.totd) {
                at = zx_tape.g_k++ * zx_tape.g.nb;
                for (j = 0; j < zx_tape.g.nb; j++, at++)
                    s = s << 1 | (zx_tape.g.dstrm[at >> 3] >> (7u - (at & 7u)) & 1u);
                zx_tape.g_sym = zx_tape.g.ddef + (s % zx_tape.g.asd) * (1u + 2u * zx_tape.g.npd);
                zx_tape.g_np = zx_tape.g.npd;
                zx_tape.g_pi = 0;
                continue;
            }
            zx_tape.g_sym = 0;
            zx_tape.phase = ZTP_PAUSE;
            continue;
        }
        case ZTP_TONE:
            if (zx_tape.count) {
                zx_tape.count--;
                zx_tape.level ^= 1u;
                return zx_tape.p_pilot;
            }
            zx_tape.phase = ZTP_NEXT;
            continue;
        case ZTP_PULSES:
            if (zx_tape.count) {
                zx_tape.count--;
                zx_tape.level ^= 1u;
                zx_tape.seq += 2;
                return zxt_le16(zx_tape.seq - 2);
            }
            zx_tape.phase = ZTP_NEXT;
            continue;
        case ZTP_DIRECT: {              /* a sample a bit, its level as it is */
            uint32_t bits;
            if (zx_tape.bi >= zx_tape.bn) {
                zx_tape.phase = ZTP_PAUSE;
                continue;
            }
            bits = zx_tape.bi + 1u == zx_tape.bn ? zx_tape.used : 8u;
            if (zx_tape.bit >= bits) {
                zx_tape.bi++;
                zx_tape.bit = 0;
                continue;
            }
            zx_tape.level = (uint8_t)(zx_tape.bp[zx_tape.bi] >> (7u - zx_tape.bit++) & 1u);
            return zx_tape.t_sample;
        }
        default:
            return 0;
        }
    }
    return 0;
}

static void zx_tape_stop(void)
{
    zx.tape_play = 0;
    zx.skip_pc = 0x10000u;
    zx.gs_pc = 0x10000u;
    zx.ear_in = 1;
    zx_tape.manual = 0;
}
/* a key scan made without the port (ZX/FM's own ROM's, in C): its eight reads counted as the original's KEY-SCAN's are,
 * none a loader's, so AUTO PLAY stops the signal after four, as there (a program back in BASIC or the editor after its
 * load: without, only ZXT_IDLE stopped it, the tape round to its first block heard meanwhile with REAL+SOUND) */
static inline void zx_tape_scan_reads(void)
{
    zx_tape.det_n = 0;
    zx_tape.det_miss = zx_tape.det_miss + 8u < ZXT_MISS ? zx_tape.det_miss + 8u : ZXT_MISS;
    if (zx_tape.det_miss >= ZXT_MISS && zx.tape_play && !zx_tape.manual)
        zx_tape_stop();             /* (where it is: it goes on from there) */
}

static void zx_tape_play(int on)
{
    if (!on || !zx_tape.blocks) {
        zx_tape_stop();
        return;
    }
    zx.tape_play = 1;
    zx_tape.manual = 1;
    zx_tape.idle = 0;
    zx_tape.edge_t = zx.cpu.t;
}

/* REC (zx.rec_on): 48 BASIC's SA-BYTES (0x04C2: A the flag, IX where, DE how long) about to run: the block noted, the
 * interrupts off, the machine waiting there (zx48.h's hook) till the caller has written the block and calls
 * zx_tape_save_done: then on through SA/LD-RET (0x053F) to SA-BYTES' caller, as the routine would end */
static int zx_tape_save_trap(z80_t *z)
{
    zx.rec_a = z->af.b.h;
    zx.rec_ix = z->ix.w;
    zx.rec_de = z->de.w;
    zx.rec_iff1 = z->iff1;
    zx.rec_iff2 = z->iff2;
    z->iff1 = z->iff2 = 0;
    zx.rec_wait = 1;
    return 1;
}
/* the M1 hook at zx.rec_pc (zx48.h): 1 marks time there. At SA-BYTES with REC on: INSTANT, the trap above; TAPE LOADS
 * REAL (a SAVE at its own speed: the stripes, the sound, the time; ZX/FM's ROM's SA_REAL, rom.md): the block noted and
 * SA-BYTES left to run, the hook moved to where it returns to; there (the stack as before the call) the block is taken
 * from memory as the trap takes it, the machine waiting with interrupts off (memory as the save left it), when SAVE
 * changed MIC as often as the whole block needs (its pilot's 8,063 half-waves before a header, 3,223 before data, and
 * 16 a byte, the flag and the parity too, a byte's worth spared); short (BREAK): not recorded (zx.rec_broken) */
static void zx_tape_save_note(z80_t *z)  /* (REAL: SA-BYTES about to run, z at its entry: the block and its return noted) */
{
    uint16_t sp = z->sp.w;
    zx.rec_a = z->af.b.h;
    zx.rec_ix = z->ix.w;
    zx.rec_de = z->de.w;
    zx.rec_ret = (uint16_t)(zx.rd[sp >> 14][sp & 0x3FFFu] |
                            zx.rd[(uint16_t)(sp + 1u) >> 14][(uint16_t)(sp + 1u) & 0x3FFFu] << 8);
    zx.rec_sp = (uint32_t)sp + 2u;
    zx.rec_edges = 0;
    zx.rec_real = 1;
    zx.rec_pc = zx.rec_ret;
}
static int zx_tape_save_hook(z80_t *z, uint32_t pc)
{
    if (zx.rec_wait)
        return 1;                       /* (waiting: rec_pc is where it waits) */
    if (zx.rec_real) {
        if (z->sp.w != (uint16_t)zx.rec_sp)
            return 0;                   /* (the address, but not SA-BYTES' return to it) */
        zx.rec_real = 0;
        zx.rec_pc = 0x04C2u;
        if (!zx.rec_on)
            return 0;                   /* (REC stopped meanwhile) */
        if (zx.rec_edges + 16u < (zx.rec_a < 0x80u ? 8063u : 3223u) + 16u * ((uint32_t)zx.rec_de + 2u)) {
            zx.rec_broken = 1;
            return 0;
        }
        zx.rec_pc = pc;
        zx.rec_iff1 = z->iff1;
        zx.rec_iff2 = z->iff2;
        z->iff1 = z->iff2 = 0;
        zx.rec_wait = 2;
        return 1;
    }
    if (pc != 0x04C2u || !zx.rec_on || zx.rd[0] != zx.rom48)
        return 0;
    if (!zx.tape_real)
        return zx_tape_save_trap(z);
    zx_tape_save_note(z);
    return 0;
}
static inline void zx_tape_save_gone(void)   /* (a SAVE at its own speed that never returned: BREAK's report) */
{
    zx.rec_real = 0;
    zx.rec_pc = 0x04C2u;
    if (zx.rec_on)
        zx.rec_broken = 1;
}
static inline void zx_tape_save_done(void)   /* (the caller, the machine still: plat_lock) */
{
    zx.cpu.iff1 = zx.rec_iff1;
    zx.cpu.iff2 = zx.rec_iff2;
    if (zx.rec_wait == 2u) {             /* (a SAVE at its own speed: on from where it returned to) */
        zx.rec_pc = 0x04C2u;
        zx.rec_wait = 0;
        return;
    }
    zx.cpu.ix.w = (uint16_t)(zx.rec_ix + zx.rec_de + 1u);   /* (as SA-BYTES ends: IX one past the block, DE FFFF, A 0,
                                         * F 51; measured) */
    zx.cpu.de.w = 0xFFFFu;
    zx.cpu.af.w = 0x0051u;
    zx.cpu.pc = 0x053Fu;
    zx.rec_wait = 0;
}

/* FAST FORWARD (the TAPE overlay's SEL, zx.tape_on set): 48 BASIC's LD-BYTES waiting for its block in the signal (its
 * pc before the flag byte: LD-BREAK to LD-SYNC, or in LD-EDGE-1 / -2 called from there; SA/LD-RET on the stack) started
 * again from its entry, where the INSTANT trap takes it: A and F as it was called with (kept in AF'), the block whose
 * leader plays the trap's to hand, the signal stopped. 1: so; 0: not there (the signal goes on, the caller's FAST). */
static inline uint32_t zxt_rd16(uint32_t a)
{
    return zx.rd[(a & 0xFFFFu) >> 14][a & 0x3FFFu] | (uint32_t)zx.rd[((a + 1u) & 0xFFFFu) >> 14][(a + 1u) & 0x3FFFu] << 8;
}
static inline int zx_tape_ff(void)
{
    uint32_t pc = zx.cpu.pc, sp = zx.cpu.sp.w, ret;
    z80_pair_t a;
    if (zx.rd[0] != zx.rom48 || !zx_tape.blocks)
        return 0;
    ret = zxt_rd16(sp);
    if (pc >= 0x05E3u && pc < 0x0605u && ret >= 0x056Cu && ret < 0x05A9u) {   /* (in LD-EDGE, called from there) */
        sp += 2u;
        ret = zxt_rd16(sp);
    } else if (pc < 0x056Bu || pc >= 0x05A9u)
        return 0;
    if (ret != 0x053Fu)
        return 0;
    if ((zx_tape.phase == ZTP_PILOT || zx_tape.phase == ZTP_SYNC1 || zx_tape.phase == ZTP_SYNC2) && zx_tape.block)
        zx_tape_seek(zx_tape.block - 1u);
    zx_tape_stop();
    a = zx.cpu.af;
    zx.cpu.af = zx.cpu.af2;
    zx.cpu.af2 = a;
    zx.cpu.sp.w = (uint16_t)(sp + 2u);
    zx.cpu.pc = 0x0556u;
    return 1;
}

/* the signal up to T-state t (a read of the ULA's port): EAR in, zx.ear_in */
static void zx_tape_ear(int32_t t)
{
    uint32_t k = 0;
    while (zx.tape_play && t >= zx_tape.edge_t && k++ < 64u) {
        int32_t at = zx_tape.edge_t;
        uint32_t len = zxt_step();
        if (!len) {
            zx_tape_stop();
            break;
        }
        zx_tape.edge_t += (int32_t)zxt_scale(len);
        if (zx.tape_heard && zx_tape.level != zx.tape_snd) {   /* REAL+SOUND: the level heard from the edge on */
            zx.tape_snd = zx_tape.level;
            if (zx.ev_n < ZX_EV_N)
                zx.ev[zx.ev_n++] = (uint32_t)(at < 0 ? 0 : at) << 6 | (uint32_t)zx.tape_snd << 5 | zx.port;
        }
    }
    zx.ear_in = zx_tape.level;
}

/* Edge skipping: the ROM's edge loop (LD-SAMPLE: INC B; RET Z; LD A,n; IN A,(FE); RRA; RET NC; XOR C; AND 20H; JR Z,
 * back: 59 T-states a pass and the port's contention), or a loader's copy of it in memory the ULA does not contend, run
 * in C pass by pass while a pass would only count: each pass's read at its T-state (the port's contention as the bus
 * has it), its EAR the level C waits on, no key of its half-row down, B not wrapping, the run's end not near; then B, R,
 * A, F, Q and MEMPTR as the passes leave them. The pass that differs (the edge, a key, B's end) is the Z80's own. The
 * loop's PC comes from the loader detection (zx.skip_pc); zxt_noskip turns it off (to compare). */
static uint8_t zxt_noskip;
static uint32_t zxt_skipped;            /* the passes run so (the tests' count) */
static const uint8_t ZXT_SAMPLE[13] = {0x04, 0xC8, 0x3E, 0x00, 0xDB, 0xFE, 0x1F, 0xD0, 0xA9, 0xE6, 0x20, 0x28, 0xF3};
static int zxt_is_sample(uint32_t l)   /* the loop at l (LD A,n any n), in one page the ULA does not contend */
{
    uint32_t i;
    if (l > 0xFFFFu - 13u || zx.cont[l >> 14] || zx.cont[(l + 12u) >> 14])
        return 0;
    for (i = 0; i < 13u; i++)
        if (i != 3u && zx.rd[(l + i) >> 14][(l + i) & 0x3FFFu] != ZXT_SAMPLE[i])
            return 0;
    return 1;
}
static int32_t zx_tape_skip(z80_t *z, int32_t t, int32_t t_end)
{
    uint32_t l = zx.skip_pc, hi, p, b = z->bc.b.h, c = z->bc.b.l, k = 0, row;
    if (!zxt_is_sample(l)) {            /* (the code there changed) */
        zx.skip_pc = 0x10000u;
        return t;
    }
    if (zx.cont[z->i >> 6])             /* (I in contended memory: RET Z's and RET NC's IR cycles contended, not counted
                                         * here: the Z80's own passes) */
        return t;
    hi = zx.rd[(l + 3u) >> 14][(l + 3u) & 0x3FFFu];
    p = hi << 8 | 0xFEu;
    while (t + 400 < t_end && ((b + 1u) & 0xFFu)) {
        uint32_t v = 0xFFu;
        int32_t s = zx_io_early(t + 23, p);   /* (INC B 4, RET Z 5, LD A,n 7, IN's fetch and n 7: the read) */
        zx_tape_ear(s);
        for (row = 0; row < 8u; row++)
            if (!(hi & (1u << row)))
                v &= (uint8_t)(zx.keys[row] | 0xE0u);
        if (!zx.ear_in)
            v &= 0xBFu;
        if (!(v & 1u) || (((v >> 1) ^ c) & 0x20u))
            break;                      /* (a key: RET NC leaves; an edge: JR Z falls through) */
        t = zx_io_late(s, p) + 32;      /* (the read's end; RRA 4, RET NC 5, XOR C 4, AND 20H 7, JR Z 12) */
        b = (b + 1u) & 0xFFu;
        k++;
    }
    if (k) {
        z->bc.b.h = (uint8_t)b;
        z->r = (uint8_t)(z->r + 9u * k);
        z->af.b.h = 0;                  /* (AND 20H: 0; S 0, Z, H, P/V 1, N, C 0, bits 3 and 5 of 0) */
        z->af.b.l = 0x54u;
        z->q = 0x54u;
        z->wz.w = (uint16_t)(p + 1u);   /* (IN A,(n): MEMPTR the port + 1) */
        zx_tape.det_seen = 1;           /* (the loader's reads: the tape plays on) */
        zx_tape.det_miss = 0;
        zxt_skipped += k;
    }
    return t;
}

/* General loop skipping: any loader's edge loop, learned from the Z80 itself and run ahead in C while a pass would only
 * count. Learned at the reads of an even port while the tape plays (zx_gs_read, after each read: its pc, the T-state
 * at its end, the port, the value): three reads in a row by the same IN (2 bytes: IN A,(n), or ED's IN r,(C)), the same
 * value in its bits 0-4 and 6 (the keys and EAR), nothing written in memory between them, and between each two: one of
 * B C D E H L IXH IXL IYH IYL one up or one down (the counter), every other register the same (A, F, SP, IX's and IY's
 * other halves, the alternate set, I), R the same step, the same T-states. The IN's code (its page, I's) where the ULA
 * does not contend. Then at the IN's own M1 (zx_gs_skip): pass by pass, each read's T-state from the pass's start (the
 * IN's fetch: 7, or 8 for ED's) with the port's contention as the bus has it, the tape's signal there, the value the
 * read would give (the keys of the port's half-rows, EAR): while it is the learned one, the counter not about to reach
 * FF or 00 (where loops end) and the run's end not near, the pass is counted (the counter, R, the T-states: the learned
 * pass's rest: from a read's end to the IN's next fetch, learned at that fetch (zx.gs_m1), so the read's own
 * contention is the bus's each pass). The pass that differs is the Z80's own. MEMPTR and Q stay as the last pass
 * the Z80 ran left them. zxt_nogs turns it off (to compare); zxt_gskipped counts the passes. */
static uint8_t zxt_nogs;
static uint32_t zxt_gskipped;
static void zx_tape_detect(uint32_t pc, uint32_t b, int32_t t);
static uint32_t zxt_gs_dbg_in;          /* (the IN of the last run ahead: the tests' report) */
static void (*zxt_gs_trace)(int kind, int32_t t, uint32_t a, uint32_t b);   /* (a host test's: 0 a read, 1 a run ahead) */
static struct {
    uint32_t pc, n, w, p, reg, d, r;     /* (the IN's end pc; consistent steps seen; writes; the port; the counter's index;
                                          * the T-states a pass; R's step) */
    int32_t t, dir;
    uint8_t v, s[23];
} zxt_gs;
static uint8_t *zxt_gs_regp(z80_t *z, uint32_t i)   /* the register vector: A F B C D E H L IXH IXL IYH IYL SPH SPL A' F'
                                                     * B' C' D' E' H' L' I */
{
    switch (i) {
    case 0: return &z->af.b.h; case 1: return &z->af.b.l; case 2: return &z->bc.b.h; case 3: return &z->bc.b.l;
    case 4: return &z->de.b.h; case 5: return &z->de.b.l; case 6: return &z->hl.b.h; case 7: return &z->hl.b.l;
    case 8: return &z->ix.b.h; case 9: return &z->ix.b.l; case 10: return &z->iy.b.h; case 11: return &z->iy.b.l;
    case 12: return &z->sp.b.h; case 13: return &z->sp.b.l; case 14: return &z->af2.b.h; case 15: return &z->af2.b.l;
    case 16: return &z->bc2.b.h; case 17: return &z->bc2.b.l; case 18: return &z->de2.b.h; case 19: return &z->de2.b.l;
    case 20: return &z->hl2.b.h; case 21: return &z->hl2.b.l; default: return &z->i;
    }
}
static int zxt_gs_in_at(uint32_t a)      /* a 2-byte IN of the ULA's kind at a: 7 (IN A,(n)), 8 (IN r,(C)), else 0 */
{
    uint8_t o = zx.rd[a >> 14][a & 0x3FFFu], o2 = zx.rd[((a + 1u) & 0xFFFFu) >> 14][(a + 1u) & 0x3FFFu];
    if (o == 0xDBu)
        return 7;
    if (o == 0xEDu && (o2 & 0xC7u) == 0x40u)
        return 8;
    return 0;
}
static void zx_gs_read(z80_t *z, uint32_t pc, int32_t t, uint32_t p, uint8_t v)
{
    uint32_t i, diff = 0, idx = 0, pre, in = (pc - 2u) & 0xFFFFu;
    int32_t dir = 0;
    uint8_t s[23];
    if (zxt_nogs || zx.skip_pc != 0x10000u)
        return;
    for (i = 0; i < 23u; i++)
        s[i] = *zxt_gs_regp(z, i);
    pre = (uint32_t)zxt_gs_in_at(in);
    if (pc != zxt_gs.pc || !pre || zx.cont[in >> 14] || zx.cont[z->i >> 6] || zx.wcount != zxt_gs.w ||
        zx.gs_m1 < zxt_gs.t ||
        ((v ^ zxt_gs.v) & 0x5Fu)) {
        zxt_gs.n = 0;
        zx.gs_pc = 0x10000u;
    } else {
        for (i = 0; i < 23u; i++)
            if (s[i] != zxt_gs.s[i]) {
                diff++;
                idx = i;
            }
        if (diff == 1u && idx >= 2u && idx <= 11u)
            dir = (uint8_t)(s[idx] - zxt_gs.s[idx]) == 1u ? 1 : (uint8_t)(zxt_gs.s[idx] - s[idx]) == 1u ? -1 : 0;
        if (!dir) {
            zxt_gs.n = 0;
            zx.gs_pc = 0x10000u;
        } else if (zxt_gs.n && (idx != zxt_gs.reg || dir != zxt_gs.dir || (uint32_t)(zx.gs_m1 - zxt_gs.t) != zxt_gs.d ||
                                (uint32_t)((uint8_t)(z->r - zxt_gs.r)) != zxt_gs.n)) {
            zxt_gs.n = 0;               /* (not the same step as the last: begun again from this one) */
            zx.gs_pc = 0x10000u;
        } else {
            if (!zxt_gs.n) {
                zxt_gs.reg = idx;
                zxt_gs.dir = dir;
                zxt_gs.d = (uint32_t)(zx.gs_m1 - zxt_gs.t);   /* (the pass's rest: the read's end to the IN's fetch) */
            }
            zxt_gs.n = (uint32_t)((uint8_t)(z->r - zxt_gs.r));   /* (R's step: its fetch count's, 8 bits; kept in n once a
                                         * step is seen: never 0, a pass has fetches) */
            if (zx.gs_pc == 0x10000u && zxt_gs.d < 2000u)
                zx.gs_pc = in;          /* (learned: run ahead from the IN's next M1) */
        }
    }
    zxt_gs.pc = pc;
    zxt_gs.t = t;
    zx.gs_in = in;
    zx.gs_m1 = t - 0x40000000;          /* (no fetch of it seen yet) */
    zxt_gs.r = z->r;
    zxt_gs.w = zx.wcount;
    zxt_gs.p = p;
    zxt_gs.v = v;
    for (i = 0; i < 23u; i++)
        zxt_gs.s[i] = s[i];
}
static int32_t zx_gs_skip(z80_t *z, int32_t t, int32_t t_end)
{
    uint32_t in = zx.gs_pc, pre = (uint32_t)zxt_gs_in_at(in), k = 0, row, rstep = zxt_gs.n & 0xFFu, port;
    int32_t t0 = t;
    uint8_t *c = zxt_gs_regp(z, zxt_gs.reg), cv = *c;
    if (!pre || zx.wcount != zxt_gs.w || zx.skip_pc != 0x10000u) {
        zx.gs_pc = 0x10000u;            /* (the code, or memory, changed: learned again) */
        zxt_gs.n = 0;
        return t;
    }
    while (t + (int32_t)zxt_gs.d + 420 < t_end) {
        uint8_t nv = (uint8_t)(cv + zxt_gs.dir), hi;
        uint32_t v = 0xFFu, bb, db;
        int32_t s, e;
        if (nv == 0x00u || nv == 0xFFu)
            break;                      /* (the counter at its end: the Z80's own passes) */
        if (pre == 7u)
            port = (uint32_t)z->af.b.h << 8 | zx.rd[((in + 1u) & 0xFFFFu) >> 14][(in + 1u) & 0x3FFFu];
        else
            port = zxt_gs.reg == 2u ? (uint32_t)cv << 8 | z->bc.b.l : zxt_gs.reg == 3u ? (uint32_t)z->bc.b.h << 8 | cv :
                   z->bc.w;
        if (port & 1u)
            break;
        hi = (uint8_t)(port >> 8);
        bb = zxt_gs.reg == 2u ? cv : z->bc.b.h;   /* (AUTO PLAY sees each read as the Z80's would be: only a plain hit, the same
                                         * pc, B one on, soon after, is given here, once the pass is known to be run
                                         * ahead (a hit changes nothing the read sees); anything else is the Z80's own) */
        db = (bb - zx_tape.det_b) & 0xFFu;
        if (((in + 2u) & 0xFFFFu) != zx_tape.det_pc || (uint32_t)(t + (int32_t)pre - zx_tape.det_t) >= 1000u ||
            (db != 1u && db != 0xFFu))
            break;
        s = zx_io_early(t + (int32_t)pre, port);
        e = zx_io_late(s, port);
        zx_tape_ear(s);
        for (row = 0; row < 8u; row++)
            if (!(hi & (1u << row)))
                v &= (uint8_t)(zx.keys[row] | 0xE0u);
        if (!zx.ear_in)
            v &= 0xBFu;
        if ((v ^ zxt_gs.v) & 0x5Fu)
            break;                      /* (a key, or an edge: the read differs) */
        zx_tape_detect((in + 2u) & 0xFFFFu, bb, t + (int32_t)pre);
        t = e + (int32_t)zxt_gs.d;
        cv = nv;
        k++;
    }
    if (k) {
        *c = cv;
        z->r = (uint8_t)(z->r + rstep * k);   /* (the fetch count; bit 7 is r7's) */
        if (zxt_gs_trace)
            zxt_gs_trace(1, t0, k, (uint32_t)t);
        zxt_gskipped += k;              /* (AUTO PLAY was told each read: zx_tape_detect above) */
        zxt_gs_dbg_in = in;
        zxt_gs.n = 0;                   /* (the next pass's read: a step from the one before it, not one learned) */
        zxt_gs.pc = 0x10000u;
    }
    return t;
}

/* AUTO PLAY: a read of the ULA's port by the instruction at pc with B b, at T-state t (the live instance, each read) */
static void zx_tape_detect(uint32_t pc, uint32_t b, int32_t t)
{
    uint32_t db = (b - zx_tape.det_b) & 0xFFu;
    if (zxt_gs_trace)
        zxt_gs_trace(0, t, pc, b << 16 | zx_tape.det_n << 8 | zx.tape_play << 7 | zx_tape.det_miss);
    if (pc == zx_tape.det_pc && (uint32_t)(t - zx_tape.det_t) < 1000u && (db == 1u || db == 0xFFu)) {
        if (zx_tape.det_n < ZXT_DETECT)
            zx_tape.det_n++;
        if (zx_tape.det_n >= ZXT_DETECT) {  /* (a run of them, not one by chance: the ROM's key scan steps B FE -> FD) */
            zx_tape.det_miss = 0;
            zx_tape.det_seen = 1;
            if (zx.skip_pc != pc - 6u && !zxt_noskip && zxt_is_sample(pc - 6u))
                zx.skip_pc = pc - 6u;   /* (the ROM's edge loop, or a loader's copy of it: run in C from now) */
            if (!zx.tape_play && zx_tape.blocks) {
                zx.tape_play = 1;       /* (from now: the next change one pulse on) */
                zx_tape.idle = 0;
                zx_tape.edge_t = t;
            }
        }
    } else {
        zx_tape.det_n = 0;
        if (zx_tape.det_miss < ZXT_MISS)
            zx_tape.det_miss++;
        else if (zx.tape_play && !zx_tape.manual)
            zx_tape_stop();             /* (a program reading its keys: the tape waits where it is) */
    }
    zx_tape.det_pc = pc;
    zx_tape.det_b = b;
    zx_tape.det_t = t;
}

/* at each frame's end: AUTO PLAY's stop, the signal's T-state moved back by the frame's length. Unread, a block's data
 * (its sync, data, pulse sequences, direct recording) plays on to the frame's end, as a cassette's would: a loader that
 * waits without reading (the ROM's LD-WAIT, a second after each edge it hears while looking for its header) lets the
 * blocks it does not want go by; a pilot, a tone or a pause waits (the next change at the next frame's start), so a
 * program busy between blocks finds the next one where it was */
static void zx_tape_frame(void)
{
    uint32_t n = 0;
    if (zx_tape.det_t > -(1 << 28))     /* (long unread: kept from wrapping) */
        zx_tape.det_t -= (int32_t)zx.frame_t;
    if (!zx_tape.blocks) {
        zx_tape_stop();
        return;
    }
    while (zx.tape_play && n++ < 8u && zx_tape.edge_t <= (int32_t)zx.frame_t &&
           (zx_tape.phase == ZTP_SYNC1 || zx_tape.phase == ZTP_SYNC2 || zx_tape.phase == ZTP_DATA ||
            zx_tape.phase == ZTP_PULSES || zx_tape.phase == ZTP_DIRECT))
        zx_tape_ear((int32_t)zx.frame_t);
    if (zx.tape_play) {
        zx_tape.edge_t -= (int32_t)zx.frame_t;
        if (zx_tape.edge_t < -(int32_t)zx.frame_t)   /* (a signal not read for long: from now on) */
            zx_tape.edge_t = 0;
        zx_tape.idle = zx_tape.det_seen || zx_tape.manual ? 0u : zx_tape.idle + 1u;
        if (zx_tape.idle >= ZXT_IDLE)
            zx_tape_stop();             /* (where it is: it goes on from there) */
    }
    zx_tape.det_seen = 0;
}
