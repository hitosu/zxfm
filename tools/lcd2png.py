# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""The FM-1's LCD as ZX/FM's app read it back (fm1midi's -ZxLcd: 240 x 240 RGB565, low byte first) as a PNG.
  lcd2png.py LCD.raw OUT.png"""
import sys
from PIL import Image

d = open(sys.argv[1], "rb").read()
if len(d) != 240 * 240 * 2:
    raise SystemExit(f"lcd2png: {len(d)} B, not 115,200")
img = Image.new("RGB", (240, 240))
px = img.load()
for i in range(240 * 240):
    c = d[2 * i] | d[2 * i + 1] << 8
    px[i % 240, i // 240] = ((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)
img.save(sys.argv[2])
print(sys.argv[2])
