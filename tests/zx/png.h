/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* png.h: the host tests' PNG writer (RGB565 pixels in, an uncompressed PNG out). The includer has fails. */
/* a PNG of w x h RGB565 pixels, uncompressed (stored deflate blocks) */
static uint32_t crc_tab[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    size_t i;
    if (!crc_tab[1]) {
        uint32_t k, j, v;
        for (k = 0; k < 256; k++) { v = k; for (j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; crc_tab[k] = v; }
    }
    c = ~c;
    for (i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n)
{
    uint8_t h[8], c[4];
    uint32_t k;
    be32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f); if (n) fwrite(d, 1, n, f);
    k = crc(0, h + 4, 4); if (n) k = crc(k, d, n); be32(c, k); fwrite(c, 1, 4, f);
}
static void png(const char *path, const uint16_t *px, uint32_t w, uint32_t h)
{
    size_t raw_n = (size_t)h * (1 + 3 * w), blocks = raw_n / 65535 + 1, z_n = 2 + raw_n + 5 * blocks + 4, i, o = 0;
    uint8_t *raw = malloc(raw_n), *zb = malloc(z_n), ihdr[13];
    uint32_t a = 1, b = 0, x, y;
    FILE *f = fopen(path, "wb");
    if (!raw || !zb || !f) { printf("FAILED: can't write %s\n", path); fails++; return; }
    for (y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * (1 + 3 * w);
        r[0] = 0;
        for (x = 0; x < w; x++) {
            uint32_t c = px[y * w + x];
            r[1 + 3 * x] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            r[2 + 3 * x] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            r[3 + 3 * x] = (uint8_t)((c & 31) * 255 / 31);
        }
    }
    zb[o++] = 0x78; zb[o++] = 0x01;
    for (i = 0; i < raw_n; ) {
        size_t n = raw_n - i > 65535 ? 65535 : raw_n - i;
        zb[o++] = (uint8_t)(i + n == raw_n);
        zb[o++] = (uint8_t)n; zb[o++] = (uint8_t)(n >> 8); zb[o++] = (uint8_t)~n; zb[o++] = (uint8_t)(~n >> 8);
        memcpy(zb + o, raw + i, n); o += n; i += n;
    }
    for (i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be32(zb + o, b << 16 | a); o += 4;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    be32(ihdr, w); be32(ihdr + 4, h); ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13); chunk(f, "IDAT", zb, (uint32_t)o); chunk(f, "IEND", NULL, 0);
    fclose(f); free(raw); free(zb);
}

