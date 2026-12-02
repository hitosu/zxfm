/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxfdc.h: the +2A / +3's disk controller, a uPD765A as its data sheet describes it, on ports 2FFD (its main status)
 * and 3FFD (its data), drive A: a .dsk image (CPCEMU's "MV - CPC" and "EXTENDED CPC DSK") read where it lies, read
 * only. Commands: SPECIFY, SENSE DRIVE STATUS, RECALIBRATE, SENSE INTERRUPT STATUS, SEEK, READ ID, READ DATA (and READ
 * DELETED DATA, READ TRACK the same); WRITE DATA, WRITE DELETED DATA and FORMAT TRACK answer write-protected; others
 * are invalid. No timing: a byte is always ready, a seek done at once. Without TC (the +3 has none), a read ends after
 * EOT's sector with ST0's abnormal end and ST1's END OF CYLINDER, as +3DOS expects. Drive B is not there. The
 * controller is there only when a disk was in at the machine's start (zx_fdc_reset): then +3DOS finds drive A ("Drives
 * A: and M: available"); without, the ports read 0xFF, as a +2A's (an empty drive's answers sent +3DOS to "Drive not
 * ready" in the middle of a tape's program: `tests/zx`), and a disk put in later needs a reset to be seen.
 *   zx_fdc_insert(img, len)   the disk in drive A: 0, or -1 not a .dsk (none then)
 *   zx_fdc_eject()            no disk
 *   zx_fdc_reset()            the controller as at power-on (the disk stays)
 *   zx_fdc_msr() / zx_fdc_rd() / zx_fdc_wr(v)   the ports */
#define ZXF_TRACKS 168u                 /* (84 tracks, two sides) */
typedef struct {
    const uint8_t *img;                 /* the disk in drive A (0 none) */
    uint32_t len;
    uint8_t ext, tracks, sides;
    uint32_t toff[ZXF_TRACKS];          /* each track's Track-Info, 0 none (unformatted) */
    uint8_t phase;                      /* 0 command, 1 execution (data to the CPU), 2 result */
    uint8_t cmd[9], ncmd, want;
    uint8_t res[7], nres, rpos;
    uint8_t pcn[2], intr, ist0, ius;    /* the cylinder under each head; a seek's interrupt pending, its ST0 and drive */
    const uint8_t *buf;                 /* the sector being read */
    uint32_t blen, bpos;
    uint8_t c, h, r, n, eot, hd, us, rot;
    uint8_t log[16], logr[16], logn;    /* (the last commands and their first result byte: a look while debugging) */
    uint8_t present;                    /* the controller there (a disk in at the start) */
    uint8_t dirty;                      /* sectors written, not yet in the library (zxf_ram) */
    uint8_t wbuf[512];                  /* a sector being written (execution, the CPU to the controller: phase 3) */
    uint8_t fmt_sc, fmt_d, fmt_k;       /* FORMAT TRACK: its sectors, filler, the ID bytes of the sector coming */
    uint8_t wd;                         /* the image a .dsk (0: this controller's), a .trd (1) or an .scl (2): the Beta
                                         * 128's (zxbeta.h) */
} zx_fdc_t;
static zx_fdc_t zx_fdc;
static inline uint32_t zxf_rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
/* Writes: the sectors written kept over the image, newest first: in RAM (ZXF_CHG of them, till the app writes them to
 * the library) over the changes kept there (a changes file: "ZXFMCHG1", its count, then its records, given by
 * zx_fdc_kept). A record: the track (cylinder * sides + side), R, N, 0, the sector's 512 bytes.
 *   zx_fdc_kept(d, n)        the changes file's records (d: the file; 0 none)
 *   zxf_ram, zxf_nram        the changes not written yet; zx_fdc.dirty: some */
#define ZXF_CHG 32u
#define ZXF_SEC 512u
#define ZXF_REC (4u + ZXF_SEC)
typedef struct { uint8_t t, r, n, pad; uint8_t d[ZXF_SEC]; } zxf_rec_t;
static zxf_rec_t zxf_ram[ZXF_CHG];
static uint32_t zxf_nram;
static const uint8_t *zxf_kept;          /* (the changes file's first record) */
static uint32_t zxf_nkept;
static inline void zx_fdc_kept(const uint8_t *d, uint32_t n)
{
    zxf_kept = 0;
    zxf_nkept = 0;
    if (d && n >= 12u && !memcmp(d, "ZXFMCHG1", 8)) {
        uint32_t c = (uint32_t)d[8] | (uint32_t)d[9] << 8 | (uint32_t)d[10] << 16 | (uint32_t)d[11] << 24;
        if (c <= (n - 12u) / ZXF_REC) {   /* (a count past the file: none; no wrap) */
            zxf_kept = d + 12;
            zxf_nkept = c;
        }
    }
}
static inline const uint8_t *zxf_changed(uint32_t t, uint32_t r)   /* sector R of track t as written last, or 0 */
{
    uint32_t i;
    for (i = 0; i < zxf_nram; i++)
        if (zxf_ram[i].t == t && zxf_ram[i].r == r)
            return zxf_ram[i].d;
    for (i = zxf_nkept; i-- > 0; ) {
        const uint8_t *p = zxf_kept + i * ZXF_REC;
        if (p[0] == t && p[1] == r)
            return p + 4;
    }
    return 0;
}
static inline int zxf_store(uint32_t t, uint32_t r, uint32_t n, const uint8_t *d)   /* a sector written: 0, -1 no room */
{
    uint32_t i;
    for (i = 0; i < zxf_nram && !(zxf_ram[i].t == t && zxf_ram[i].r == r); i++)
        ;
    if (i == zxf_nram) {
        if (zxf_nram >= ZXF_CHG)
            return -1;
        zxf_nram++;
    }
    zxf_ram[i].t = (uint8_t)t;
    zxf_ram[i].r = (uint8_t)r;
    zxf_ram[i].n = (uint8_t)n;
    zxf_ram[i].pad = 0;
    memcpy(zxf_ram[i].d, d, ZXF_SEC);
    zx_fdc.dirty = 1;
    return 0;
}
static inline uint32_t zxf_t(void) { return (uint32_t)zx_fdc.pcn[0] * zx_fdc.sides + zx_fdc.hd; }
/* sector R of track t (cylinder x sides + side) in an image: its place in it (0: none) */
static inline uint32_t zxf_place(const uint8_t *img, uint32_t len, uint32_t t, uint32_t r)
{
    uint32_t ext, k, off = 0x100u, i, ns, d;
    if (len >= 9u * 256u && len % 256u == 0u && img[8u * 256u + 0xE7u] == 0x10u && memcmp(img, "MV - CPC", 8) &&
        memcmp(img, "EXTENDED CPC DSK", 16))   /* (a .trd: 256-byte sectors in order) */
        return r >= 1u && r <= 16u && (t * 16u + r) * 256u <= len ? (t * 16u + r - 1u) * 256u : 0u;
    if (len < 0x100u || (!memcmp(img, "EXTENDED CPC DSK", 16) ? 0 : memcmp(img, "MV - CPC", 8)))
        return 0;
    ext = !memcmp(img, "EXTENDED CPC DSK", 16);
    if (!img[0x31] || t >= (uint32_t)img[0x30] * img[0x31] || t >= ZXF_TRACKS)
        return 0;
    for (k = 0; k < t; k++)
        off += ext ? (uint32_t)img[0x34u + k] << 8 : zxf_rd16(img + 0x32);
    if (off + 0x100u > len || memcmp(img + off, "Track-Info", 10))
        return 0;
    ns = img[off + 0x15u];
    for (d = off + 0x100u, i = 0; i < ns && i < 29u; i++) {
        const uint8_t *s = img + off + 0x18u + 8u * i;
        uint32_t sl = ext ? zxf_rd16(s + 6) : 128u << (s[3] & 7u);
        if (s[2] == r)
            return d + sl <= len ? d : 0u;
        d += sl;
    }
    return 0;
}
/* bytes off..off+n of an image with its changes in: kept (a changes file's records, in order) then those in RAM */
static inline void zxf_with_changes(const uint8_t *img, uint32_t len, const uint8_t *kept, uint32_t nkept,
                                    const zxf_rec_t *ram, uint32_t nram, uint32_t off, uint32_t n, uint8_t *out)
{
    uint32_t i, k;
    memcpy(out, img + off, n);
    for (k = 0; k < nkept + nram; k++) {
        const uint8_t *rec = k < nkept ? kept + k * ZXF_REC : (const uint8_t *)&ram[k - nkept];
        int trd = len >= 2304u && memcmp(img, "MV - CPC", 8) && memcmp(img, "EXTENDED CPC DSK", 16);   /* (a .trd's) */
        uint32_t p = zxf_place(img, len, rec[0], rec[1]), sz = trd ? 256u : ZXF_SEC;
        if ((!p && !(trd && rec[0] == 0u && rec[1] == 1u)) || p + sz <= off || p >= off + n)
            continue;
        for (i = 0; i < sz; i++)
            if (p + i >= off && p + i < off + n)
                out[p + i - off] = rec[4u + i];
    }
}




static inline void zx_fdc_reset(void)
{
    zx_fdc.phase = zx_fdc.ncmd = zx_fdc.nres = zx_fdc.rpos = 0;
    zx_fdc.pcn[0] = zx_fdc.pcn[1] = 0;
    zx_fdc.intr = 0;
    zx_fdc.rot = 0;
    zx_fdc.logn = 0;
    zx_fdc.present = zx_fdc.img != 0;
}
static inline void zx_fdc_eject(void)    /* (its changes not written yet go: the app writes them first) */
{
    zx_fdc.img = 0;
    zx_fdc.len = 0;
    if (zx_fdc.phase == 1 || zx_fdc.phase >= 3u)
        zx_fdc.phase = 0;
    zxf_nram = 0;
    zx_fdc.dirty = 0;
    zxf_kept = 0;
    zxf_nkept = 0;
}
static inline int zx_fdc_is_dsk(const uint8_t *d, uint32_t n)   /* a .dsk's signature */
{
    return n >= 0x100u && (!memcmp(d, "EXTENDED CPC DSK", 16) || !memcmp(d, "MV - CPC", 8));
}
static inline int zx_fdc_is_trd(const uint8_t *d, uint32_t n)   /* a .trd (TR-DOS's mark in track 0's ninth sector) or
                                                                * an .scl (its signature): 1, 2; 0 neither */
{
    if (n >= 9u && !memcmp(d, "SINCLAIR", 8) && n >= 9u + 14u * d[8])
        return 2;
    return n >= 9u * 256u && n % 256u == 0u && d[8u * 256u + 0xE7u] == 0x10u && !zx_fdc_is_dsk(d, n);
}
static inline void zx_fdc_moved(const uint8_t *img)   /* the disk in, now at another place (the library made room): a
                                                    * read under way goes on from there */
{
    if (!zx_fdc.img)
        return;
    if (zx_fdc.buf && zx_fdc.buf >= zx_fdc.img && zx_fdc.buf < zx_fdc.img + zx_fdc.len)
        zx_fdc.buf = img + (zx_fdc.buf - zx_fdc.img);
    zx_fdc.img = img;
}
static inline int zx_fdc_insert(const uint8_t *img, uint32_t len)
{
    uint32_t t, off = 0x100u, size;
    zx_fdc_eject();
    zx_fdc.wd = 0;
    if (!zx_fdc_is_dsk(img, len) && zx_fdc_is_trd(img, len)) {   /* (the Beta 128's: zxbeta.h reads it) */
        zx_fdc.wd = (uint8_t)zx_fdc_is_trd(img, len);
        zx_fdc.img = img;
        zx_fdc.len = len;
        return 0;
    }
    if (len < 0x100u)
        return -1;
    if (!memcmp(img, "EXTENDED CPC DSK", 16))
        zx_fdc.ext = 1;
    else if (!memcmp(img, "MV - CPC", 8))
        zx_fdc.ext = 0;
    else
        return -1;
    zx_fdc.tracks = img[0x30];
    zx_fdc.sides = img[0x31];
    if (!zx_fdc.tracks || !zx_fdc.sides || zx_fdc.sides > 2u || (uint32_t)zx_fdc.tracks * zx_fdc.sides > ZXF_TRACKS)
        return -1;
    for (t = 0; t < ZXF_TRACKS; t++)
        zx_fdc.toff[t] = 0;
    for (t = 0; t < (uint32_t)zx_fdc.tracks * zx_fdc.sides; t++) {
        size = zx_fdc.ext ? (uint32_t)img[0x34u + t] << 8 : zxf_rd16(img + 0x32);
        if (size && off + 0x100u <= len && !memcmp(img + off, "Track-Info", 10))
            zx_fdc.toff[t] = off;
        off += size;
    }
    zx_fdc.img = img;
    zx_fdc.len = len;
    return 0;
}

/* the track under drive us's head, side h: its Track-Info, or 0 */
static inline const uint8_t *zxf_track(uint32_t h)
{
    uint32_t c = zx_fdc.pcn[0], t;
    if (!zx_fdc.img || c >= zx_fdc.tracks || h >= zx_fdc.sides)
        return 0;
    t = c * zx_fdc.sides + h;
    return zx_fdc.toff[t] ? zx_fdc.img + zx_fdc.toff[t] : 0;
}
/* sector i of a track: its info (C H R N ST1 ST2 length) and its data */
static inline const uint8_t *zxf_sector(const uint8_t *tr, uint32_t i, uint32_t *len)
{
    const uint8_t *s = tr + 0x18u + 8u * i, *d = tr + 0x100u;
    uint32_t k;
    for (k = 0; k < i; k++) {
        const uint8_t *p = tr + 0x18u + 8u * k;
        d += zx_fdc.ext ? zxf_rd16(p + 6) : 128u << (p[3] & 7u);
    }
    *len = zx_fdc.ext ? zxf_rd16(s + 6) : 128u << (s[3] & 7u);
    return d;
}
static inline int zxf_find(uint32_t r)  /* the sector C, R on the track under the head (side hd): it, ready to read */
{
    const uint8_t *tr = zxf_track(zx_fdc.hd);
    uint32_t i, ns = tr ? tr[0x15] : 0u, len;
    for (i = 0; i < ns && i < 29u; i++) {
        const uint8_t *s = tr + 0x18u + 8u * i;
        if (s[0] == zx_fdc.c && s[2] == r) {
            const uint8_t *d = zxf_sector(tr, i, &len), *w;
            if ((uint32_t)(d - zx_fdc.img) + len > zx_fdc.len)
                return 0;
            if (len == ZXF_SEC && (w = zxf_changed(zxf_t(), r)) != 0)
                d = w;                  /* (written since: that copy) */
            zx_fdc.buf = d;
            zx_fdc.blen = len;
            zx_fdc.bpos = 0;
            return 1;
        }
    }
    return 0;
}

static inline void zxf_result(uint32_t st0, uint32_t st1, uint32_t st2)   /* a read-type command's seven bytes */
{
    zx_fdc.res[0] = (uint8_t)(st0 | (uint32_t)zx_fdc.hd << 2 | zx_fdc.us);
    zx_fdc.res[1] = (uint8_t)st1;
    zx_fdc.res[2] = (uint8_t)st2;
    zx_fdc.res[3] = zx_fdc.c;
    zx_fdc.res[4] = zx_fdc.h;
    zx_fdc.res[5] = zx_fdc.r;
    zx_fdc.res[6] = zx_fdc.n;
    zx_fdc.nres = 7;
    zx_fdc.rpos = 0;
    zx_fdc.phase = 2;
}
static inline int zxf_ready(void) { return zx_fdc.us == 0u && zx_fdc.img; }

static inline void zxf_execute(void)
{
    uint32_t op = zx_fdc.cmd[0] & 0x1Fu;
    zx_fdc.log[zx_fdc.logn & 15u] = zx_fdc.cmd[0];
    zx_fdc.us = zx_fdc.cmd[1] & 1u;     /* (drives A and B: the +3's two) */
    zx_fdc.hd = (zx_fdc.cmd[1] >> 2) & 1u;
    zx_fdc.phase = 0;
    switch (op) {
    case 0x03:                          /* SPECIFY */
        break;
    case 0x04: {                        /* SENSE DRIVE STATUS: ST3 */
        uint32_t st3 = (uint32_t)zx_fdc.hd << 2 | zx_fdc.us;
        if (zxf_ready())
            st3 |= 0x20u | (zx_fdc.sides == 2u ? 0x08u : 0u) | (zx_fdc.pcn[0] == 0u ? 0x10u : 0u);   /* (ready, writable) */
        zx_fdc.res[0] = (uint8_t)st3;
        zx_fdc.nres = 1;
        zx_fdc.rpos = 0;
        zx_fdc.phase = 2;
        break;
    }
    case 0x07:                          /* RECALIBRATE */
    case 0x0F:                          /* SEEK */
        zx_fdc.pcn[zx_fdc.us] = op == 0x07u ? 0u : zx_fdc.cmd[2];
        zx_fdc.intr = 1;
        zx_fdc.ius = zx_fdc.us;
        zx_fdc.ist0 = (uint8_t)(0x20u | (uint32_t)zx_fdc.hd << 2 | zx_fdc.us | (zx_fdc.us ? 0x48u : 0u));   /* (drive A
                                         * is there, a disk in or not: its head moves; B is not) */
        break;
    case 0x08:                          /* SENSE INTERRUPT STATUS */
        if (zx_fdc.intr) {
            zx_fdc.res[0] = zx_fdc.ist0;
            zx_fdc.res[1] = zx_fdc.pcn[zx_fdc.ius];
            zx_fdc.nres = 2;
            zx_fdc.intr = 0;
        } else {
            zx_fdc.res[0] = 0x80u;
            zx_fdc.nres = 1;
        }
        zx_fdc.rpos = 0;
        zx_fdc.phase = 2;
        break;
    case 0x0A: {                        /* READ ID: the next sector passing under the head */
        const uint8_t *tr = zxf_ready() ? zxf_track(zx_fdc.hd) : 0;
        uint32_t ns = tr ? tr[0x15] : 0u;
        if (!zxf_ready()) {
            zxf_result(0x48u, 0, 0);
            break;
        }
        if (!ns) {
            zxf_result(0x40u, 0x01u, 0);    /* (no address mark: unformatted) */
            break;
        }
        {
            const uint8_t *s = tr + 0x18u + 8u * (zx_fdc.rot++ % (ns > 29u ? 29u : ns));
            zx_fdc.c = s[0]; zx_fdc.h = s[1]; zx_fdc.r = s[2]; zx_fdc.n = s[3];
        }
        zxf_result(0, 0, 0);
        break;
    }
    case 0x02:                          /* READ TRACK */
    case 0x06:                          /* READ DATA */
    case 0x0C:                          /* READ DELETED DATA */
        zx_fdc.c = zx_fdc.cmd[2]; zx_fdc.h = zx_fdc.cmd[3]; zx_fdc.r = zx_fdc.cmd[4]; zx_fdc.n = zx_fdc.cmd[5];
        zx_fdc.eot = zx_fdc.cmd[6];
        if (!zxf_ready()) {
            zxf_result(0x48u, 0, 0);
            break;
        }
        if (!zxf_find(zx_fdc.r)) {
            zxf_result(0x40u, 0x04u, 0);    /* (NO DATA: no such sector) */
            break;
        }
        zx_fdc.phase = 1;
        break;
    case 0x05:                          /* WRITE DATA, WRITE DELETED DATA: the CPU's bytes into the sector (its 512, kept
                                         * over the image: zxf_store) */
    case 0x09:
        zx_fdc.c = zx_fdc.cmd[2]; zx_fdc.h = zx_fdc.cmd[3]; zx_fdc.r = zx_fdc.cmd[4]; zx_fdc.n = zx_fdc.cmd[5];
        zx_fdc.eot = zx_fdc.cmd[6];
        if (!zxf_ready()) {
            zxf_result(0x48u, 0, 0);
            break;
        }
        if (!zxf_find(zx_fdc.r) || zx_fdc.blen != ZXF_SEC) {
            zxf_result(0x40u, 0x04u, 0);    /* (NO DATA: no such sector of 512) */
            break;
        }
        zx_fdc.bpos = 0;
        zx_fdc.phase = 3;
        break;
    case 0x0D:                          /* FORMAT TRACK: N SC GPL D; the sectors' IDs from the CPU, each sector of the
                                         * track the image has filled with D (the image's layout kept) */
        zx_fdc.n = zx_fdc.cmd[2];
        zx_fdc.fmt_sc = zx_fdc.cmd[3];
        zx_fdc.fmt_d = zx_fdc.cmd[5];
        zx_fdc.fmt_k = 0;
        zx_fdc.c = (uint8_t)zx_fdc.pcn[0];
        if (!zxf_ready() || !zxf_track(zx_fdc.hd)) {
            zxf_result(zxf_ready() ? 0x40u : 0x48u, zxf_ready() ? 0x02u : 0u, 0);
            break;
        }
        zx_fdc.bpos = 0;
        zx_fdc.phase = 4;
        break;
    default:                            /* (invalid) */
        zx_fdc.res[0] = 0x80u;
        zx_fdc.nres = 1;
        zx_fdc.rpos = 0;
        zx_fdc.phase = 2;
        break;
    }
}

static inline uint8_t zx_fdc_msr(void)
{
    if (zx_fdc.phase == 1)
        return 0xF0u;                   /* (RQM, DIO: to the CPU, EXM, CB) */
    if (zx_fdc.phase == 3 || zx_fdc.phase == 4)
        return 0xB0u;                   /* (RQM, EXM, CB: from the CPU) */
    if (zx_fdc.phase == 2)
        return 0xD0u;                   /* (RQM, DIO, CB) */
    return zx_fdc.ncmd ? 0x90u : 0x80u;
}
static inline uint8_t zx_fdc_rd(void)
{
    uint8_t v = 0xFFu;
    if (zx_fdc.phase == 1) {
        v = zx_fdc.buf[zx_fdc.bpos++];
        if (zx_fdc.bpos >= zx_fdc.blen) {   /* the sector done: the next, or the end at EOT */
            if (zx_fdc.r >= zx_fdc.eot) {
                zx_fdc.c++;             /* (no TC: the read runs off EOT, END OF CYLINDER) */
                zx_fdc.r = 1;
                zxf_result(0x40u, 0x80u, 0);
            } else if (!zxf_find(++zx_fdc.r))
                zxf_result(0x40u, 0x04u, 0);
        }
    } else if (zx_fdc.phase == 2) {
        v = zx_fdc.res[zx_fdc.rpos++];
        if (zx_fdc.rpos >= zx_fdc.nres)
            zx_fdc.phase = 0;
    }
    return v;
}
static inline void zx_fdc_wr(uint8_t v)
{
    static const uint8_t LEN[32] = {1, 1, 9, 3, 2, 9, 9, 2, 1, 9, 2, 1, 9, 6, 1, 3,
                                    1, 9, 1, 1, 1, 1, 1, 1, 1, 9, 1, 1, 1, 9, 1, 1};
    if (zx_fdc.phase == 3) {            /* a sector's byte; the sector done: kept, the next or the end at EOT */
        zx_fdc.wbuf[zx_fdc.bpos++] = v;
        if (zx_fdc.bpos >= ZXF_SEC) {
            if (zxf_store(zxf_t(), zx_fdc.r, zx_fdc.n, zx_fdc.wbuf)) {
                zxf_result(0x40u, 0x10u, 0);   /* (no room for more changes: OVERRUN, the app writes them first) */
                return;
            }
            if (zx_fdc.r >= zx_fdc.eot) {
                zx_fdc.c++;
                zx_fdc.r = 1;
                zxf_result(0x40u, 0x80u, 0);
            } else if (!zxf_find(++zx_fdc.r) || zx_fdc.blen != ZXF_SEC)
                zxf_result(0x40u, 0x04u, 0);
            else
                zx_fdc.bpos = 0;
        }
        return;
    }
    if (zx_fdc.phase == 4) {            /* FORMAT's IDs: C H R N a sector; its sector filled */
        zx_fdc.cmd[zx_fdc.bpos++] = v;
        if (zx_fdc.bpos >= 4u) {         /* (the image's k-th sector of the track filled, whatever its ID sent) */
            const uint8_t *tr = zxf_track(zx_fdc.hd);
            uint32_t ns = tr ? tr[0x15] : 0u, r;
            zx_fdc.bpos = 0;
            memset(zx_fdc.wbuf, zx_fdc.fmt_d, ZXF_SEC);
            if (zx_fdc.fmt_k < ns && zx_fdc.fmt_k < 29u) {
                r = tr[0x18u + 8u * zx_fdc.fmt_k + 2u];
                zx_fdc.r = (uint8_t)r;
                if (zxf_find(r) && zx_fdc.blen == ZXF_SEC && zxf_store(zxf_t(), r, zx_fdc.n, zx_fdc.wbuf)) {
                    zxf_result(0x40u, 0x10u, 0);
                    return;
                }
            }
            if (++zx_fdc.fmt_k >= zx_fdc.fmt_sc)
                zxf_result(0, 0, 0);
        }
        return;
    }
    if (zx_fdc.phase != 0)
        return;                         /* (not while it gives data or results) */
    if (!zx_fdc.ncmd)
        zx_fdc.want = LEN[v & 0x1Fu];
    zx_fdc.cmd[zx_fdc.ncmd++] = v;
    if (zx_fdc.ncmd >= zx_fdc.want) {
        zx_fdc.ncmd = 0;
        zxf_execute();
        zx_fdc.logr[zx_fdc.logn++ & 15u] = zx_fdc.phase == 2 ? zx_fdc.res[0] : zx_fdc.phase == 1 ? 0xEEu : zx_fdc.ist0;
    }
}
