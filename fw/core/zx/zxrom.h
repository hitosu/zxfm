/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxrom.h: the machines' ROMs, from the library. The Spectrum's ROMs are not part of ZX/FM: their owner sends them
 * (files of kind ZXLIB_ROM, `.rom`, of whole 16 KB parts: one ROM, or several in a row as a 32 KB 128K or a 64 KB +3
 * file), and ZX/FM finds each part by its CRC-32: only these numbers are in it. A machine's ROMs are copied into its
 * memory at a reset (zx48.h), so a file read in place may move or go afterwards.
 *   zxrom_scan()           the library's ROM files read again when they changed (their places, sizes, numbers): the
 *                          parts found, zxrom.part[] (where they lie); 1 when anything changed
 *   zxrom_for(m, r)        machine m's (ZXK_*) ROMs into r[4]: 0, or 1 + the first part it lacks (ZXR_*)
 *   zxrom_known(d, n)      a file's 16 KB parts that are known ROMs (an upload with none is refused)
 *   zxrom_machine(d, n)    the machine (ZXK_*) the file's first known part belongs to, or ZXK_N
 * Needs zxlib.h (its files and CRC-32) and zx48.h's ZXK_*. */
enum { ZXR_48, ZXR_128_0, ZXR_128_1, ZXR_P2_0, ZXR_P2_1, ZXR_P3_0, ZXR_P3_1, ZXR_P3_2, ZXR_P3_3, ZXR_TR504, ZXR_TR503,
       ZXR_N };
#define ZXR_SIZE 16384u
static const uint32_t ZXR_CRC[ZXR_N] = {   /* (Amstrad's images, as the Spectrum emulators carry them) */
    0xDDEE531Fu,                        /* the 48K */
    0xE76799D2u, 0xB96A36BEu,           /* the 128K: its editor and menu, 48 BASIC */
    0x5D2E8C66u, 0x98B1320Bu,           /* the +2 */
    0x17373DA2u, 0xF1D1D99Eu, 0x3DBF351Du, 0x04448EAAu,  /* the +2A / +3 (4.0): 0-3 */
    0xBA310874u, 0x10751ABAu            /* the Beta 128's TR-DOS 5.04, 5.03 (the Pentagon's disks: zxbeta.h) */
};
static const char *const ZXR_NAME[ZXR_N] = {"48K", "128K 0", "128K 1", "+2 0", "+2 1", "+3 0", "+3 1", "+3 2", "+3 3",
                                            "TR-DOS 5.04", "TR-DOS 5.03"};
static struct {
    const uint8_t *part[ZXR_N];         /* each known part found, where it lies (0: none) */
    uint32_t sig;                       /* the ROM files as last read: their places, sizes and numbers */
} zxrom = {{0}, 0xFFFFFFFFu};

static int zxrom_part(const uint8_t *p)  /* a 16 KB part: which ROM it is (ZXR_*), or -1 */
{
    uint32_t c = zxlib_crc(0, p, ZXR_SIZE), i;
    for (i = 0; i < ZXR_N; i++)
        if (c == ZXR_CRC[i])
            return (int)i;
    return -1;
}
static uint32_t zxrom_known(const uint8_t *d, uint32_t n)
{
    uint32_t k, got = 0;
    if (!n || n % ZXR_SIZE)
        return 0;
    for (k = 0; k < n; k += ZXR_SIZE)
        got += zxrom_part(d + k) >= 0;
    return got;
}
static uint32_t zxrom_machine(const uint8_t *d, uint32_t n)
{
    uint32_t k;
    int r;
    for (k = 0; n % ZXR_SIZE == 0 && k < n; k += ZXR_SIZE)
        if ((r = zxrom_part(d + k)) >= 0)
            return r == ZXR_48 ? ZXK_48K : r <= ZXR_128_1 ? ZXK_128K : r <= ZXR_P2_1 ? ZXK_PLUS2 : r <= ZXR_P3_3 ? ZXK_PLUS3 :
                   ZXK_PENT;
    return ZXK_N;
}
static int zxrom_scan(void)
{
    uint32_t s = 2166136261u, i, k;
    for (i = 0; i < zxlib.n; i++)
        if (zxlib.f[i].kind == ZXLIB_ROM)
            s = ((((s ^ zxlib.f[i].addr) * 16777619u) ^ zxlib.f[i].size) * 16777619u ^ zxlib.f[i].seq) * 16777619u;
    if (s == zxrom.sig)
        return 0;
    zxrom.sig = s;
    for (k = 0; k < ZXR_N; k++)
        zxrom.part[k] = 0;
    for (i = 0; i < zxlib.n; i++) {     /* (the newest first: a part sent again is taken from its newest file) */
        const uint8_t *d;
        if (zxlib.f[i].kind != ZXLIB_ROM || zxlib.f[i].size % ZXR_SIZE)
            continue;
        d = zxlib_data(i);
        for (k = 0; k < zxlib.f[i].size; k += ZXR_SIZE) {
            int r = zxrom_part(d + k);
            if (r >= 0 && !zxrom.part[r])
                zxrom.part[r] = d + k;
        }
    }
    return 1;
}
static const uint8_t *zxrom_trdos(void)  /* the owner's TR-DOS ROM (5.04 first), or 0 */
{
    return zxrom.part[ZXR_TR504] ? zxrom.part[ZXR_TR504] : zxrom.part[ZXR_TR503];
}
static uint32_t zxrom_for(uint32_t m, const uint8_t **r)
{
    static const uint8_t NEED[ZXK_N][4] = {   /* (each machine's parts, ZXR_N past its last) */
        {ZXR_48, ZXR_N, ZXR_N, ZXR_N}, {ZXR_128_0, ZXR_128_1, ZXR_N, ZXR_N}, {ZXR_P2_0, ZXR_P2_1, ZXR_N, ZXR_N},
        {ZXR_128_0, ZXR_128_1, ZXR_N, ZXR_N}, {ZXR_P3_0, ZXR_P3_1, ZXR_P3_2, ZXR_P3_3}, {ZXR_48, ZXR_N, ZXR_N, ZXR_N}};
                                         /* (the 16K runs the 48K's ROM) */
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        uint32_t p = m < ZXK_N ? NEED[m][k] : ZXR_48;
        r[k] = p < ZXR_N ? zxrom.part[p] : 0;
        if (p < ZXR_N && !r[k])
            return 1u + p;
    }
    if (m == ZXK_PENT)                   /* (the Pentagon's TR-DOS, if the owner sent one: not needed to start it) */
        r[2] = zxrom_trdos();
    return 0;
}
