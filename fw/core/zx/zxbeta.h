/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxbeta.h: the Beta 128 disk interface (the Pentagon's TR-DOS), its WD1793 as the controller's data sheet describes it,
 * on the interface's ports: 1F the command (written) and the status (read), 3F the track, 5F the sector, 7F the data
 * register; FF the interface's own (written: bits 0-1 the drive, 2 the controller running (0: reset), 4 the side, 0 the
 * upper (side 1); read: bit 7 INTRQ, 6 DRQ). The ports answer only while the interface's ROM is paged in (zx48.h). Its
 * disk is zx_fdc's image (zxfdc.h: the one disk in): a .trd (256-byte sectors, 16 a track, the tracks in the order
 * cylinder x 2 + side, a short file's missing tracks blank) or an .scl (read as the .trd it makes: track 0 its catalogue
 * made from the .scl's headers, the files one after another from track 1); the sectors written kept in zx_fdc's change
 * store (sector R of track t, a 512-byte slot of which 256 are used), drive A only. Timed as a turning disk (a turn
 * 200 ms, the index pulse 4): each track's sectors in the order TR-DOS's FORMAT writes them (1 9 2 10 3 11 ... 8 16,
 * measured), a byte every 32 us, DRQ not served in time LOST DATA as the data sheet has it.
 *   zxw_reset()                 the controller reset (its registers; the heads stay: a power-on also clears zxw)
 *   zxw_in(p, now) / zxw_out(p, v, now)   the ports (now: T-states since the start, for the index)
 *   zxw_sector(cyl, side, r, out)         a sector with the changes in: 0, -1 not there
 *   zxw_is_trd(d, n), zxw_is_scl(d, n)    an image's kind */
#define ZXW_SEC 256u
typedef struct {
    uint8_t cmd, st, trk, sec, data, sys;   /* the WD1793's registers; the interface's port FF as written */
    uint8_t cyl[4];                      /* each drive's head */
    int8_t dir;                          /* the last step's way */
    uint8_t type;                        /* the last command's type (1-4): which status bits mean what */
    uint8_t drq, intrq, busy;
    uint8_t phase;                       /* 0 none; 1 bytes to the CPU (buf); 2 a sector from the CPU; 3 a track's format */
    uint8_t buf[ZXW_SEC];
    uint16_t pos, n;
    uint8_t ft_k, ft_mark, ft_id[4], ft_n;   /* WRITE TRACK: the stream's state, the ID seen, the data bytes taken */
    uint16_t ft_count;
    uint8_t wait_drq;                    /* the next byte comes at until (READ ADDRESS: the disk turning) */
    uint8_t hld;                         /* the head loaded (the Beta's READY: its drive's motor runs) */
    uint8_t idx_irq;                     /* FORCE INTERRUPT I2: INTRQ at the next index pulse */
    uint32_t unload;                     /* when an idle head unloads (15 turns after a command's end) */
    uint32_t t0;                         /* a sector's first byte under the head (a multi-sector command's next: a slot on) */
    uint8_t ending;                      /* a command whose end (busy off, INTRQ) waits for the clock */
    uint32_t until;                      /* when (T-states since the start) */
    uint8_t end_st;                      /* its status then */
} zx_wd_t;
#define ZXW_MS 3500u                     /* (T-states a millisecond: the Pentagon's 3.5 MHz) */
#define ZXW_TURN (200u * ZXW_MS)         /* (a turn of the disk, 300 a minute) */
#define ZXW_SLOT (376u * ZXW_BYTE)       /* (a sector's part of it, ID to ID: 376 bytes, as TR-DOS's FORMAT writes a track) */
#define ZXW_ID0 (26u * ZXW_BYTE)         /* (the index pulse to the first ID's mark: gap 1 and the sync) */
#define ZXW_BYTE 112u                    /* (a byte's time under the head: 32 us, MFM at 250 kbit/s) */
#define ZXW_DATA (44u * ZXW_BYTE)        /* (from a sector's ID to its data's first byte: the ID, gap 2, the sync, the mark) */
static inline uint32_t zxw_slot(uint32_t s) { s = (s - 1u) % 16u; return s < 8u ? s * 2u : (s - 8u) * 2u + 1u; }   /* sector
                                          * s's place on the track (TR-DOS's order: 1 9 2 10 ...) */
static inline uint32_t zxw_at_slot(uint32_t k) { return (k & 1u) ? k / 2u + 9u : k / 2u + 1u; }   /* the sector at place k */
static inline uint32_t zxw_when(uint32_t now, uint32_t s)   /* when sector s's data next comes under the head (its ID seen
                                          * first: a command after the ID has passed waits for the next turn) */
{
    uint32_t a = now % ZXW_TURN, id = ZXW_ID0 + zxw_slot(s) * ZXW_SLOT, at = id + ZXW_DATA;
    return now + (id >= a ? at - a : at + ZXW_TURN - a);
}
static zx_wd_t zxw;

static inline int zxw_is_scl(const uint8_t *d, uint32_t n)
{
    return n >= 9u && !memcmp(d, "SINCLAIR", 8) && n >= 9u + 14u * d[8];
}
static inline int zxw_is_trd(const uint8_t *d, uint32_t n)   /* (track 0's ninth sector: TR-DOS's mark 0x10) */
{
    return n >= 9u * ZXW_SEC && n % ZXW_SEC == 0u && d[8u * ZXW_SEC + 0xE7u] == 0x10u;
}
/* an .scl's track 0 (its catalogue, sectors 1-8, then the disk's sector 9) made from its headers */
static inline void zxw_scl_t0(const uint8_t *d, uint32_t r, uint8_t *out)
{
    uint32_t nf = d[8], i, at = 16;      /* (the files from track 1: logical sector 16 on) */
    memset(out, 0, ZXW_SEC);
    for (i = 0; i < nf; i++) {
        const uint8_t *h = d + 9u + 14u * i;
        if (r >= 1u && r <= 8u && i / 16u == r - 1u) {
            uint8_t *e = out + (i % 16u) * 16u;
            memcpy(e, h, 14);            /* (the name, its kind, its start and length, its sectors) */
            e[14] = (uint8_t)(at % 16u);
            e[15] = (uint8_t)(at / 16u);
        }
        at += h[13];
    }
    if (r == 9u) {                       /* the disk: the first free sector and track, 80 tracks two sides, the files,
                                          * the sectors free, TR-DOS's mark, the label */
        uint32_t fr = at < 2560u ? 2560u - at : 0u;
        out[0xE1] = (uint8_t)(at % 16u);
        out[0xE2] = (uint8_t)(at / 16u);
        out[0xE3] = 0x16;
        out[0xE4] = (uint8_t)nf;
        out[0xE5] = (uint8_t)fr;
        out[0xE6] = (uint8_t)(fr >> 8);
        out[0xE7] = 0x10;
        memset(out + 0xEA, ' ', 9);
        memset(out + 0xF5, ' ', 8);
    }
}
static inline int zxw_sector(uint32_t cyl, uint32_t side, uint32_t r, uint8_t *out)
{
    const uint8_t *img = zx_fdc.img, *c;
    uint32_t len = zx_fdc.len, t = cyl * 2u + side, l, off;
    if (!img || r < 1u || r > 16u || cyl >= 84u)
        return -1;
    if ((c = zxf_changed(t, r)) != 0) {
        memcpy(out, c, ZXW_SEC);
        return 0;
    }
    l = t * 16u + r - 1u;
    memset(out, 0, ZXW_SEC);
    if (zx_fdc.wd == 2u) {               /* (an .scl) */
        uint32_t nf = img[8];
        if (t == 0u) {
            zxw_scl_t0(img, r, out);
            return 0;
        }
        off = 9u + 14u * nf + (l - 16u) * ZXW_SEC;
        if (off + ZXW_SEC <= len)
            memcpy(out, img + off, ZXW_SEC);
        else if (off < len)
            memcpy(out, img + off, len - off);
        return 0;
    }
    off = l * ZXW_SEC;                   /* (a .trd) */
    if (off + ZXW_SEC <= len)
        memcpy(out, img + off, ZXW_SEC);
    return 0;
}
static inline int zxw_store(uint32_t cyl, uint32_t side, uint32_t r, const uint8_t *in)
{
    static uint8_t w[ZXF_SEC];
    if (!zx_fdc.img || r < 1u || r > 16u || cyl >= 84u)
        return -1;
    memcpy(w, in, ZXW_SEC);
    memset(w + ZXW_SEC, 0, ZXF_SEC - ZXW_SEC);
    return zxf_store(cyl * 2u + side, r, 1u, w);
}

static inline void zxw_reset(void)      /* the controller reset (its heads stay where they are: a power-on puts them
                                          * at track 0, zx48.h) */
{
    zxw.cmd = 0; zxw.st = 0; zxw.trk = 0; zxw.sec = 1; zxw.data = 0;
    zxw.dir = 1;
    zxw.hld = zxw.idx_irq = 0;
    zxw.type = 1;
    zxw.drq = zxw.intrq = zxw.busy = 0;
    zxw.phase = 0;
    zxw.ending = zxw.wait_drq = 0;
    zxw.until = 0;
}
static inline uint32_t zxw_drive(void) { return zxw.sys & 3u; }
static inline uint32_t zxw_side(void) { return (zxw.sys & 0x10u) ? 0u : 1u; }
static inline int zxw_disk(void) { return zxw_drive() == 0u && zx_fdc.img && zx_fdc.wd; }   /* (drive A: a disk in) */
static inline int zxw_ready(void) { return zxw.hld && zxw_disk(); }   /* (the Beta wires READY to the head load) */
static uint32_t zxw_now;                 /* (the time of the port access being served) */
static inline void zxw_done(uint8_t st)  /* a command's end: its status, INTRQ; the head unloads 15 turns later */
{
    zxw.st = st;
    zxw.busy = 0;
    zxw.drq = zxw.wait_drq = 0;
    zxw.phase = 0;
    zxw.intrq = 1;
    zxw.unload = zxw_now + 15u * ZXW_TURN;
}
static inline void zxw_late(uint32_t now);
static inline void zxw_clock(uint32_t now)   /* a command timed: its end when its time has come */
{
    zxw_now = now;
    if (zxw.hld && !zxw.busy && (int32_t)(now - zxw.unload) >= 0)
        zxw.hld = 0;
    if (zxw.idx_irq && zxw_disk() && now % ZXW_TURN < 4u * ZXW_MS) {
        zxw.idx_irq = 0;
        zxw.intrq = 1;
    }
    if (zxw.wait_drq && (int32_t)(now - zxw.until) >= 0) {
        zxw.wait_drq = 0;
        zxw.drq = 1;
    }
    zxw_late(now);
    if (zxw.ending && (int32_t)(now - zxw.until) >= 0) {
        zxw.ending = 0;
        zxw_done(zxw.end_st);
    }
    if (zxw.phase == 3u && (int32_t)(now - zxw.until) >= 0) {   /* WRITE TRACK: no byte by the index pulse, ended there
                                          * with LOST DATA (nothing written); else at the next one */
        if (!zxw.ft_count)
            zxw_done(0x04u);
        else if ((int32_t)(now - zxw.until - ZXW_TURN) >= 0)
            zxw_done(zxw.ft_count < 6250u ? 0x04u : 0x00u);
    }
}
static inline void zxw_later(uint32_t now, uint32_t t, uint8_t st)   /* the command ends t T-states from now */
{
    zxw.busy = 1;
    zxw.ending = 1;
    zxw.until = now + t;
    zxw.end_st = st;
    zxw.intrq = 0;
}
static inline uint8_t zxw_status(uint32_t now)
{
    uint8_t s;
    zxw_clock(now);
    s = zxw.st;
    if (zxw.busy) s |= 0x01u;
    if (!zxw_ready()) s |= 0x80u;
    if (zxw.type == 1u) {                /* (type I, and after FORCE INTERRUPT: the index pulse, track 0, the head
                                          * loaded (with HLT, the system port's bit 3)) */
        s &= (uint8_t)~0x26u;
        if (!zxw_disk() || (zxw.hld && now % ZXW_TURN < 4u * ZXW_MS)) s |= 0x02u;
        if (zxw.cyl[zxw_drive()] == 0u) s |= 0x04u;
        if (zxw.hld && (zxw.sys & 0x08u)) s |= 0x20u;
    } else {
        s &= (uint8_t)~0x02u;
        if (zxw.drq) s |= 0x02u;
    }
    return s;
}
static inline void zxw_command(uint8_t c, uint32_t now)
{
    static const uint8_t RATE[4] = {6, 12, 20, 30};   /* (ms a step: the 1 MHz clock's) */
    uint32_t d = zxw_drive(), r, i;
    zxw_clock(now);
#ifdef ZXW_TRACE
    ZXW_TRACE(c);                        /* (a host tool's trace of the commands) */
#endif
    zxw.intrq = 0;
    if ((c & 0xF0u) == 0xD0u) {          /* FORCE INTERRUPT: what runs stops; the status a type I's; INTRQ now (I3) or at
                                          * the next index pulse (I2) */
        zxw.cmd = c;
        zxw.type = 1;
        zxw.ending = zxw.wait_drq = 0;
        zxw.busy = 0;
        zxw.drq = 0;
        zxw.phase = 0;
        zxw.idx_irq = (c & 0x04u) != 0u;
        if (c & 0x08u)
            zxw.intrq = 1;
        zxw.st &= 0x18u;
        zxw.unload = now + 15u * ZXW_TURN;
        return;
    }
    if (zxw.busy)                        /* (a command written while one runs: ignored) */
        return;
    zxw.cmd = c;
    zxw.idx_irq = 0;
    if (!(c & 0x80u)) {                  /* type I: RESTORE, SEEK, STEP (IN, OUT): the head moved at once */
        int32_t cy = zxw.cyl[d];
        zxw.type = 1;
        if (c & 0x08u)                   /* (h: the head loaded; neither h nor V: unloaded) */
            zxw.hld = 1;
        else if (!(c & 0x04u))
            zxw.hld = 0;
        if ((c & 0xF0u) == 0x00u) {
            cy = 0;
            zxw.trk = 0;
        } else if ((c & 0xF0u) == 0x10u) {
            cy += (int32_t)zxw.data - (int32_t)zxw.trk;
            zxw.trk = zxw.data;
        } else {
            if ((c & 0xE0u) == 0x40u) zxw.dir = 1;
            else if ((c & 0xE0u) == 0x60u) zxw.dir = -1;
            cy += zxw.dir;
            if (c & 0x10u)
                zxw.trk = (uint8_t)(zxw.trk + zxw.dir);
        }
        {
            uint32_t steps = (uint32_t)(cy > zxw.cyl[d] ? cy - zxw.cyl[d] : zxw.cyl[d] - cy);
            uint32_t t = (steps * RATE[c & 3u] + ((c & 0x04u) ? 15u : 0u)) * ZXW_MS + 100u;   /* (the steps, the settle) */
            zxw.cyl[d] = (uint8_t)(cy < 0 ? 0 : cy > 85 ? 85 : cy);
            zxw.st = 0;
            zxw_later(now, t, (uint8_t)((c & 0x04u) && zxw.cyl[d] != zxw.trk ? 0x10u : 0x00u));   /* (V: the track checked) */
        }
        return;
    }
    zxw.type = 2;
    if (!zxw_ready()) {                  /* (type II, III: not ready, the head unloaded: refused at once) */
        zxw_done(0x80u);
        return;
    }
    switch (c & 0xF0u) {
    case 0x80: case 0x90:                /* READ SECTOR: when it comes under the head (E: after 15 ms), a byte each
                                          * byte's time, the end when its CRC has passed; not there: RECORD NOT FOUND
                                          * after 5 turns' search */
        zxw.type = 2;
        if (zxw.trk != zxw.cyl[d] || zxw_sector(zxw.cyl[d], zxw_side(), zxw.sec, zxw.buf)) {
            zxw.st = 0;
            zxw_later(now, 5u * ZXW_TURN, 0x10u);
            return;
        }
        zxw.pos = 0; zxw.n = ZXW_SEC;
        zxw.phase = 1; zxw.busy = 1; zxw.drq = 0; zxw.st = 0;
        zxw.t0 = zxw.until = zxw_when(now + ((c & 0x04u) ? 15u * ZXW_MS : 0u), zxw.sec);
        zxw.wait_drq = 1;
        return;
    case 0xA0: case 0xB0:                /* WRITE SECTOR: the same times */
        zxw.type = 2;
        if (zxw.trk != zxw.cyl[d] || zxw.sec < 1u || zxw.sec > 16u) {
            zxw.st = 0;
            zxw_later(now, 5u * ZXW_TURN, 0x10u);
            return;
        }
        zxw.pos = 0; zxw.n = ZXW_SEC;
        zxw.phase = 2; zxw.busy = 1; zxw.drq = 0; zxw.st = 0;
        zxw.t0 = zxw.until = zxw_when(now + ((c & 0x04u) ? 15u * ZXW_MS : 0u), zxw.sec) - 22u * ZXW_BYTE;
        zxw.wait_drq = 1;                /* (the first byte asked for before the data's mark) */
        return;
    case 0xC0:                           /* READ ADDRESS: the next ID under the head (track, side, sector, size 1, CRC) */
        zxw.type = 3;
        {                                /* (the next sector's ID: its first byte when it comes) */
            uint32_t a = now % ZXW_TURN, k = a <= ZXW_ID0 ? 0u : (a - ZXW_ID0 + ZXW_SLOT - 1u) / ZXW_SLOT;
            zxw.until = now + (k < 16u ? ZXW_ID0 + k * ZXW_SLOT - a : ZXW_TURN + ZXW_ID0 - a);
            r = zxw_at_slot(k < 16u ? k : 0u);
        }
        zxw.buf[0] = zxw.cyl[d]; zxw.buf[1] = 0; zxw.buf[2] = (uint8_t)r; zxw.buf[3] = 1;   /* (side 0 on both sides,
                                          * as TR-DOS's FORMAT writes the IDs) */
        {                                /* (its CRC: CCITT from 0xFFFF over A1 A1 A1 FE and the four, as on a disk) */
            uint32_t crc = 0xFFFFu, k, b;
            static const uint8_t AM[4] = {0xA1, 0xA1, 0xA1, 0xFE};
            for (k = 0; k < 8u; k++) {
                crc ^= (uint32_t)(k < 4u ? AM[k] : zxw.buf[k - 4u]) << 8;
                for (b = 0; b < 8u; b++)
                    crc = (crc & 0x8000u) ? ((crc << 1) ^ 0x1021u) & 0xFFFFu : (crc << 1) & 0xFFFFu;
            }
            zxw.buf[4] = (uint8_t)(crc >> 8); zxw.buf[5] = (uint8_t)crc;
        }
        zxw.sec = zxw.cyl[d];
        zxw.pos = 0; zxw.n = 6;
        zxw.phase = 1; zxw.busy = 1; zxw.drq = 0; zxw.wait_drq = 1; zxw.st = 0;
        return;
    case 0xE0:                           /* READ TRACK: its sectors' data in turn (no gaps or marks) */
        zxw.type = 3;
        zxw_done(0x10u);
        return;
    case 0xF0:                           /* WRITE TRACK (a format): the stream taken, its sectors kept */
        zxw.type = 3;
        zxw.phase = 3; zxw.busy = 1; zxw.drq = 1; zxw.st = 0;
        zxw.ft_k = zxw.ft_mark = zxw.ft_n = 0;
        zxw.ft_count = 0;
        zxw.until = now + ZXW_TURN - now % ZXW_TURN;   /* (the next index pulse) */
        for (i = 0; i < 4u; i++) zxw.ft_id[i] = 0;
        return;
    }
}
static inline void zxw_rd_on(uint32_t now)   /* a byte gone to the CPU, or lost: the next one a byte's time on (the
                                          * disk does not wait), or the command's end */
{
    uint8_t lost = (uint8_t)(zxw.st & 0x04u);
    if (zxw.pos < zxw.n) {
        zxw.wait_drq = 1;
        zxw.until += ZXW_BYTE;
        return;
    }
    if ((zxw.cmd & 0xF0u) == 0xC0u) {    /* (READ ADDRESS: its last byte was the CRC's) */
        zxw_done(lost);
        return;
    }
    if ((zxw.cmd & 0xF0u) == 0x90u) {    /* (a multi-sector read: the next, its slot on; none past 16) */
        zxw.sec++;
        if (zxw.sec <= 16u && !zxw_sector(zxw.cyl[zxw_drive()], zxw_side(), zxw.sec, zxw.buf)) {
            zxw.pos = 0;
            zxw.t0 = zxw.until = zxw_when(zxw.until, zxw.sec);
            zxw.wait_drq = 1;
            return;
        }
        zxw.phase = 0;
        zxw.ending = 1; zxw.end_st = (uint8_t)(0x10u | lost);
        zxw.until = now + 5u * ZXW_TURN;
        return;
    }
    zxw.phase = 0;                       /* (the end when the CRC has passed) */
    zxw.ending = 1; zxw.end_st = lost;
    zxw.until += 3u * ZXW_BYTE;
}
static inline void zxw_wr_on(void)      /* a byte taken from the CPU, or a 0 in its place: the next asked for a byte's
                                          * time on, or the sector kept (a multi-sector write: the next, its slot on) */
{
    uint8_t lost = (uint8_t)(zxw.st & 0x04u);
    if (zxw.pos < zxw.n) {
        zxw.wait_drq = 1;
        zxw.until = (zxw.pos == 1u ? zxw.t0 + 22u * ZXW_BYTE : zxw.until) + ZXW_BYTE;
        return;
    }
    if (zxw_store(zxw.cyl[zxw_drive()], zxw_side(), zxw.sec, zxw.buf)) {
        zxw.phase = 0;
        zxw.ending = 1; zxw.end_st = (uint8_t)(0x10u | lost);
        zxw.until += 3u * ZXW_BYTE;
        return;
    }
    if ((zxw.cmd & 0xF0u) == 0xB0u && zxw.sec < 16u) {
        zxw.sec++;
        zxw.pos = 0;
        zxw.t0 = zxw.until = zxw_when(zxw.until + 22u * ZXW_BYTE, zxw.sec) - 22u * ZXW_BYTE;
        zxw.wait_drq = 1;
        return;
    }
    zxw.phase = 0;                       /* (the end when the CRC is written) */
    zxw.ending = 1; zxw.end_st = lost;
    zxw.until += 3u * ZXW_BYTE;
}
static inline void zxw_late(uint32_t now)   /* DRQ not served in time (the data sheet's LOST DATA): a byte read is
                                          * passed over; a byte to write is a 0, the first one missing the data's mark
                                          * ends the command, nothing written */
{
    while (zxw.drq && (zxw.phase == 1u || zxw.phase == 2u)) {
        if (zxw.phase == 2u && zxw.pos == 0u) {
            if ((int32_t)(now - zxw.t0 - 22u * ZXW_BYTE) < 0)
                return;
            zxw_done(0x04u);
            return;
        }
        if ((int32_t)(now - zxw.until - ZXW_BYTE) < 0)
            return;
        zxw.st |= 0x04u;
        zxw.drq = 0;
        if (zxw.phase == 1u) {
            zxw.pos++;
            zxw_rd_on(now);
        } else {
            zxw.buf[zxw.pos++] = 0;
            zxw_wr_on();
        }
        if (zxw.wait_drq && (int32_t)(now - zxw.until) >= 0) {
            zxw.wait_drq = 0;
            zxw.drq = 1;
        }
    }
}
static inline uint8_t zxw_data_rd(uint32_t now)
{
    uint8_t v = zxw.data;
    zxw_clock(now);
    if (zxw.phase == 1u && zxw.drq) {
        v = zxw.data = zxw.buf[zxw.pos++];
        zxw.drq = 0;
        zxw_rd_on(now);
    }
    return v;
}
static inline void zxw_data_wr(uint8_t v, uint32_t now)
{
    zxw_clock(now);
    zxw.data = v;
    if (zxw.phase == 2u && zxw.drq) {
        zxw.buf[zxw.pos++] = v;
        zxw.drq = 0;
        zxw_wr_on();
    } else if (zxw.phase == 3u) {        /* WRITE TRACK's stream: F5 (sync) F5 F5 FE: an ID (track, side, sector, size),
                                          * F7 its CRC; F5 F5 F5 FB: the data, 256 bytes, kept as that sector */
        zxw.ft_count++;
        if (zxw.ft_mark == 2u) {         /* (the data's bytes) */
            zxw.buf[zxw.ft_n++] = v;
            if (zxw.ft_n == 0u) {        /* (256 taken: wrapped) */
                zxw_store(zxw.cyl[zxw_drive()], zxw_side(), zxw.ft_id[2], zxw.buf);
                zxw.ft_mark = 0;
            }
        } else if (zxw.ft_mark == 1u) {  /* (the ID's four bytes) */
            zxw.ft_id[zxw.ft_k++] = v;
            if (zxw.ft_k >= 4u)
                zxw.ft_mark = 0;
        } else if (v == 0xF5u)
            zxw.ft_k = (uint8_t)(zxw.ft_k < 3u ? zxw.ft_k + 1u : 3u);
        else {
            if (zxw.ft_k >= 1u && v == 0xFEu) { zxw.ft_mark = 1; zxw.ft_k = 0; return; }
            if (zxw.ft_k >= 1u && v == 0xFBu) { zxw.ft_mark = 2; zxw.ft_n = 0; zxw.ft_k = 0; return; }
            zxw.ft_k = 0;
        }
        if (zxw.ft_count >= 6250u)       /* (a turn's bytes: the track done) */
            zxw_done(0);
    }
}
static inline uint8_t zxw_in(uint32_t p, uint32_t now)
{
    switch (p & 0xE0u) {
    case 0x00: { uint8_t s = zxw_status(now); zxw.intrq = 0; return s; }   /* 1F (the read clears INTRQ) */
    case 0x20: return zxw.trk;                          /* 3F */
    case 0x40: return zxw.sec;                          /* 5F */
    case 0x60: return zxw_data_rd(now);                    /* 7F */
    default: zxw_clock(now); return (uint8_t)((zxw.intrq ? 0x80u : 0u) | (zxw.drq ? 0x40u : 0u));   /* FF: INTRQ, DRQ
                                          * (bits 0-5 read 0) */
    }
}
static inline void zxw_out(uint32_t p, uint8_t v, uint32_t now)
{
#ifdef ZXW_TRACE_OUT
    ZXW_TRACE_OUT(p, v);                 /* (a host tool's trace of the writes) */
#endif
    switch (p & 0xE0u) {
    case 0x00: zxw_command(v, now); break;
    case 0x20: zxw.trk = v; break;
    case 0x40: zxw.sec = v; break;
    case 0x60: zxw_data_wr(v, now); break;
    default:
        if (!(v & 0x04u))                /* (the controller held in reset) */
            zxw_reset();
        zxw.sys = v;
        break;
    }
}
