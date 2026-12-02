# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's demo on a tape (.tap): a BASIC loader, a loading screen, then the code (6000 on: programs/demo/demo.asm,
PT/FM/ZX's player and its demo song, ZX/FM's font, the logo, the tables).
  python3 -I programs/demo/build.py OUT.tap [--work DIR]     (DIR: the intermediate files, default build/demo)"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ORG = 0x6000


def load_module(name, path):
    import importlib.util
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def word(v):
    return [v & 0xFF, (v >> 8) & 0xFF]


def number(n):                          # a BASIC number: its digits, then 0x0E and the small-integer form
    return [ord(c) for c in str(n)] + [0x0E, 0, 0] + word(n) + [0]


def loader():
    """10 CLEAR 24575: BORDER 0: PAPER 0: INK 7: CLS: LOAD "" SCREEN$: LOAD "" CODE: RANDOMIZE USR 24576 (the ROM's loader
    for both: at once with TAPE LOADS INSTANT, line by line with REAL, heard with REAL+SOUND)"""
    CLEAR, LOAD, CODE, SCREEN, RANDOMIZE, USR, BORDER, PAPER, INK, CLS = 0xFD, 0xEF, 0xAF, 0xAA, 0xF9, 0xC0, 0xE7, 0xDA, 0xD9, 0xFB
    colon = ord(":")
    body = [CLEAR] + number(ORG - 1) + [colon, BORDER] + number(0) + [colon, PAPER] + number(0) + [colon, INK] + \
        number(7) + [colon, CLS, colon, LOAD, 34, 34, SCREEN, colon, LOAD, 34, 34, CODE, colon, RANDOMIZE, USR] + \
        number(ORG) + [0x0D]
    return bytes([0, 10] + word(len(body)) + body)


def block(flag, data):
    x = flag
    for v in data:
        x ^= v
    b = bytes([flag]) + data + bytes([x])
    return bytes(word(len(b))) + b


def header(kind, name, data, p1, p2):
    return bytes([kind]) + name.ljust(10)[:10].encode("ascii") + bytes(word(len(data)) + word(p1) + word(p2))


def glyph(font, ch):
    return font[(ord(ch) - 32) * 8:(ord(ch) - 32) * 8 + 8]


def logo(font, text="ZX/FM"):
    """text at 4 x the font: 32 pixels a character, 32 lines, its lower half's pixels thinned to stripes ('ZX/FM' 20
    bytes a line; 'PT/FM/ZX' 32, the screen's width)."""
    w = 32 * len(text)
    bits = [[0] * w for _ in range(32)]
    for k, ch in enumerate(text):
        g = glyph(font, ch)
        for y in range(32):
            for x in range(32):
                if g[y // 4] >> (7 - x // 4) & 1:
                    if y >= 16 and (y % 4) == 3:
                        continue
                    bits[y][32 * k + x] = 1
    out = bytearray()
    for y in range(32):
        for b in range(w // 8):
            v = 0
            for i in range(8):
                v = v << 1 | bits[y][8 * b + i]
            out.append(v)
    return bytes(out)


def screen(font, logo_bits):
    """the loading screen: INTRODUCING, the logo, its line, the stripes in the corner"""
    pix = bytearray(6144)
    att = bytearray([0x00] * 768)

    def addr(row, line, col):
        return ((row & 0x18) << 8) | (line << 8) | ((row & 7) << 5) | col

    def plot(x, y):
        if 0 <= x < 256 and 0 <= y < 192:
            pix[addr(y >> 3, y & 7, x >> 3)] |= 0x80 >> (x & 7)
    # (the black filled with detail, so the tape's sound is not one tone for most of the picture: stars above the
    # horizon, a perspective grid below it; the title, its texts and the stripes drawn over them)
    import random
    rnd = random.Random(1982)
    HOR = 136
    for y in range(HOR - 2):
        for c in range(32):
            if rnd.random() < 0.3:
                plot(8 * c + rnd.randrange(8), y)
    for _ in range(14):                 # (a few bright ones, a cross)
        x, y = rnd.randrange(4, 252), rnd.randrange(4, HOR - 6)
        for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)):
            plot(x + dx, y + dy)
        att[32 * (y >> 3) + (x >> 3)] = 0x47
    for r in range(HOR // 8):
        for c in range(32):
            if not att[32 * r + c]:
                att[32 * r + c] = rnd.choice((0x01, 0x05, 0x07, 0x06, 0x01, 0x05))
    for k in range(1, 11):              # (the grid's lines across: closer together toward the horizon)
        y = HOR + (k * k * 55) // 100
        for x in range(256):
            plot(x, min(y, 191))
    for k in range(-12, 13):            # (its lines toward the vanishing point)
        x0 = 128 + 40 * k
        for y in range(HOR, 192):
            plot(128 + (x0 - 128) * (y - HOR) // (191 - HOR), y)
    for r in range(HOR // 8, 24):
        for c in range(32):
            att[32 * r + c] = 0x03 if r < 20 else 0x43

    for line in range(32):
        for b in range(20):
            pix[addr(7 + line // 8, line % 8, 6 + b)] = logo_bits[20 * line + b]
    for r, a in zip(range(7, 11), (0x42, 0x46, 0x44, 0x45)):
        for c in range(6, 26):              # (the logo's own cells only: the stars beside it keep theirs)
            att[32 * r + c] = a

    def text(row, s, a, col=None):     # (a: one attribute, or one a character)
        col = (32 - len(s)) // 2 if col is None else col
        for i, ch in enumerate(s):
            g = glyph(font, ch)
            for line in range(8):
                pix[addr(row, line, col + i)] = g[line]
            att[32 * row + col + i] = a[i] if isinstance(a, (list, tuple)) else a

    # (row 3: the ROM's "Bytes: DEMO      " (the name padded to 10) printed at its columns 0-16 once the code's header
    # is read, white on black (the loader's two LOADs, through 48 BASIC or the 128's Tape Loader alike); a blue bar after
    # it finishes the line)
    for line in range(8):
        for c in range(32):
            pix[addr(3, line, c)] = 0
    for c in range(32):
        att[32 * 3 + c] = 0x07 if c < 17 else 0x4F
    text(3, "<< INCOMING", [0x4F] * 3 + [0xCF] * 8, col=19)
    text(5, "INTRODUCING", 0x46)
    text(13, "A ZX SPECTRUM FOR THE FM-1", 0x47)
    text(21, "LOADING", [0xC2, 0xC6, 0xC4, 0xC5, 0xC3, 0xC7, 0xC6])     # (flashing, a colour a letter)
    for k, a in enumerate((0x10, 0x30, 0x20, 0x28)):      # the stripes: red, yellow, green, cyan papers
        for r in range(17, 24):
            c = 24 + k + (23 - r)
            if c < 32:
                att[32 * r + c] = a
    return bytes(pix + att)


def lz(data):
    """a byte LZ for the demo's pictures (LZ_UNP in demo.asm): a byte t < 80 copies the t + 1 bytes after it; a byte
    t >= 80 copies (t & 7F) + 3 bytes from the word after it back in the output (overlapping: a run); greedy"""
    out, lit, i, last = bytearray(), bytearray(), 0, {}
    heads = {}

    def flush():
        while lit:
            n = min(len(lit), 128)
            out.append(n - 1)
            out.extend(lit[:n])
            del lit[:n]
    while i < len(data):
        best, bo = 0, 0
        for j in reversed(heads.get(data[i:i + 3], [])[-64:]):
            k = 0
            while i + k < len(data) and k < 130 and data[j + k] == data[i + k]:
                k += 1
            if k > best:
                best, bo = k, i - j
        if best >= 3:
            flush()
            out.append(0x80 | (best - 3))
            out.extend(bytes(word(bo)))
            for p in range(i, i + best):
                heads.setdefault(data[p:p + 3], []).append(p)
            i += best
        else:
            heads.setdefault(data[i:i + 3], []).append(i)
            lit.append(data[i])
            i += 1
    flush()
    return bytes(out)


def unlz(packed, n):
    out, i = bytearray(), 0
    while len(out) < n:
        t = packed[i]
        if t < 0x80:
            out += packed[i + 1:i + 2 + t]
            i += t + 2
        else:
            o = packed[i + 1] | packed[i + 2] << 8
            for _ in range((t & 0x7F) + 3):
                out.append(out[-o])
            i += 3
    return bytes(out)


def ui_screen():
    """PT/FM/ZX's screen behind the wave's second visit: ptfmzx-ui.scr (6,912 bytes: the tracker playing this demo's song
    at its position 04, taken from ZX/FM's emulator running PTFMZX.TAP), packed"""
    scr = open(os.path.join(HERE, "ptfmzx-ui.scr"), "rb").read()
    assert len(scr) == 6912
    p = lz(scr)
    assert unlz(p, 6912) == scr
    return p


KEYS_PAGES = [
    ("BASE: THE GAME PAGE",
     {1: "SP", 2: "M", 3: "Z", 4: "X", 6: "SS", 8: "<", 10: "<", 11: "^", 12: "v", 13: ">", 15: ">", 20: "O", 22: "O",
      23: "Q", 24: "A", 25: "P", 26: "EN", 27: "P"},
     ["QAOP, THE CURSOR KEYS, SPACE:", "BUILT IN, READY FOR GAMES;", "FOUR PAGES MORE: THE KEYBOARD"]),
    ("BASE: THE JOYSTICK PAGE",
     {**{k: "F" for k in (1, 2, 3, 4, 6, 8, 10, 11, 12, 13, 15)}, 20: "<", 22: "<", 23: "^", 24: "v", 25: ">",
      26: "EN", 27: ">"},
     ["KEMPSTON, SINCLAIR 1 AND 2,", "CURSOR OR QAOP: PICKED IN GLO", "PRESETS TURNS THE PAGES"]),
    ("A MAP FOR EACH TAPE",
     {1: "1", 3: "DL", 8: "Z", 9: "S", 10: "X", 11: "D", 12: "C", 13: "V", 14: "G", 15: "B", 16: "H", 17: "N",
      18: "J", 19: "M", 20: "Q", 21: "2", 22: "W", 23: "3", 24: "E", 25: "R", 26: "5", 27: "T"},
     ["PT/FM/ZX'S OWN: A PIANO", "IN USE WHILE ITS TAPE IS IN;", "MAPS ARE TEXT: WRITE YOURS"]),
]


def keys_page(font, title, labels, lines):
    """the key maps part's screen (6,912 bytes): KEY MAPS at the logo's size, the page's name, the FM-1's 27 note keys
    (F3 to G5: 16 white keys, 11 black) with the Spectrum keys a map gives them, three lines under them"""
    pix = bytearray(6144)
    att = bytearray([0x00] * 768)

    def addr(y, x8):
        return ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2) | x8

    def plot(x, y, on=1):
        a = addr(y, x >> 3)
        if on:
            pix[a] |= 0x80 >> (x & 7)
        else:
            pix[a] &= ~(0x80 >> (x & 7)) & 0xFF

    def chars(s, x, y, on=1):
        for i, ch in enumerate(s):
            g = glyph(font, ch)
            for line in range(8):
                for b in range(8):
                    if g[line] >> (7 - b) & 1:
                        plot(x + 8 * i + b, y + line, on)

    def text(row, s, a):
        col = (32 - len(s)) // 2
        chars(s, 8 * col, 8 * row)
        for i in range(len(s)):
            att[32 * row + col + i] = a
    big = logo(font, "KEY MAPS")
    for line in range(32):
        for b in range(32):
            pix[addr(8 + line, b)] = big[32 * line + b]
    for r, a in zip(range(1, 5), (0x42, 0x46, 0x44, 0x45)):
        for c in range(32):
            att[32 * r + c] = a
    text(6, title, 0x47)
    top, bot, btm = 64, 127, 103                    # (the keys: rows 8-15; the black ones 40 lines long)
    for r in range(8, 16):
        for c in range(32):
            att[32 * r + c] = 0x78
    for x in range(256):
        plot(x, top)
        plot(x, bot)
    white = [n for n in range(27) if (5 + n) % 12 not in (1, 3, 6, 8, 10)]     # (F3 the first: semitones from C)
    wx = {}
    for i, n in enumerate(white):
        wx[n] = 16 * i
        for y in range(top, bot + 1):
            plot(16 * i, y)
    for n in range(27):
        if n in wx:
            s = labels.get(n + 1, "")
            if s:
                chars(s, wx[n] + (8 - 4 * len(s)) + (1 if len(s) == 2 else 0), 112)
        else:
            cx = wx[n - 1] + 16
            for y in range(top, btm + 1):
                for x in range(cx - 5, cx + 5):
                    plot(x, y)
            s = labels.get(n + 1, "")
            if len(s) == 1:
                chars(s, cx - 4, 88, 0)
    for row, s, a in zip((17, 19, 21), lines, (0x45, 0x46, 0x47)):
        text(row, s, a)
    return bytes(pix + att)


def sine():
    import math
    return bytes(int(round(31.5 + 31.5 * math.sin(2 * math.pi * i / 256))) for i in range(256))


def stars():
    """64 stars: x, y (a line of the odd character rows 3-23), speed 1-3"""
    import random
    rnd = random.Random(1983)
    rows = [r for r in range(3, 24, 2)]
    out = bytearray()
    for i in range(64):
        out += bytes([rnd.randrange(256), 8 * rnd.choice(rows) + rnd.randrange(8), 1 + i % 3])
    return bytes(out)


def obj3d():
    """the solids for the 3D part: each turned about three axes over 128 steps (whole turns, so it loops), seen in
    perspective, its corners as screen x, y for each step; as assembler text (OBJ_TAB, OBJ_N)"""
    import math
    cube = ([(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)],
            [(a, b) for a in range(8) for b in range(a + 1, 8) if bin(a ^ b).count("1") == 1])
    t1 = [(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)]     # two tetrahedra, a star
    t2 = [(-x, -y, -z) for x, y, z in t1]
    star = (t1 + t2, [(a, b) for a in range(4) for b in range(a + 1, 4)] + [(4 + a, 4 + b) for a in range(4) for b in range(a + 1, 4)])
    out = ["; made by programs/demo/build.py"]
    tab = []
    for k, (verts, edges) in enumerate((cube, star)):
        steps = []
        for s in range(128):
            a, b, c = (2 * math.pi * s / 128 * m for m in (1, 2, 3))
            pts = []
            for x, y, z in verts:
                y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
                x, z = x * math.cos(b) + z * math.sin(b), -x * math.sin(b) + z * math.cos(b)
                x, y = x * math.cos(c) - y * math.sin(c), x * math.sin(c) + y * math.cos(c)
                f = 150.0 / (z + 4.2)
                pts.append((max(0, min(255, int(round(128 + 1.05 * f * x)))), max(8, min(167, int(round(88 + 1.05 * f * y))))))
            steps.append(pts)
        out.append(f"OBJ{k}_E: DB " + ", ".join(f"{a}, {b}" for a, b in edges))
        out.append(f"OBJ{k}_T: DW " + ", ".join(f"OBJ{k}_S{s}" for s in range(128)))
        for s, pts in enumerate(steps):
            out.append(f"OBJ{k}_S{s}: DB " + ", ".join(f"{x}, {y}" for x, y in pts))
        tab.append(f"        DB {len(verts)}, {len(edges)}\n        DW OBJ{k}_T, OBJ{k}_E\n        DW 0")
    out.append("OBJ_N EQU 2")
    out.append("OBJ_TAB:")
    out += tab
    return "\n".join(out) + "\n"


PALETTE = [0x00, 0x08, 0x09, 0x11, 0x1A, 0x12, 0x2B, 0x23, 0x3C, 0x3E, 0x2E, 0x1D, 0x15, 0x0C, 0x0A, 0x01]


def palt():
    """the plasma's colours for a caption's rows: each one's paper, bright, with white ink on the dark ones and black
    on the light ones"""
    out = []
    for i in range(256):
        paper = (PALETTE[(i >> 3) & 15] >> 3) & 7
        out.append(0x40 | paper << 3 | (0 if paper >= 4 else 7))
    return bytes(out)


def pal256():
    return bytes(PALETTE[(i >> 3) & 15] for i in range(256))


MAIN = """; made by programs/demo/build.py
        ORG $6000
        INCLUDE "{demo}"
        INCLUDE "{player}"
FONT:   INCBIN "font.bin"
LOGO:   INCBIN "logo.bin"
LOGO2:  INCBIN "logo2.bin"
UI_LZ:  INCBIN "ui.lz"
SONG:   INCBIN "demo.pfz"
        ALIGN 256
SINE:   INCBIN "sine.bin"
PAL256: INCBIN "pal256.bin"
PALT:   INCBIN "palt.bin"
COLT:   DS 32
        ALIGN 256
WBUF:   DS 256
LINETAB: DS 384
STARS:  DS 256
STARS0: INCBIN "stars.bin"
        INCLUDE "obj3d.inc"
        INCLUDE "{hi}"
CODE_END:
        ORG $C000                       ; (bank 0's, paged in while the key maps part runs: its three screens)
KEYS0:  INCBIN "keys0.lz"
KEYS1:  INCBIN "keys1.lz"
KEYS2:  INCBIN "keys2.lz"
HIGH_END:
"""


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    out = argv[1]
    work = argv[argv.index("--work") + 1] if "--work" in argv else os.path.join(ROOT, "build", "demo")
    os.makedirs(work, exist_ok=True)
    gf = load_module("gen_font", os.path.join(ROOT, "fw", "tools", "gen_font.py"))
    font = bytes(b for g in gf.load() for b in g)
    pz = load_module("ptfmzx", os.path.join(ROOT, "tools", "ptfmzx.py"))
    song = pz.compile_song(pz.parse(open(os.path.join(ROOT, "programs", "ptfmzx", "songs", "demo.txt")).read()))
    lg = logo(font)
    open(os.path.join(work, "obj3d.inc"), "w").write(obj3d())
    files = {"stars.bin": stars(),
             "font.bin": font, "logo.bin": lg, "logo2.bin": logo(font, "PT/FM/ZX"), "ui.lz": ui_screen(), "demo.pfz": song, "sine.bin": sine(), "pal256.bin": pal256(), "palt.bin": palt()}
    for i, (t, lab, lines) in enumerate(KEYS_PAGES):
        files[f"keys{i}.lz"] = lz(keys_page(font, t, lab, lines))
        open(os.path.join(work, f"keys{i}.scr"), "wb").write(keys_page(font, t, lab, lines))
    for k, v in files.items():
        open(os.path.join(work, k), "wb").write(v)
    open(os.path.join(work, "main.asm"), "w").write(MAIN.format(
        demo=os.path.join(HERE, "demo.asm"), player=os.path.join(ROOT, "programs", "ptfmzx", "player.asm"),
        hi=os.path.join(HERE, "demo_hi.asm")))
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "zxasm.py"), os.path.join(work, "main.asm"),
                        os.path.join(work, "main.h"), "--bin", os.path.join(work, "main.bin"), "--lst",
                        os.path.join(work, "main.lst"), "--name", "demo_main", "--prefix", "DM_"])
    if r.returncode:
        return 1
    syms = open(os.path.join(work, "main.h")).read()
    hi = int(syms.split("#define DM_BOTTOM_BARS ")[1].split("u")[0], 16)
    if hi < 0x8000:
        print("build.py: demo_hi.asm's code below 8000 (contended: its floating bus reads would all be FF)", file=sys.stderr)
        return 1
    img = open(os.path.join(work, "main.bin"), "rb").read()
    code = img[ORG:]
    if int(syms.split("#define DM_CODE_END ")[1].split("u")[0], 16) > 0xBE00:
        print("build.py: the code runs into the interrupt's table at BE00", file=sys.stderr)
        return 1
    scr = screen(font, lg)
    bas = loader()
    tap = b""
    tap += block(0, header(0, "ZX/FM", bas, 10, len(bas)))
    tap += block(0xFF, bas)
    tap += block(0, header(3, "SCREEN", scr, 0x4000, 0x8000))
    tap += block(0xFF, scr)
    tap += block(0, header(3, "DEMO", code, ORG, 0x8000))
    tap += block(0xFF, code)
    open(out, "wb").write(tap)
    print(f"build.py: {out}: {len(tap)} bytes (the code {len(code)} bytes at {ORG:04X}-{ORG + len(code) - 1:04X})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
