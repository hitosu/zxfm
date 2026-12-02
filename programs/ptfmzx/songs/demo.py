# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""PT/FM/ZX's demo song (the one ZX/FM's demo plays), written out in the song's text form on stdout.
  python3 -I demo.py > demo.txt
Techno with an IDM edge, in the manner of the small demos of the scene: C minor, 150 BPM (speed 5, 4 rows a beat,
64-row patterns of 4 bars). Track A the arpeggios (one frame a note) and the lead, B a buzz bass (the AY's envelope
at the note's pitch), C broken beats with stutters and rolls."""
import random

ROWS = 64
NOTE = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}
NAMES = ["C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"]
CH = {"Cm": ("C", "m"), "G#": ("G#", "M"), "D#": ("D#", "M"), "A#": ("A#", "M"), "Fm": ("F", "m"), "C#": ("C#", "M"),
      "G": ("G", "M"), "Gm": ("G", "m")}


def inst(n, name, steps, loop=None):
    out = [f"instrument {n} {name}"]
    for i, s in enumerate(steps):
        if loop is not None and i == loop:
            out.append("  loop")
        out.append("  " + s)
    return "\n".join(out)


def arp_inst(n, name, shape, top=0xD, low=0x7, decay=20):
    """a chord one frame a note (shape: semitones), its volume falling over decay frames, then held"""
    steps = []
    for i in range(decay):
        v = max(low, top - (top - low) * i // decay)
        steps.append(f"{v:X} T - 0 {shape[i % len(shape)]} 0")
    for k in range(len(shape)):
        steps.append(f"{low:X} T - 0 {shape[k]} 0")
    return inst(n, name, steps, loop=decay)


INSTRUMENTS = "\n".join([
    arp_inst(1, "ARP MINOR", [0, 3, 7, 12]),
    arp_inst(2, "ARP MAJOR", [0, 4, 7, 12]),
    inst(3, "BUZZ BASS", ["F T - 0 0 0 B", "F T - 0 0 0 B", "F T - 0 0 0 B"], loop=2),
    inst(4, "KICK", ["F T N 3 24 0", "F T - 0 14 0", "E T - 0 7 0", "D T - 0 3 0", "B T - 0 0 0", "8 T - 0 -2 0",
                     "5 T - 0 -4 0", "0 - - 0 0 0"]),
    inst(5, "SNARE", ["F T N 7 12 0", "E - N 7 0 0", "C - N 8 0 0", "A - N 9 0 0", "7 - N 10 0 0", "4 - N 11 0 0",
                      "2 - N 12 0 0", "0 - - 0 0 0"]),
    inst(6, "HAT", ["B - N 1 0 0", "6 - N 1 0 0", "2 - N 1 0 0", "0 - - 0 0 0"]),
    inst(7, "OPEN HAT", ["B - N 1 0 0", "A - N 1 0 0", "9 - N 1 0 0", "8 - N 1 0 0", "6 - N 1 0 0", "5 - N 1 0 0",
                         "3 - N 1 0 0", "2 - N 1 0 0", "1 - N 1 0 0", "0 - - 0 0 0"]),
    inst(8, "LEAD", ["F T - 0 0 0", "E T - 0 0 0", "D T - 0 0 0", "D T - 0 0 0", "C T - 0 0 2", "C T - 0 0 0",
                     "C T - 0 0 -2", "C T - 0 0 0"], loop=4),
    inst(9, "GLITCH", ["F T N 2 24 0", "D T - 0 -12 0", "F T - 0 19 0", "B T N 5 7 0", "9 T - 0 31 0", "6 T - 0 0 0",
                       "0 - - 0 0 0"]),
    arp_inst(10, "ARP PAD", [0, 7, 12, 15], top=0x9, low=0x5, decay=28),
    arp_inst(12, "ARP BASS", [0, 12, 7], top=0xC, low=0x9, decay=12),
    inst(11, "STAB", ["F T - 0 12 0", "D T - 0 7 0", "B T - 0 0 0", "8 T - 0 12 0", "5 T - 0 7 0", "2 T - 0 0 0",
                      "0 - - 0 0 0"]),
])


def n(name, octave):
    return NOTE[name] + 12 * (octave - 1)


def cell(note=None, ins=None, vol=None, cmd=None):
    return {"note": note, "ins": ins, "vol": vol, "cmd": cmd}


def empty():
    return [[cell() for _ in range(3)] for _ in range(ROWS)]


def fmt_note(v):
    return "---" if v is None else "OFF" if v == "off" else NAMES[v % 12] + str(v // 12 + 1)


def fmt(c):
    return "%s %s %s %s" % (fmt_note(c["note"]), ".." if c["ins"] is None else "%02X" % c["ins"],
                            "." if c["vol"] is None else "%X" % c["vol"],
                            ". .." if c["cmd"] is None else "%X %02X" % c["cmd"])


def put(p, r, t, **k):
    c = p[r][t]
    for key, v in k.items():
        c[key] = v


# ---- the parts ----

ARP_RHYTHMS = ["x..x..x.x..x..x.", "x.x..x.xx..x.x..", "x..x.x..x..x.xx.", "xx.x..x..x.x..x."]


def arps(p, chords, octave=4, rhythm=0, vol=None, cmd=None):
    """the chords' arpeggios on A, retriggered in a 3-3-2 manner (a polyrhythm against the beat)"""
    for b, ch in enumerate(chords):
        root, q = CH[ch]
        r_ = ARP_RHYTHMS[(rhythm + b) % len(ARP_RHYTHMS)] if isinstance(rhythm, int) else rhythm
        for i, x in enumerate(r_):
            if x == "x":
                put(p, 16 * b + i, 0, note=n(root, octave), ins=1 if q == "m" else 2, vol=vol)


def pad(p, chords, octave=4):
    for b, ch in enumerate(chords):
        root, q = CH[ch]
        put(p, 16 * b, 0, note=n(root, octave), ins=10, vol=0xF)
        put(p, 16 * b + 8, 0, note=n(root, octave + (1 if b % 2 else 0)), ins=10)


BASS_RHYTHMS = [  # x a note, o the octave up, - OFF, . nothing
    "x.x-.x-ox.x-o.x-", "x..xo-x.x-.xo.x.", "x.x-x.ox-.x.x-o-", "x..x..x.x.ox-x.o"]


def bass(p, chords, start=0, rhythm=None, octave=2, ins=3):
    for b, ch in enumerate(chords):
        root = n(CH[ch][0], octave)
        if root > n("F", octave):
            root -= 12
        pat = rhythm or BASS_RHYTHMS[b % len(BASS_RHYTHMS)]
        for i, x in enumerate(pat):
            r = 16 * b + i
            if r < start:
                continue
            if x == "x":
                put(p, r, 1, note=root, ins=ins)
            elif x == "o":
                put(p, r, 1, note=root + 12, ins=ins)
            elif x == "-":
                put(p, r, 1, note="off")


BEATS = {  # K kick, S snare, h hat, o open hat, g glitch, . nothing
    "four": "K.h.S.hoK.h.S.hh",
    "broken": "K.h.S.hK.Kh.S.hh",
    "broken2": "K.hKS.h..Kh.S.oh",
    "half": "K.h.h.h.S.h.h.hh",
    "glitch": "KhhhS.gK.KhSSgSS",
    "hats": "..h...h...h...ho",
    "kick": "K...K...K...K...",
    "roll": "S.S.S.S.SSSSSSSS",
}
DRUM = {"K": (n("C", 3), 4), "S": (n("D", 4), 5), "h": (n("C", 7), 6), "o": (n("C", 7), 7), "g": (n("C", 5), 9)}


def beat(p, names, start=0):
    for b, name in enumerate(names):
        for i, x in enumerate(BEATS[name]):
            r = 16 * b + i
            if x != "." and r >= start:
                note, ins = DRUM[x]
                put(p, r, 2, note=note, ins=ins)


def lead(p, text, octave=0, vib=True):
    """'G-5:3 G#5:3 R:2 ...': notes and lengths in rows on A; long notes get an octave arpeggio or a vibrato"""
    r = 0
    first = True
    for tok in text.split():
        name, ln = tok.split(":")
        ln = int(ln)
        if name == "R":
            put(p, r, 0, note="off")
        else:
            put(p, r, 0, note=n(name[:-1].rstrip("-"), int(name[-1]) + octave), ins=8 if first else None)
            first = False
            if ln == 4:
                for k in range(1, ln):
                    put(p, r + k, 0, cmd=(0, 0x0C))
            elif ln >= 6 and vib:
                for k in range(2, ln):
                    put(p, r + k, 0, cmd=(4, 0x31))
        r += ln


def stutter(p, rows, note, ins=9):
    for r in rows:
        put(p, r, 0, note=note, ins=ins)


A = ["Cm", "G#", "D#", "A#"]
B = ["Fm", "C#", "G#", "G"]
BRK = ["G#", "D#", "Fm", "G"]
LEAD1 = ("G-5:3 G#5:3 G-5:2 D#5:4 C-5:4 C-6:3 A#5:3 G#5:2 D#5:6 R:2 "
         "G-5:3 G#5:3 A#5:2 G-5:4 D#5:4 F-5:3 G-5:3 F-5:2 D-5:6 R:2")
LEAD2 = ("G-5:3 G#5:3 G-5:2 D#5:4 G-5:4 C-6:3 D-6:3 D#6:2 C-6:6 R:2 "
         "A#5:3 G-5:3 D#5:2 G-5:4 A#5:4 C-6:6 A#5:2 G-5:8")


def patterns():
    rnd = random.Random(150)
    P = {}
    p = empty(); arps(p, A, rhythm=0, vol=0xA); beat(p, ["hats"] * 4); P[0] = p                     # intro
    p = empty(); arps(p, A, rhythm=1, vol=0xC); beat(p, ["kick", "kick", "kick", "half"]); bass(p, A, start=16); P[1] = p
    p = empty(); arps(p, A, rhythm=0); beat(p, ["four", "broken", "four", "broken2"]); bass(p, A); P[2] = p
    p = empty(); arps(p, A, rhythm=2); beat(p, ["broken", "broken2", "broken", "glitch"]); bass(p, A); P[3] = p
    p = empty(); lead(p, LEAD1); beat(p, ["four", "broken", "four", "broken2"]); bass(p, A); P[4] = p     # the lead
    p = empty(); lead(p, LEAD2); beat(p, ["broken", "broken2", "four", "glitch"]); bass(p, A); P[5] = p
    p = empty(); arps(p, B, rhythm="x.x.xxx.x..x.xx."); beat(p, ["broken2", "glitch", "broken2", "glitch"]); bass(p, B)
    for b in range(4):                                                                                  # glitches
        stutter(p, [16 * b + 13, 16 * b + 14, 16 * b + 15], n(CH[B[b]][0], 5 + rnd.randrange(2)))
    P[6] = p
    p = empty(); arps(p, B, octave=5, rhythm=3); beat(p, ["glitch", "broken", "glitch", "roll"]); bass(p, B, octave=3, ins=12)
    P[7] = p                            # (an arpeggio bass under the cube: the buzz bass there too heavy on the speaker)
    p = empty(); pad(p, BRK); beat(p, ["hats", "hats", "hats", "half"]); P[8] = p                     # the breakdown
    p = empty(); arps(p, BRK, rhythm="x.x.x.x.x.x.x.x.", vol=0xB); beat(p, ["half", "half", "roll", "roll"])
    for r in range(48, 64):                                                                            # (rising)
        put(p, r, 0, cmd=(1, 0x02))
    P[9] = p
    p = empty(); arps(p, A, rhythm=1); beat(p, ["four", "broken", "glitch", "broken2"]); bass(p, A); P[10] = p
    p = empty(); lead(p, LEAD1, octave=1); beat(p, ["broken", "four", "broken2", "glitch"]); bass(p, A); P[11] = p
    p = empty(); arps(p, A, octave=5, rhythm=3); beat(p, ["broken2", "glitch", "broken", "glitch"]); bass(p, A, octave=3, ins=12)
    for b in range(4):
        stutter(p, [16 * b + 6, 16 * b + 7, 16 * b + 14, 16 * b + 15], n(CH[A[b]][0], 6))
    P[12] = p
    p = empty(); lead(p, LEAD2); beat(p, ["four", "broken", "four", "broken2"]); bass(p, A); P[13] = p
    p = empty(); arps(p, A, rhythm=0, vol=0xA); beat(p, ["four", "four", "half", "hats"]); bass(p, A); P[14] = p   # outro
    p = empty()                                                                                        # the end
    put(p, 0, 0, note=n("C", 4), ins=1, vol=0xF); put(p, 0, 1, note=n("C", 2), ins=3); put(p, 0, 2, note=n("C", 3), ins=4)
    put(p, 4, 2, note=n("C", 7), ins=7)
    put(p, 24, 1, note="off")
    for r in range(16, 48):
        put(p, r, 0, vol=max(0, 15 - (r - 16) // 2))
    put(p, 48, 0, note="off"); put(p, 48, 2, note="off")
    P[15] = p
    return P


ORDER = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 7, 13, 5, 3, 14, 15]


def main():
    out = ["; PT/FM/ZX's demo song: made by demo.py (python3 -I demo.py > demo.txt)", "name ZX/FM DEMO", "speed 5",
           "order " + " ".join(map(str, ORDER)) + " loop 2", INSTRUMENTS]
    for k, p in sorted(patterns().items()):
        out.append("pattern %d rows %d" % (k, ROWS))
        for r, row in enumerate(p):
            if any(c != cell() for c in row):
                out.append("  %02X  %s" % (r, " | ".join(fmt(c) for c in row)))
    print("\n".join(out))


if __name__ == "__main__":
    main()
