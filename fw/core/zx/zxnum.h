/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxnum.h: the Spectrum's numbers, the 5-byte form (specs/rom.md, the numbers), for ZX/FM's own BASIC: written from the
 * documented format, with integer arithmetic only (the FM-1's firmware uses no floating point).
 *   a small integer (-65535..65535): 00, its sign (00 or FF), the value low and high (a negative one as 65536 + v), 00;
 *   otherwise: the exponent + 128, then 32 bits of mantissa (0.1mmm... binary), its top bit replaced by the sign.
 *   zxn_from_int / zxn_to_int, zxn_add / sub / mul / div / neg, zxn_cmp, zxn_int (INT: down), zxn_parse (decimal text),
 *   zxn_fmt (as PRINT shows it). Each returns 0, or a report (6: Number too big; ...). */
typedef struct { uint8_t b[5]; } zxn;
typedef struct { int32_t e; uint32_t m; uint32_t s; } zxn_u;   /* m * 2^(e - 32), m's bit 31 set (or m 0: zero) */

static void zxn_unpack(const zxn *a, zxn_u *u)
{
    if (!a->b[0]) {                     /* (a small integer) */
        int32_t v = (int32_t)(a->b[2] | (uint32_t)a->b[3] << 8);
        if (a->b[1]) v -= 65536;
        u->s = v < 0;
        u->m = (uint32_t)(v < 0 ? -v : v);
        u->e = 32;
        if (!u->m) return;
        while (!(u->m & 0x80000000u)) { u->m <<= 1; u->e--; }
        return;
    }
    u->e = (int32_t)a->b[0] - 128;
    u->s = a->b[1] >> 7;
    u->m = (uint32_t)(a->b[1] | 0x80u) << 24 | (uint32_t)a->b[2] << 16 | (uint32_t)a->b[3] << 8 | a->b[4];
}
static int zxn_pack(const zxn_u *u, zxn *a)   /* a small integer whenever the value is one */
{
    if (!u->m) { a->b[0] = a->b[1] = a->b[2] = a->b[3] = a->b[4] = 0; return 0; }
    if (u->e >= 1 && u->e <= 16) {      /* (an integer below 65536?) */
        uint32_t sh = (uint32_t)(32 - u->e);
        if (!(u->m & ((1u << sh) - 1u))) {
            uint32_t v = u->m >> sh;
            a->b[0] = 0;
            a->b[1] = u->s ? 0xFFu : 0u;
            if (u->s) v = 65536u - v;
            a->b[2] = (uint8_t)v; a->b[3] = (uint8_t)(v >> 8); a->b[4] = 0;
            return 0;
        }
    }
    if (u->e + 128 > 255)
        return 6;                       /* (Number too big) */
    if (u->e + 128 < 1) { a->b[0] = a->b[1] = a->b[2] = a->b[3] = a->b[4] = 0; return 0; }   /* (too small: zero) */
    a->b[0] = (uint8_t)(u->e + 128);
    a->b[1] = (uint8_t)((u->m >> 24 & 0x7Fu) | (u->s ? 0x80u : 0u));
    a->b[2] = (uint8_t)(u->m >> 16); a->b[3] = (uint8_t)(u->m >> 8); a->b[4] = (uint8_t)u->m;
    return 0;
}
static int zxn_norm64(uint64_t m, int32_t e, uint32_t s, zxn *r)   /* m * 2^(e - 64) rounded to 32 bits */
{
    zxn_u u;
    if (!m) { u.m = 0; return zxn_pack(&u, r); }
    while (!(m & 0x8000000000000000ull)) { m <<= 1; e--; }
    m += 0x80000000ull;                 /* (to the nearest) */
    if (m < 0x80000000ull) { m = 0x8000000000000000ull; e++; }
    u.m = (uint32_t)(m >> 32); u.e = e; u.s = s;
    return zxn_pack(&u, r);
}
static int zxn_packf(const zxn_u *u, zxn *a)   /* the 5-byte float form whatever the value (an integral one too) */
{
    if (!u->m) { a->b[0] = a->b[1] = a->b[2] = a->b[3] = a->b[4] = 0; return 0; }
    if (u->e + 128 > 255)
        return 6;                       /* (Number too big) */
    if (u->e + 128 < 1) { a->b[0] = a->b[1] = a->b[2] = a->b[3] = a->b[4] = 0; return 0; }
    a->b[0] = (uint8_t)(u->e + 128);
    a->b[1] = (uint8_t)((u->m >> 24 & 0x7Fu) | (u->s ? 0x80u : 0u));
    a->b[2] = (uint8_t)(u->m >> 16); a->b[3] = (uint8_t)(u->m >> 8); a->b[4] = (uint8_t)u->m;
    return 0;
}
static int32_t zxn_small(const zxn *a) { int32_t v = (int32_t)(a->b[2] | (uint32_t)a->b[3] << 8); return a->b[1] ? v - 65536 : v; }
static int zxn_int_or_float(int64_t v, zxn *r)   /* a result of two small integers: a small one when it fits (-65536 ..
                                         * 65535: 00 FF 00 00 00 is -65536), else a float (exact up to 2^32) */
{
    zxn_u u;
    if (v >= -65536 && v <= 65535) {
        uint32_t w = (uint32_t)(v < 0 ? v + 65536 : v);
        r->b[0] = 0; r->b[1] = v < 0 ? 0xFFu : 0u; r->b[2] = (uint8_t)w; r->b[3] = (uint8_t)(w >> 8); r->b[4] = 0;
        return 0;
    }
    u.s = v < 0;
    u.m = (uint32_t)(v < 0 ? -v : v);
    u.e = 32;
    while (!(u.m & 0x80000000u)) { u.m <<= 1; u.e--; }
    return zxn_packf(&u, r);
}
static int zxn_from_int(int32_t v, zxn *r)
{
    uint64_t m = (uint64_t)(uint32_t)(v < 0 ? -v : v) << 32;
    return zxn_norm64(m, 32, v < 0, r);
}
/* addition as the original's (measured: its results on 23,000 sums and differences, random and probing, every bit
 * the same): two small integers give a small integer when it fits; else in two's complement with 24 guard bits, the
 * smaller exponent's operand shifted to the larger's (floored), the sum rounded at the larger's last bit (a tie up
 * when positive, towards zero when negative), a carry's bit out rounded again the same way, then normalized (the bits
 * a cancellation brings in zeros): a float, whatever its value */
static int zxn_add(zxn *r, const zxn *a, const zxn *b)
{
    zxn_u x, y, z;
    int64_t X, Y, S;
    uint64_t M;
    int32_t d;
    if (!a->b[0] && !b->b[0])
        return zxn_int_or_float((int64_t)zxn_small(a) + zxn_small(b), r);
    zxn_unpack(a, &x); zxn_unpack(b, &y);
    if (!x.m) { *r = *b; return 0; }
    if (!y.m) { *r = *a; return 0; }
    if (y.e > x.e) { zxn_u t = x; x = y; y = t; }
    d = x.e - y.e;
    X = (int64_t)((uint64_t)x.m << 24);
    Y = (int64_t)((uint64_t)y.m << 24);
    if (x.s) X = -X;
    if (y.s) Y = -Y;
    Y = d >= 62 ? (Y < 0 ? -1 : 0) : Y >> d;   /* (an arithmetic shift: floored) */
    S = X + Y;
    z.s = S < 0;
    M = (uint64_t)(S < 0 ? -S : S);
    M = (M + (1u << 23) - z.s) >> 24;   /* (at the larger's last bit) */
    z.e = x.e;
    if (M >= (1ull << 32)) {            /* (a carry: the bit out rounded again) */
        uint32_t out = (uint32_t)(M & 1u);
        M >>= 1;
        z.e++;
        if (out && !z.s) M++;
        if (M >= (1ull << 32)) { M >>= 1; z.e++; }
    }
    if (!M) return zxn_from_int(0, r);
    while (!(M & 0x80000000u)) { M <<= 1; z.e--; }
    z.m = (uint32_t)M;
    return zxn_packf(&z, r);
}
static void zxn_neg(zxn *a)
{
    zxn_u u;
    zxn_unpack(a, &u);
    if (u.m) u.s ^= 1u;
    zxn_pack(&u, a);
}
static int zxn_sub(zxn *r, const zxn *a, const zxn *b) { zxn nb = *b; zxn_neg(&nb); return zxn_add(r, a, &nb); }
static int zxn_mul(zxn *r, const zxn *a, const zxn *b)   /* two small integers: a small one when it fits; else the
                                         * product rounded to the nearest (half up), a float (measured: as the original's) */
{
    zxn_u x, y;
    uint64_t m;
    int32_t e;
    if (!a->b[0] && !b->b[0])
        return zxn_int_or_float((int64_t)zxn_small(a) * zxn_small(b), r);
    zxn_unpack(a, &x); zxn_unpack(b, &y);
    if (!x.m || !y.m) return zxn_from_int(0, r);
    m = (uint64_t)x.m * y.m;
    e = x.e + y.e;
    while (!(m & 0x8000000000000000ull)) { m <<= 1; e--; }
    m += 0x80000000ull;
    if (m < 0x80000000ull) { m = 0x8000000000000000ull; e++; }
    x.m = (uint32_t)(m >> 32); x.e = e; x.s ^= y.s;
    return zxn_packf(&x, r);
}
static int zxn_div(zxn *r, const zxn *a, const zxn *b)
{
    zxn_u x, y;
    uint64_t q = 0, rem;
    uint32_t i;
    zxn_unpack(a, &x); zxn_unpack(b, &y);
    if (!y.m) return 6;                 /* (Number too big: a division by zero) */
    if (!x.m) return zxn_from_int(0, r);
    rem = x.m;                          /* (33 quotient bits, x.m / y.m with 32 after the point, by shifting and
                                         * subtracting: no 64-bit division) */
    for (i = 0; i < 33u; i++) {
        q <<= 1;
        if (rem >= y.m) { rem -= y.m; q |= 1u; }
        rem <<= 1;
    }
    x.e -= y.e;                         /* (as the original's, measured: a 33-bit quotient rounded on its last bit, half
                                         * up; one of 32 bits as it is: truncated) */
    if (q >= 0x100000000ull) {
        q = (q + 1u) >> 1;
        x.e++;
        if (q >= 0x100000000ull) { q >>= 1; x.e++; }
    }
    x.m = (uint32_t)q;
    x.s ^= y.s;
    return zxn_packf(&x, r);
}
static int zxn_cmp(const zxn *a, const zxn *b)   /* -1, 0, 1 */
{
    zxn d;
    zxn_u u;
    zxn_sub(&d, a, b);
    zxn_unpack(&d, &u);
    return !u.m ? 0 : u.s ? -1 : 1;
}
static int zxn_int(zxn *r, const zxn *a)   /* INT: the integer at or below */
{
    zxn_u u;
    uint32_t sh;
    zxn_unpack(a, &u);
    if (!u.m || u.e >= 32) { *r = *a; return 0; }
    if (u.e <= 0) return zxn_from_int(u.s ? -1 : 0, r);
    sh = (uint32_t)(32 - u.e);
    if (u.m & ((1u << sh) - 1u)) {
        u.m &= ~((1u << sh) - 1u);
        if (u.s) {                      /* (a negative fraction: one further down) */
            zxn t, one;
            zxn_pack(&u, &t);
            zxn_from_int(1, &one);
            return zxn_sub(r, &t, &one);
        }
    }
    return zxn_pack(&u, r);
}
static int zxn_to_int(const zxn *a, int32_t *v)   /* rounded to the nearest; 0, or 1 (out of range) */
{
    zxn_u u;
    uint64_t x;
    zxn_unpack(a, &u);
    if (!u.m) { *v = 0; return 0; }
    if (u.e > 31) return 1;
    if (u.e < 0) { *v = 0; return 0; }
    x = ((uint64_t)u.m << 1) >> (32 - u.e);   /* (one bit below the point, for the rounding) */
    x = (x + 1u) >> 1;
    if (x > 0x7FFFFFFFull) return 1;
    *v = u.s ? -(int32_t)x : (int32_t)x;
    return 0;
}
/* digits, a point, E and its exponent, as the original's (measured: 320 typed numbers, every byte the same): the whole
 * part v * 10 + d (a small integer while it fits); each digit after the point times a scale divided by 10 at each
 * digit, added; E: times 10 (or divided by 10) as many times */
static int zxn_parse(const uint8_t *s, uint32_t n, zxn *r, uint32_t *used)
{
    zxn ten, d, acc, scale, t;
    uint32_t i = 0, frac = 0, any = 0;
    int32_t ex = 0, es = 1;
    zxn_from_int(10, &ten);
    zxn_from_int(0, &acc);
    zxn_from_int(1, &scale);
    while (i < n && ((s[i] >= '0' && s[i] <= '9') || (s[i] == '.' && !frac))) {
        if (s[i] == '.') { frac = 1; i++; continue; }
        zxn_from_int(s[i] - '0', &d);
        if (!frac) {
            if (zxn_mul(&t, &acc, &ten)) return 6;
            zxn_add(&acc, &t, &d);
        } else {
            zxn_div(&t, &scale, &ten);
            scale = t;
            zxn_mul(&t, &d, &scale);
            zxn_add(&acc, &acc, &t);
        }
        any = 1;
        i++;
    }
    if (!any) return 1;
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        uint32_t j = i + 1u;
        int32_t x = 0;
        if (j < n && (s[j] == '+' || s[j] == '-')) { es = s[j] == '-' ? -1 : 1; j++; }
        if (j < n && s[j] >= '0' && s[j] <= '9') {
            while (j < n && s[j] >= '0' && s[j] <= '9') { if (x < 10000) x = x * 10 + (s[j] - '0'); j++; }
            ex += es * x;
            i = j;
        }
    }
    {
        zxn_u ua;
        zxn_unpack(&acc, &ua);
        if (!ua.m) ex = 0;              /* (0 E anything: 0) */
    }
    if (ex > 60) return 6;              /* (past 1.7E38 whatever the digits) */
    if (ex < -80) { zxn_from_int(0, r); if (used) *used = i; return 0; }   /* (below the smallest: 0) */
    while (ex > 0) { if (zxn_mul(&acc, &acc, &ten)) return 6; ex--; }
    while (ex < 0) { zxn_div(&acc, &acc, &ten); ex++; }
    *r = acc;
    if (used) *used = i;
    return 0;
}
static int zxn_pow10(int32_t k, zxn *r)   /* 10^k (|k| < 40) */
{
    zxn ten, one;
    int rc = 0;
    zxn_from_int(10, &ten);
    zxn_from_int(1, &one);
    *r = one;
    while (k > 0 && !rc) { rc = zxn_mul(r, r, &ten); k--; }
    while (k < 0 && !rc) { rc = zxn_div(r, r, &ten); k++; }
    return rc;
}
/* as PRINT shows it: an integer plainly; else up to 8 significant digits, rounded, trailing zeros dropped, no 0 before
 * the point but between 0.1 and 1 (0.5, -0.25, .05: measured); E form (1.2345679E+9, 1E-6) for 1E8 and over or under 1E-5 */
static uint32_t zxn_fmt(const zxn *a, char *out)
{
    zxn_u u;
    int32_t iv, e10 = 0, i;
    uint32_t k = 0, digits[9], nd, d;
    zxn x = *a, p, q;
    zxn_unpack(a, &u);
    if (!u.m) { out[0] = '0'; out[1] = 0; return 1; }
    if (u.e <= 27 && u.e > 0 && !(u.m & ((1u << (32 - u.e)) - 1u))) {   /* (an integer below 2^27: plainly) */
        char b[12]; uint32_t j = 0, v;
        zxn_to_int(a, &iv);
        if (iv < 100000000 && iv > -100000000) {
            v = (uint32_t)(iv < 0 ? -iv : iv);
            if (iv < 0) out[k++] = '-';
            do { b[j++] = (char)('0' + v % 10u); v /= 10u; } while (v);
            while (j) out[k++] = b[--j];
            out[k] = 0;
            return k;
        }
    }
    if (u.s) { out[k++] = '-'; zxn_neg(&x); }
    /* the decimal exponent: 10^e10 <= x < 10^(e10+1), from the binary one, then corrected */
    e10 = (int32_t)(((u.e - 1) * 1233) >> 12);   /* (log10 2 ~ 1233 / 4096; corrected below, at the extremes by the
                                         * digits' own count) */
    if (e10 > -36 && e10 < 36) {
        zxn_pow10(e10, &p);
        if (zxn_cmp(&x, &p) < 0) { e10--; zxn_pow10(e10, &p); }
        else { zxn_pow10(e10 + 1, &q); if (zxn_cmp(&x, &q) >= 0) { e10++; p = q; } }
    }
    /* 9 digits: x * 10^(8-e10) as an integer (scaled 10^30 at a time: no step past the range), rounded at the ninth */
    {
        zxn s, t;
        int32_t v9 = 0, sc, tries;
        for (tries = 0; tries < 3; tries++) {   /* (9 digits, else the exponent one off: again) */
            t = x;
            sc = 8 - e10;
            while (sc > 30) { zxn_pow10(30, &s); zxn_mul(&t, &t, &s); sc -= 30; }
            while (sc < -30) { zxn_pow10(30, &s); zxn_div(&t, &t, &s); sc += 30; }
            zxn_pow10(sc < 0 ? -sc : sc, &s);
            if (sc < 0) zxn_div(&t, &t, &s); else zxn_mul(&t, &t, &s);
            if (zxn_to_int(&t, &v9) || v9 >= 1000000000) { e10++; continue; }
            if (v9 < 100000000) { e10--; continue; }
            break;
        }
        v9 = (v9 + 5) / 10;             /* (8 significant digits) */
        if (v9 >= 100000000) { v9 /= 10; e10++; }
        for (i = 7; i >= 0; i--) { digits[i] = (uint32_t)(v9 % 10); v9 /= 10; }
    }
    nd = 8;
    while (nd > 1 && !digits[nd - 1u]) nd--;
    if (e10 >= 8 || e10 < -5) {          /* (E form: d.ddddddE+n) */
        out[k++] = (char)('0' + digits[0]);
        if (nd > 1) { out[k++] = '.'; for (d = 1; d < nd; d++) out[k++] = (char)('0' + digits[d]); }
        out[k++] = 'E';
        out[k++] = e10 < 0 ? '-' : '+';
        iv = e10 < 0 ? -e10 : e10;
        if (iv >= 10) out[k++] = (char)('0' + iv / 10);
        out[k++] = (char)('0' + iv % 10);
    } else if (e10 < 0) {               /* (.000ddd: no 0 before the point, but 0.ddd) */
        if (e10 == -1) out[k++] = '0';
        out[k++] = '.';
        for (i = -1; i > e10; i--) out[k++] = '0';
        for (d = 0; d < nd; d++) out[k++] = (char)('0' + digits[d]);
    } else {
        for (d = 0; d < nd || (int32_t)d <= e10; d++) {
            if ((int32_t)d == e10 + 1) out[k++] = '.';
            out[k++] = (char)('0' + (d < 8u ? digits[d] : 0u));
        }
    }
    out[k] = 0;
    return k;
}

/* ---------------------------------------------------------------------------------------------- the functions --- */
/* each 0, or a report: 6 (Number too big), 10 (A: Invalid argument); series in the 5-byte arithmetic itself */
static const zxn ZXN_LN2 = {{0x80, 0x31, 0x72, 0x17, 0xF8}};
static const zxn ZXN_PI2 = {{0x81, 0x49, 0x0F, 0xDA, 0xA2}};
static const zxn ZXN_PI6 = {{0x80, 0x06, 0x0A, 0x91, 0xC1}}, ZXN_SQRT3 = {{0x81, 0x5D, 0xB3, 0xD7, 0x43}};
static int zxn_scale2(zxn *r, const zxn *a, int32_t k)   /* a * 2^k */
{
    zxn_u u;
    zxn_unpack(a, &u);
    if (!u.m) { *r = *a; return 0; }
    u.e += k;
    return zxn_pack(&u, r);
}
static int zxn_pow(zxn *r, const zxn *x, const zxn *y);   /* (below) */
static int zxn_sqrt(zxn *r, const zxn *a)   /* x ^ 0.5: the original's SQR is exactly that (measured), so SQR 25 is
                                          * 5.0000000012 and SQR 25 = 5 false there too */
{
    static const zxn HALF = {{0x80, 0x00, 0x00, 0x00, 0x00}};
    return zxn_pow(r, a, &HALF);
}
/* EXP as the original's (measured, black box: its results on 12,000 operands): t = x * 1/ln 2 (81 38 AA 3B 29), n = INT t,
 * f = t - n; 2^f by a Chebyshev series in z = 2 (f - 0.5) summed from its last term (b = (2z b' - b'') + c, the result
 * b0 - b2), 8 terms; then times 2^n, in the float form (EXP 0 is 81 00 00 00 00). 99.8 % bit for bit (its series'
 * constants fitted to the series' values the original leaves in mem-0..2: Z, b2, b1), the rest within 1 ulp */
static const zxn ZXN_INVLN2 = {{0x81, 0x38, 0xAA, 0x3B, 0x29}};
static const zxn ZXN_EXPS[8] = {   /* (fitted, black box: the original's series values left in mem-0..2 after EXP on 20,000
                                         * operands, the constants by least squares: 99.8 % bit for bit) */
    {{0x81, 0x3A, 0x7E, 0xF8, 0xCF}},
    {{0x7E, 0x7E, 0xBB, 0x94, 0x58}},
    {{0x7B, 0x2F, 0xB0, 0xB0, 0x14}},
    {{0x77, 0x21, 0xF7, 0xAF, 0x24}},
    {{0x72, 0x60, 0x32, 0xC9, 0x09}},
    {{0x6D, 0x78, 0x65, 0x40, 0x17}},
    {{0x68, 0x65, 0x65, 0xF9, 0xB3}},
    {{0x63, 0x35, 0xFF, 0xE0, 0xE8}}
};
static int zxn_exp(zxn *r, const zxn *x)
{
    zxn t, n, f, z, Z, b0, b1, b2, two, half;
    zxn_u u;
    int32_t k;
    int i;
    zxn_unpack(x, &u);
    if (zxn_mul(&t, x, &ZXN_INVLN2) || (zxn_int(&n, &t), zxn_to_int(&n, &k)))
        return u.s ? zxn_from_int(0, r) : 6;   /* (far out: 0 below, Number too big above) */
    zxn_sub(&f, &t, &n);
    zxn_from_int(2, &two);
    memset(&half, 0, sizeof half);
    half.b[0] = 0x80;
    zxn_sub(&z, &f, &half);
    zxn_mul(&z, &z, &two);
    zxn_add(&Z, &z, &z);
    zxn_from_int(0, &b1);
    zxn_from_int(0, &b2);
    b0 = b1;
    for (i = 7; i >= 0; i--) {
        zxn_mul(&t, &Z, &b1);
        zxn_sub(&t, &t, &b2);
        zxn_add(&b0, &t, &ZXN_EXPS[i]);
        if (i) { b2 = b1; b1 = b0; }
    }
    zxn_sub(&t, &b0, &b2);
    zxn_unpack(&t, &u);
    u.e += k;
    return zxn_packf(&u, r);
}
/* LN as the original's (measured, black box): x = m 2^k with m in [0.8, 1.6) (m < 0.8 doubled, 80 4C CC CC CD the edge);
 * v = m - 1 exactly ((m - 0.5) - 0.5: a plain m - 1 loses m's last bit below 1); ln m = v C(z), C a Chebyshev series in
 * z = 2.5 v - 0.5 summed from its last term as EXP's, 12 terms (fitted); then k LN2 + that (k = 0: as it is). 99.7 % bit
 * for bit on the fold, the rest within 1 ulp */
static const zxn ZXN_LNS[12] = {   /* (fitted, black box: the original's series values left in mem-0..2 after LN on 20,000
                                         * operands of its fold, the constants by least squares: 99.7 % bit for bit there) */
    {{0x80, 0x6E, 0x23, 0x80, 0x93}},
    {{0x7D, 0xA7, 0x9C, 0x7E, 0x5E}},
    {{0x7A, 0x1B, 0x43, 0xCA, 0x36}},
    {{0x77, 0xA0, 0xFE, 0x5C, 0xFC}},
    {{0x74, 0x31, 0x9F, 0xB4, 0x02}},
    {{0x71, 0xCB, 0xDA, 0x96, 0x00}},
    {{0x6E, 0x70, 0x6F, 0x60, 0xEF}},
    {{0x6C, 0x90, 0xA9, 0xFF, 0x80}},
    {{0x69, 0x30, 0xC5, 0x03, 0x93}},
    {{0x66, 0xDA, 0xA4, 0xEC, 0xB9}},
    {{0x64, 0x08, 0xFF, 0xD8, 0xE7}},
    {{0x61, 0xAC, 0x00, 0x8B, 0x14}}
};
static int zxn_ln(zxn *r, const zxn *x)
{
    static const zxn K25 = {{0x82, 0x20, 0, 0, 0}}, HALF = {{0x80, 0, 0, 0, 0}};
    zxn_u u;
    zxn m, v, z, Z, t, b0, b1, b2, ek;
    int32_t e;
    int i;
    zxn_unpack(x, &u);
    if (!u.m || u.s) return 10;
    e = u.e;                            /* (x = m 2^e, m in [0.5, 1): to [0.8, 1.6)) */
    u.e = 0;
    zxn_pack(&u, &m);
    if (u.m < 0xCCCCCCCDu) { zxn_scale2(&m, &m, 1); e--; }
    zxn_sub(&v, &m, &HALF);
    zxn_sub(&v, &v, &HALF);
    zxn_mul(&z, &v, &K25);
    zxn_sub(&z, &z, &HALF);
    zxn_add(&Z, &z, &z);
    zxn_from_int(0, &b1);
    zxn_from_int(0, &b2);
    b0 = b1;
    for (i = 11; i >= 0; i--) {
        zxn_mul(&t, &Z, &b1);
        zxn_sub(&t, &t, &b2);
        zxn_add(&b0, &t, &ZXN_LNS[i]);
        if (i) { b2 = b1; b1 = b0; }
    }
    zxn_sub(&t, &b0, &b2);
    zxn_mul(&t, &t, &v);
    if (!e) { *r = t; return 0; }
    zxn_from_int(e, &ek);
    zxn_mul(&ek, &ek, &ZXN_LN2);
    return zxn_add(r, &ek, &t);
}
/* SIN and COS as the original's (measured, black box: its results near every zero from -3 pi to 12 pi bit for bit, and on
 * 8,000 operands in [-9, 9]): the turn t = x * 1/(2 pi) (7E 22 F9 83 6E), w = t - INT (t + 1/2) in [-1/2, 1/2); SIN: past
 * a quarter folded back, 1/4 - (|w| - 1/4) with w's sign (so exactly: a plain 1/2 - |w| would lose |w|'s last bit just
 * under a half); COS: -(|w| - 1/4); then z C (Z), C a Chebyshev series in Z = (z z - 1/32) 32 summed backwards as EXP's,
 * 6 constants (the last three fitted to the series' values the original leaves in mem-0..2: Z, b2, b1, then rounded
 * to their short forms). SIN, COS and TAN bit for bit on all of 61,000 operands from 1e-3 to 1e8; past 2^32 or so the
 * turn is whole: SIN 0, COS 1 */
static const zxn ZXN_TURN = {{0x7E, 0x22, 0xF9, 0x83, 0x6E}};
static const zxn ZXN_SINS[6] = {
    {{0x83, 0x23, 0x5D, 0x1B, 0xEA}}, {{0x80, 0x92, 0x0D, 0xCD, 0xED}}, {{0x7B, 0x15, 0x63, 0xBB, 0x23}},
    {{0x75, 0x8F, 0x38, 0xEE, 0x00}}, {{0x6E, 0x1F, 0x0B, 0x00, 0x00}}, {{0x66, 0xE6, 0x00, 0x00, 0x00}}};
static int zxn_sin_cos(zxn *r, const zxn *x, int cos)
{
    static const zxn HALF = {{0x80, 0, 0, 0, 0}}, QUARTER = {{0x7F, 0, 0, 0, 0}}, K32 = {{0x86, 0, 0, 0, 0}},
                     K1_32 = {{0x7C, 0, 0, 0, 0}};
    zxn t, n, w, a, z, Z, b0, b1, b2;
    zxn_u u;
    int neg, i;
    zxn_mul(&t, x, &ZXN_TURN);
    zxn_add(&n, &t, &HALF);
    zxn_int(&n, &n);
    zxn_sub(&w, &t, &n);
    zxn_unpack(&w, &u);
    neg = u.s;
    u.s = 0;
    zxn_pack(&u, &a);                    /* |w| */
    if (cos) {
        zxn_sub(&z, &a, &QUARTER);
        zxn_neg(&z);
    } else {
        z = w;
        if (zxn_cmp(&a, &QUARTER) > 0) {
            zxn_sub(&z, &a, &QUARTER);
            zxn_sub(&z, &QUARTER, &z);
            if (neg) zxn_neg(&z);
        }
    }
    zxn_mul(&t, &z, &z);
    zxn_sub(&t, &t, &K1_32);
    zxn_mul(&Z, &t, &K32);
    zxn_add(&Z, &Z, &Z);
    zxn_from_int(0, &b1);
    zxn_from_int(0, &b2);
    b0 = b1;
    for (i = 5; i >= 0; i--) {
        zxn_mul(&t, &Z, &b1);
        zxn_sub(&t, &t, &b2);
        zxn_add(&b0, &t, &ZXN_SINS[i]);
        if (i) { b2 = b1; b1 = b0; }
    }
    zxn_sub(&t, &b0, &b2);
    return zxn_mul(r, &z, &t);
}
static int zxn_tan(zxn *r, const zxn *x)
{
    zxn s, c;
    zxn_u u;
    int rc = zxn_sin_cos(&s, x, 0);
    if (rc || (rc = zxn_sin_cos(&c, x, 1))) return rc;
    zxn_unpack(&c, &u);
    if (!u.m) return 6;
    return zxn_div(r, &s, &c);
}
/* ATN as the original's (measured, black box: its results on 6,000 operands in [-1, 1] and identities): |x| <= 1 an odd
 * Chebyshev series, x * S (z), z = (x + x) x - 1, S summed backwards as EXP's (b0 - b2), 12 constants (fitted: 99.8 %
 * bit for bit there, the rest within 1 ulp); |x| > 1: pi/2 - ATN (1 / x), -pi/2 below -1 (exactly so, 400 of 400 each) */
static const zxn ZXN_ATNS[12] = {   /* (fitted, black box: the original's series values left in mem-0..2 after ATN on 20,000 operands,
                                         * the constants by least squares: ATN bit for bit on 99.8 %) */
    {{0x80, 0x61, 0xA1, 0xB3, 0x0C}},
    {{0x7C, 0xD8, 0xDE, 0x63, 0xBE}},
    {{0x79, 0x36, 0x73, 0x1B, 0x5D}},
    {{0x76, 0xB5, 0x09, 0x36, 0xBE}},
    {{0x73, 0x42, 0xC4, 0x00, 0x02}},
    {{0x70, 0xDB, 0xE8, 0xB3, 0xFE}},
    {{0x6E, 0x00, 0x36, 0x74, 0xFF}},
    {{0x6B, 0x98, 0xFC, 0xFF, 0x56}},
    {{0x68, 0x39, 0xBC, 0x02, 0x55}},
    {{0x65, 0xE4, 0x8D, 0x28, 0xF7}},
    {{0x63, 0x0D, 0xFF, 0x16, 0x74}},
    {{0x60, 0xB2, 0x02, 0x87, 0x89}}
};
static void zxn_atn_series(zxn *r, const zxn *x)
{
    zxn one, z, Z, t, b0, b1, b2;
    int i;
    zxn_from_int(1, &one);
    zxn_add(&t, x, x);
    zxn_mul(&z, &t, x);
    zxn_sub(&z, &z, &one);
    zxn_add(&Z, &z, &z);
    zxn_from_int(0, &b1);
    zxn_from_int(0, &b2);
    b0 = b1;
    for (i = 11; i >= 0; i--) {
        zxn_mul(&t, &Z, &b1);
        zxn_sub(&t, &t, &b2);
        zxn_add(&b0, &t, &ZXN_ATNS[i]);
        if (i) { b2 = b1; b1 = b0; }
    }
    zxn_sub(&t, &b0, &b2);
    zxn_mul(r, &t, x);
}
static int zxn_atn(zxn *r, const zxn *x)
{
    static const zxn NPI2 = {{0x81, 0xC9, 0x0F, 0xDA, 0xA2}};
    zxn one, a, t;
    zxn_u u;
    zxn_from_int(1, &one);
    zxn_unpack(x, &u);
    a = *x;
    if (u.s) zxn_neg(&a);
    if (zxn_cmp(&a, &one) <= 0) {
        zxn_atn_series(r, x);
        return 0;
    }
    zxn_div(&t, &one, x);
    zxn_atn_series(&t, &t);
    return zxn_sub(r, u.s ? &NPI2 : &ZXN_PI2, &t);
}
static int zxn_asn(zxn *r, const zxn *x)   /* 2 ATN (x / (1 + SQR -(x * x - 1))): the original's ASN on 99.6 % of operands
                                          * (measured; the rest 1-2 ulps off) */
{
    zxn one, t, s;
    int rc;
    zxn_from_int(1, &one);
    zxn_mul(&t, x, x);
    if (zxn_cmp(&t, &one) > 0) return 10;
    zxn_sub(&t, &t, &one);              /* (1 - x x as -(x x - 1): the original's inner ATN argument so on 99.3 % of
                                         * operands, its Z left in mem-0 compared; 1 - x x on 89 %) */
    zxn_neg(&t);
    if ((rc = zxn_sqrt(&s, &t))) return rc;
    zxn_add(&s, &one, &s);
    zxn_div(&t, x, &s);
    if ((rc = zxn_atn(&t, &t))) return rc;
    return zxn_add(r, &t, &t);
}
static int zxn_acs(zxn *r, const zxn *x)   /* -(ASN x - pi/2), as the original's (measured: 300 of 300 so composed) */
{
    zxn a;
    int rc = zxn_asn(&a, x);
    if (rc) return rc;
    rc = zxn_sub(r, &a, &ZXN_PI2);
    zxn_neg(r);
    return rc;
}
static int zxn_pow(zxn *r, const zxn *x, const zxn *y)   /* x ^ y: EXP (y * LN x), whole powers too, as the original's
                                          * (measured: so 10 ^ 2 - 100 is 2.98E-8 there; whole powers by squaring matched
                                          * it on 80 of 266 small ones, this way on 251) */
{
    zxn_u ux, uy;
    zxn t;
    int rc;
    zxn_unpack(x, &ux);
    zxn_unpack(y, &uy);
    if (!ux.m) return !uy.m ? zxn_from_int(1, r) : uy.s ? 6 : zxn_from_int(0, r);   /* (0 ^ 0 the integer 1) */
    if (ux.s) return 10;                /* (a negative base: A Invalid argument whatever the power, 0 too, as the
                                         * original's: its LN refuses it) */
    if (!uy.m) {                        /* (x ^ 0: 1 in the float form) */
        zxn_u u1;
        zxn_from_int(1, r);
        zxn_unpack(r, &u1);
        return zxn_packf(&u1, r);
    }
    if ((rc = zxn_ln(&t, x)))
        return rc;
    zxn_mul(&t, &t, y);
    return zxn_exp(r, &t);
}
