/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxlib.h: the library in the FM-1's user area: tapes and snapshots kept as they were uploaded (.tap, .tzx, .sna,
 * .z80), each a file of whole 4 KB blocks in a row inside one of the area's two regions, read where it lies
 * (plat_flash_ptr: a tape plays from there, a snapshot loads from there). A file's first 256 B are its header, its
 * bytes follow (from a page's start: copied a word at a time):
 *   0 "ZXFMLIB1"   8 kind (ZXLIB_TAPE ... ZXLIB_PRN)   9..11 0   12 size   16 the bytes' CRC-32   20 seq (the upload's
 *   number: the newest the highest)   24 the name (32 B, 0-padded)   56 the CRC-32 of bytes 0..55   60 live: 0xFF, 0x00
 *   deleted (that byte programmed alone); the numbers little-endian
 * A file is written bytes first, its header last: an upload cut short leaves no file, only blocks no file covers,
 * which count as free whatever they hold (another firmware's data too) and are erased before they are written. A
 * file replacing one of its name is written whole before the old one is deleted (two of a name after a power cut: the
 * newer counts, the older is deleted at the mount; two with the same number, a compaction's move cut short, are the
 * same: the first kept).
 *   zxlib_mount()              the files (zxlib.n, zxlib.f[]: the newest first)
 *   zxlib_begin(kind, size, name)   a new file: 0, ZXLIB_NOROOM (no blocks enough in a row), ZXLIB_BAD
 *   zxlib_write(d, n)          its next bytes: 0, -1 (a flash error)
 *   zxlib_end()                its header: the new file's index (0), or ZXLIB_BAD (not all its bytes came) or -1
 *   zxlib_abort()              the file given up (its blocks free)
 *   zxlib_delete(i)            0 or -1
 *   zxlib_data(i)              its bytes, where they lie
 *   zxlib_free_kb(), zxlib_largest_kb()   the room: all of it, the most one file can take
 *   zxlib_compact()            the free blocks brought together: each file, from the last, moved into the first run
 *                              of free blocks before it that holds it whole (its copy written whole, header last, with
 *                              its own number, then the old one deleted: after a power cut the two are the same, and
 *                              the mount keeps the first); the files moved, or -1
 * Needs plat_flash_ptr, plat_flash_erase and plat_flash_prog (plat.h's; the tests' own on the PC) and string.h. */
#define ZXLIB_R1 0x00093000u            /* the user area's two regions */
#define ZXLIB_R1_END 0x000E0000u
#define ZXLIB_R2 0x000E5000u
#define ZXLIB_R2_END 0x000FF000u
#define ZXLIB_B1 ((ZXLIB_R1_END - ZXLIB_R1) / 4096u)   /* 77 blocks, then 26 */
#define ZXLIB_BLOCKS (ZXLIB_B1 + (ZXLIB_R2_END - ZXLIB_R2) / 4096u)
#define ZXLIB_HEAD 256u
#define ZXLIB_NAME 32u
#define ZXLIB_EXTRA 64u                 /* a file's header from here to its end: the app's (a snapshot's tape) */
#define ZXLIB_NOROOM (-3)
#define ZXLIB_BAD (-2)
/* the kinds: 1 a tape, 2 a snapshot, 3 the app's settings, 4 a disk (.dsk), 5 a key map (.zxmap), 6 a disk's changes
 * (its sectors written), 7 a machine's ROMs (.rom, whole 16 KB parts: zxrom.h); 3 and 6 the app's own: listed last,
 * not shown */
enum { ZXLIB_TAPE = 1, ZXLIB_SNAP = 2, ZXLIB_SET = 3, ZXLIB_DISK = 4, ZXLIB_MAP = 5, ZXLIB_DCHG = 6, ZXLIB_ROM = 7,
       ZXLIB_PRN = 8 };
#define ZXLIB_HIDDEN(k) ((k) == ZXLIB_SET || (k) == ZXLIB_DCHG)

typedef struct {
    uint32_t addr, size, seq;
    uint16_t first, blocks;             /* its blocks: the first, how many */
    uint8_t kind;
    char name[ZXLIB_NAME + 1];
} zxlib_file_t;

static struct {
    uint32_t n, shown;                  /* the files; those shown (the first: tapes and snapshots, the newest first) */
    zxlib_file_t f[ZXLIB_BLOCKS];
    uint32_t seq;                       /* the highest seq found or given */
    /* the file being written */
    uint32_t w_on, w_first, w_blocks, w_size, w_got, w_done, w_erased, w_kind, page_n;
    char w_name[ZXLIB_NAME + 1];
    const uint8_t *w_extra;             /* the header's bytes from ZXLIB_EXTRA its own (zxlib_extra), w_extra_n of them */
    uint32_t w_extra_n;
    uint8_t page[256];
} zxlib;

static uint32_t zxlib_crc(uint32_t c, const uint8_t *d, uint32_t n)   /* CRC-32 (zip's), a nibble at a time */
{
    static const uint32_t T[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u,
                                   0x4DB26158u, 0x5005713Cu, 0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                   0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    c = ~c;
    while (n--) {
        c ^= *d++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}
static uint32_t zxlib_rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void zxlib_wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t zxlib_addr(uint32_t b) { return b < ZXLIB_B1 ? ZXLIB_R1 + b * 4096u : ZXLIB_R2 + (b - ZXLIB_B1) * 4096u; }
static uint32_t zxlib_end_of(uint32_t b) { return b < ZXLIB_B1 ? ZXLIB_B1 : ZXLIB_BLOCKS; }   /* its region's end */
static uint32_t zxlib_blocks_for(uint32_t size) { return (ZXLIB_HEAD + size + 4095u) / 4096u; }

/* a file whose header starts block b: its blocks, or 0 */
static uint32_t zxlib_file_at(uint32_t b, zxlib_file_t *f)
{
    const uint8_t *h = plat_flash_ptr(zxlib_addr(b));
    uint32_t size, nb, i;
    if (!h || memcmp(h, "ZXFMLIB1", 8) || h[60] != 0xFFu || (h[8] < ZXLIB_TAPE || h[8] > ZXLIB_PRN) ||
        zxlib_rd32(h + 56) != zxlib_crc(0, h, 56))
        return 0;
    size = zxlib_rd32(h + 12);
    nb = zxlib_blocks_for(size);
    if (!size || nb > zxlib_end_of(b) - b || zxlib_rd32(h + 16) != zxlib_crc(0, h + ZXLIB_HEAD, size))
        return 0;
    f->addr = zxlib_addr(b);
    f->size = size;
    f->seq = zxlib_rd32(h + 20);
    f->first = (uint16_t)b;
    f->blocks = (uint16_t)nb;
    f->kind = h[8];
    for (i = 0; i < ZXLIB_NAME; i++)
        f->name[i] = (char)h[24 + i];
    f->name[ZXLIB_NAME] = 0;
    return nb;
}

static int zxlib_same(const char *a, const char *b)   /* (no strcmp on the FM-1) */
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int zxlib_delete_at(uint32_t addr)   /* the live byte programmed: the file gone */
{
    static const uint8_t z = 0;
    return plat_flash_prog(addr + 60u, &z, 1);
}

static void zxlib_mount(void)
{
    uint32_t b = 0, i, j, nb;
    zxlib.n = 0;
    zxlib.seq = 0;
    while (b < ZXLIB_BLOCKS) {
        zxlib_file_t *f = &zxlib.f[zxlib.n];
        nb = zxlib_file_at(b, f);
        if (!nb) {
            b++;
            continue;
        }
        if (f->seq > zxlib.seq)
            zxlib.seq = f->seq;
        zxlib.n++;
        b += nb;
    }
    for (i = 1; i < zxlib.n; i++) {     /* the newest first */
        zxlib_file_t t = zxlib.f[i];
        for (j = i; j > 0 && zxlib.f[j - 1].seq < t.seq; j--)
            zxlib.f[j] = zxlib.f[j - 1];
        zxlib.f[j] = t;
    }
    for (i = 0; i < zxlib.n; i++)       /* two of a name (a replacement cut short): the older deleted */
        for (j = i + 1; j < zxlib.n; )
            if (zxlib_same(zxlib.f[i].name, zxlib.f[j].name)) {
                uint32_t k;
                zxlib_delete_at(zxlib.f[j].addr);
                for (k = j; k + 1u < zxlib.n; k++)
                    zxlib.f[k] = zxlib.f[k + 1u];
                zxlib.n--;
            } else
                j++;
    for (i = 0, j = 0; i < zxlib.n; i++)   /* (the settings and a disk's changes last: the files shown first, in their
                                          * order) */
        if (!ZXLIB_HIDDEN(zxlib.f[i].kind)) {
            zxlib_file_t t = zxlib.f[i];
            uint32_t k;
            for (k = i; k > j; k--)
                zxlib.f[k] = zxlib.f[k - 1u];
            zxlib.f[j++] = t;
        }
    zxlib.shown = j;
}

static const uint8_t *zxlib_data(uint32_t i) { return i < zxlib.n ? plat_flash_ptr(zxlib.f[i].addr + ZXLIB_HEAD) : 0; }

/* the first block of nb free in a row in one region (ZXLIB_BLOCKS: none) */
static uint32_t zxlib_room(uint32_t nb)
{
    uint8_t used[ZXLIB_BLOCKS];
    uint32_t i, b, run = 0;
    memset(used, 0, sizeof used);
    for (i = 0; i < zxlib.n; i++)
        for (b = 0; b < zxlib.f[i].blocks; b++)
            used[zxlib.f[i].first + b] = 1;
    for (b = 0; b < ZXLIB_BLOCKS; b++) {
        if (b == ZXLIB_B1)
            run = 0;
        run = used[b] ? 0 : run + 1;
        if (run == nb)
            return b + 1u - nb;
    }
    return ZXLIB_BLOCKS;
}
static uint32_t zxlib_largest_kb(void)
{
    uint32_t nb = ZXLIB_B1 > ZXLIB_BLOCKS - ZXLIB_B1 ? ZXLIB_B1 : ZXLIB_BLOCKS - ZXLIB_B1;
    while (nb && zxlib_room(nb) == ZXLIB_BLOCKS)
        nb--;
    return nb ? (nb * 4096u - ZXLIB_HEAD) / 1024u : 0u;
}
static uint32_t zxlib_free_kb(void)
{
    uint32_t i, used = 0;
    for (i = 0; i < zxlib.n; i++)
        used += zxlib.f[i].blocks;
    return (ZXLIB_BLOCKS - used) * 4u;
}

/* where a new file of nb blocks goes: one bigger than the second region at the end of the first region's last run
 * that holds it (big files kept at the first region's end), a smaller one into the tightest free run that holds it,
 * either region (the second's first, when as tight): the free room kept in long runs (ZXLIB_BLOCKS: none) */
static uint32_t zxlib_place(uint32_t nb)
{
    uint8_t used[ZXLIB_BLOCKS];
    uint32_t i, b, s = 0, run = 0, best = ZXLIB_BLOCKS, best_len = ~0u;
    memset(used, 0, sizeof used);
    for (i = 0; i < zxlib.n; i++)
        for (b = 0; b < zxlib.f[i].blocks; b++)
            used[zxlib.f[i].first + b] = 1;
    for (b = 0; b <= ZXLIB_BLOCKS; b++) {   /* (each free run: s, its length run) */
        if (b == ZXLIB_BLOCKS || b == ZXLIB_B1 || used[b]) {
            if (run >= nb) {
                if (nb > ZXLIB_BLOCKS - ZXLIB_B1) {
                    if (s < ZXLIB_B1)    /* (the last run in the first region: its end) */
                        best = s + run - nb;
                } else if (run < best_len || (run == best_len && s >= ZXLIB_B1)) {
                    best = s;
                    best_len = run;
                }
            }
            run = 0;
            if (b == ZXLIB_BLOCKS)
                break;
            if (b == ZXLIB_B1 && !used[b]) {
                s = b;
                run = 1;
            }
            continue;
        }
        if (!run)
            s = b;
        run++;
    }
    return best;
}

static int zxlib_begin(uint32_t kind, uint32_t size, const char *name)
{
    uint32_t nb = zxlib_blocks_for(size), b, i;
    zxlib.w_on = 0;
    if (kind < ZXLIB_TAPE || kind > ZXLIB_PRN || !size ||
        size > ZXLIB_B1 * 4096u - ZXLIB_HEAD)
        return ZXLIB_BAD;
    b = zxlib_place(nb);
    if (b == ZXLIB_BLOCKS)
        return ZXLIB_NOROOM;
    for (i = 0; i < ZXLIB_NAME && name && name[i]; i++)   /* (its printable characters) */
        zxlib.w_name[i] = name[i] >= 32 && name[i] < 127 ? name[i] : '_';
    zxlib.w_name[i] = 0;
    zxlib.w_first = b;
    zxlib.w_blocks = nb;
    zxlib.w_size = size;
    zxlib.w_kind = kind;
    zxlib.w_got = zxlib.w_done = zxlib.w_erased = zxlib.page_n = 0;
    zxlib.w_extra_n = 0;
    zxlib.w_on = 1;
    return 0;
}
/* the file being written gets x (n bytes, at most ZXLIB_HEAD - ZXLIB_EXTRA) in its header from ZXLIB_EXTRA: x read at
 * zxlib_end (kept till then); a move keeps them */
static void zxlib_extra(const uint8_t *x, uint32_t n)
{
    zxlib.w_extra = x;
    zxlib.w_extra_n = n < ZXLIB_HEAD - ZXLIB_EXTRA ? n : ZXLIB_HEAD - ZXLIB_EXTRA;
}
static const uint8_t *zxlib_extra_of(uint32_t i)   /* file i's header from ZXLIB_EXTRA (0xFF where nothing was put) */
{
    return i < zxlib.n ? plat_flash_ptr(zxlib.f[i].addr + ZXLIB_EXTRA) : 0;
}

static int zxlib_flush(void)            /* the page gathered, programmed (its block erased first) */
{
    uint32_t at = ZXLIB_HEAD + zxlib.w_done, base = zxlib_addr(zxlib.w_first);
    if (!zxlib.page_n)
        return 0;
    while (zxlib.w_erased <= at / 4096u) {
        if (plat_flash_erase(base + zxlib.w_erased * 4096u))
            return -1;
        zxlib.w_erased++;
    }
    if (plat_flash_prog(base + at, zxlib.page, zxlib.page_n))
        return -1;
    zxlib.w_done += zxlib.page_n;
    zxlib.page_n = 0;
    return 0;
}

static int zxlib_write(const uint8_t *d, uint32_t n)
{
    if (!zxlib.w_on)
        return -1;
    while (n && zxlib.w_got < zxlib.w_size) {
        uint32_t k = 256u - zxlib.page_n;
        if (k > n)
            k = n;
        if (k > zxlib.w_size - zxlib.w_got)
            k = zxlib.w_size - zxlib.w_got;
        memcpy(zxlib.page + zxlib.page_n, d, k);
        zxlib.page_n += k;
        zxlib.w_got += k;
        d += k;
        n -= k;
        if (zxlib.page_n == 256u && zxlib_flush()) {
            zxlib.w_on = 0;
            return -1;
        }
    }
    return 0;
}

static void zxlib_abort(void) { zxlib.w_on = 0; }

/* the file being written, whole and programmed, its header not yet (not in the library: an old one of its name still
 * there): its data, to be checked before zxlib_end (or zxlib_abort); 0 when cut short or the flash failed */
static const uint8_t *zxlib_written(void)
{
    if (!zxlib.w_on || zxlib.w_got != zxlib.w_size || zxlib_flush())
        return 0;
    return plat_flash_ptr(zxlib_addr(zxlib.w_first) + ZXLIB_HEAD);
}

static int zxlib_end_seq(uint32_t seq);
static int zxlib_end(void) { return zxlib_end_seq(++zxlib.seq); }
static int zxlib_end_seq(uint32_t seq)
{
    uint8_t h[60];
    uint32_t base = zxlib_addr(zxlib.w_first), i;
    const uint8_t *d;
    if (!zxlib.w_on)
        return -1;
    zxlib.w_on = 0;
    if (zxlib.w_got != zxlib.w_size)
        return ZXLIB_BAD;
    if (zxlib_flush())
        return -1;
    d = plat_flash_ptr(base + ZXLIB_HEAD);
    if (!d)
        return -1;
    memcpy(h, "ZXFMLIB1", 8);
    h[8] = (uint8_t)zxlib.w_kind;
    h[9] = h[10] = h[11] = 0;
    zxlib_wr32(h + 12, zxlib.w_size);
    zxlib_wr32(h + 16, zxlib_crc(0, d, zxlib.w_size));
    zxlib_wr32(h + 20, seq);
    memset(h + 24, 0, ZXLIB_NAME);
    for (i = 0; i < ZXLIB_NAME && zxlib.w_name[i]; i++)
        h[24 + i] = (uint8_t)zxlib.w_name[i];
    zxlib_wr32(h + 56, zxlib_crc(0, h, 56));
    if (zxlib.w_extra_n && zxlib.w_extra && zxlib.w_extra[0] != 0xFFu &&   /* (its extra first: the header makes the file) */
        plat_flash_prog(base + ZXLIB_EXTRA, zxlib.w_extra, zxlib.w_extra_n))
        return -1;
    zxlib.w_extra_n = 0;
    if (plat_flash_prog(base, h, 60))
        return -1;
    for (i = 0; i < zxlib.n; i++)       /* the old one of its name goes, now the new one is whole */
        if (zxlib_same(zxlib.f[i].name, zxlib.w_name))
            zxlib_delete_at(zxlib.f[i].addr);
    zxlib_mount();
    return 0;                           /* (the newest: the first) */
}

/* the first run of nb free blocks in one region that ends before block limit (ZXLIB_BLOCKS: none) */
static uint32_t zxlib_room_before(uint32_t nb, uint32_t limit)
{
    uint32_t b = zxlib_room(nb);
    return b + nb <= limit ? b : ZXLIB_BLOCKS;
}
static int zxlib_compact(void)
{
    int moved = 0;
    for (;;) {
        uint32_t i, best = ZXLIB_BLOCKS, at = 0;
        for (i = 0; i < zxlib.n; i++) {  /* the last file that fits whole in a run before it */
            uint32_t b = zxlib_room_before(zxlib.f[i].blocks, zxlib.f[i].first);
            if (b < ZXLIB_BLOCKS && (best == ZXLIB_BLOCKS || zxlib.f[i].first > zxlib.f[best].first)) {
                best = i;
                at = b;
            }
        }
        if (best == ZXLIB_BLOCKS)
            return moved;
        {
            zxlib_file_t f = zxlib.f[best];
            const uint8_t *d = plat_flash_ptr(f.addr + ZXLIB_HEAD);
            uint32_t k;
            for (k = 0; k <= ZXLIB_NAME; k++)
                zxlib.w_name[k] = f.name[k];
            zxlib.w_first = at;
            zxlib.w_blocks = f.blocks;
            zxlib.w_size = f.size;
            zxlib.w_kind = f.kind;
            zxlib.w_got = zxlib.w_done = zxlib.w_erased = zxlib.page_n = 0;
            zxlib.w_on = 1;
            if (!d || zxlib_write(d, f.size) || zxlib_end_seq(f.seq))   /* (the old one deleted by its name) */
                return -1;
        }
        moved++;
    }
}

/* file i copied whole to block at (with its own number: the order stays), then the old one deleted by its name (a
 * power cut between: the two the same, the start keeps one) */
static int zxlib_move(uint32_t i, uint32_t at)
{
    zxlib_file_t f = zxlib.f[i];
    const uint8_t *d = plat_flash_ptr(f.addr + ZXLIB_HEAD);
    uint32_t k;
    for (k = 0; k <= ZXLIB_NAME; k++)
        zxlib.w_name[k] = f.name[k];
    zxlib.w_first = at;
    zxlib.w_blocks = f.blocks;
    zxlib.w_size = f.size;
    zxlib.w_kind = f.kind;
    zxlib.w_got = zxlib.w_done = zxlib.w_erased = zxlib.page_n = 0;
    zxlib.w_extra = plat_flash_ptr(f.addr + ZXLIB_EXTRA);   /* (its extra with it) */
    zxlib.w_extra_n = ZXLIB_HEAD - ZXLIB_EXTRA;
    zxlib.w_on = 1;
    return !d || zxlib_write(d, f.size) || zxlib_end_seq(f.seq) ? -1 : 0;
}

/* the first run of nb blocks free in used (one region), or ZXLIB_BLOCKS */
static uint32_t zxlib_run(const uint8_t *used, uint32_t nb)
{
    uint32_t b, run = 0;
    for (b = 0; b < ZXLIB_BLOCKS; b++) {
        if (b == ZXLIB_B1)
            run = 0;
        run = used[b] ? 0 : run + 1;
        if (run == nb)
            return b + 1u - nb;
    }
    return ZXLIB_BLOCKS;
}

/* Room for nb blocks in a row made by moving files out of the way, either way and between the regions: of every
 * window of nb blocks in one region, the one whose files are the fewest blocks and can all go, whole, into runs
 * outside it (the largest first, each into the first run that holds it); its largest file moved there, then again,
 * till the run is free. 0: there; ZXLIB_NOROOM: no window can be cleared; -1: the flash failed */
static int zxlib_make_room(uint32_t nb)
{
    uint32_t step;
    for (step = 0; step < 2u * ZXLIB_BLOCKS; step++) {
        uint8_t owner[ZXLIB_BLOCKS], tmp[ZXLIB_BLOCKS], in[ZXLIB_BLOCKS];
        uint32_t w, i, b, best = ~0u, mv = 0, to = 0;
        if (zxlib_room(nb) < ZXLIB_BLOCKS)
            return 0;
        memset(owner, 0, sizeof owner);
        for (i = 0; i < zxlib.n; i++)
            for (b = 0; b < zxlib.f[i].blocks; b++)
                owner[zxlib.f[i].first + b] = (uint8_t)(i + 1u);
        for (w = 0; w + nb <= ZXLIB_BLOCKS; w++) {
            uint32_t cost = 0, big = 0, at = 0, ok = 1, k;
            if (w < ZXLIB_B1 && w + nb > ZXLIB_B1)
                continue;                /* (a run is in one region) */
            memset(in, 0, zxlib.n);
            for (b = w; b < w + nb; b++)
                if (owner[b] && !in[owner[b] - 1u]) {
                    in[owner[b] - 1u] = 1;
                    cost += zxlib.f[owner[b] - 1u].blocks;
                }
            if (!cost || cost >= best)
                continue;
            for (b = 0; b < ZXLIB_BLOCKS; b++)   /* (the window and every file taken: where the window's files can go) */
                tmp[b] = owner[b] || (b >= w && b < w + nb);
            for (k = 0; ok; k++) {       /* (the window's files, the largest first) */
                uint32_t m = ZXLIB_BLOCKS, r;
                for (i = 0; i < zxlib.n; i++)
                    if (in[i] == 1u && (m == ZXLIB_BLOCKS || zxlib.f[i].blocks > zxlib.f[m].blocks))
                        m = i;
                if (m == ZXLIB_BLOCKS)
                    break;
                r = zxlib_run(tmp, zxlib.f[m].blocks);
                if (r == ZXLIB_BLOCKS) {
                    ok = 0;
                    break;
                }
                for (b = r; b < r + zxlib.f[m].blocks; b++)
                    tmp[b] = 1;
                in[m] = 2;
                if (!k) {
                    big = m;
                    at = r;
                }
            }
            if (ok) {
                best = cost;
                mv = big;
                to = at;
            }
        }
        if (best == ~0u)
            return ZXLIB_NOROOM;
        if (zxlib_move(mv, to))
            return -1;
    }
    return ZXLIB_NOROOM;
}

static int zxlib_delete(uint32_t i)
{
    if (i >= zxlib.n || zxlib_delete_at(zxlib.f[i].addr))
        return -1;
    zxlib_mount();
    return 0;
}
