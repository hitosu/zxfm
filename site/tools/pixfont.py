#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""The landing's pixel font: ZX/FM's own 8 x 8 font (fw/core/ui/zxfont.txt, the firmware's texts) as an outline
webfont, each pixel a square: ZXFM Pixel (every glyph 8 pixels wide, as on the screen) and ZXFM Pixel Prop (letters as
wide as their ink and a pixel of space each side; digits stay 8 wide, so figures line up). WOFF2, about 2 KB each.
0x7F, the font's copyright sign, is U+00A9.

  python3 -I site/tools/pixfont.py      fw/core/ui/zxfont.txt -> site/fonts/zxfm-pixel.woff2, zxfm-pixel-prop.woff2
"""
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "fw" / "core" / "ui" / "zxfont.txt"
OUT = ROOT / "site" / "fonts"
U = 64                                    # font units a pixel
BASE = 1                                  # the rows under the baseline: row 7, the descenders'


def read_font(path):
    """code -> its 8 rows of 8 bits ("#" a pixel)"""
    glyphs, code, rows = {}, None, []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("char "):
            code, rows = int(line.split()[1], 16), []
        elif code is not None and len(line) >= 8 and set(line[:8]) <= {"#", "."}:
            rows.append(int(line[:8].replace("#", "1").replace(".", "0"), 2))
            if len(rows) == 8:
                glyphs[0xA9 if code == 0x7F else code], code = rows, None
    return glyphs


def build(glyphs, family, prop, out):
    names = [".notdef"] + ["u%04X" % c for c in sorted(glyphs)]
    fb = FontBuilder(8 * U, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({c: "u%04X" % c for c in glyphs})
    outlines, metrics = {".notdef": TTGlyphPen(None).glyph()}, {".notdef": (8 * U, 0)}
    for c, rows in glyphs.items():
        on = lambda bits, x: bits >> (7 - x) & 1                # noqa: E731
        xo, adv = 0, 8
        if prop and not 48 <= c <= 57:
            cols = [x for x in range(8) if any(on(bits, x) for bits in rows)]
            if cols:
                xo, adv = 1 - cols[0], cols[-1] - cols[0] + 3
            else:
                adv = 4                                         # the space
        pen = TTGlyphPen(None)
        lsb = None
        for r, bits in enumerate(rows):
            y = (8 - BASE - 1 - r) * U
            x = 0
            while x < 8:                                        # a row's runs of pixels, a rectangle each
                if on(bits, x):
                    x1 = x
                    while x1 < 8 and on(bits, x1):
                        x1 += 1
                    x0u, x1u = (xo + x) * U, (xo + x1) * U
                    lsb = x0u if lsb is None else min(lsb, x0u)
                    pen.moveTo((x0u, y)); pen.lineTo((x0u, y + U)); pen.lineTo((x1u, y + U)); pen.lineTo((x1u, y))
                    pen.closePath()
                    x = x1
                else:
                    x += 1
        outlines["u%04X" % c] = pen.glyph()
        metrics["u%04X" % c] = (adv * U, lsb or 0)              # (the left side bearing the ink's start)
    fb.setupGlyf(outlines)
    fb.setupHorizontalMetrics(metrics)
    asc, desc = (8 - BASE) * U, BASE * U
    fb.setupHorizontalHeader(ascent=asc, descent=-desc)
    fb.setupNameTable({"familyName": family, "styleName": "Regular",
                       "copyright": "ZX/FM's font, Copyright (C) 2026 Vasily Kazantsev. GPL-3.0-only."})
    fb.setupOS2(sTypoAscender=asc, sTypoDescender=-desc, sTypoLineGap=0, usWinAscent=asc, usWinDescent=desc)
    fb.setupPost()
    fb.font.flavor = "woff2"
    fb.save(str(out))
    print(out, out.stat().st_size, "B")


if __name__ == "__main__":
    g = read_font(SRC)
    assert len(g) == 96, len(g)
    OUT.mkdir(parents=True, exist_ok=True)
    build(g, "ZXFM Pixel", False, OUT / "zxfm-pixel.woff2")
    build(g, "ZXFM Pixel Prop", True, OUT / "zxfm-pixel-prop.woff2")
