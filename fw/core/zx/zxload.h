/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxload.h: 48 BASIC's tape loader, LD-BYTES (0x0556), as the original's: measured as a black box on its bus (each port
 * read, port write and memory write with its T-state, the ULA's contention off and on; specs/rom.md "LD-BYTES") and
 * made here as a timed state machine: every access at the original's T-state, its contention through the bus's own
 * functions (zx48.h), its fetches counted for R, its registers, flags and stack bytes as it leaves them. ZX/FM's ROM
 * runs it from LD_RUN's loop (zxfm48.asm): each turn goes on up to the run's end, and the next turn comes at the
 * T-state of its next access (zl_turn). Included by zxos.h.
 *
 * The schedule measured (T-states between accesses; R the fetches of the stretch):
 * - the edge wait: the port 0x7FFE read every 59 T-states (9 fetches), B one up before each (at 0: back, Z set, 15
 *   T-states after the pass's start); SPACE down (bit 0 clear): back 15 after the read's end; EAR (bit 6) not the
 *   level C's bit 5 holds: the edge: C's bits turned, the border written ((C AND 7) OR 8) 60 after the read's end,
 *   back 14 after the write (carry set); its first read 358 + 23 after the end of the call's push (CALL's 17), or,
 *   for a pulse's second half (the first's edge found), 377 + 23 after the first's border write;
 * - LD-BYTES: the border 0x0F 30 in; 0x053F pushed (its return through the end below); the port 0x0FFE read: C its
 *   EAR in bit 5, 2 in bits 0-1; then the edges wanted: one (a timeout tries again; SPACE ends); a second's wait (HL
 *   0x0415 rounds of B's count down, 13 T-states a round, B's own first); a pulse pair (two halves); 256 pairs of the
 *   pilot, B from 0x9C, each over 0xC6 (else from the first edge again); then halves from B 0xC9 till one under
 *   0xD4 (the sync's first), the sync's second; the colours from C XOR 3; each byte's 8 bits as pulse pairs from B
 *   0xB0 (a byte's first from 0xB2), a bit 1 when B ends over 0xCB; the first byte against the flag (A at the call;
 *   another: back), each next one stored at IX (or, carry reset at the call, compared: another: back), DE counted
 *   down, H the bytes XORed; DE at 0: the last byte is the parity: back with A H, CP 1's flags (carry: all right);
 * - its end (the address pushed first): AF pushed, the border from BORDCR, the port 0x7FFE read (SPACE: report D),
 *   interrupts on, AF back, RET. */

static struct {
    int32_t t;                          /* the next access's (or instruction's) T-state, from frame fr's start */
    uint32_t fr;
    uint32_t st;                        /* where it goes on (the source's line numbers: a protothread) */
    uint32_t ret;                       /* where the edge wait goes back to */
    uint32_t pc;                        /* the original's return address its edge wait pushed (0: a pulse's second half) */
    uint32_t two;                       /* the wait is a pulse pair's (two halves) */
    uint32_t n;                         /* fetches since the call (R) */
    int32_t lim;                        /* this turn's end: the run's */
    uint8_t r0;                         /* R at the call */
    uint8_t res;                        /* how the wait ended: 0 none (B to 0), 1 an edge, 2 SPACE */
    uint8_t m1;                         /* the RET into its end: 4 (RET) or 5 T-states (RET cc) before its reads */
    uint16_t popped;                    /* the address the last RET took */
    uint16_t at, sp0;                   /* the address called; the stack then */
    uint8_t data;                       /* its bytes begun (FAST FORWARD: zxos.h's zo_ld_ff) */
    z80_pair_t af0, af20, bc0, de0, hl0, ix0;   /* (the registers of the call) */
    uint8_t space;                      /* SPACE down at the end's read */
} zl;

static void zl_wr(uint32_t a, uint32_t v)       /* a write at zl.t: its 3 T-states, contended as the bus has it */
{
    a &= 0xFFFFu;
    ZX_TRACE_WR(a, zl.t);
    if (zx.cont[a >> 14]) zl.t += (int32_t)zx_delay(zl.t);
    zl.t += 3;
    zo_po(a, v & 0xFFu);
}
static uint32_t zl_rd(uint32_t a)               /* a read at zl.t */
{
    a &= 0xFFFFu;
    ZX_TRACE_RD(a);
    if (zx.cont[a >> 14]) zl.t += (int32_t)zx_delay(zl.t);
    zl.t += 3;
    return zo_pk(a);
}
static uint32_t zl_in(z80_t *z, uint32_t p, uint32_t pc)   /* a port read, its I/O cycle at zl.t (pc: AUTO PLAY's view) */
{
    uint32_t r;
    zx_tape_detect(pc, z->bc.b.h, zl.t);
    r = zx_in_xip(zl.t, p);
    zl.t = (int32_t)(r & 0xFFFFFF00u) / 256;   /* (the T-state back with its sign: a read the last frame left, taken
                                         * after its end, comes at a negative one; r >> 8 made it 2^24 more, and the
                                         * loader then waited for good, the tape playing on past the block) */
    return r & 0xFFu;
}
static void zl_call(z80_t *z, uint32_t ret)     /* CALL: 17 T-states, the return address pushed 11 in */
{
    zl.t += 11;
    zl_wr(z->sp.w - 1u, ret >> 8);
    zl_wr(z->sp.w - 2u, ret);
    z->sp.w = (uint16_t)(z->sp.w - 2u);
    zl.n += 1;
}
static uint32_t zl_pop2(z80_t *z, uint32_t m1)  /* RET / RET cc taken / POP: m1 T-states, then the two reads */
{
    uint32_t v;
    zl.t += (int32_t)m1;
    v = zl_rd(z->sp.w);
    v |= zl_rd(z->sp.w + 1u) << 8;
    z->sp.w = (uint16_t)(z->sp.w + 2u);
    zl.n += 1;
    zl.popped = (uint16_t)v;
    return v;
}
static void zl_i(uint32_t t, uint32_t n) { zl.t += (int32_t)t; zl.n += n; }

#if defined(__GNUC__) && !defined(__clang__)   /* (the protothread's cases fall through on purpose) */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
/* the protothread: ZL_AT() before each instruction with an access: past the run's end, the turn ends there */
#define ZL_AT() do { zl.st = __LINE__; case __LINE__: if (zl.t >= zl.lim) return 0; } while (0)
#define ZL_EDGE(two_, pc_) do { zl.two = (two_); zl.pc = (pc_); zl.ret = __LINE__; zl.st = ZL_WAIT; goto again; \
                                case __LINE__:; } while (0)
enum { ZL_START = 1, ZL_WAIT, ZL_FIRST, ZL_PILOT, ZL_SYNC, ZL_BIT, ZL_END, ZL_LOOP, ZL_DONE, ZL_RET, ZL_READ, ZL_BYTE,
       ZL_E2, ZL_E1, ZL_CPA, ZL_RETNZ, ZL_MARK };

static uint32_t zl_ldret(z80_t *z)       /* its end (0x053F, the address pushed first): AF kept, the border, SPACE, EI */
{
    uint32_t b, v;
    zl.t += 5;                          /* (AF pushed) */
    zl_wr(z->sp.w - 1u, z->af.b.h); zl_wr(z->sp.w - 2u, z->af.b.l); z->sp.w = (uint16_t)(z->sp.w - 2u);
    zl.n += 1;
    zl.t += 10; (void)zl_rd(SV_BORDCR); zl.n += 1;
    b = (zo_pk(SV_BORDCR) & 0x38u) >> 3;
    zl_i(7 + 12 + 7, 5);
    zl.t = zx_out_xip(zl.t, b << 8 | 0xFEu, (uint8_t)b);
    zl_i(14, 2);
    v = zl_in(z, 0x7FFEu, 2);
    zl_i(8, 2);
    z->iff1 = z->iff2 = 1;
    if (!(v & 1u)) { zl_i(7, 1); return 2; }   /* (SPACE: report D) */
    zl_i(12, 1);
    z->af.w = (uint16_t)zl_pop2(z, 4);
    z->pc = (uint16_t)zl_pop2(z, 4);
    return 1;
}
static uint32_t zl_end(z80_t *z)         /* the RET out of the loader: into its end if the call pushed it, else back */
{
    if (zl.t >= zl.lim) return 0;
    if (zl_pop2(z, zl.m1) == 0x053Fu)
        return zl_ldret(z);
    z->pc = zl.popped;
    return 1;
}

/* the machine from zl.st; 0: the turn's end (zl.t its next access), 1: back to the caller (z's pc set), 2: report D */
static uint32_t zl_go(z80_t *z)
{
    z80_pair_t x;
    uint32_t v, c, l, o;
again:
    switch (zl.st) {
    case ZL_START:
        z->af2 = z->af;                 /* (the flag and LOAD kept, with INC D's flags) */
        z->af2.b.l = (uint8_t)((z->af.b.l & 1u) | (zo_inc_flags(z->de.b.h, 0) & ~1u));
        zl_i(30, 6);
    case ZL_RET:                        /* (from the border on: zl_start sets the time before it) */
        z->iff1 = z->iff2 = 0;
        ZL_AT();
        z->af.b.h = 0x0F;
        zl.t = zx_out_xip(zl.t, 0x0FFEu, 0x0F);   /* (the border white, MIC on) */
        zl_i(15, 2);
        ZL_AT();
        zl.pc = 0x053Fu;                /* (its end's address: the return through it) */
        zl_wr(z->sp.w - 1u, zl.pc >> 8); zl_wr(z->sp.w - 2u, zl.pc); z->sp.w = (uint16_t)(z->sp.w - 2u);
        zl_i(7, 1);
    case ZL_READ:                       /* (the port read with A's row: C the level) */
        ZL_AT();
        v = zl_in(z, (uint32_t)z->af.b.h << 8 | 0xFEu, 1);
        z->af.b.h = (uint8_t)(((v >> 1) & 0x20u) | 2u);
        zl_i(4 + 7 + 7, 3);
        z->bc.b.l = z->af.b.h;
        zl_i(4, 1);
    case ZL_CPA:
        z->af.b.l = (uint8_t)(0x42u | (z->af.b.h & 0x28u));   /* (CP A) */
        zl_i(4, 1);
    case ZL_RETNZ:
        if (!(z->af.b.l & Z80_FZ)) { zl.m1 = 5; zl.st = ZL_END; goto again; }
        zl_i(5, 1);
    case ZL_FIRST:                      /* the first edge (none: again; SPACE: the end) */
        ZL_AT();
        ZL_EDGE(0, 0x056Fu);
        if (zl.res == 0) { zl_i(17, 2); zl.st = ZL_FIRST; goto again; }
        if (zl.res == 2) { zl_i(12, 1); zl.m1 = 5; zl.st = ZL_END; goto again; }
        v = z->bc.b.h ? z->bc.b.h : 256u;   /* (a second's wait: HL 0x0415 rounds of B's count down) */
        zl_i(7 + 10, 2);
        zl.t += (int32_t)(13u * v - 5u + 26u + 1043u * (13u * 256u - 5u + 26u) + 13u * 256u - 5u + 21u);
        zl.n += v + 1044u * 256u + 1045u * 4u;
        z->bc.b.h = 0; z->hl.w = 0;
        z->af.b.h = 0; z->af.b.l = 0x44u;   /* (OR L: zero) */
        ZL_AT();
        ZL_EDGE(1, 0x057Eu);
        if (zl.res != 1) goto fail;
        zl_i(14, 2);
    case ZL_PILOT:                      /* the pilot: 256 pulse pairs, each B from 0x9C to over 0xC6 */
        z->bc.b.h = 0x9C;
        ZL_AT();
        ZL_EDGE(1, 0x0585u);
        if (zl.res != 1) goto fail;
        z->af.b.h = 0xC6; z->af.b.l = (uint8_t)zo_cp_flags(0xC6, z->bc.b.h);
        if (!(z->af.b.l & 1u)) { zl_i(30, 4); zl.st = ZL_FIRST; goto again; }   /* (too short: the first edge again) */
        z->af.b.l = (uint8_t)zo_inc_flags(z->hl.b.h, 1);
        z->hl.b.h = (uint8_t)(z->hl.b.h + 1u);
        if (z->hl.b.h) { zl_i(48, 7); zl.st = ZL_PILOT; goto again; }
        zl_i(43, 7);
    case ZL_SYNC:                       /* the sync: halves from B 0xC9, till one under 0xD4; then its second */
        z->bc.b.h = 0xC9;
        ZL_AT();
        ZL_EDGE(0, 0x0594u);
        if (zl.res != 1) goto fail;
        z->af.b.h = z->bc.b.h; z->af.b.l = (uint8_t)zo_cp_flags(z->bc.b.h, 0xD4);
        if (!(z->af.b.l & 1u)) { zl_i(37, 5); zl.st = ZL_SYNC; goto again; }
        zl_i(25, 4);
        ZL_AT();
        ZL_EDGE(0, 0x059Eu);
        if (zl.res != 1) { zl.m1 = 5; zl.st = ZL_END; goto again; }
        z->bc.b.l ^= 3u;
        z->af.b.h = z->bc.b.l; z->af.b.l = (uint8_t)zo_szp(z->bc.b.l);
        zl_i(20, 4);
    case ZL_MARK:                       /* (the bytes from here: H 0, B 0xB0, the marker) */
        zl.data = 1;
        z->hl.b.h = 0; z->bc.b.h = 0xB0; z->hl.b.l = 1;
        zl_i(33, 4);
    case ZL_BIT:                        /* a bit: a pulse pair, 1 when B ends over 0xCB */
        ZL_AT();
        ZL_EDGE(1, 0x05CDu);
        if (zl.res != 1) { zl.m1 = 5; zl.st = ZL_END; goto again; }
        c = 0xCBu < z->bc.b.h; l = z->hl.b.l; o = l >> 7;
        z->af.b.h = 0xCB;
        z->hl.b.l = (uint8_t)(l << 1 | c);
        z->af.b.l = (uint8_t)((zo_szp(z->hl.b.l) & ~1u) | o);   /* (RL L's) */
        z->bc.b.h = 0xB0;
        zl_i(41, 7);
        if (!o) { zl.st = ZL_BIT; goto again; }
        z->af.b.h = (uint8_t)(z->hl.b.h ^ z->hl.b.l);   /* (H the bytes XORed; DE 0: the parity was the last) */
        z->hl.b.h = z->af.b.h;
        z->af.b.h = (uint8_t)(z->de.b.h | z->de.b.l);
        z->af.b.l = (uint8_t)zo_szp(z->af.b.h);
        zl_i(20, 5);
        if (!z->de.w) {
            zl_i(7 + 4 + 7, 3);
            z->af.b.h = z->hl.b.h; z->af.b.l = (uint8_t)zo_cp_flags(z->hl.b.h, 1);
            zl.m1 = 4; zl.st = ZL_END; goto again;
        }
        zl_i(12, 1);
    case ZL_BYTE:                       /* (the byte in L: the flag's, or stored, or compared) */
        x = z->af; z->af = z->af2; z->af2 = x;
        zl_i(4, 1);
        if (!(z->af.b.l & Z80_FZ)) {    /* (the first: the flag) */
            c = z->bc.b.l;
            zl_i(12, 1);
            z->bc.b.l = (uint8_t)(c << 1 | (z->af.b.l & 1u));
            z->af.b.l = (uint8_t)((zo_szp(z->bc.b.l) & ~1u) | (c >> 7));
            zl_i(8, 2);
            z->af.b.h ^= z->hl.b.l;
            z->af.b.l = (uint8_t)zo_szp(z->af.b.h);
            zl_i(4, 1);
            if (z->af.b.h) { zl.m1 = 5; zl.st = ZL_END; goto again; }
            c = z->bc.b.l;
            z->af.b.h = (uint8_t)(c >> 1 | (z->af.b.l & 1u) << 7);
            z->af.b.l = (uint8_t)((z->af.b.l & 0xC4u) | (c & 1u) | (z->af.b.h & 0x28u));
            z->bc.b.l = z->af.b.h;
            z->de.w = (uint16_t)(z->de.w + 1u);
            zl_i(5 + 4 + 4 + 4 + 6 + 12, 6);
        } else if (z->af.b.l & 1u) {    /* (LOAD: stored at IX) */
            zl_i(7 + 7, 2);
            ZL_AT();
            zl_i(16, 2);
            zl_wr(z->ix.w, z->hl.b.l);
            zl_i(12 + 10, 3);
            z->ix.w = (uint16_t)(z->ix.w + 1u);
        } else {                        /* (VERIFY: compared with IX's) */
            zl_i(7 + 12, 2);
            ZL_AT();
            zl_i(16, 2);
            z->af.b.h = (uint8_t)(zl_rd(z->ix.w) ^ z->hl.b.l);
            z->af.b.l = (uint8_t)zo_szp(z->af.b.h);
            zl_i(4, 1);
            if (z->af.b.h) { zl.m1 = 5; zl.st = ZL_END; goto again; }
            zl_i(5 + 10, 3);
            z->ix.w = (uint16_t)(z->ix.w + 1u);
        }
        z->de.w = (uint16_t)(z->de.w - 1u);
        x = z->af; z->af = z->af2; z->af2 = x;
        z->bc.b.h = 0xB2; z->hl.b.l = 1;
        zl_i(6 + 4 + 7 + 7, 4);
        zl.st = ZL_BIT;
        goto again;

    case ZL_WAIT:                       /* the edge wait: called (zl.pc pushed), one edge or a pulse pair's two */
        if (zl.pc) {
            if (zl.two) {
                ZL_AT();
                zl_call(z, zl.pc);
                zl.pc = 0x05E6u;
            }
            ZL_AT();
            zl_call(z, zl.pc);
            zl_i(358, 46);
            z->af.b.h = 0; z->af.b.l = 0x54u;   /* (the wait before: A 0, AND A's flags) */
        }
        if (0) {
    case ZL_E2:                         /* (LD-EDGE-2 called by a program: its own wait's call, then the pair) */
            ZL_AT();
            zl_call(z, 0x05E6u);
            zl.two = 1;
    case ZL_E1:                         /* (LD-EDGE-1 called by a program) */
            zl_i(358, 46);
            z->af.b.h = 0; z->af.b.l = 0x54u;
            zl.ret = ZL_DONE;
        }
    case ZL_LOOP:
        for (;;) {                      /* (a pass: B up, at 0 back) */
            z->af.b.l = (uint8_t)zo_inc_flags(z->bc.b.h, z->af.b.l & 1u);
            z->bc.b.h = (uint8_t)(z->bc.b.h + 1u);
            if (!z->bc.b.h) { zl_i(4, 1); zl.res = 0; goto back; }
            zl_i(23, 4);
            ZL_AT();
            v = zl_in(z, 0x7FFEu, 0x05EDu);
            c = (v >> 1) | (uint32_t)(z->af.b.l & 1u) << 7;   /* (RRA) */
            if (!(v & 1u)) {            /* (SPACE) */
                z->af.b.h = (uint8_t)c;
                z->af.b.l = (uint8_t)((z->af.b.l & 0xC4u) | (c & 0x28u));
                zl_i(4, 1); zl.res = 2; goto back;
            }
            if (!((c ^ z->bc.b.l) & 0x20u)) {
                z->af.b.h = 0; z->af.b.l = 0x54u;
                zl_i(32, 5);
                continue;
            }
            z->bc.b.l = (uint8_t)~z->bc.b.l;   /* (the edge: the level and the colour turned, the border) */
            zl_i(60, 11);
            ZL_AT();
            v = (z->bc.b.l & 7u) | 8u;
            zl.t = zx_out_xip(zl.t, v << 8 | 0xFEu, (uint8_t)v);
            z->af.b.h = (uint8_t)v;
            z->af.b.l = (uint8_t)((zo_szp(v) & 0xC4u) | 1u | (v & 0x28u));   /* (OR's, then SCF) */
            zl.res = 1;
            zl_i(4, 1);
            (void)zl_pop2(z, 4);
            if (zl.two) {               /* (the pair's second half: on at once) */
                zl.two = 0;
                zl_i(5 + 358, 47);
                z->af.b.h = 0; z->af.b.l = 0x54u;
                continue;
            }
            zl.st = zl.ret;
            goto again;
        }
    back:                               /* (no edge, or SPACE: back, through the pair's RET NC too) */
        (void)zl_pop2(z, 5);
        if (zl.two) { zl.two = 0; (void)zl_pop2(z, 5); }
        zl.st = zl.ret;
        goto again;

    case ZL_END:
        return zl_end(z);
    case ZL_DONE:                       /* (back where the program's call came from) */
        z->pc = zl.popped;
        return 1;
    }
    return 1;

fail:                                   /* (a wait that ended without its edge: SPACE the end, none from the first edge) */
    if (zl.res == 2) { zl_i(12, 1); zl.m1 = 5; zl.st = ZL_END; goto again; }
    zl_i(17, 2);
    zl.st = ZL_FIRST;
    goto again;
}
#undef ZL_AT
#undef ZL_EDGE
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/* LD-BYTES's call (the hook at 0x0556, or its hand-over: by_hook 0, its ED 0F's 8 T-states and 2 fetches in): its time
 * from the call's T-state; a turn now */
static uint32_t zl_turn(z80_t *z);
static uint32_t zl_start(z80_t *z, uint32_t by_hook, uint32_t at)   /* at: the entry's address */
{
    zl.t = z->t - (by_hook ? 0 : 8);
    zl.fr = zx.frames;
    zl.n = 0;
    zl.r0 = (uint8_t)(z->r - (by_hook ? 0u : 2u));
    zl.lim = zx.run_end;
    zl.st = ZL_START;
    zl.at = (uint16_t)at; zl.sp0 = z->sp.w; zl.data = 0;
    zl.af0 = z->af; zl.af20 = z->af2; zl.bc0 = z->bc; zl.de0 = z->de; zl.hl0 = z->hl; zl.ix0 = z->ix;
    switch (at) {                       /* (the points programs enter it at, as measured: the time to that point) */
    case 0x0557: z->af2 = z->af; z->de.b.h = (uint8_t)(z->de.b.h - 1u); zl_i(26, 5); zl.st = ZL_RET; break;
    case 0x0559: z->de.b.h = z->de.b.h; zl_i(18, 3); zl.st = ZL_RET; break;
    case 0x0561:                        /* (the program's HL pushed for the end: its own return) */
        zl.t += 5; zl_wr(z->sp.w - 1u, z->hl.b.h); zl_wr(z->sp.w - 2u, z->hl.b.l); z->sp.w = (uint16_t)(z->sp.w - 2u);
        zl_i(7, 2); zl.st = ZL_READ; break;
    case 0x0562: zl_i(7, 1); zl.st = ZL_READ; break;
    case 0x0569: z->bc.b.l = z->af.b.h; zl_i(4, 1); zl.st = ZL_CPA; break;
    case 0x056A: zl.st = ZL_CPA; break;
    case 0x056B: zl.st = ZL_RETNZ; break;
    case 0x056C: zl.st = ZL_FIRST; break;
    case 0x0580: zl_i(7, 1); zl.st = ZL_PILOT; break;
    case 0x058F: zl_i(7, 1); zl.st = ZL_SYNC; break;
    case 0x05A3: zl.st = ZL_MARK; break;
    case 0x05A9: zl.data = 1; zl.st = ZL_BYTE; break;
    case 0x05E3: zl.st = ZL_E2; break;
    case 0x05E7: zl.st = ZL_E1; break;
    case 0x053F: if (zl_ldret(z) == 2) return zo_raise(z, 13);
        z->t = zl.t; z->r = (uint8_t)((zl.r0 & 0x80u) | ((zl.r0 + zl.n) & 0x7Fu)); return z->pc;
    }
    return zl_turn(z);
}
static uint32_t zl_turn(z80_t *z)        /* a turn: on up to the run's end; then LD_RUN's loop, its next turn timed */
{
    uint32_t r;
    while (zl.fr != zx.frames) { zl.t -= (int32_t)zx.frame_t; zl.fr++; }
    zl.lim = zx.run_end;
    r = zl_go(z);
    if (!r) {                           /* (the next turn at zl.t: LD_RUN's JR and hand-over, 20 T-states, before it; at
                                         * most the run's end, as a CPU's time runs: the tape's signal and the sound's
                                         * events see the T-state it has) */
        int32_t w = zl.t - 20;
        if (w > zl.lim) w = zl.lim;
        if (w > z->t) z->t = w;
        return ZXA_LD_RUN + 3u;
    }
    z->t = zl.t;
    z->r = (uint8_t)((zl.r0 & 0x80u) | ((zl.r0 + zl.n) & 0x7Fu));
    if (r == 2) return zo_raise(z, 13);  /* (SPACE at the end: report D) */
    return z->pc;
}
