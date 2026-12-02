# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""PT/FM/ZX's songs (specs/ptfmzx.md): the text form compiled to the binary one (.pfz), and the reference
player: each frame's AY registers, as programs/ptfmzx/player.asm writes them.
  ptfmzx.py SONG.txt OUT.pfz                 compile
  ptfmzx.py SONG.txt OUT.tap                 compile onto a tape: a CODE block named after the song (10 characters),
                                             at 6000 (where the editor loads it)
  ptfmzx.py SONG.txt --regs OUT.txt [N]      compile, then N frames (default: the song twice round) of registers, a
                                             line a frame: R0-R12 in hex, then R13 or -- (not written); with six
                                             tracks the second chip's 14 after the first's
The text form, a line each (';' starts a comment):
  name TEXT                    the song's name (16 characters at most)
  tracks N                     3 (the default) or 6 (TurboSound: D-F on the second AY)
  speed N                      frames a row (1-31)
  order P P P ... [loop N]     the order list (patterns' numbers) and the position it loops to (0)
  instrument N [NAME]          an instrument (1-31); its steps on the lines after, one a frame:
    V T N NP S F [B]           volume (hex 0-F), tone (T or -), noise (N or -), noise period (0-31), semitones,
                               fine offset, B: the buzz (the channel on the envelope, its period the note's / 16, a
                               saw restarted at the note's first step); 'loop' on its own line before a step marks the
                               loop step
  pattern N rows R             a pattern (0-63) of R rows (1-64); then its rows:
    RR  C-4 01 F 3 10 | ... | ...     the row (hex), then each track: note (C-4, C#4, ---, OFF), instrument (01-1F or
                                      ..), volume (0-F or .), command and its byte ('3 10' or '. ..'); rows not given
                                      are empty"""
import sys

AY_CLOCK = 1773400
NOTES = {"C-": 0, "C#": 1, "D-": 2, "D#": 3, "E-": 4, "F-": 5, "F#": 6, "G-": 7, "G#": 8, "A-": 9, "A#": 10, "B-": 11}
NAMES = [k for k, _ in sorted(NOTES.items(), key=lambda x: x[1])]


def periods():
    """The 96 notes' tone periods, C-1 to B-8 (A-4 440 Hz, equal temperament, the 128K's AY clock)."""
    out = []
    for n in range(96):
        f = 440.0 * 2.0 ** ((n + 12 - 57) / 12.0)
        out.append(min(4095, int(round(AY_CLOCK / (16.0 * f)))))
    return out


PERIODS = periods()
VOLTAB = [[(a * b) // 15 for b in range(16)] for a in range(16)]   # [step's volume][row's volume]


class SongError(Exception):
    pass


def note_of(s):
    if s == "---":
        return None
    if s == "OFF":
        return "off"
    if len(s) != 3 or s[:2] not in NOTES or not s[2].isdigit():
        raise SongError(f"not a note: {s}")
    n = NOTES[s[:2]] + (int(s[2]) - 1) * 12
    if not 0 <= n < 96:
        raise SongError(f"note out of range: {s}")
    return n


def parse(text):
    song = {"name": "", "tracks": 3, "speed": 6, "order": [], "loop": 0, "instruments": {}, "patterns": {}}
    cur = None
    for ln, raw in enumerate(text.splitlines(), 1):
        line = raw.split(";", 1)[0].rstrip()
        if not line.strip():
            continue
        w = line.split()
        try:
            if not raw[0].isspace():
                cur = None
                if w[0] == "name":
                    song["name"] = line.split(None, 1)[1][:16] if len(w) > 1 else ""
                elif w[0] == "tracks":
                    song["tracks"] = int(w[1])
                    if song["tracks"] not in (3, 6):
                        raise SongError("tracks 3 or 6")
                elif w[0] == "speed":
                    song["speed"] = int(w[1])
                    if not 1 <= song["speed"] <= 31:
                        raise SongError("speed 1-31")
                elif w[0] == "order":
                    o = w[1:]
                    if "loop" in o:
                        k = o.index("loop")
                        song["loop"] = int(o[k + 1])
                        o = o[:k]
                    song["order"] = [int(x) for x in o]
                elif w[0] == "instrument":
                    n = int(w[1])
                    if not 1 <= n <= 31:
                        raise SongError("instrument 1-31")
                    cur = ("i", n)
                    song["instruments"][n] = {"name": " ".join(w[2:]), "steps": [], "loop": None}
                elif w[0] == "pattern":
                    n = int(w[1])
                    rows = int(w[3]) if len(w) > 3 and w[2] == "rows" else 64
                    if not 0 <= n < 64 or not 1 <= rows <= 64:
                        raise SongError("pattern 0-63, rows 1-64")
                    cur = ("p", n)
                    song["patterns"][n] = {"rows": rows, "cells": {}}
                else:
                    raise SongError(f"unknown: {w[0]}")
            elif cur and cur[0] == "i":
                ins = song["instruments"][cur[1]]
                if w == ["loop"]:
                    ins["loop"] = len(ins["steps"])
                    continue
                v, t, nz, npd, semi, fine = w[:6]
                step = {"vol": int(v, 16), "tone": t == "T", "noise": nz == "N", "np": int(npd), "semi": int(semi),
                        "fine": int(fine), "buzz": len(w) > 6 and w[6] == "B"}
                if not (0 <= step["vol"] <= 15 and 0 <= step["np"] <= 31 and -48 <= step["semi"] <= 47 and
                        -128 <= step["fine"] <= 127):
                    raise SongError("a step's value out of range")
                ins["steps"].append(step)
            elif cur and cur[0] == "p":
                pat = song["patterns"][cur[1]]
                row = int(w[0].rstrip(":"), 16)
                if not 0 <= row < pat["rows"]:
                    raise SongError("row out of the pattern")
                parts = line.split(None, 1)[1].split("|")
                cells = []
                for p in parts:
                    f = p.split()
                    if len(f) != 5:
                        raise SongError(f"a track's cell needs 5 fields: {p.strip()}")
                    note = note_of(f[0])
                    ins = None if f[1] == ".." else int(f[1], 16)
                    vol = None if f[2] == "." else int(f[2], 16)
                    cmd = None if f[3] == "." else (int(f[3], 16), int(f[4], 16))
                    if ins is not None and not 1 <= ins <= 31:
                        raise SongError("instrument 01-1F")
                    cells.append((note, ins, vol, cmd))
                if len(cells) > song["tracks"]:
                    raise SongError(f"more cells than the song's {song['tracks']} tracks")
                pat["cells"][row] = cells
            else:
                raise SongError("a step or row outside an instrument or pattern")
        except (SongError, ValueError, IndexError) as e:
            raise SongError(f"line {ln}: {e}: {raw.strip()}")
    if not song["order"]:
        raise SongError("no order list")
    for p in song["order"]:
        if p not in song["patterns"]:
            raise SongError(f"order names pattern {p}, not given")
    if not 0 <= song["loop"] < len(song["order"]):
        raise SongError("loop position out of the order list")
    for n, ins in song["instruments"].items():
        if not 1 <= len(ins["steps"]) <= 64:
            raise SongError(f"instrument {n}: 1-64 steps")
    return song


def stream(pat, track):
    """A track's bytes in a pattern."""
    out = []
    rows = pat["rows"]
    r = 0
    while r < rows:
        c = pat["cells"].get(r)
        cell = c[track] if c and track < len(c) else (None, None, None, None)
        note, ins, vol, cmd = cell
        if ins is not None:
            out.append(0x60 + ins)
        if vol is not None:
            out.append(0x80 + vol)
        if cmd is not None:
            out += [0x90 + cmd[0], cmd[1]]
        if note is not None:
            out.append(0x60 if note == "off" else note)
            r += 1
            continue
        k = 0                            # this row and the empty ones after it
        while r + 1 + k < rows and k < 63:
            c2 = pat["cells"].get(r + 1 + k)
            if c2 and track < len(c2) and c2[track] != (None, None, None, None):
                break
            k += 1
        out.append(0xA0 + k)
        r += 1 + k
    return out


def compile_song(song):
    tracks = song["tracks"]
    pats = sorted(song["patterns"])
    npat = max(pats) + 1
    head = bytearray(b"PFZ\x01")
    head += bytes([tracks, song["speed"], len(song["order"]), song["loop"]])
    body = bytearray()
    base = 30
    order_off = base
    body += bytes(song["order"])
    ptab_off = base + len(body)
    body += bytes(2 * npat)
    itab_off = base + len(body)
    body += bytes(2 * 32)
    for p in pats:
        pat = song["patterns"][p]
        at = base + len(body)
        body[ptab_off - base + 2 * p:ptab_off - base + 2 * p + 2] = at.to_bytes(2, "little")
        streams = [stream(pat, t) for t in range(tracks)]
        hdr = 1 + 2 * tracks
        body.append(pat["rows"])
        offs = []
        o = at + hdr
        for s in streams:
            offs.append(o)
            o += len(s)
        for x in offs:
            body += x.to_bytes(2, "little")
        for s in streams:
            body += bytes(s)
    for n in sorted(song["instruments"]):
        ins = song["instruments"][n]
        at = base + len(body)
        body[itab_off - base + 2 * n:itab_off - base + 2 * n + 2] = at.to_bytes(2, "little")
        body += bytes([len(ins["steps"]), 0xFF if ins["loop"] is None else ins["loop"]])
        for s in ins["steps"]:
            body += bytes([s["vol"] | (0 if s["tone"] else 0x10) | (0x20 if s["noise"] else 0) | (0x40 if s.get("buzz") else 0),
                           s["np"], s["semi"] & 0xFF,
                           s["fine"] & 0xFF])
    head += order_off.to_bytes(2, "little") + ptab_off.to_bytes(2, "little") + itab_off.to_bytes(2, "little")
    head += song["name"].upper().ljust(16)[:16].encode("ascii")
    assert len(head) == base
    out = bytes(head + body)
    if len(out) > 32768:
        raise SongError("song over 32 KB")
    return out


def s8(b):
    return b - 256 if b > 127 else b


def s16(w):
    return w - 65536 if w > 32767 else w


class Player:
    """The reference player: what player.asm does, frame by frame (specs/ptfmzx.md)."""

    def __init__(self, data):
        self.d = data
        self.w = lambda o: data[o] | data[o + 1] << 8
        self.tracks = data[4]
        self.speed = data[5]
        self.olen, self.loop = data[6], data[7]
        self.order, self.ptab, self.itab = self.w(8), self.w(10), self.w(12)
        self.ch = [dict(ptr=0, skip=0, note=0, ins=0, step=0, on=False, vol=15, cmd=None, par=0, fresh=False,
                        arp=0, slide=0, vib=0, env=False) for _ in range(self.tracks)]
        self.chips = [dict(noise=0, r11=0, r12=0, r13=None) for _ in range(self.tracks // 3)]
        self.pos = 0
        self.load(0)
        self.delay = 1

    def load(self, pos):
        self.pos = pos
        p = self.w(self.ptab + 2 * self.d[self.order + pos])
        self.rows = self.d[p]
        self.row = 0
        for t in range(self.tracks):
            self.ch[t]["ptr"] = self.w(p + 1 + 2 * t)
            self.ch[t]["skip"] = 0

    def read(self, t):
        c = self.ch[t]
        chip = self.chips[t // 3]
        c["cmd"] = None
        c["fresh"] = True
        c["arp"] = 0
        if c["skip"]:
            c["skip"] -= 1
            return
        d = self.d
        while True:
            b = d[c["ptr"]]
            c["ptr"] += 1
            if b < 0x60:
                if c["cmd"] is not None and c["cmd"][0] == 3 and c["on"]:
                    c["slide"] = s16((c["slide"] + PERIODS[c["note"]] - PERIODS[b]) & 0xFFFF)
                    c["note"] = b
                else:
                    c["note"] = b
                    c["step"] = 0
                    c["on"] = True
                    c["slide"] = 0
                    c["vib"] = 0
                    c["env"] = c["cmd"] is not None and c["cmd"][0] == 8
                return
            if b == 0x60:
                c["on"] = False
                return
            if b < 0x80:
                c["ins"] = b - 0x60
            elif b < 0x90:
                c["vol"] = b - 0x80
            elif b < 0xA0:
                k, p = b - 0x90, d[c["ptr"]]
                c["ptr"] += 1
                c["cmd"] = (k, p)
                if k == 8:
                    c["env"] = True
                    chip["r13"] = p & 15
                elif k == 9:
                    chip["r11"], chip["r12"] = 0, p
                elif k == 15 and p:
                    self.speed = self.delay = p & 31 or 1
            else:
                c["skip"] = b - 0xA0
                return

    def frame(self):
        """One PLAY: each chip's 14 registers as written (R13 None when not written this frame): [(regs, r13), ...]."""
        for chip in self.chips:
            chip["r13"] = None
        self.delay -= 1
        if self.delay == 0:
            self.delay = self.speed
            if self.row == self.rows:
                p = self.pos + 1
                self.load(self.loop if p >= self.olen else p)
            for t in range(self.tracks):
                self.read(t)
            self.row += 1
        return [self.chip_frame(k) for k in range(len(self.chips))]

    def chip_frame(self, ci):
        chip = self.chips[ci]
        regs = [0] * 13
        mix = 0
        for t in range(3):
            c = self.ch[3 * ci + t]
            vol = 0
            tone = noise = False
            per = 0
            if c["on"] and c["ins"] and self.w(self.itab + 2 * c["ins"]):
                ia = self.w(self.itab + 2 * c["ins"])
                n, lp = self.d[ia], self.d[ia + 1]
                if c["step"] >= n:               # (an instrument shorter than the step reached: its loop, else its last)
                    c["step"] = lp if lp != 0xFF else n - 1
                s = ia + 2 + 4 * c["step"]
                sv, snp, ssemi, sfine = self.d[s], self.d[s + 1], s8(self.d[s + 2]), s8(self.d[s + 3])
                cmd = c["cmd"]
                if cmd and not c["fresh"]:
                    k, p = cmd
                    if k == 1:
                        c["slide"] -= p
                    elif k == 2:
                        c["slide"] += p
                    elif k == 3:
                        if c["slide"] > 0:
                            c["slide"] = max(0, c["slide"] - p)
                        elif c["slide"] < 0:
                            c["slide"] = min(0, c["slide"] + p)
                    elif k == 4:
                        c["vib"] = (c["vib"] + (p >> 4)) & 63
                c["slide"] = s16(c["slide"] & 0xFFFF)
                semi = c["note"] + ssemi
                if cmd and cmd[0] == 0:
                    semi += (0, cmd[1] >> 4, cmd[1] & 15)[c["arp"]]
                    c["arp"] = (c["arp"] + 1) % 3
                semi = max(0, min(95, semi))
                per = PERIODS[semi] + sfine + c["slide"]
                if cmd and cmd[0] == 4:
                    v = c["vib"]
                    tri = v - 16 if v < 32 else 47 - v
                    per += (tri * (cmd[1] & 15)) >> 3
                per = s16(per & 0xFFFF)          # (16-bit sums, as the Z80's)
                per = 0 if per < 0 else min(per, 4095)
                vol = VOLTAB[sv & 15][c["vol"]]
                if sv & 0x40:                    # the buzz: the envelope, its period the note's / 16, a saw from its start
                    vol = 16
                    e = (per + 8) >> 4
                    chip["r11"], chip["r12"] = e & 0xFF, e >> 8
                    if c["step"] == 0 and chip["r13"] is None:
                        chip["r13"] = 8
                tone = not sv & 0x10
                noise = bool(sv & 0x20)
                if noise:
                    chip["noise"] = snp
                c["step"] = c["step"] + 1 if c["step"] + 1 < n else (lp if lp != 0xFF else c["step"])
            c["fresh"] = False
            regs[2 * t] = per & 0xFF
            regs[2 * t + 1] = per >> 8
            regs[8 + t] = 16 if (c["env"] and c["on"]) else vol
            mix |= (0 if tone else 1) << t
            mix |= (0 if noise else 1) << (t + 3)
        regs[6] = chip["noise"]
        regs[7] = mix
        regs[11], regs[12] = chip["r11"], chip["r12"]
        return regs, chip["r13"]

    def length(self):
        """Frames to the song's end (its last position's last row played out)."""
        n = 0
        while True:
            last = self.pos == self.olen - 1 and self.row == self.rows and self.delay == 1
            self.frame()
            n += 1
            if last or n > 500000:
                return n


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    try:
        song = parse(open(argv[1], encoding="utf-8").read())
        data = compile_song(song)
    except SongError as e:
        print(f"ptfmzx: {argv[1]}: {e}", file=sys.stderr)
        return 1
    if argv[2] == "--regs":
        n = int(argv[4]) if len(argv) > 4 else 2 * Player(data).length() + 50
        pl = Player(data)
        with open(argv[3], "w") as f:
            for _ in range(n):
                f.write(" ".join(" ".join("%02X" % x for x in r) + " " + ("--" if r13 is None else "%02X" % r13)
                                 for r, r13 in pl.frame()) + "\n")
        return 0
    if argv[2].lower().endswith(".tap"):
        def blk(flag, b):
            x = flag
            for v in b:
                x ^= v
            b = bytes([flag]) + b + bytes([x])
            return len(b).to_bytes(2, "little") + b
        hdr = bytes([3]) + (song["name"].upper() or "SONG").ljust(10)[:10].encode("ascii") + len(data).to_bytes(2, "little") + \
            (0x6000).to_bytes(2, "little") + (32768).to_bytes(2, "little")
        open(argv[2], "wb").write(blk(0, hdr) + blk(0xFF, data))
    else:
        open(argv[2], "wb").write(data)
    print(f"ptfmzx: {argv[2]}: {len(data)} bytes, {len(song['order'])} positions, {len(song['patterns'])} patterns, "
          f"{len(song['instruments'])} instruments")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
