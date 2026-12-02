#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""The landing's pictures (specs/site.md):

  python3 -I site/tools/images.py hero HERO.png   hero.html's picture -> site/img/hero.webp (2400 px), hero-phone.webp
                                                  (the FM-1 cropped close, 1200 px) and og.jpg (1200 x 630, for link
                                                  previews)
  python3 -I site/tools/images.py card            site/screens' four -> img/card.png (480 x 480), the card's picture in
                                                  The Firmware Hub's catalogue (fmhub.json): the logo, the machines,
                                                  the demo and PT/FM/ZX, each a real screen at its own size
"""
import sys
from pathlib import Path

from PIL import Image

SITE = Path(__file__).resolve().parents[1]
CROP_PHONE = (.20, .08, .92, .92)         # fractions of the picture: the FM-1 close, for narrow screens
CROP_OG = (.20, .04, 1.0, .787)           # 1200 x 630's shape out of a 16 : 9 picture


def crop(im, box):
    w, h = im.size
    return im.crop((round(box[0] * w), round(box[1] * h), round(box[2] * w), round(box[3] * h)))


def scaled(im, width):
    return im.resize((width, round(im.size[1] * width / im.size[0])), Image.LANCZOS)


CARD = ("demo-logo", "menu-machine", "demo-plasma", "ptfmzx")      # (left to right, top to bottom)


def card():
    im = Image.new("RGB", (480, 480))
    for i, n in enumerate(CARD):
        im.paste(Image.open(SITE / "screens" / (n + ".png")).convert("RGB"), ((i % 2) * 240, (i // 2) * 240))
    dest = SITE.parent / "img" / "card.png"
    im.save(dest, optimize=True)
    print(dest, im.size, dest.stat().st_size, "B")


def hero(src):
    out = SITE / "img"
    out.mkdir(exist_ok=True)
    im = Image.open(src).convert("RGB")
    for name, pic in (("hero.webp", scaled(im, 2400)), ("hero-phone.webp", scaled(crop(im, CROP_PHONE), 1200))):
        pic.save(out / name, "WEBP", quality=82, method=6)
    scaled(crop(im, CROP_OG), 1200).resize((1200, 630), Image.LANCZOS).save(out / "og.jpg", quality=86, optimize=True)
    for name in ("hero.webp", "hero-phone.webp", "og.jpg"):
        print(out / name, (out / name).stat().st_size, "B")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "hero":
        hero(sys.argv[2])
    elif sys.argv[1:] == ["card"]:
        card()
    else:
        raise SystemExit(__doc__)
