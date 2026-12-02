/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Vasily Kazantsev */
/* zxscreen.h: the Spectrum's picture for the FM-1's 240 x 240, and text in a ZX font for the firmware's own screens.
 * FIT: the width at 15/16 (each output pixel the area average of the two source pixels it covers: of 16 source
 * pixels, output j takes (15 - j) / 16 of pixel j and (j + 1) / 16 of pixel j + 1), the 192 lines whole. Colours as
 * RGB565, swapped into the LCD's byte order when asked.
 *
 *   zx_pal[16]                          the 8 colours, then the 8 bright ones
 *   zx_fit_row(scr, y, flash, swap, out) the picture's line y (0-191) as 240 pixels; scr: the 6,912 bytes at 0x4000
 *   zx_text_row(font, s, py, sy, ink, paper, swap, out)   a row of 240 pixels of a line of 30 characters: font the
 *                                       96 glyphs of 8 x 8 from ' ', py the pixel row in the line, sy 1 (8 x 8) or 2
 *                                       (8 x 16)
 */
#define ZX_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define ZX_N 0xD7
static const uint16_t zx_pal[16] = {
    ZX_RGB(0, 0, 0), ZX_RGB(0, 0, ZX_N), ZX_RGB(ZX_N, 0, 0), ZX_RGB(ZX_N, 0, ZX_N),
    ZX_RGB(0, ZX_N, 0), ZX_RGB(0, ZX_N, ZX_N), ZX_RGB(ZX_N, ZX_N, 0), ZX_RGB(ZX_N, ZX_N, ZX_N),
    ZX_RGB(0, 0, 0), ZX_RGB(0, 0, 255), ZX_RGB(255, 0, 0), ZX_RGB(255, 0, 255),
    ZX_RGB(0, 255, 0), ZX_RGB(0, 255, 255), ZX_RGB(255, 255, 0), ZX_RGB(255, 255, 255)
};

/* the picture's colours (zx_palette): SPECTRUM (zx_pal's), GREYSCALE, GREEN, AMBER: each colour's index its
 * brightness (black, blue, red, magenta, green, cyan, yellow, white), as a monochrome monitor shows it; the firmware's own
 * screens keep zx_pal */
enum { ZXP_SPECTRUM, ZXP_GREY, ZXP_GREEN, ZXP_AMBER, ZXP_N };
static uint16_t zx_pic[16] = {
    ZX_RGB(0, 0, 0), ZX_RGB(0, 0, ZX_N), ZX_RGB(ZX_N, 0, 0), ZX_RGB(ZX_N, 0, ZX_N),
    ZX_RGB(0, ZX_N, 0), ZX_RGB(0, ZX_N, ZX_N), ZX_RGB(ZX_N, ZX_N, 0), ZX_RGB(ZX_N, ZX_N, ZX_N),
    ZX_RGB(0, 0, 0), ZX_RGB(0, 0, 255), ZX_RGB(255, 0, 0), ZX_RGB(255, 0, 255),
    ZX_RGB(0, 255, 0), ZX_RGB(0, 255, 255), ZX_RGB(255, 255, 0), ZX_RGB(255, 255, 255)
};
static uint8_t zx_pic_id;
static inline void zx_palette(uint32_t p)
{
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        uint32_t l = (i & 7u) * ((i & 8u) ? 255u : (uint32_t)ZX_N) / 7u;
        zx_pic[i] = p == ZXP_GREY ? ZX_RGB(l, l, l) : p == ZXP_GREEN ? ZX_RGB(l / 4u, l, l / 4u) :
                    p == ZXP_AMBER ? ZX_RGB(l, l * 3u / 4u, l / 8u) : zx_pal[i];
    }
    zx_pic_id = (uint8_t)(p < ZXP_N ? p : 0u);
}

static inline uint16_t zx_swap(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }

/* wa / 16 of a, the rest of b: the three fields spread apart so one multiply mixes them all */
static inline uint32_t zx_mix(uint32_t a, uint32_t b, uint32_t wa)
{
    uint32_t x = (a | a << 16) & 0x07E0F81Fu, y = (b | b << 16) & 0x07E0F81Fu;
    uint32_t m = ((x * wa + y * (16u - wa)) >> 4) & 0x07E0F81Fu;
    return (m | m >> 16) & 0xFFFFu;
}

/* wa / 32 of a, the rest of b (each field's product stays below the next field: 32 x 63 is under 2^11) */
static inline uint32_t zx_mix32(uint32_t a, uint32_t b, uint32_t wa)
{
    uint32_t x = (a | a << 16) & 0x07E0F81Fu, y = (b | b << 16) & 0x07E0F81Fu;
    uint32_t m = ((x * wa + y * (32u - wa)) >> 5) & 0x07E0F81Fu;
    return (m | m >> 16) & 0xFFFFu;
}

/* The filters (zx_fit_filter), for every scaling: AVERAGE each output pixel (or row) the area average of the source
 * ones it covers; NEAREST the nearest source one; SHARP the source ones as they are, one output in each group blended
 * (the seam). FIT's 16 -> 15 in zx_fit_row; 4 -> 5 (zx_up: ZOOM's columns, STRETCH's and ZOOM's lines) and 4 -> 3
 * (zx_down: BORDER's both ways) as tables: each output the source at [0], mixed with the next by [1] / 16 of it */
enum { ZXF_AVERAGE, ZXF_NEAREST, ZXF_SHARP, ZXF_N };
static uint8_t zx_fit_filter;
static const uint8_t zx_up[ZXF_N][5][2] = {
    {{0, 16}, {0, 4}, {1, 8}, {2, 12}, {3, 16}}, {{0, 16}, {0, 16}, {1, 16}, {2, 16}, {3, 16}},
    {{0, 16}, {0, 8}, {1, 16}, {2, 16}, {3, 16}}};
static const uint8_t zx_down[ZXF_N][3][2] = {
    {{0, 12}, {1, 8}, {2, 4}}, {{0, 16}, {1, 16}, {2, 16}}, {{0, 16}, {1, 8}, {3, 16}}};

/* n cells of the picture's line y from column c0, 8n colours (FLASH swapping ink and paper) */
static inline void zx_cells(const uint8_t *scr, uint32_t y, uint32_t c0, uint32_t n, uint32_t flash, uint16_t *s)
{
    const uint8_t *bm = scr + (((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2));
    const uint8_t *at = scr + 6144u + (y >> 3) * 32u;
    uint32_t c, i;
    for (c = c0; c < c0 + n; c++) {
        uint32_t a = at[c], b = bm[c], br = (a >> 3) & 8u;
        uint16_t ink = zx_pic[(a & 7u) | br], paper = zx_pic[((a >> 3) & 7u) | br];
        if ((a & 0x80u) && flash) {
            uint16_t t = ink; ink = paper; paper = t;
        }
        for (i = 0; i < 8u; i++)
            *s++ = (b & (0x80u >> i)) ? ink : paper;
    }
}

/* groups of 4 source colours, each to per (5 or 3) by the table t */
static inline void zx_scale(const uint16_t *s, uint32_t groups, const uint8_t (*t)[2], uint32_t per, uint16_t *out)
{
    uint32_t g, j;
    for (g = 0; g < groups; g++, s += 4)
        for (j = 0; j < per; j++) {
            uint32_t a = s[t[j][0]], w = t[j][1];
            *out++ = (uint16_t)(w >= 16u ? a : zx_mix(a, s[t[j][0] + 1u], w));
        }
}

static void zx_fit_row(const uint8_t *scr, uint32_t y, uint32_t flash, int swap, uint16_t *out)
{
    const uint8_t *bm = scr + (((y & 0xC0u) << 5) | ((y & 7u) << 8) | ((y & 0x38u) << 2));
    const uint8_t *at = scr + 6144u + (y >> 3) * 32u;
    uint32_t src[16], g, k, i, j;
    for (g = 0; g < 16u; g++) {         /* two character cells, 16 source pixels, 15 out */
        for (k = 0; k < 2u; k++) {
            uint32_t c = 2u * g + k, a = at[c], b = bm[c], br = (a >> 3) & 8u;
            uint32_t ink = zx_pic[(a & 7u) | br], paper = zx_pic[((a >> 3) & 7u) | br];
            if ((a & 0x80u) && flash) {
                uint32_t s = ink; ink = paper; paper = s;
            }
            for (i = 0; i < 8u; i++)
                src[k * 8u + i] = (b & (0x80u >> i)) ? ink : paper;
        }
        for (j = 0; j < 15u; j++) {
            uint32_t c = zx_fit_filter == ZXF_NEAREST ? src[j] :
                         zx_fit_filter == ZXF_SHARP ? (j < 7u ? src[j] : j == 7u ? zx_mix(src[7], src[8], 8u) : src[j + 1u]) :
                         zx_mix(src[j], src[j + 1], 15u - j);
            out[g * 15u + j] = swap ? zx_swap(c) : (uint16_t)c;
        }
    }
}

static void zx_text_row(const uint8_t *font, const char *s, uint32_t py, uint32_t sy, uint16_t ink, uint16_t paper,
                        int swap, uint16_t *out)
{
    uint32_t c, i, gy = py / sy;
    uint16_t on = swap ? zx_swap(ink) : ink, off = swap ? zx_swap(paper) : paper;
    for (c = 0; c < 30u; c++) {
        uint32_t ch = (s && *s) ? (uint8_t)*s++ : ' ';
        uint32_t bits;
        if (ch < 32u || ch > 127u)
            ch = '?';
        bits = gy < 8u ? font[(ch - 32u) * 8u + gy] : 0u;
        for (i = 0; i < 8u; i++)
            out[c * 8u + i] = (bits & (0x80u >> i)) ? on : off;
    }
}
