/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxdos.h: ZX/FM's own +3DOS, its disk side (specs/rom.md, the +2A / +3), written from the +3's documented formats.
 * Drive A is the controller's disk (zxfdc.h: its image with the sectors written over it), read and written here a
 * sector at a time (no controller commands). Its CP/M filesystem: the disk's spec in track 0's first sector (type 0 or
 * 3, sides, tracks, sectors, their size, reserved tracks, the block size, the directory's blocks; a first sector of
 * another kind: the +3's own, 40 tracks of 9 sectors of 512 from R 1, a reserved track, 1 KB blocks, 2 of directory;
 * a CPC disk by its sectors' IDs, 0x41 its system format, 0xC1 its data format), records of 128, directory entries of
 * 32 (the user, the name and type with their attribute bits, the extent's number EX, S1, S2, its records RC, 16 block
 * numbers of 8 bits: up to 255 blocks, 64 entries), a file's first 128 bytes its header ("PLUS3DOS", 1A, issue 1,
 * version 0, the file's length with the header, the +3 BASIC header at 15: type, length, two parameters; at 127 the
 * sum of the 127 before it). Only user 0's files are seen.
 *   zd_mount()                 the disk's format and directory read: 0, or a +3DOS error (ZD_*)
 *   zd_name(s, n, nm, &drv)    a file name as typed ("a:name.ext"): its 11 characters, its drive (0 none given)
 *   zd_open(nm, &f)            a file's extents, its length; zd_get(&f, off, n, a) its bytes into memory at a
 *   zd_hdr(&f, h)              its header's +3 BASIC part (type, length, param 1, param 2): 0, or -1 none
 *   zd_put_begin(nm, hdr, len, src, from)   a file written: the old one of that name kept as .BAK; zd_put_step() goes
 *                              on (1 more to do: a frame, the app keeps the 16 sectors waiting; 0 done; -error)
 *   zd_erase(nm), zd_rename(a, b), zd_free_k(), zd_cat(...)
 * Writes go into the controller's RAM (zxf_store); the app keeps them in the library when 16 wait: a long write waits
 * a frame for that (zd_put_step returns 1). */

enum { ZD_NOTREADY = 0, ZD_WPROT = 1, ZD_UNRECOG = 6, ZD_UNKNOWN = 7, ZD_BADNAME = 20, ZD_BADPARAM = 21,
       ZD_NODRIVE = 22, ZD_NOFILE = 23, ZD_EXISTS = 24, ZD_EOF = 25, ZD_FULL = 26, ZD_DIRFULL = 27, ZD_READONLY = 28,
       ZD_NOTOPEN = 29, ZD_ACCESS = 30, ZD_RENAME = 31, ZD_EXTENT = 32, ZD_TOOBIG = 34, ZD_NOBOOT = 35, ZD_INUSE = 36 };
static const char *const ZD_MSG[37] = {
    "Drive not ready", "Disk is write protected", "Seek fail", "CRC data error", "No data", "Missing address mark",
    "Unrecognised disk format", "Unknown disk error", "Disk changed whilst file was open", "Unsuitable media for drive",
    "?", "?", "?", "?", "?", "?", "?", "?", "?", "?",
    "Bad filename", "Bad parameter", "Drive not found", "File not found", "File already exists", "End of file",
    "Disk full", "Directory full", "Read-only file", "File number not open", "Access denied",
    "Cannot rename between drives", "Extent missing", "Uncached", "File too big", "Disk not bootable", "Drive in use"};

#define ZD_DIRS 64u                     /* (directory entries at most) */
#define ZD_WAIT 16u                     /* (sectors waiting in the controller's RAM: past this, a write waits a frame) */
typedef struct {
    uint8_t sides, alt, tracks, sectors, first, psh, off, bsh, dirblk, exm;
    uint16_t spt, dsm, drm, bls;        /* records a track; blocks less one; entries less one; a block's bytes */
} zd_fmt_t;
typedef struct {
    uint8_t ent[16], n;                 /* its directory entries in extent order */
    uint32_t len;                       /* its records' bytes (128 a record) */
} zd_file_t;
static struct {
    zd_fmt_t f;
    uint8_t mounted;
    uint8_t dir[ZD_DIRS * 32u];
    uint8_t sec[512];
    uint8_t def;                        /* the default drive of LOAD and SAVE: 'A', 'M' or 'T' */
    struct {                            /* a write under way (SAVE, COPY) */
        uint8_t on, copied, nm[11], hdr[128];
        uint32_t waits;                 /* (frames waited for room) */
        uint8_t blk[192];
        uint32_t nblk, len, src, sec, nsec;
        zd_file_t from;                 /* COPY's source (from.n 0: memory at src) */
    } w;
} zd;

static uint32_t zd_imgtrack(uint32_t lt)   /* a track of the format's (from the disk's start) to the image's track */
{
    uint32_t is = zx_fdc.sides ? zx_fdc.sides : 1u;
    if (zd.f.sides < 2u)
        return lt * is;                 /* (one side: side 0) */
    if (zd.f.alt == 2u)                 /* (both sides one after the other: side 1 backwards) */
        return lt < zd.f.tracks ? lt * 2u : (2u * zd.f.tracks - 1u - lt) * 2u + 1u;
    return lt;                          /* (the sides alternate: cylinder * 2 + side) */
}
static const uint8_t *zd_sector(uint32_t t, uint32_t r)   /* sector R of image track t as the disk has it now (0 none) */
{
    const uint8_t *w = zxf_changed(t, r);
    uint32_t p;
    if (w)
        return w;
    if (!zx_fdc.img)
        return 0;
    p = zxf_place(zx_fdc.img, zx_fdc.len, t, r);
    return p ? zx_fdc.img + p : 0;
}
static void zd_place(uint32_t rec, uint32_t *t, uint32_t *r, uint32_t *off)   /* record rec of the disk (from the
                                                                                 * reserved tracks' end) */
{
    uint32_t lt = zd.f.off + rec / zd.f.spt, s = (rec % zd.f.spt) >> zd.f.psh;
    *t = zd_imgtrack(lt);
    *r = zd.f.first + s;
    *off = (rec & ((1u << zd.f.psh) - 1u)) * 128u;
}
static const uint8_t *zd_rec(uint32_t rec)
{
    uint32_t t, r, o;
    const uint8_t *s;
    zd_place(rec, &t, &r, &o);
    s = zd_sector(t, r);
    return s ? s + o : 0;
}
static int zd_sec_store(uint32_t rec)   /* zd.sec (holding rec's sector, changed) stored over the disk */
{
    uint32_t t, r, o;
    zd_place(rec, &t, &r, &o);
    return zxf_store(t, r, 2, zd.sec) ? ZD_UNKNOWN : 0;
}
static int zd_dir_store(void)           /* the directory's records written back (a sector at a time) */
{
    uint32_t n = (zd.f.drm + 1u) / 4u, rec, per = 1u << zd.f.psh, k;
    for (rec = 0; rec < n; rec += per) {
        const uint8_t *s;
        uint32_t t, r, o;
        zd_place(rec, &t, &r, &o);
        s = zd_sector(t, r);
        if (!s)
            return ZD_UNKNOWN;
        memcpy(zd.sec, s, 512);
        for (k = 0; k < per && rec + k < n; k++)
            memcpy(zd.sec + k * 128u, zd.dir + (rec + k) * 128u, 128);
        if (zd_sec_store(rec))
            return ZD_UNKNOWN;
    }
    return 0;
}
static int zd_mount(void)
{
    static const uint8_t P3[8] = {0, 0, 40, 9, 2, 1, 3, 2};   /* (the +3's own format) */
    const uint8_t *s, *spec = P3;
    uint32_t i, n;
    zd.mounted = 0;
    if (!zx_fdc.img)
        return ZD_NOTREADY;
    memset(&zd.f, 0, sizeof zd.f);
    zd.f.first = 1;
    s = zd_sector(0, 1);
    if (!s) {                           /* (no R 1: a CPC disk, by its sectors' IDs) */
        static const uint8_t CPC[8] = {0, 0, 40, 9, 2, 0, 3, 2};
        spec = CPC;
        if (zd_sector(0, 0xC1))
            zd.f.first = 0xC1;
        else if (zd_sector(0, 0x41))
            zd.f.first = 0x41;
        else
            return ZD_UNRECOG;
    } else if ((s[0] == 0 || s[0] == 3) && s[1] <= 2u && s[2] && s[3] && s[4] == 2u && s[6] >= 1u && s[6] <= 4u && s[7])
        spec = s;
    zd.f.sides = spec[1] ? 2 : 1;
    zd.f.alt = spec[1];
    zd.f.tracks = spec[2];
    zd.f.sectors = spec[3];
    zd.f.psh = spec[4];
    zd.f.off = (uint8_t)(zd.f.first == 0x41 ? 2u : spec[5]);
    zd.f.bsh = spec[6];
    zd.f.dirblk = spec[7];
    zd.f.spt = (uint16_t)(zd.f.sectors << zd.f.psh);
    zd.f.bls = (uint16_t)(128u << zd.f.bsh);
    n = ((uint32_t)zd.f.tracks * zd.f.sides - zd.f.off) * zd.f.spt / (1u << zd.f.bsh);
    if (n < 2u || n - 1u > 255u || zd.f.off >= (uint32_t)zd.f.tracks * zd.f.sides)
        return ZD_UNRECOG;              /* (8-bit block numbers only) */
    zd.f.dsm = (uint16_t)(n - 1u);
    zd.f.drm = (uint16_t)((uint32_t)zd.f.dirblk * zd.f.bls / 32u - 1u);
    zd.f.exm = (uint8_t)(16u * zd.f.bls / 16384u - 1u);
    if (zd.f.drm + 1u > ZD_DIRS)
        return ZD_UNRECOG;
    for (i = 0; i < (zd.f.drm + 1u) / 4u; i++) {
        const uint8_t *p = zd_rec(i);
        if (!p)
            return ZD_UNKNOWN;
        memcpy(zd.dir + i * 128u, p, 128);
    }
    zd.mounted = 1;
    return 0;
}

/* names: 11 characters, the name's 8 and the type's 3, capitals, '?' any (from '*'); the drive given, or 0 */
static int zd_name(const uint8_t *s, uint32_t n, uint8_t *nm, uint32_t *drv)
{
    uint32_t i = 0, k = 0, ext = 0;
    *drv = 0;
    if (n >= 2u && s[1] == ':') {
        *drv = s[0] >= 'a' && s[0] <= 'z' ? s[0] - 32u : s[0];
        i = 2;
    }
    memset(nm, ' ', 11);
    for (; i < n; i++) {
        uint32_t c = s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32u : s[i];
        if (c == '.') {
            if (ext) return ZD_BADNAME;
            ext = 1;
            k = 8;
            continue;
        }
        if (c == '*') {                 /* (the rest of the name or the type: any) */
            for (; k < (ext ? 11u : 8u); k++) nm[k] = '?';
            continue;
        }
        if (c <= ' ' || c >= 127u || c == ',' || c == ';' || c == ':' || c == '=' || c == '<' || c == '>' ||
            c == '[' || c == ']' || c == '|')
            return ZD_BADNAME;
        if (k >= (ext ? 11u : 8u))
            return ZD_BADNAME;
        nm[k++] = (uint8_t)c;
    }
    return 0;
}
static int zd_match(const uint8_t *e, const uint8_t *nm)   /* a directory entry of user 0 named nm ('?' any) */
{
    uint32_t i;
    if (e[0] != 0)
        return 0;
    for (i = 0; i < 11u; i++)
        if (nm[i] != '?' && (e[1u + i] & 0x7Fu) != nm[i])
            return 0;
    return 1;
}
static uint32_t zd_ext(const uint8_t *e) { return ((uint32_t)e[14] << 5 | (e[12] & 31u)) >> (zd.f.exm == 0 ? 0 : zd.f.exm == 1 ? 1 : zd.f.exm == 3 ? 2 : 3); }
static uint32_t zd_rpe(void) { return 16u << zd.f.bsh; }   /* (records an entry holds: 16 blocks) */
static int zd_open(const uint8_t *nm, zd_file_t *f)   /* the file named nm (no '?'): its entries in extent order */
{
    uint32_t i, k, best;
    memset(f, 0, sizeof *f);
    for (k = 0; k < 16u; k++) {         /* (extent k's entry, if there) */
        best = 0xFFu;
        for (i = 0; i <= zd.f.drm; i++)
            if (zd_match(zd.dir + i * 32u, nm) && zd_ext(zd.dir + i * 32u) == k)
                best = i;
        if (best == 0xFFu)
            break;
        f->ent[f->n++] = (uint8_t)best;
    }
    if (!f->n)
        return ZD_NOFILE;
    {
        const uint8_t *e = zd.dir + f->ent[f->n - 1u] * 32u;
        f->len = ((f->n - 1u) * zd_rpe() + (uint32_t)(e[12] & zd.f.exm) * 128u + e[15]) * 128u;
    }
    return 0;
}
static const uint8_t *zd_frec(const zd_file_t *f, uint32_t rec)   /* the file's record rec (0: past its end) */
{
    uint32_t rpb = 1u << zd.f.bsh, k = rec / zd_rpe(), b;
    if (k >= f->n || rec * 128u >= f->len)
        return 0;
    b = zd.dir[f->ent[k] * 32u + 16u + (rec % zd_rpe()) / rpb];
    if (!b || b > zd.f.dsm)
        return 0;
    return zd_rec(b * rpb + rec % rpb);
}
static int zd_get(const zd_file_t *f, uint32_t off, uint32_t n, uint32_t a)   /* n bytes from off into memory at a */
{
    while (n) {
        const uint8_t *p = zd_frec(f, off / 128u);
        uint32_t o = off % 128u, k = 128u - o < n ? 128u - o : n, i;
        if (!p)
            return ZD_EOF;
        for (i = 0; i < k; i++)
            zo_po(a + i, p[o + i]);
        a += k; off += k; n -= k;
    }
    return 0;
}
static int zd_hdr(const zd_file_t *f, uint8_t *h)   /* the file's header: its first 128 bytes (0), or -1 none */
{
    const uint8_t *p = zd_frec(f, 0);
    uint32_t i, sum = 0;
    if (!p || memcmp(p, "PLUS3DOS\x1A", 9))
        return -1;
    for (i = 0; i < 127u; i++)
        sum += p[i];
    if ((sum & 0xFFu) != p[127])
        return -1;
    memcpy(h, p, 128);
    return 0;
}
static void zd_used(uint8_t *map)       /* the blocks taken: the directory's and every entry's (a bit each) */
{
    uint32_t i, k;
    memset(map, 0, 32);
    for (i = 0; i < zd.f.dirblk; i++)
        map[i >> 3] |= (uint8_t)(1u << (i & 7u));
    for (i = 0; i <= zd.f.drm; i++) {
        const uint8_t *e = zd.dir + i * 32u;
        if (e[0] == 0xE5u || e[0] > 15u)
            continue;
        for (k = 0; k < 16u; k++)
            if (e[16u + k] && e[16u + k] <= zd.f.dsm)
                map[e[16u + k] >> 3] |= (uint8_t)(1u << (e[16u + k] & 7u));
    }
}
static uint32_t zd_free_k(void)         /* the room left, in KB */
{
    uint8_t map[32];
    uint32_t i, n = 0;
    zd_used(map);
    for (i = 0; i <= zd.f.dsm; i++)
        if (!(map[i >> 3] & (1u << (i & 7u))))
            n++;
    return n * zd.f.bls / 1024u;
}
static void zd_drop(const uint8_t *nm)  /* every entry of nm gone (the directory in RAM) */
{
    uint32_t i;
    for (i = 0; i <= zd.f.drm; i++)
        if (zd_match(zd.dir + i * 32u, nm))
            zd.dir[i * 32u] = 0xE5;
}
static int zd_erase(const uint8_t *nm)  /* ERASE: the file(s) gone */
{
    uint32_t i, n = 0;
    for (i = 0; i <= zd.f.drm; i++)
        if (zd_match(zd.dir + i * 32u, nm)) {
            if (zd.dir[i * 32u + 9u] & 0x80u) return ZD_READONLY;
            n++;
        }
    if (!n)
        return ZD_NOFILE;
    zd_drop(nm);
    return zd_dir_store();
}
static int zd_rename(const uint8_t *from, const uint8_t *to)   /* MOVE: the file renamed (its attribute bits kept) */
{
    zd_file_t f;
    uint32_t i, k;
    if (zd_open(from, &f))
        return ZD_NOFILE;
    for (i = 0; i <= zd.f.drm; i++)
        if (zd_match(zd.dir + i * 32u, to))
            return ZD_EXISTS;
    for (i = 0; i < f.n; i++)
        for (k = 0; k < 11u; k++)
            zd.dir[f.ent[i] * 32u + 1u + k] = (uint8_t)((zd.dir[f.ent[i] * 32u + 1u + k] & 0x80u) | to[k]);
    return zd_dir_store();
}

/* a file written: SAVE's (its header and the bytes at src in memory) or COPY's (the bytes of zd.w.from). The blocks
 * taken first, the data a sector at a time (zd_put_step), the directory last; the old file of that name kept as
 * .BAK (an older .BAK gone), as +3DOS does */
static int zd_put_begin(const uint8_t *nm, const uint8_t *hdr, uint32_t len, uint32_t src, const zd_file_t *from)
{
    uint8_t map[32], bak[11];
    uint32_t need, i, b, ents = 0, sum = 0;
    zd_file_t old;
    memset(&zd.w, 0, sizeof zd.w);
    memcpy(zd.w.nm, nm, 11);
    if (hdr) {                          /* (SAVE: the header made here) */
        memcpy(zd.w.hdr, "PLUS3DOS\x1A\x01\x00", 11);
        zd.w.hdr[11] = (uint8_t)(len + 128u); zd.w.hdr[12] = (uint8_t)((len + 128u) >> 8);
        zd.w.hdr[13] = (uint8_t)((len + 128u) >> 16); zd.w.hdr[14] = 0;
        memcpy(zd.w.hdr + 15, hdr, 7);
        for (i = 0; i < 127u; i++)
            sum += zd.w.hdr[i];
        zd.w.hdr[127] = (uint8_t)sum;
        zd.w.len = len + 128u;
    } else {
        zd.w.from = *from;
        zd.w.len = from->len;
    }
    zd.w.src = src;
    if (!zd_open(nm, &old)) {           /* (the old one: name.BAK) */
        memcpy(bak, nm, 8);
        memcpy(bak + 8, "BAK", 3);
        if (zd.dir[old.ent[0] * 32u + 9u] & 0x80u)
            return ZD_READONLY;
        zd_drop(bak);
        for (i = 0; i < old.n; i++)
            memcpy(zd.dir + old.ent[i] * 32u + 1u, bak, 11);
    }
    need = (zd.w.len + zd.f.bls - 1u) / zd.f.bls;
    if (!need)
        need = 1;
    if (need > sizeof zd.w.blk)
        return ZD_TOOBIG;
    zd_used(map);
    for (b = 0; b <= zd.f.dsm && zd.w.nblk < need; b++)
        if (!(map[b >> 3] & (1u << (b & 7u))))
            zd.w.blk[zd.w.nblk++] = (uint8_t)b;
    if (zd.w.nblk < need)
        return ZD_FULL;
    for (i = 0; i <= zd.f.drm; i++)
        if (zd.dir[i * 32u] == 0xE5u)
            ents++;
    if (ents < (need + 15u) / 16u)
        return ZD_DIRFULL;
    zd.w.nsec = (zd.w.len + 511u) / 512u;
    zd.w.on = 1;
    return 0;
}
static int zd_put_step(void)            /* 1 more to do (a frame first), 0 done, or -error */
{
    uint32_t per = 1u << zd.f.psh, rpb = 1u << zd.f.bsh;
    while (zd.w.sec < zd.w.nsec) {
        uint32_t rec0 = zd.w.sec * per, b = zd.w.blk[rec0 / rpb], rec = b * rpb + rec0 % rpb, k, i;
        const uint8_t *s;
        uint32_t t, r, o;
        if (zxf_nram >= ZD_WAIT)
            return 1;
        zd_place(rec, &t, &r, &o);
        s = zd_sector(t, r);
        if (!s) { zd.w.on = 0; return -ZD_UNKNOWN; }
        memset(zd.sec, 0, 512);
        for (k = 0; k < per; k++) {     /* (its records: the header, then the bytes) */
            uint32_t pos = (rec0 + k) * 128u;
            const uint8_t *fr = zd.w.from.n ? zd_frec(&zd.w.from, rec0 + k) : 0;
            for (i = 0; i < 128u && pos + i < zd.w.len; i++)
                zd.sec[k * 128u + i] = zd.w.from.n ? (fr ? fr[i] : 0u)
                                                   : pos + i < 128u ? zd.w.hdr[pos + i] : zo_pk(zd.w.src + pos + i - 128u);
        }
        if (zd_sec_store(rec)) { zd.w.on = 0; return -ZD_UNKNOWN; }
        zd.w.sec++;
    }
    if (zxf_nram + (zd.f.drm + 1u) / 16u > ZXF_CHG)
        return 1;                       /* (room for the directory's sectors) */
    {                                   /* the entries: 16 blocks each */
        uint32_t recs = (zd.w.len + 127u) / 128u, k = 0, i, j;
        for (i = 0; i <= zd.f.drm && k * 16u < zd.w.nblk; i++) {
            uint8_t *e = zd.dir + i * 32u;
            uint32_t r;
            if (e[0] != 0xE5u)
                continue;
            memset(e, 0, 32);
            memcpy(e + 1, zd.w.nm, 11);
            r = recs > k * zd_rpe() ? recs - k * zd_rpe() : 0u;
            if (r > zd_rpe()) r = zd_rpe();
            e[12] = (uint8_t)((k * (zd.f.exm + 1u) + (r ? (r - 1u) / 128u : 0u)) & 31u);
            e[14] = (uint8_t)((k * (zd.f.exm + 1u)) >> 5);
            e[15] = (uint8_t)(r ? r - ((r - 1u) / 128u) * 128u : 0u);
            for (j = 0; j < 16u && k * 16u + j < zd.w.nblk; j++)
                e[16u + j] = zd.w.blk[k * 16u + j];
            k++;
        }
    }
    zd.w.on = 0;
    return zd_dir_store() ? -ZD_UNKNOWN : 0;
}

#if ZX_PAGES >= 12
/* ------------------------------------------------------------------------------------ +3DOS's calls (ROM 2) --- */
/* The jump table at 0100h in ROM 2 (ZX/FM's ROM puts a hand-over at each entry, ZT_DOS: zd_call), the routines as the
 * +3 manual documents them (part 27 of chapter 8): carry set done, else A the error; the registers it names as
 * results. Files 0-15 on drive A, opened, read and written through the controller's disk as zxdos.h's first half does;
 * C000h-FFFFh is the page in C (B for the DD routines) for the bytes read and written, 8000h page 2, 4000h page 5;
 * the header's 8 bytes (DOS REF HEAD) and the XDPB (DOS REF XDPB) in page 7 at FF00h / FFC0h. A write that fills the
 * controller's RAM waits in DOSW (ZT_DOSW: the time going on, the app keeping the sectors) and goes on. The DD
 * routines are the controller's: a sector read or written in C, DD L READ / WRITE's commands to the controller itself.
 * Not done: drive B, M: (the RAM disk is BASIC's), DOS OPEN DRIVE; ALERT is never called (errors are returned). */
#define ZD_FILES 16u
#define ZD_HDRAT 0x3F00u                /* (page 7: the header data, 8 bytes a file) */
#define ZD_XDPBAT 0x3FC0u               /* (page 7: the XDPB) */
typedef struct {
    uint8_t open, access, wr, hdr, changed;
    uint8_t nm[11];
    uint8_t blk[180];
    uint32_t nblk, pos, len;
} zd_fh_t;
static zd_fh_t zd_fh[ZD_FILES];
static struct { uint8_t on, b, c, k; uint32_t left, a; } zd_pend;   /* (a call waiting for room: k the routine) */
static uint32_t zd_up(uint32_t c) { return c >= 'a' && c <= 'z' ? c - 32u : c; }
static uint8_t zd_dosdef = 'A';

static uint8_t *zd_mem(uint32_t a, uint32_t page)   /* address a with page 'page' at C000h (0: the ROM) */
{
    a &= 0xFFFFu;
    if (a >= 0xC000u) return zx_mem[ZX_PI[page & 7u]] + (a - 0xC000u);
    if (a >= 0x8000u) return zx_mem[ZX_PI[2]] + (a - 0x8000u);
    if (a >= 0x4000u) return zx_mem[ZX_PI[5]] + (a - 0x4000u);
    return 0;
}
static int zd_fname(uint32_t a, uint8_t *nm, int wild)   /* a name in memory, FFh at its end (a drive and a user first:
                                                           * "A:", "0A:" ...) */
{
    uint8_t s[24];
    uint32_t n = 0, drv, i;
    int e;
    while (n < sizeof s && zo_pk(a + n) != 0xFFu) { s[n] = zo_pk(a + n); n++; }
    for (i = 0; i < n && s[i] != ':'; i++) {
    }
    if (i < n) {                        /* (a drive, maybe a user: the drive's letter just before the colon) */
        if (!i || (zd_up(s[i - 1u]) != 'A')) return ZD_NODRIVE;
        memmove(s, s + i - 1u, n - (i - 1u));
        n -= i - 1u;
    }
    e = zd_name(s, n, nm, &drv);
    if (!e && nm[0] == ' ') e = ZD_BADNAME;
    for (i = 0; !e && !wild && i < 11u; i++)
        if (nm[i] == '?') e = ZD_BADNAME;
    return e;
}
static int zd_fh_load(zd_fh_t *h)       /* an open file's blocks from its directory entries */
{
    zd_file_t f;
    uint32_t i, k;
    h->nblk = 0;
    h->len = 0;
    if (zd_open(h->nm, &f)) return 0;
    for (i = 0; i < f.n; i++)
        for (k = 0; k < 16u && h->nblk < sizeof h->blk; k++)
            if (zd.dir[f.ent[i] * 32u + 16u + k])
                h->blk[h->nblk++] = zd.dir[f.ent[i] * 32u + 16u + k];
    h->len = f.len;
    return 0;
}
static int zd_fh_block(zd_fh_t *h, uint32_t bi)   /* the file's block bi there (a free one taken): 0, or the error */
{
    uint8_t map[32];
    uint32_t b, j;
    while (h->nblk <= bi) {
        if (h->nblk >= sizeof h->blk) return ZD_TOOBIG;
        zd_used(map);
        for (j = 0; j < ZD_FILES; j++)  /* (blocks other open files took) */
            if (zd_fh[j].open) {
                uint32_t k;
                for (k = 0; k < zd_fh[j].nblk; k++) map[zd_fh[j].blk[k] >> 3] |= (uint8_t)(1u << (zd_fh[j].blk[k] & 7u));
            }
        for (b = 0; b <= zd.f.dsm && (map[b >> 3] & (1u << (b & 7u))); b++) {
        }
        if (b > zd.f.dsm) return ZD_FULL;
        h->blk[h->nblk++] = (uint8_t)b;
    }
    return 0;
}
static const uint8_t *zd_fh_rec(const zd_fh_t *h, uint32_t rec)
{
    uint32_t rpb = 1u << zd.f.bsh;
    if (rec / rpb >= h->nblk) return 0;
    return zd_rec(h->blk[rec / rpb] * rpb + rec % rpb);
}
static int zd_fh_put(zd_fh_t *h, uint32_t pos, uint8_t v)   /* a byte written at pos (its sector read, changed, kept) */
{
    uint32_t rpb = 1u << zd.f.bsh, rec = pos / 128u, t, r, o;
    const uint8_t *s;
    int e = zd_fh_block(h, rec / rpb);
    if (e) return e;
    zd_place(h->blk[rec / rpb] * rpb + rec % rpb, &t, &r, &o);
    s = zd_sector(t, r);
    if (!s) return ZD_UNKNOWN;
    if (s != zd.sec) memcpy(zd.sec, s, 512);
    zd.sec[o + pos % 128u] = v;
    if (zxf_store(t, r, 2, zd.sec)) return ZD_UNKNOWN;
    h->changed = 1;
    if (pos + 1u > h->len) h->len = pos + 1u;
    return 0;
}
static int zd_fh_close(zd_fh_t *h)      /* its header and directory entries written (a file written to) */
{
    uint8_t *hd = zx_mem[ZX_PI[7]] + ZD_HDRAT + 8u * (uint32_t)(h - zd_fh);
    uint32_t i, k, recs, len = h->len;
    if (!h->open) return ZD_NOTOPEN;
    h->open = 0;
    if (!h->wr || !h->changed) return 0;
    if ((i = (uint32_t)zd_mount()) != 0) return (int)i;
    if (h->hdr) {                       /* (the header: PLUS3DOS, the length, the header data, its sum) */
        uint8_t b[128];
        uint32_t sum = 0;
        memset(b, 0, sizeof b);
        memcpy(b, "PLUS3DOS\x1A\x01\x00", 11);
        b[11] = (uint8_t)len; b[12] = (uint8_t)(len >> 8); b[13] = (uint8_t)(len >> 16);
        memcpy(b + 15, hd, 8);
        for (i = 0; i < 127u; i++) sum += b[i];
        b[127] = (uint8_t)sum;
        for (i = 0; i < 128u; i++) {
            int e = zd_fh_put(h, i, b[i]);
            if (e) return e;
        }
        h->len = len;
    }
    zd_drop(h->nm);
    recs = (len + 127u) / 128u;
    for (i = 0, k = 0; i <= zd.f.drm && k * 16u < h->nblk; i++) {
        uint8_t *e = zd.dir + i * 32u;
        uint32_t r, j;
        if (e[0] != 0xE5u) continue;
        memset(e, 0, 32);
        memcpy(e + 1, h->nm, 11);
        r = recs > k * zd_rpe() ? recs - k * zd_rpe() : 0u;
        if (r > zd_rpe()) r = zd_rpe();
        e[12] = (uint8_t)((k * (zd.f.exm + 1u) + (r ? (r - 1u) / 128u : 0u)) & 31u);
        e[14] = (uint8_t)((k * (zd.f.exm + 1u)) >> 5);
        e[15] = (uint8_t)(r ? r - ((r - 1u) / 128u) * 128u : 0u);
        for (j = 0; j < 16u && k * 16u + j < h->nblk; j++) e[16u + j] = h->blk[k * 16u + j];
        k++;
    }
    if (k * 16u < h->nblk) return ZD_DIRFULL;
    return zd_dir_store();
}
static void zd_xdpb(uint8_t *x)         /* the disk's XDPB (27 bytes, the manual's layout) */
{
    uint32_t ss = 128u << zd.f.psh;
    memset(x, 0, 27);
    x[0] = (uint8_t)zd.f.spt; x[1] = (uint8_t)(zd.f.spt >> 8);
    x[2] = zd.f.bsh; x[3] = (uint8_t)((1u << zd.f.bsh) - 1u); x[4] = zd.f.exm;
    x[5] = (uint8_t)zd.f.dsm; x[6] = (uint8_t)(zd.f.dsm >> 8);
    x[7] = (uint8_t)zd.f.drm; x[8] = (uint8_t)(zd.f.drm >> 8);
    x[9] = (uint8_t)(0xFF00u >> zd.f.dirblk); x[10] = 0;
    x[11] = (uint8_t)((zd.f.drm + 1u) / 4u); x[12] = 0;
    x[13] = zd.f.off; x[14] = 0;
    x[15] = zd.f.psh; x[16] = (uint8_t)((1u << zd.f.psh) - 1u);
    x[17] = zd.f.alt; x[18] = zd.f.tracks; x[19] = zd.f.sectors; x[20] = zd.f.first;
    x[21] = (uint8_t)ss; x[22] = (uint8_t)(ss >> 8);
    x[23] = 0x2A; x[24] = 0x52; x[25] = 0x60; x[26] = 0;
}
static void zd_ok(z80_t *z) { z->af.b.l |= 1u; }
static void zd_err(z80_t *z, int e) { z->af.b.h = (uint8_t)e; z->af.b.l &= (uint8_t)~1u; }
static uint32_t zd_write_on(z80_t *z)   /* DOS WRITE's bytes going on: 1 more (wait for room), 0 done */
{
    zd_fh_t *h = &zd_fh[zd_pend.b & 15u];
    while (zd_pend.left) {
        uint8_t *p = zd_mem(zd_pend.a, zd_pend.c);
        int e;
        if (zxf_nram >= ZXF_CHG - 1u) return 1;
        e = zd_fh_put(h, h->pos, p ? *p : 0u);
        if (e) { zd_pend.on = 0; z->de.w = (uint16_t)zd_pend.left; zd_err(z, e); return 0; }
        h->pos++;
        zd_pend.a++;
        zd_pend.left--;
    }
    zd_pend.on = 0;
    zd_ok(z);
    return 0;
}
/* routine k of the table (0100h + 3k); 0 back to the caller, 1 the write waits (DOSW), else a pc (DOS BOOT) */
static uint32_t zd_call(z80_t *z, uint32_t k)
{
    uint32_t b = z->bc.b.h & 15u, i;
    zd_fh_t *h = &zd_fh[b];
    uint8_t nm[11], nm2[11];
    int e = 0;
    if (k >= 29u && k <= 52u && k != 29u && !zx_fdc.present) { zd_err(z, ZD_NODRIVE); return 0; }
    zd_pend.k = (uint8_t)k;
    if ((k >= 2u && k <= 13u) || (k >= 17u && k <= 19u) || k == 22u || k == 24u || k == 27u) {
        if (!zx_fdc.present) { zd_err(z, ZD_NODRIVE); return 0; }
        if ((k == 2u || k == 3u || (k >= 10u && k <= 13u) || k == 24u || k == 27u || !zd.mounted) && (e = zd_mount()) != 0) {
            zd_err(z, e);           /* (the directory read again for the calls that use it) */
            return 0;
        }
    }
    switch (k) {
    case 0:                             /* DOS INITIALISE: files closed, drive A (M without a disk), user 0 */
        memset(zd_fh, 0, sizeof zd_fh);
        zd_dosdef = zx_fdc.present ? 'A' : 'M';
        zd_ok(z);
        return 0;
    case 1:                             /* DOS VERSION */
        z->de.b.h = 1; z->de.b.l = 0;
        return 0;
    case 2: {                           /* DOS OPEN: B file, C access, D create action, E open action, HL its name */
        zd_file_t f;
        uint32_t exists, cr = z->de.b.h, op = z->de.b.l;
        if (h->open) { zd_err(z, ZD_INUSE); return 0; }
        if ((e = zd_fname(z->hl.w, nm, 0)) != 0) { zd_err(z, e); return 0; }
        for (i = 0; i < ZD_FILES; i++)
            if (zd_fh[i].open && !memcmp(zd_fh[i].nm, nm, 11)) { zd_err(z, ZD_ACCESS); return 0; }
        exists = !zd_open(nm, &f);
        memset(h, 0, sizeof *h);
        memcpy(h->nm, nm, 11);
        h->access = z->bc.b.l;
        h->wr = (z->bc.b.l & 7u) == 2u || (z->bc.b.l & 7u) == 3u;
        if (exists && (op == 1u || op == 2u)) {
            uint8_t hb[128];
            zd_fh_load(h);
            h->hdr = op == 1u && !zd_hdr(&f, hb);
            if (h->hdr) {
                memcpy(zx_mem[ZX_PI[7]] + ZD_HDRAT + 8u * b, hb + 15, 8);
                h->len = hb[11] | (uint32_t)hb[12] << 8 | (uint32_t)hb[13] << 16;
                h->pos = 128;
            }
            h->open = 1;
            z->af.b.l &= (uint8_t)~0x40u;
            zd_ok(z);
            return 0;
        }
        if (exists) {
            if (op == 0u) { zd_err(z, ZD_EXISTS); return 0; }
            if (op == 3u) {             /* (the old one name.BAK) */
                memcpy(nm2, nm, 8);
                memcpy(nm2 + 8, "BAK", 3);
                zd_drop(nm2);
                for (i = 0; i < f.n; i++) memcpy(zd.dir + f.ent[i] * 32u + 1u, nm2, 11);
            } else if (op == 4u)
                zd_drop(nm);
            else { zd_err(z, ZD_BADPARAM); return 0; }
            if ((e = zd_dir_store()) != 0) { zd_err(z, e); return 0; }
        }
        if (cr == 0u) { zd_err(z, ZD_NOFILE); return 0; }
        if (cr > 2u) { zd_err(z, ZD_BADPARAM); return 0; }
        h->hdr = cr == 1u;
        h->pos = h->len = h->hdr ? 128u : 0u;
        h->changed = 1;
        h->wr = 1;
        memset(zx_mem[ZX_PI[7]] + ZD_HDRAT + 8u * b, 0, 8);
        h->open = 1;
        z->af.b.l |= 0x40u;
        zd_ok(z);
        return 0;
    }
    case 3:                             /* DOS CLOSE */
        if ((e = zd_fh_close(h)) != 0) zd_err(z, e); else zd_ok(z);
        return 0;
    case 4:                             /* DOS ABANDON */
        h->open = 0;
        zd_ok(z);
        return 0;
    case 5:                             /* DOS REF HEAD: IX the header data (page 7), zero: none */
        if (!h->open) { zd_err(z, ZD_NOTOPEN); return 0; }
        z->ix.w = (uint16_t)(0xC000u + ZD_HDRAT + 8u * b);
        if (h->hdr) z->af.b.l &= (uint8_t)~0x40u; else z->af.b.l |= 0x40u;
        zd_ok(z);
        return 0;
    case 6: {                           /* DOS READ: C the page, DE bytes (0: 64K), HL where */
        uint32_t n = z->de.w ? z->de.w : 0x10000u, a = z->hl.w;
        if (!h->open) { zd_err(z, ZD_NOTOPEN); return 0; }
        while (n) {
            const uint8_t *r = h->pos < h->len ? zd_fh_rec(h, h->pos / 128u) : 0;
            uint8_t *p;
            if (!r) { z->de.w = (uint16_t)n; zd_err(z, ZD_EOF); return 0; }
            p = zd_mem(a, z->bc.b.l);
            if (p) *p = r[h->pos % 128u];
            h->pos++; a++; n--;
        }
        zd_ok(z);
        return 0;
    }
    case 7:                             /* DOS WRITE: C the page, DE bytes, HL from where */
        if (!h->open || !h->wr) { zd_err(z, ZD_NOTOPEN); return 0; }
        zd_pend.on = 1; zd_pend.b = (uint8_t)b; zd_pend.c = z->bc.b.l;
        zd_pend.left = z->de.w ? z->de.w : 0x10000u;
        zd_pend.a = z->hl.w;
        return zd_write_on(z);
    case 8: {                           /* DOS BYTE READ: C the byte, zero: soft EOF (1Ah) */
        const uint8_t *r = h->open && h->pos < h->len ? zd_fh_rec(h, h->pos / 128u) : 0;
        if (!h->open) { zd_err(z, ZD_NOTOPEN); return 0; }
        if (!r) { zd_err(z, ZD_EOF); return 0; }
        z->bc.b.l = r[h->pos % 128u];
        h->pos++;
        if (z->bc.b.l == 0x1Au) z->af.b.l |= 0x40u; else z->af.b.l &= (uint8_t)~0x40u;
        zd_ok(z);
        return 0;
    }
    case 9:                             /* DOS BYTE WRITE: C the byte */
        if (!h->open || !h->wr) { zd_err(z, ZD_NOTOPEN); return 0; }
        if (zxf_nram >= ZXF_CHG - 1u) { zd_pend.on = 2; return 1; }   /* (room first: DOSW comes back here) */
        if ((e = zd_fh_put(h, h->pos, z->bc.b.l)) != 0) { zd_err(z, e); return 0; }
        h->pos++;
        zd_ok(z);
        return 0;
    case 10: {                          /* DOS CATALOG: B entries of 13 (n + 1), DE the buffer (entry 0: the first name
                                         * wanted after), HL the name (wildcards) */
        uint32_t n = z->bc.b.h, buf = z->de.w, got = 0, j, found;
        uint8_t last[11], cand[11], best[11];
        if (n < 2u) { zd_err(z, ZD_BADPARAM); return 0; }
        if ((e = zd_fname(z->hl.w, nm, 1)) != 0) { zd_err(z, e); return 0; }
        for (i = 0; i < 11u; i++) last[i] = zo_pk(buf + i) & 0x7Fu;
        while (got + 1u < n) {          /* (the next name after last, in ASCII order) */
            found = 0;
            for (j = 0; j <= zd.f.drm; j++) {
                const uint8_t *d = zd.dir + j * 32u;
                if (!zd_match(d, nm) || (!(z->bc.b.l & 1u) && (d[10] & 0x80u))) continue;
                for (i = 0; i < 11u; i++) cand[i] = d[1u + i] & 0x7Fu;
                if (memcmp(cand, last, 11) <= 0) continue;
                if (!found || memcmp(cand, best, 11) < 0) { memcpy(best, cand, 11); found = 1; }
            }
            if (!found) break;
            {
                zd_file_t f;
                uint32_t kb = 0, q, m;
                memcpy(last, best, 11);
                if (!zd_open(last, &f))
                    for (q = 0; q < f.n; q++)
                        for (m = 0; m < 16u; m++) if (zd.dir[f.ent[q] * 32u + 16u + m]) kb++;
                kb = kb * zd.f.bls / 1024u;
                got++;
                for (i = 0; i < 11u; i++) zo_po(buf + got * 13u + i, last[i]);
                zo_po(buf + got * 13u + 11u, kb & 0xFFu);
                zo_po(buf + got * 13u + 12u, kb >> 8);
            }
        }
        z->bc.b.h = (uint8_t)got;
        zd_ok(z);
        return 0;
    }
    case 11:                            /* DOS FREE SPACE: HL the KB */
        z->hl.w = (uint16_t)zd_free_k();
        zd_ok(z);
        return 0;
    case 12:                            /* DOS DELETE: HL the name (wildcards) */
        if ((e = zd_fname(z->hl.w, nm, 1)) != 0 || (e = zd_erase(nm)) != 0) zd_err(z, e); else zd_ok(z);
        return 0;
    case 13:                            /* DOS RENAME: HL the old name, DE the new */
        if ((e = zd_fname(z->hl.w, nm, 0)) != 0 || (e = zd_fname(z->de.w, nm2, 0)) != 0 || (e = zd_rename(nm, nm2)) != 0)
            zd_err(z, e);
        else
            zd_ok(z);
        return 0;
    case 14: {                          /* DOS BOOT: track 0's first sector, its sum 3, at FE00h in RAM 4 7 6 3, at FE10h */
        const uint8_t *bs = zx_fdc.present ? zd_sector(0, 1) : 0;
        uint32_t sum = 0;
        for (i = 0; bs && i < 512u; i++) sum += bs[i];
        if (!bs || (sum & 0xFFu) != 3u) { zd_err(z, bs ? ZD_NOBOOT : ZD_NOTREADY); return 0; }
        z->t = zx_out_xip(z->t, 0x7FFDu, 0x03);
        z->t = zx_out_xip(z->t, 0x1FFDu, 0x07);
        for (i = 0; i < 512u; i++) zo_po(0xFE00u + i, bs[i]);
        z->sp.w = 0xFE00u;
        z->iff1 = z->iff2 = 0;
        return 0xFE10u;
    }
    case 15:                            /* DOS SET DRIVE: A the drive, FFh: which */
        if (z->af.b.h != 0xFFu) {
            uint32_t d = zd_up(z->af.b.h);
            if (d != 'A' && d != 'M') { zd_err(z, ZD_NODRIVE); return 0; }
            zd_dosdef = (uint8_t)d;
        }
        z->af.b.h = zd_dosdef;
        zd_ok(z);
        return 0;
    case 16:                            /* DOS SET USER: only 0 */
        if (z->af.b.h != 0xFFu && z->af.b.h != 0u) { zd_err(z, ZD_BADPARAM); return 0; }
        z->af.b.h = 0;
        zd_ok(z);
        return 0;
    case 17: case 19:                   /* DOS GET POSITION, DOS GET EOF: E HL */
        if (!h->open) { zd_err(z, ZD_NOTOPEN); return 0; }
        i = k == 17u ? h->pos : h->len;
        z->de.b.l = (uint8_t)(i >> 16);
        z->hl.w = (uint16_t)i;
        zd_ok(z);
        return 0;
    case 18:                            /* DOS SET POSITION: E HL */
        if (!h->open) { zd_err(z, ZD_NOTOPEN); return 0; }
        h->pos = (uint32_t)z->de.b.l << 16 | z->hl.w;
        zd_ok(z);
        return 0;
    case 20:                            /* DOS GET 1346: the buffers (as the +3 sets them at its start) */
        z->de.w = 0x0020u;
        z->hl.w = 0x2060u;
        return 0;
    case 21: case 22: case 23: case 26: case 28: case 30: case 31: case 32: case 38: case 44: case 47: case 50:
    case 51: case 52:                   /* (SET 1346, FLUSH, SET ACCESS, SET MESSAGE, MAP B, DD INIT / SETUP / SET RETRY /
                                         * TEST UNSUITABLE / ENCODE / L SEEK / the motor: nothing to do here) */
        if (k == 26u || k == 28u || k == 44u) z->hl.w = 0;
        if (k == 52u || k == 51u) z->t = zx_out_xip(z->t, 0x1FFDu, zx.p1ffd & ~8u);
        if (k == 50u) z->t = zx_out_xip(z->t, 0x1FFDu, zx.p1ffd | 8u);
        zd_ok(z);
        return 0;
    case 24: {                          /* DOS SET ATTRIBUTES: D to set, E to clear (bit 0 t3 ... bit 6 f1), HL the name */
        uint32_t j, found = 0;
        if ((e = zd_fname(z->hl.w, nm, 1)) != 0) { zd_err(z, e); return 0; }
        for (j = 0; j <= zd.f.drm; j++) {
            uint8_t *d = zd.dir + j * 32u;
            if (!zd_match(d, nm)) continue;
            found = 1;
            for (i = 0; i < 7u; i++) {  /* (bit i: t3 t2 t1 f4 f3 f2 f1, the bytes 11 10 9 4 3 2 1) */
                static const uint8_t AT[7] = {11, 10, 9, 4, 3, 2, 1};
                if (z->de.b.h & (1u << i)) d[AT[i]] |= 0x80u;
                if (z->de.b.l & (1u << i)) d[AT[i]] &= 0x7Fu;
            }
        }
        if (!found) { zd_err(z, ZD_NOFILE); return 0; }
        if ((e = zd_dir_store()) != 0) zd_err(z, e); else zd_ok(z);
        return 0;
    }
    case 25:                            /* DOS OPEN DRIVE: not here */
        zd_err(z, ZD_BADPARAM);
        return 0;
    case 27:                            /* DOS REF XDPB: IX, page 7 */
        zd_xdpb(zx_mem[ZX_PI[7]] + ZD_XDPBAT);
        z->ix.w = 0xC000u + ZD_XDPBAT;
        zd_ok(z);
        return 0;
    case 29:                            /* DD INTERFACE: carry with the controller */
        if (zx_fdc.present) z->af.b.l |= 1u; else z->af.b.l &= (uint8_t)~1u;
        return 0;
    case 33: case 34: case 35: {        /* DD READ / WRITE / CHECK SECTOR: B the page, C unit, D track, E sector (from 0),
                                         * HL the bytes, IX the XDPB */
        const uint8_t *s;
        uint32_t t, r;
        if (z->bc.b.l & 3u) { zd_err(z, ZD_NOTREADY); return 0; }
        if (zd_mount()) { zd.f.sides = 1; zd.f.first = 1; }
        t = zd_imgtrack(z->de.b.h);
        r = zd.f.first + z->de.b.l;
        s = zd_sector(t, r);
        if (!s) { zd_err(z, 4); return 0; }   /* (No data) */
        if (k == 34u) {
            if (zxf_nram >= ZXF_CHG - 1u) { zd_pend.on = 3; return 1; }
            for (i = 0; i < 512u; i++) { uint8_t *p = zd_mem(z->hl.w + i, z->bc.b.h); zd.sec[i] = p ? *p : 0u; }
            if (zxf_store(t, r, 2, zd.sec)) { zd_err(z, ZD_UNKNOWN); return 0; }
        } else {
            uint32_t same = 1;
            for (i = 0; i < 512u; i++) {
                uint8_t *p = zd_mem(z->hl.w + i, z->bc.b.h);
                if (k == 33u) { if (p) *p = s[i]; }
                else if (p && *p != s[i] && *p != 0xFFu && s[i] != 0xFFu) same = 0;
            }
            if (k == 35u) { if (same) z->af.b.l |= 0x40u; else z->af.b.l &= (uint8_t)~0x40u; }
        }
        zd_ok(z);
        return 0;
    }
    case 36: {                          /* DD FORMAT: the track's sectors filled with E */
        uint32_t t = zd_imgtrack(z->de.b.h), r;
        if (zxf_nram + 10u > ZXF_CHG) { zd_pend.on = 4; return 1; }
        memset(zd.sec, z->de.b.l, 512);
        for (r = 0; r < 256u; r++)
            if (zd_sector(t, r) && zxf_store(t, r, 2, zd.sec)) { zd_err(z, ZD_UNKNOWN); return 0; }
        zd_ok(z);
        return 0;
    }
    case 37:                            /* DD READ ID: A the first sector's number */
        if (zd_mount()) { zd_err(z, ZD_UNRECOG); return 0; }
        z->af.b.h = zd.f.first;
        z->hl.w = 0xC000u + ZD_XDPBAT + 32u;
        zd_ok(z);
        return 0;
    case 39: case 40: case 45: case 46: {   /* DD LOGIN, DD SEL FORMAT, DD L XDPB, DD L DPB: the XDPB at IX */
        uint8_t x[27];
        uint32_t ty = 0;
        if (k == 39u) { if ((e = zd_mount()) != 0) { zd_err(z, e); return 0; } }
        else if (zd_mount()) { zd_err(z, ZD_UNRECOG); return 0; }
        zd_xdpb(x);
        for (i = 0; i < (k == 46u ? 15u : 27u); i++) zo_po(z->ix.w + i, x[i]);
        z->af.b.h = (uint8_t)ty;
        z->de.w = (uint16_t)((zd.f.dsm + 8u) / 8u);
        z->hl.w = 0;
        zd_ok(z);
        return 0;
    }
    case 41:                            /* DD ASK 1: no drive B */
        z->af.b.l &= (uint8_t)~1u;
        return 0;
    case 42:                            /* DD DRIVE STATUS: ST3 */
        z->af.b.h = (uint8_t)((z->bc.b.l & 7u) | (zx_fdc.img && !(z->bc.b.l & 3u) ? 0x20u | (zx_fdc.pcn[0] ? 0u : 0x10u) : 0u));
        return 0;
    case 43:                            /* DD EQUIPMENT: one side, one track */
        z->af.b.h = 0x05;
        return 0;
    case 48: case 49: {                 /* DD L READ / WRITE: HL's block (page, buffer, count, the command's bytes) to the
                                         * controller; HL its results in page 7 */
        uint32_t pb = z->hl.w, page = zo_pk(pb), buf = zo_pk2(pb + 1u), cnt = zo_pk2(pb + 3u), nc = zo_pk(pb + 5u);
        uint8_t *res = zx_mem[ZX_PI[7]] + ZD_XDPBAT + 32u;
        for (i = 0; i < nc && i < 9u; i++) zx_fdc_wr(zo_pk(pb + 6u + i));
        for (i = 0; i < cnt; i++) {
            uint8_t *p = zd_mem(buf + i, page);
            if (zx_fdc.phase == 1u) { uint8_t v = zx_fdc_rd(); if (p) *p = v; }
            else if (zx_fdc.phase == 3u || zx_fdc.phase == 4u) zx_fdc_wr(p ? *p : 0u);
            else break;
        }
        while (zx_fdc.phase == 1u) (void)zx_fdc_rd();
        for (i = 0; i < 7u && zx_fdc.phase == 2u; i++) res[i] = zx_fdc_rd();
        z->hl.w = 0xC000u + ZD_XDPBAT + 32u;
        return 0;
    }
    default:
        zd_err(z, ZD_BADPARAM);
        return 0;
    }
}
static uint32_t zd_wait(z80_t *z)       /* DOSW: a write waiting for room (the time going on, the app keeping the
                                         * sectors waiting): 1 still, 0 done, 2 the call again (zd_pend.k) */
{
    if (zxf_nram >= ZXF_CHG - 1u) { (void)zo_spend(z, 3500); return 1; }
    if (zd_pend.on == 1u) return zd_write_on(z);
    zd_pend.on = 0;
    return 2;
}
#endif
