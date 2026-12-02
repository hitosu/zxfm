# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's own demo tape: a BASIC loader and a machine-code part, for the 48K and the 128K (an AY on its ports):
colour text, border stripes that move, a tune on the AY, a beep on the beeper; SPACE goes back to BASIC.
  zxfm_demo.py OUT.tap
  zxfm_demo.py --tzx OUT.tzx    the same as a .tzx whose blocks are of five kinds (standard 10, turbo 11 with the
                                standard timings, then the code's block as a pure tone 12, a pulse sequence 13 and pure
                                data 14) and a text 30: what the ROM's loader reads as the .tap (a REAL test)
  zxfm_demo.py --g19 OUT.tzx    the same as a .tzx of generalized data blocks (19): each block's pilot and syncs as
                                symbols run-length coded, its bits as two-pulse symbols (855 / 1,710 T-states)
  zxfm_demo.py --turbo OUT.tzx  a custom loader's tape: the BASIC loader and a small loader of its own (standard
                                blocks), then the demo's code in a turbo block (11: pilot 1,200 T, syncs 400, bits 500 /
                                1,000) that only the small loader reads (its own edge timing; an XOR check)
The Z80 code is assembled here by hand (a few instructions, labels resolved in two passes)."""
import sys

ORG = 0x8000
AY_CLOCK = 1773400


def word(v):
    return [v & 0xFF, (v >> 8) & 0xFF]


class Asm:
    def __init__(self, org):
        self.org, self.out, self.labels, self.fix = org, [], {}, []

    def pc(self):
        return self.org + len(self.out)

    def label(self, name):
        self.labels[name] = self.pc()

    def b(self, *bs):
        self.out += list(bs)

    def nn(self, op, v):                   # an opcode (list) and a 16-bit operand: a number or a label
        self.out += op
        if isinstance(v, str):
            self.fix.append((len(self.out), v, "abs"))
            self.out += [0, 0]
        else:
            self.out += word(v)

    def rel(self, op, name):               # JR / DJNZ to a label
        self.out.append(op)
        self.fix.append((len(self.out), name, "rel"))
        self.out.append(0)

    def done(self):
        for at, name, kind in self.fix:
            t = self.labels[name]
            if kind == "abs":
                self.out[at:at + 2] = word(t)
            else:
                e = t - (self.org + at + 1)
                if not -128 <= e <= 127:
                    raise SystemExit(f"zxfm_demo: jump to {name} out of reach")
                self.out[at] = e & 0xFF
        return bytes(self.out)


def text():
    AT, INK, PAPER, BRIGHT = 22, 16, 17, 19
    lines = [(2, 9, 6, "Z X / F M"), (5, 3, 5, "a ZX Spectrum on the FM-1"), (8, 5, 4, "the 48K, the 128K, the AY"),
             (11, 3, 7, "written from scratch, 2026"), (17, 6, 3, "SPACE: back to BASIC")]
    out = []
    for row, col, ink, s in lines:
        out += [AT, row, col, INK, ink, BRIGHT, 1] + [ord(c) for c in s]
    return out + [0xFF]


def period(midi):
    f = 440.0 * 2 ** ((midi - 69) / 12)
    return max(1, min(4095, round(AY_CLOCK / (16 * f))))


def tune():
    # A minor: a melody of eighths over a bass of quarters; (melody, bass) MIDI notes a step
    mel = [69, 72, 76, 72, 69, 72, 76, 79, 77, 74, 69, 74, 77, 81, 77, 74,
           76, 72, 67, 72, 76, 79, 76, 72, 71, 68, 64, 68, 71, 74, 76, 71]
    bass = [45, 45, 45, 45, 45, 45, 45, 45, 50, 50, 50, 50, 50, 50, 50, 50,
            48, 48, 48, 48, 48, 48, 48, 48, 52, 52, 52, 52, 52, 52, 52, 52]
    out = []
    for m, bn in zip(mel, bass):
        out += word(period(m)) + word(period(bn))
    return out + [0xFF, 0xFF]


def code():
    a = Asm(ORG)
    a.b(0x3E, 0x07); a.nn([0x32], 0x5C8D)          # ld a,7 : ld (ATTR-P),a   white ink on black paper
    a.nn([0x32], 0x5C48)                            # ld (BORDCR),a
    a.b(0xAF, 0xD3, 0xFE)                           # xor a : out (254),a      the border black
    a.nn([0xCD], 0x0D6B)                            # call CLS
    a.b(0x3E, 0x02); a.nn([0xCD], 0x1601)          # ld a,2 : call CHAN-OPEN  the upper screen
    a.nn([0x21], "text")                            # ld hl,text
    a.label("pr")
    a.b(0x7E, 0xFE, 0xFF); a.rel(0x28, "prdone")   # ld a,(hl) : cp 255 : jr z,prdone
    a.b(0xD7, 0x23); a.rel(0x18, "pr")             # rst 16 : inc hl : jr pr
    a.label("prdone")
    a.nn([0x21], 964); a.nn([0x11], 88)            # ld hl,964 : ld de,88     (440 Hz, 0.2 s)
    a.nn([0xCD], 0x03B5)                            # call BEEPER
    for reg, val in ((7, 0xF8), (8, 13), (9, 10), (10, 0)):   # tones A and B on, noise off; their volumes
        a.b(0x3E, reg, 0x1E, val); a.nn([0xCD], "ayw")         # ld a,reg : ld e,val : call ayw
    a.nn([0x21], "tune"); a.nn([0x22], "notep")    # ld hl,tune : ld (notep),hl
    a.b(0xFB)                                       # ei
    a.label("main")
    a.b(0x76)                                       # halt                     the frame starts
    a.nn([0x3A], "phase"); a.b(0x3C); a.nn([0x32], "phase")   # ld a,(phase) : inc a : ld (phase),a
    a.b(0x4F, 0x06, 120)                            # ld c,a : ld b,120        120 stripes of ~2.3 lines
    a.label("st")
    a.b(0x79, 0xE6, 0x07, 0xD3, 0xFE, 0x0C)        # ld a,c : and 7 : out (254),a : inc c
    a.b(0x16, 30)                                   # ld d,30
    a.label("dl")
    a.b(0x15); a.rel(0x20, "dl")                   # dec d : jr nz,dl
    a.rel(0x10, "st")                               # djnz st
    a.b(0x3E, 0x7F, 0xDB, 0xFE, 0x1F)              # ld a,0x7F : in a,(254) : rra    SPACE (half-row B-SPACE, bit 0)
    a.rel(0x30, "quit")                             # jr nc,quit
    a.nn([0x3A], "tick"); a.b(0x3C); a.nn([0x32], "tick")     # ld a,(tick) : inc a : ld (tick),a
    a.b(0xE6, 0x07); a.rel(0x20, "main")           # and 7 : jr nz,main       a step every 8 frames
    a.nn([0x2A], "notep")                           # ld hl,(notep)
    a.b(0x7E, 0x23, 0xA6)                           # ld a,(hl) : inc hl : and (hl)   (255 255: the end)
    a.b(0x2B, 0x3C); a.rel(0x20, "play")           # dec hl : inc a : jr nz,play
    a.nn([0x21], "tune")                            # ld hl,tune               from the start again
    a.label("play")
    a.b(0x5E, 0x23, 0x56, 0x23)                     # ld e,(hl) : inc hl : ld d,(hl) : inc hl
    a.b(0x3E, 0x00); a.nn([0xCD], "ayw")           # ld a,0 : call ayw         A's period
    a.b(0x5A, 0x3E, 0x01); a.nn([0xCD], "ayw")     # ld e,d : ld a,1 : call ayw
    a.b(0x5E, 0x23, 0x56, 0x23)                     # the bass's period
    a.b(0x3E, 0x02); a.nn([0xCD], "ayw")
    a.b(0x5A, 0x3E, 0x03); a.nn([0xCD], "ayw")
    a.nn([0x22], "notep")                           # ld (notep),hl
    a.rel(0x18, "main")                             # jr main
    a.label("quit")
    for reg in (8, 9):                              # the AY silent, the border white, back to BASIC
        a.b(0x3E, reg, 0x1E, 0); a.nn([0xCD], "ayw")
    a.b(0x3E, 0x07, 0xD3, 0xFE, 0xC9)              # ld a,7 : out (254),a : ret
    a.label("ayw")                                  # the AY's register A := E
    a.nn([0x01], 0xFFFD); a.b(0xED, 0x79)          # ld bc,0xFFFD : out (c),a
    a.b(0x06, 0xBF, 0xED, 0x59, 0xC9)              # ld b,0xBF : out (c),e : ret
    a.label("phase"); a.b(0)
    a.label("tick"); a.b(0)
    a.label("notep"); a.b(0, 0)
    a.label("text"); a.b(*text())
    a.label("tune"); a.b(*tune())
    return a.done()


TURBO = 0xF000                                    # the small loader's place (uncontended RAM: its timing steady)


def turbo_loader(n):
    """a custom loader of its own: the turbo block's n bytes (and their XOR after them) to ORG, then the demo; border
    stripes while it loads, red when the check fails (back to BASIC)"""
    a = Asm(TURBO)
    a.b(0xF3)                                       # di
    a.b(0xDB, 0xFE, 0xE6, 0x40, 0x4F)              # in a,(254) : and 0x40 : ld c,a   the level now
    a.label("find")
    a.b(0x16, 0x00)                                 # ld d,0                  pilot pulses in a row
    a.label("fp")
    a.nn([0xCD], "edge")                            # call edge
    a.b(0x78, 0xB7); a.rel(0x28, "find")           # ld a,b : or a : jr z,find   (no edge: again)
    a.b(0xFE, 19); a.rel(0x38, "find")             # cp 19 : jr c,find       a short pulse: not the pilot
    a.b(0x14); a.rel(0x20, "fp")                   # inc d : jr nz,fp        256 of them
    a.label("sync")
    a.nn([0xCD], "edge")
    a.b(0x78, 0xB7); a.rel(0x28, "find")
    a.b(0xFE, 19); a.rel(0x30, "sync")             # cp 19 : jr nc,sync      the pilot goes on
    a.nn([0xCD], "edge")                            # the second sync pulse
    a.nn([0xDD, 0x21], ORG); a.nn([0x11], n + 1)   # ld ix,ORG : ld de,n+1   (the data and their XOR)
    a.b(0x26, 0x00)                                 # ld h,0                  the XOR so far
    a.label("byte")
    a.b(0x2E, 0x01)                                 # ld l,1                  (a marker: 8 bits shifted in, it falls out)
    a.label("bit")
    a.nn([0xCD], "edge"); a.nn([0xCD], "edge")     # a bit: two pulses alike; the second's length
    a.b(0x78, 0xFE, 17, 0x3F, 0xCB, 0x15)          # ld a,b : cp 17 : ccf : rl l   (17 loops or more: a 1)
    a.rel(0x30, "bit")                              # jr nc,bit
    a.b(0x7D, 0xDD, 0x77, 0x00, 0xAC, 0x67)        # ld a,l : ld (ix+0),a : xor h : ld h,a
    a.b(0xDD, 0x23, 0x1B, 0x7A, 0xB3); a.rel(0x20, "byte")   # inc ix : dec de : ld a,d : or e : jr nz,byte
    a.b(0xFB, 0x7C, 0xB7)                           # ei : ld a,h : or a
    a.rel(0x20, "bad")                              # jr nz,bad
    a.nn([0xC3], ORG)                               # jp ORG                  the demo
    a.label("bad")
    a.b(0x3E, 0x02, 0xD3, 0xFE, 0xC9)              # ld a,2 : out (254),a : ret   (red: the check failed)
    a.label("edge")                                 # the next edge: B the loops it took (43 T each), 0 none
    a.b(0x06, 0x00)                                 # ld b,0
    a.label("e1")
    a.b(0x04, 0xC8)                                 # inc b : ret z
    a.b(0xDB, 0xFE, 0xE6, 0x40, 0xB9); a.rel(0x28, "e1")   # in a,(254) : and 0x40 : cp c : jr z,e1
    a.b(0x4F, 0x0F, 0x0F, 0x0F, 0x0F, 0xD3, 0xFE, 0xC9)   # ld c,a : rrca x4 : out (254),a : ret   (green stripes)
    return a.done()


def number(n):                                  # a BASIC number: its digits, then 0x0E and the small-integer form
    return [ord(c) for c in str(n)] + [0x0E, 0, 0] + word(n) + [0]


def basic(start=ORG):
    CLEAR, LOAD, CODE, RANDOMIZE, USR = 0xFD, 0xEF, 0xAF, 0xF9, 0xC0
    body = [CLEAR] + number(ORG - 1) + [ord(":"), LOAD, ord('"'), ord('"'), CODE, ord(":"), RANDOMIZE, USR] + \
        number(start) + [0x0D]
    return bytes([0, 10] + word(len(body)) + body)


def block(flag, data):
    x = flag
    for v in data:
        x ^= v
    b = bytes([flag]) + data + bytes([x])
    return bytes(word(len(b))) + b


def header(kind, name, data, p1, p2):
    return bytes([kind]) + name.ljust(10)[:10].encode("ascii") + bytes(word(len(data)) + word(p1) + word(p2))


def tzx(blocks):
    """the four .tap blocks (each its length first) as a .tzx of several kinds of block"""
    body = [b[2:] for b in blocks]
    out = bytearray(b"ZXTape!\x1a\x01\x14")
    note = b"ZX/FM's demo"
    out += bytes([0x30, len(note)]) + note
    out += bytes([0x10]) + bytes(word(1000) + word(len(body[0]))) + body[0]
    out += bytes([0x11]) + bytes(word(2168) + word(667) + word(735) + word(855) + word(1710) + word(3223) + [8] +
                                 word(1000)) + bytes(word(len(body[1])) + [0]) + body[1]
    out += bytes([0x10]) + bytes(word(1000) + word(len(body[2]))) + body[2]
    out += bytes([0x12]) + bytes(word(2168) + word(3223))
    out += bytes([0x13, 2]) + bytes(word(667) + word(735))
    out += bytes([0x14]) + bytes(word(855) + word(1710) + [8] + word(1000)) + bytes(word(len(body[3])) + [0]) + body[3]
    return bytes(out)


def g19(blocks):
    """the four .tap blocks as generalized data blocks (19), the ROM's timings written as symbols"""
    out = bytearray(b"ZXTape!\x1a\x01\x14")
    for b in blocks:
        body = b[2:]
        pilot = 8063 if body[0] < 0x80 else 3223
        pdef = bytes([0]) + bytes(word(2168) + word(0)) + bytes([0]) + bytes(word(667) + word(735))   # (NPP 2)
        prle = bytes([0]) + bytes(word(pilot)) + bytes([1]) + bytes(word(1))
        ddef = bytes([0]) + bytes(word(855) + word(855)) + bytes([0]) + bytes(word(1710) + word(1710))   # (NPD 2)
        totd = 8 * len(body)
        rest = bytes(word(1000)) + bytes(word(2) + word(0)) + bytes([2, 2]) + bytes(word(totd & 0xFFFF) + word(totd >> 16)) + \
            bytes([2, 2]) + pdef + prle + ddef + body
        out += bytes([0x19]) + bytes(word(len(rest) & 0xFFFF) + word(len(rest) >> 16)) + rest
    return bytes(out)


def main():
    prog, mc = basic(), code()
    blocks = [block(0, header(0, "ZXFM DEMO", prog, 10, len(prog))), block(0xFF, prog),
              block(0, header(3, "zxfm demo", mc, ORG, 32768)), block(0xFF, mc)]
    if sys.argv[1] == "--turbo":
        prog, ld = basic(TURBO), turbo_loader(len(mc))
        x = 0
        for v in mc:
            x ^= v
        payload = mc + bytes([x])
        out = bytearray(b"ZXTape!\x1a\x01\x14")
        for b in (block(0, header(0, "ZXFM TURBO", prog, 10, len(prog))), block(0xFF, prog),
                  block(0, header(3, "loader", ld, TURBO, 32768)), block(0xFF, ld)):
            out += bytes([0x10]) + bytes(word(1000) + word(len(b) - 2)) + b[2:]
        out += bytes([0x11]) + bytes(word(1200) + word(400) + word(400) + word(500) + word(1000) + word(1500) + [8] +
                                     word(1000)) + bytes(word(len(payload)) + [0]) + payload
        data, path = bytes(out), sys.argv[2]
    elif sys.argv[1] == "--g19":
        data, path = g19(blocks), sys.argv[2]
    elif sys.argv[1] == "--tzx":
        data, path = tzx(blocks), sys.argv[2]
    else:
        data, path = b"".join(blocks), sys.argv[1]
    open(path, "wb").write(data)
    print(f"{path}: {len(data)} B (the code {len(mc)} B at {ORG})")


if __name__ == "__main__":
    main()
