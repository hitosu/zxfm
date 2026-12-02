# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""PT/FM/ZX on a tape (.tap): a BASIC loader, then one block from 6000: the demo song it starts with (where songs are
packed later), and from 8000 the editor's code (programs/ptfmzx/tracker.asm, song.asm, the player, ZX/FM's font).
  python3 -I programs/ptfmzx/build.py OUT.tap [--work DIR]     (DIR: the intermediate files, default build/ptfmzx)"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ORG = 0x6000
START = 0x8000
SM_BASE = 0xA800


def load_module(name, path):
    import importlib.util
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def word(v):
    return [v & 0xFF, (v >> 8) & 0xFF]


def number(n):
    return [ord(c) for c in str(n)] + [0x0E, 0, 0] + word(n) + [0]


def loader():
    CLEAR, LOAD, CODE, RANDOMIZE, USR, BORDER, PAPER, INK, CLS = 0xFD, 0xEF, 0xAF, 0xF9, 0xC0, 0xE7, 0xDA, 0xD9, 0xFB
    c = ord(":")
    body = [BORDER] + number(0) + [c, PAPER] + number(0) + [c, INK] + number(7) + [c, CLS, c, CLEAR] + \
        number(ORG - 1) + [c, LOAD, 34, 34, CODE, c, RANDOMIZE, USR] + number(START) + [0x0D]
    return bytes([0, 10] + word(len(body)) + body)


def block(flag, data):
    x = flag
    for v in data:
        x ^= v
    b = bytes([flag]) + data + bytes([x])
    return bytes(word(len(b))) + b


def header(kind, name, data, p1, p2):
    return bytes([kind]) + name.ljust(10)[:10].encode("ascii") + bytes(word(len(data)) + word(p1) + word(p2))


MAIN = """; made by programs/ptfmzx/build.py
SM_BASE  EQU $A800
PACK_BUF EQU $6000
        ORG $6000                       ; (the song it starts with: where songs are packed later, read once at the start)
DEMO_SONG: INCBIN "demo.pfz"
        ASSERT $ <= $7F00
        ORG $8000
        INCLUDE "{tracker}"
        INCLUDE "{song}"
        INCLUDE "{player}"
FONT8:  INCBIN "font8.bin"
CODE_END:
UNDO    EQU CODE_END                    ; (the undo's pattern, or the half of it: tracker.asm's UNDO_SAVE)
        ASSERT UNDO + 960 <= SM_BASE
"""


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    out = argv[1]
    work = argv[argv.index("--work") + 1] if "--work" in argv else os.path.join(ROOT, "build", "ptfmzx")
    os.makedirs(work, exist_ok=True)
    pz = load_module("ptfmzx", os.path.join(ROOT, "tools", "ptfmzx.py"))
    song = pz.compile_song(pz.parse(open(os.path.join(HERE, "songs", "demo.txt")).read()))
    gf = load_module("gen_font", os.path.join(ROOT, "fw", "tools", "gen_font.py"))
    open(os.path.join(work, "font8.bin"), "wb").write(bytes(b for g in gf.load() for b in g))
    open(os.path.join(work, "demo.pfz"), "wb").write(song)
    open(os.path.join(work, "main.asm"), "w").write(MAIN.format(
        tracker=os.path.join(HERE, "tracker.asm"), song=os.path.join(HERE, "song.asm"),
        player=os.path.join(HERE, "player.asm")))
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "zxasm.py"), os.path.join(work, "main.asm"),
                        os.path.join(work, "main.h"), "--bin", os.path.join(work, "main.bin"), "--lst",
                        os.path.join(work, "main.lst"), "--name", "ptfmzx_main", "--prefix", "PT_"])
    if r.returncode:
        return 1
    code = open(os.path.join(work, "main.bin"), "rb").read()[ORG:]
    bas = loader()
    tap = block(0, header(0, "PT/FM/ZX", bas, 10, len(bas))) + block(0xFF, bas)
    tap += block(0, header(3, "PTFMZX", code, ORG, 0x8000)) + block(0xFF, code)
    open(out, "wb").write(tap)
    print(f"build.py: {out}: {len(tap)} bytes (the code {len(code)} bytes at {ORG:04X}-{ORG + len(code) - 1:04X})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
