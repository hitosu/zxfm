/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxsnap.h: snapshots into the machine (zx48.h's zx), each checked whole before the machine is touched (a bad file
 * leaves it as it was), then decoded straight into its pages:
 *   .sna   a 48K's (27 bytes of registers, its 48 KB, PC on the stack); a 128K's (the same 27 + 48 KB, PC, the 7FFD
 *          value, a TR-DOS byte, then the other five RAM pages in order: 131,103 bytes, or 147,487 with a page twice)
 *   .z80   version 1 (a 48K's, its RAM run-length coded or not); versions 2 and 3, a 48K's or a 128K's, 16 KB pages
 *          coded each, the 128K's 7FFD value and AY registers with them
 * The machine follows the snapshot's (a 128K's needs ZX_PAGES 12); the ROMs stay; the T-state goes to the frame's start.
 * 0 when loaded, else why not: ZX_SNAP_SHORT (cut short or broken), ZX_SNAP_MACHINE (a machine this one is not),
 * ZX_SNAP_KIND (neither format).
 *   zx_snap_load(d, n)     by its content: a .sna by its length, else a .z80
 *   zx_snap_check(d, n)    the same checks alone, the machine untouched (before a reset to the snapshot's model)
 *   zx_snap_model(d, n)    the machine a snapshot is of (ZXK_*), -1 neither (to put that machine's ROMs in first)
 *   zx_snap_save_sna(out)  the 48K now as a .sna (49,179 bytes; PC pushed on its stack, as the format has it)
 *   zx_snap_z80_head(h)    the machine now as a .z80, version 3, its pages not coded: its 86 bytes of header into h;
 *                          the file's length back (3 pages a 48K's, 8 a 128K's, 16,387 bytes each)
 *   zx_snap_z80_read(h, off, dst, n)   that file's bytes from off on: the header's, then the pages read from the
 *                          machine as they are (the caller holds it still till the last)
 *   zx.ay_reg / zx.ay_sel  a .z80's AY registers (the caller hands them to its sound) */
enum { ZX_SNAP_OK = 0, ZX_SNAP_SHORT = -1, ZX_SNAP_MACHINE = -2, ZX_SNAP_KIND = -3 };
#define ZX_SNA_LEN 49179u
#define ZX_SNA128_LEN 131103u
#define ZX_SNA128_LEN2 147487u

static uint8_t zx_peek(uint32_t a) { a &= 0xFFFFu; return zx.rd[a >> 14][a & 0x3FFFu]; }
static void zx_poke(uint32_t a, uint8_t v) { a &= 0xFFFFu; if (a >= 0x4000u) zx.wr[a >> 14][a & 0x3FFFu] = v; }
static uint16_t zx_rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int zx_snap_model(const uint8_t *d, uint32_t n);   /* (below: the machine a snapshot is for) */
static uint8_t *zx_ram_page(uint32_t page) { return zx_mem[ZX_PI[page & 7u]]; }

static void zx_snap_common(void)
{
    zx.cpu.t = 0;
    zx.cpu.halted = 0;
    zx.cpu.ei = 0;
    zx.cpu.ldair = 0;
    zx.cpu.nmi = 0;
    zx.cpu.q = 0;
    zx.ev_n = 0;
}

/* the .sna's 27 bytes of registers (PC apart) */
static void zx_sna_regs(const uint8_t *d)
{
    z80_t *z = &zx.cpu;
    z->i = d[0];
    z->hl2.w = zx_rd16(d + 1); z->de2.w = zx_rd16(d + 3); z->bc2.w = zx_rd16(d + 5); z->af2.w = zx_rd16(d + 7);
    z->hl.w = zx_rd16(d + 9); z->de.w = zx_rd16(d + 11); z->bc.w = zx_rd16(d + 13);
    z->iy.w = zx_rd16(d + 15); z->ix.w = zx_rd16(d + 17);
    z->iff1 = z->iff2 = (d[19] >> 2) & 1u;
    z->r = d[20] & 0x7Fu; z->r7 = d[20] & 0x80u;
    z->af.w = zx_rd16(d + 21);
    z->sp.w = zx_rd16(d + 23);
    z->im = d[25] & 3u;
    zx.border = d[26] & 7u;
    zx.port = (uint8_t)(zx.border | (zx.port & 0x18u));
}

static int zx_load_sna(const uint8_t *d, uint32_t n, int dry)
{
    uint32_t i, sp;
    if (n == ZX_SNA_LEN) {
        if (dry)
            return ZX_SNAP_OK;
        zx_model(ZX_48K);
        for (i = 0; i < 3u; i++)        /* (a page at a time, by words: the sound is held off meanwhile) */
            memcpy(zx_mem[1u + i], d + 27u + i * 16384u, 16384u);
        zx_sna_regs(d);
        sp = zx.cpu.sp.w;
        zx.cpu.pc = (uint16_t)(zx_peek(sp) | zx_peek(sp + 1u) << 8);   /* (RETN, as the format means it) */
        zx.cpu.sp.w = (uint16_t)(sp + 2u);
    } else if (n == ZX_SNA128_LEN || n == ZX_SNA128_LEN2) {
#if ZX_PAGES >= 10
        uint32_t v = d[ZX_SNA_LEN + 2u], at = ZX_SNA_LEN + 4u, p;
        if (n == ZX_SNA128_LEN2 && (v & 7u) != 2u && (v & 7u) != 5u)
            return ZX_SNAP_SHORT;
        if (n == ZX_SNA128_LEN && ((v & 7u) == 2u || (v & 7u) == 5u))
            return ZX_SNAP_SHORT;
        if (dry)
            return ZX_SNAP_OK;
        zx_model((uint32_t)zx_snap_model(d, n));   /* (the 128K-class machine there, else the 128K) */
        memcpy(zx_ram_page(5), d + 27u, 16384u);   /* (a page at a time, by words: the sound is held off meanwhile) */
        memcpy(zx_ram_page(2), d + 27u + 16384u, 16384u);
        memcpy(zx_ram_page(v), d + 27u + 32768u, 16384u);
        for (p = 0; p < 8u; p++) {      /* the rest in order (but 5, 2 and the one at 0xC000) */
            if (p == 5u || p == 2u || p == (v & 7u))
                continue;
            memcpy(zx_ram_page(p), d + at, 16384u);
            at += 16384u;
        }
        zx_sna_regs(d);
        zx.cpu.pc = zx_rd16(d + ZX_SNA_LEN);
        zx_page(v);
#else
        return ZX_SNAP_MACHINE;
#endif
    } else
        return n < ZX_SNA_LEN ? ZX_SNAP_SHORT : ZX_SNAP_KIND;
    zx.ay_sel = 0;                      /* (a .sna has no AY: silent) */
    for (i = 0; i < 16u; i++)
        zx.ay_reg[i] = 0;
    zx.cpu.wz.w = zx.cpu.pc;
    zx_snap_common();
    return ZX_SNAP_OK;
}

/* the .z80 run-length code: ED ED n b is n bytes b; dst (0: only counted) gets want bytes; 0 when they came whole */
static int zx_unrle(const uint8_t *s, uint32_t n, uint8_t *dst, uint32_t want, int coded)
{
    uint32_t i = 0, o = 0;
    if (!coded) {
        if (n < want)
            return -1;
        if (dst)
            memcpy(dst, s, want);
        return 0;
    }
    while (o < want && i < n) {
        if (i + 3u < n && s[i] == 0xEDu && s[i + 1u] == 0xEDu) {
            uint32_t k = s[i + 2u], v = s[i + 3u];
            while (k-- && o < want) {
                if (dst)
                    dst[o] = (uint8_t)v;
                o++;
            }
            i += 4u;
        } else {
            if (dst)
                dst[o] = s[i];
            o++;
            i++;
        }
    }
    return o == want ? 0 : -1;
}

/* a .z80's pages (versions 2 and 3): each 3 bytes (its coded length, 0xFFFF plain; its number) and its bytes; 128:
 * pages 3-10 are RAM 0-7, else 4, 5, 8 are 0x8000, 0xC000, 0x4000. pass 0 checks, 1 writes; the pages found */
static int zx_z80_pages(const uint8_t *d, uint32_t n, uint32_t at, int is128, int write)
{
    uint32_t got = 0;
    while (at + 3u <= n) {
        uint32_t len = zx_rd16(d + at), pg = d[at + 2u], coded = len != 0xFFFFu;
        uint8_t *dst = 0;
        if (!coded)
            len = 16384u;
        if (at + 3u + len > n)
            return -1;
        if (is128 && pg >= 3u && pg <= 10u) {
            got |= 1u << (pg - 3u);
            if (write)
                dst = zx_ram_page(pg - 3u);
        } else if (!is128 && (pg == 4u || pg == 5u || pg == 8u)) {
            uint32_t b = pg == 8u ? 1u : pg == 4u ? 2u : 3u;
            got |= 1u << b;
            if (write)
                dst = zx_mem[b];
        }
        if (dst || (!write && (is128 ? (pg >= 3u && pg <= 10u) : (pg == 4u || pg == 5u || pg == 8u))))
            if (zx_unrle(d + at + 3u, len, dst, 16384u, (int)coded))
                return -1;
        at += 3u + len;
    }
    return (int)got;
}

static int zx_load_z80(const uint8_t *d, uint32_t n, int dry)
{
    z80_t *z = &zx.cpu;
    uint32_t f12, pc, i, is128 = 0, ext = 0;
    if (n < 30u)
        return ZX_SNAP_SHORT;
    f12 = d[12] == 0xFFu ? 1u : d[12];
    pc = zx_rd16(d + 6);
    if (pc) {                           /* version 1: a 48K's 48 KB after the 30 bytes */
        uint32_t coded = (f12 >> 5) & 1u;
        if (zx_unrle(d + 30, n - 30u, 0, 49152u, (int)coded))
            return ZX_SNAP_SHORT;
        if (dry)
            return ZX_SNAP_OK;
        zx_model(ZX_48K);
        {
            /* (decoded page by page: the run-length code may run across the pages' joins) */
            const uint8_t *s = d + 30;
            uint32_t m = n - 30u, si = 0, o = 0;
            while (o < 49152u && si < m) {
                if (coded && si + 3u < m && s[si] == 0xEDu && s[si + 1u] == 0xEDu) {
                    uint32_t k = s[si + 2u], v = s[si + 3u];
                    while (k-- && o < 49152u) {
                        zx_mem[1 + o / 16384u][o % 16384u] = (uint8_t)v;
                        o++;
                    }
                    si += 4u;
                } else {
                    zx_mem[1 + o / 16384u][o % 16384u] = s[si++];
                    o++;
                }
            }
        }
    } else {                            /* versions 2 and 3: their own header, then 16 KB pages */
        uint32_t hw, want, is16;
        int got;
        if (n < 32u)
            return ZX_SNAP_SHORT;
        ext = zx_rd16(d + 30);
        if (ext != 23u && ext != 54u && ext != 55u)
            return ZX_SNAP_KIND;
        if (n < 32u + ext)
            return ZX_SNAP_SHORT;
        hw = d[34];
        if (ext == 23u)                 /* version 2: 0 48K, 1 48K + IF1, 3 128K, 4 128K + IF1 */
            is128 = hw == 3u || hw == 4u;
        else                            /* version 3: 0, 1, 3 48K (+ IF1, + MGT); 4, 5, 6 128K (+ IF1, + MGT); 7, 8 +3;
                                         * 9 Pentagon; 12 +2; 13 +2A */
            is128 = (hw >= 4u && hw <= 9u) || hw == 12u || hw == 13u;
        if (!is128 && !(hw == 0u || hw == 1u || (ext != 23u && hw == 3u)))
            return ZX_SNAP_MACHINE;
        is16 = (d[37] & 0x80u) && !is128;   /* (a 16K; on a 128K the bit says +2: the same machine) */
#if ZX_PAGES < 10
        if (is128)
            return ZX_SNAP_MACHINE;
#endif
        want = is128 ? 0xFFu : is16 ? 0x02u : 0x0Eu;   /* (the 16K: page 8, 0x4000, alone) */
        got = zx_z80_pages(d, n, 32u + ext, (int)is128, 0);
        if (got < 0 || ((uint32_t)got & want) != want)
            return ZX_SNAP_SHORT;
        if (dry)
            return ZX_SNAP_OK;
        zx_model(is128 ? (uint32_t)zx_snap_model(d, n) : is16 ? ZXK_16K : ZXK_48K);
        zx_z80_pages(d, n, 32u + ext, (int)is128, 1);
        pc = zx_rd16(d + 32);
    }
    z->af.b.h = d[0]; z->af.b.l = d[1];
    z->bc.w = zx_rd16(d + 2); z->hl.w = zx_rd16(d + 4);
    z->pc = (uint16_t)pc;
    z->sp.w = zx_rd16(d + 8);
    z->i = d[10];
    z->r = d[11] & 0x7Fu; z->r7 = (uint8_t)((f12 & 1u) << 7);
    zx.border = (f12 >> 1) & 7u;
    zx.port = (uint8_t)(zx.border | (zx.port & 0x18u));
    z->de.w = zx_rd16(d + 13);
    z->bc2.w = zx_rd16(d + 15); z->de2.w = zx_rd16(d + 17); z->hl2.w = zx_rd16(d + 19);
    z->af2.b.h = d[21]; z->af2.b.l = d[22];
    z->iy.w = zx_rd16(d + 23); z->ix.w = zx_rd16(d + 25);
    z->iff1 = d[27] ? 1u : 0u; z->iff2 = d[28] ? 1u : 0u;
    z->im = d[29] & 3u;
    if (is128)
        zx_page(d[35]);
#if ZX_PAGES >= 12
    if (zx.kind == ZXK_PLUS3 && ext == 55u) {   /* (the +3's 1FFD: the last byte of version 3's longer header) */
        zx.p1ffd = d[86];
        zx_map3();
    }
#endif
    zx.ay_sel = 0;                      /* the AY's registers: versions 2 and 3 keep them (a 48K's too, when it had one) */
    for (i = 0; i < 16u; i++)
        zx.ay_reg[i] = 0;
    if (ext) {
        zx.ay_sel = d[38] & 15u;
        for (i = 0; i < 16u; i++)
            zx.ay_reg[i] = d[39u + i];
    }
    z->wz.w = z->pc;
    zx_snap_common();
    return ZX_SNAP_OK;
}

/* the machine a snapshot is for (ZXK_*), -1 none: a 128K .sna says no more than the 128K's class (the 128K-class
 * machine there stays); a .z80's hardware 9 the Pentagon, 12 the +2 */
static int zx_snap_model(const uint8_t *d, uint32_t n)
{
    uint32_t ext, hw;
    if (n == ZX_SNA_LEN)
        return ZXK_48K;
    if (n == ZX_SNA128_LEN || n == ZX_SNA128_LEN2)   /* (the +2 and the Pentagon kept: the 128K's paging; the +2A / +3
                                                      * not: its ROMs by 1FFD, which a .sna does not hold) */
        return zx.kind == ZXK_PLUS2 || zx.kind == ZXK_PENT ? zx.kind : ZXK_128K;
    if (n < 30u)
        return -1;
    if (zx_rd16(d + 6))
        return ZX_48K;                  /* (version 1) */
    if (n < 35u)
        return -1;
    ext = zx_rd16(d + 30);
    hw = d[34];
    if (ext == 23u)
        return hw == 3u || hw == 4u ? ZXK_128K : n > 37u && (d[37] & 0x80u) ? ZXK_16K : ZXK_48K;
    return hw == 9u ? ZXK_PENT : hw == 12u ? ZXK_PLUS2 : hw == 7u || hw == 8u || hw == 13u ? ZXK_PLUS3 :
           hw >= 4u && hw <= 6u ? ZXK_128K : n > 37u && (d[37] & 0x80u) ? ZXK_16K : ZXK_48K;
}

/* a snapshot's screen (the 6,912 bytes at 0x4000: the 128K's shown one, page 5 or 7 as 7FFD's bit 3 says) into out, the
 * machine untouched (the SNAPSHOT overlay's pictures); 0 when found */
static int zx_snap_screen(const uint8_t *d, uint32_t n, uint8_t *out)
{
    if (n == ZX_SNA_LEN || n == ZX_SNA128_LEN || n == ZX_SNA128_LEN2) {
        uint32_t at = 27u;
        if (n != ZX_SNA_LEN && (d[27u + 49152u + 2u] & 8u)) {   /* (the 128K's other screen, page 7) */
            uint32_t paged = d[27u + 49152u + 2u] & 7u, k;
            if (paged == 7u)
                at = 27u + 32768u;
            else
                for (at = 27u + 49152u + 4u, k = 0; k < 7u; k++)   /* (the other pages in order, 2, 5 and the paged one
                                                                    * left out) */
                    if (k != 2u && k != 5u && k != paged)
                        at += 16384u;
        }
        if (at + 6912u > n)
            return -1;
        memcpy(out, d + at, 6912u);
        return 0;
    }
    if (n < 30u)
        return -1;
    if (zx_rd16(d + 6))                 /* version 1: the 48 KB from byte 30 */
        return zx_unrle(d + 30, n - 30u, out, 6912u, (int)((d[12] == 0xFFu ? 1u : d[12]) >> 5 & 1u));
    {
        uint32_t ext, at, want;
        int m;
        if (n < 32u)
            return -1;
        ext = zx_rd16(d + 30);
        m = zx_snap_model(d, n);
        if (m < 0 || n < 32u + ext + 3u)
            return -1;
        want = m == ZXK_48K ? 8u : (d[35] & 8u) ? 10u : 8u;   /* (48K: 8 is 0x4000; 128K: 3 + its page, 5 or 7) */
        for (at = 32u + ext; at + 3u <= n; ) {
            uint32_t len = zx_rd16(d + at), coded = len != 0xFFFFu;
            if (!coded)
                len = 16384u;
            if (at + 3u + len > n)
                return -1;
            if (d[at + 2u] == want)
                return zx_unrle(d + at + 3u, len, out, 6912u, (int)coded);
            at += 3u + len;
        }
        return -1;
    }
}

static int zx_snap_load(const uint8_t *d, uint32_t n)
{
    zx.rec_pc = 0x04C2u;                /* (REC: a SAVE at its own speed, or a block waiting, forgotten with the machine
                                         * it ran in) */
    zx.rec_real = zx.rec_wait = zx.rec_broken = 0;
    return n == ZX_SNA_LEN || n == ZX_SNA128_LEN || n == ZX_SNA128_LEN2 ? zx_load_sna(d, n, 0) : zx_load_z80(d, n, 0);
}
static int zx_snap_check(const uint8_t *d, uint32_t n)   /* zx_snap_load's checks alone: the machine untouched */
{
    return n == ZX_SNA_LEN || n == ZX_SNA128_LEN || n == ZX_SNA128_LEN2 ? zx_load_sna(d, n, 1) : zx_load_z80(d, n, 1);
}

static uint32_t zx_z80_hlen(void) { return zx.kind == ZXK_PLUS3 ? 87u : 86u; }   /* (the +3's keeps 1FFD) */
static uint32_t zx_snap_z80_head(uint8_t *h)   /* (h: 87 B) */
{
    const z80_t *z = &zx.cpu;
    uint32_t i, is128 = zx.model == ZX_128K;
    for (i = 0; i < 87u; i++)
        h[i] = 0;
    h[0] = z->af.b.h; h[1] = z->af.b.l; h[2] = z->bc.b.l; h[3] = z->bc.b.h; h[4] = z->hl.b.l; h[5] = z->hl.b.h;
    h[8] = z->sp.b.l; h[9] = z->sp.b.h;  /* (PC 0 at 6: version 2 or 3) */
    h[10] = z->i;
    h[11] = (uint8_t)(z->r & 0x7Fu);
    h[12] = (uint8_t)((z->r7 ? 1u : 0u) | (zx.border & 7u) << 1);
    h[13] = z->de.b.l; h[14] = z->de.b.h; h[15] = z->bc2.b.l; h[16] = z->bc2.b.h; h[17] = z->de2.b.l; h[18] = z->de2.b.h;
    h[19] = z->hl2.b.l; h[20] = z->hl2.b.h; h[21] = z->af2.b.h; h[22] = z->af2.b.l;
    h[23] = z->iy.b.l; h[24] = z->iy.b.h; h[25] = z->ix.b.l; h[26] = z->ix.b.h;
    h[27] = z->iff1 ? 1u : 0u; h[28] = z->iff2 ? 1u : 0u; h[29] = (uint8_t)(z->im & 3u);
    h[30] = (uint8_t)(zx_z80_hlen() - 32u);   /* version 3 (54; the +3's 55, 1FFD in byte 86) */
    h[86] = zx.p1ffd;
    h[32] = (uint8_t)z->pc; h[33] = (uint8_t)(z->pc >> 8);
    h[34] = zx.kind == ZXK_PENT ? 9u : zx.kind == ZXK_PLUS2 ? 12u : zx.kind == ZXK_PLUS3 ? 7u : is128 ? 4u : 0u;   /* the hardware: 0 a 48K, 4 a 128K,
                                                                         * 9 a Pentagon, 12 a +2 */
    h[35] = is128 ? zx.p7ffd : 0u;
    h[37] = (uint8_t)(4u | (zx.kind == ZXK_16K ? 0x80u : 0u));   /* (the AY in use: its registers kept, a 48K's too;
                                         * bit 7 on a 48K-class machine: a 16K) */
    h[38] = zx.ay_sel;
    for (i = 0; i < 16u; i++)
        h[39u + i] = zx.ay_reg[i];
    h[61] = 0xFFu; h[62] = 0xFFu;       /* (0-0x3FFF the ROM) */
    return zx_z80_hlen() + (is128 ? 8u : 3u) * 16387u;
}

static void zx_snap_z80_read(const uint8_t *h, uint32_t off, uint8_t *dst, uint32_t n)
{
    uint32_t is128 = zx.model == ZX_128K;
    for (; n; n--, off++) {
        uint32_t k, o;
        if (off < zx_z80_hlen()) {
            *dst++ = h[off];
            continue;
        }
        k = (off - zx_z80_hlen()) / 16387u;
        o = (off - zx_z80_hlen()) % 16387u;
        if (k >= (is128 ? 8u : 3u))
            *dst++ = 0;
        else if (o < 2u)
            *dst++ = 0xFFu;             /* (the page's length: 0xFFFF, not coded) */
        else if (o == 2u)
            *dst++ = (uint8_t)(is128 ? 3u + k : k == 0 ? 8u : k == 1 ? 4u : 5u);
        else
            *dst++ = is128 ? zx_ram_page(k)[o - 3u] : zx_mem[1u + k][o - 3u];
    }
}

/* The machine as a .z80 (version 3) with its pages coded (the .z80's run-length code: a run of 5 or more of a byte, or of
 * 2 or more EDs, as ED ED n b; the byte after a lone ED goes as it is, never starting a run), made in order a piece at
 * a time (a snapshot into the library, written as it is made):
 *   zx_snap_z80c_begin(e)          its length (each page's coded length counted first); the machine stands till its end
 *   zx_snap_z80c_next(e, dst, n)   its next n bytes (past its end: zeros) */
typedef struct {
    uint8_t head[87];
    uint32_t hn;                        /* (its length: 86, the +3's 87) */
    uint16_t len[8];                    /* each page's coded length */
    uint32_t pages, page, stage, at;    /* the page being made; stage 0 the header, 1 a page's 3 bytes, 2 its code */
    uint8_t pend[4];                    /* a piece of code made, not given yet */
    uint32_t pn, pi;
} zx_z80c_t;

static const uint8_t *zx_z80c_src(uint32_t k)   /* page k of the .z80's order: its RAM */
{
#if ZX_PAGES >= 10
    if (zx.model == ZX_128K)
        return zx_ram_page(k);
#endif
    return zx_mem[1u + k];
}
static uint32_t zx_z80c_token(const uint8_t *p, uint32_t *i, uint8_t *out)   /* the next piece of code from p[*i] */
{
    uint32_t j = *i, b = p[j], run = 1;
    while (j + run < 16384u && run < 255u && p[j + run] == b)
        run++;
    if (run >= 5u || (b == 0xEDu && run >= 2u)) {
        out[0] = 0xEDu; out[1] = 0xEDu; out[2] = (uint8_t)run; out[3] = (uint8_t)b;
        *i = j + run;
        return 4;
    }
    if (b == 0xEDu && j + 1u < 16384u) {   /* (a lone ED: the byte after it as it is) */
        out[0] = 0xEDu;
        out[1] = p[j + 1u];
        *i = j + 2u;
        return 2;
    }
    out[0] = (uint8_t)b;
    *i = j + 1u;
    return 1;
}
static uint32_t zx_snap_z80c_begin(zx_z80c_t *e)
{
    uint32_t k, i, total = zx_z80_hlen();
    uint8_t t[4];
    zx_snap_z80_head(e->head);
    e->hn = total;
    e->pages = zx.model == ZX_128K ? 8u : 3u;
    for (k = 0; k < e->pages; k++) {
        const uint8_t *p = zx_z80c_src(k);
        uint32_t len = 0;
        for (i = 0; i < 16384u; )
            len += zx_z80c_token(p, &i, t);
        e->len[k] = (uint16_t)len;
        total += 3u + len;
    }
    e->page = e->stage = e->at = e->pn = e->pi = 0;
    return total;
}
static void zx_snap_z80c_next(zx_z80c_t *e, uint8_t *dst, uint32_t n)
{
    uint32_t is128 = zx.model == ZX_128K;
    while (n) {
        if (e->pi < e->pn) {
            *dst++ = e->pend[e->pi++];
            n--;
            continue;
        }
        e->pi = 0;
        if (e->stage == 0) {            /* the header, a byte at a time */
            e->pend[0] = e->head[e->at++];
            e->pn = 1;
            if (e->at == e->hn) {
                e->stage = 1;
                e->at = 0;
            }
        } else if (e->page >= e->pages) {
            e->pend[0] = 0;
            e->pn = 1;
        } else if (e->stage == 1) {     /* a page's length and number */
            e->pend[0] = (uint8_t)e->len[e->page];
            e->pend[1] = (uint8_t)(e->len[e->page] >> 8);
            e->pend[2] = (uint8_t)(is128 ? 3u + e->page : e->page == 0 ? 8u : e->page == 1 ? 4u : 5u);
            e->pn = 3;
            e->stage = 2;
            e->at = 0;
        } else {
            e->pn = zx_z80c_token(zx_z80c_src(e->page), &e->at, e->pend);
            if (e->at >= 16384u) {
                e->page++;
                e->stage = 1;
            }
        }
    }
}

static void zx_snap_save_sna(uint8_t *o)
{
    const z80_t *z = &zx.cpu;
    uint32_t i, sp = (z->sp.w - 2u) & 0xFFFFu;
    o[0] = z->i;
    o[1] = z->hl2.b.l; o[2] = z->hl2.b.h; o[3] = z->de2.b.l; o[4] = z->de2.b.h;
    o[5] = z->bc2.b.l; o[6] = z->bc2.b.h; o[7] = z->af2.b.l; o[8] = z->af2.b.h;
    o[9] = z->hl.b.l; o[10] = z->hl.b.h; o[11] = z->de.b.l; o[12] = z->de.b.h;
    o[13] = z->bc.b.l; o[14] = z->bc.b.h; o[15] = z->iy.b.l; o[16] = z->iy.b.h; o[17] = z->ix.b.l; o[18] = z->ix.b.h;
    o[19] = (uint8_t)(z->iff2 ? 4u : 0u);
    o[20] = (uint8_t)((z->r & 0x7Fu) | z->r7);
    o[21] = z->af.b.l; o[22] = z->af.b.h;
    o[23] = (uint8_t)sp; o[24] = (uint8_t)(sp >> 8);
    o[25] = z->im;
    o[26] = zx.border;
    for (i = 0; i < 3u; i++)
        memcpy(o + 27u + i * 16384u, zx_mem[1u + i], 16384u);
    for (i = 0; i < 2u; i++) {          /* PC onto the copy's stack, as a .sna keeps it (the machine's RAM untouched; a
                                         * stack in the ROM cannot keep it, as on a real one) */
        uint32_t a = (sp + i) & 0xFFFFu;
        if (a >= 0x4000u)
            o[27u + a - 0x4000u] = (uint8_t)(z->pc >> (8u * i));
    }
}
