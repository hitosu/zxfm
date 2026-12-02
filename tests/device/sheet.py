# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""Every PPM under DIR as a PNG beside it, and DIR/sheet.png: all of them in a grid, named.
  sheet.py DIR"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

d = Path(sys.argv[1])
shots = sorted(d.rglob("*.ppm"))
for p in shots:
    Image.open(p).save(p.with_suffix(".png"))
cols = 5
rows = (len(shots) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 250, rows * 262), (40, 40, 40))
draw = ImageDraw.Draw(sheet)
for i, p in enumerate(shots):
    x, y = (i % cols) * 250 + 5, (i // cols) * 262 + 5
    sheet.paste(Image.open(p), (x, y))
    draw.text((x, y + 242), str(p.relative_to(d).with_suffix("")), fill=(200, 200, 200))
sheet.save(d / "sheet.png")
print(f"{len(shots)} screens: {d / 'sheet.png'}")
