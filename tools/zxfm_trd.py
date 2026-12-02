#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""tools/zxfm_trd.py: ZX/FM's own TR-DOS test disks, .trd images of 80 tracks of two sides cut after their last
used track: "boot", a BASIC program that starts at line 10 (10 BORDER 2: the border red when TR-DOS has booted it),
then any CODE files asked for, their bytes a pattern ((i * 7 + k) & 255, k the file's place) to check loads by.

  python3 -I tools/zxfm_trd.py OUT.trd [--no-boot] [--code NAME:ADDR:LEN ...] [--label LABEL]

The layout (TR-DOS's): 256-byte sectors, 16 a track, logical tracks in order (cylinder x 2 + side); track 0's
sectors 1-8 the catalogue (16 bytes a file: its name, 8; its kind, B or C; for BASIC its length with its variables
and its program's length, for CODE its address and length; its sectors; its first sector; its first track), sector 9
the disk's (its first free sector and track, the disk's kind 0x16: 80 tracks, two sides; the files; the free sectors;
TR-DOS's mark 0x10 at 0xE7; its label at 0xF5); a BASIC file's bytes followed by 0x80 0xAA and its start line."""
import sys

SEC = 256


def basic_line(n, body):
    return bytes([n >> 8, n & 0xFF, len(body) & 0xFF, len(body) >> 8]) + body


def pattern(k, n):
    return bytes((i * 7 + k) & 0xFF for i in range(n))


def main():
    args = sys.argv[1:]
    out, files, boot, label = None, [], True, b"ZXFMBOOT"
    while args:
        a = args.pop(0)
        if a == "--no-boot":
            boot = False
        elif a == "--code" and args:
            name, addr, ln = args.pop(0).split(":")
            files.append((name.encode()[:8].ljust(8), b"C", int(addr, 0), int(ln, 0), pattern(len(files) + 1, int(ln, 0))))
        elif a == "--label" and args:
            label = args.pop(0).encode()[:8].ljust(8)
        elif out is None and not a.startswith("--"):
            out = a
        else:
            sys.exit(__doc__)
    if out is None:
        sys.exit(__doc__)
    if boot:
        prog = basic_line(10, bytes([0xE7, ord("2"), 0x0E, 0, 0, 2, 0, 0, 0x0D]))   # 10 BORDER 2
        files.insert(0, (b"boot    ", b"B", len(prog), len(prog), prog + bytes([0x80, 0xAA, 10, 0])))
    at, body, cat = 16, bytearray(), bytearray()
    for name, kind, p1, p2, data in files:
        nsec = (len(data) + SEC - 1) // SEC
        cat += name + kind + p1.to_bytes(2, "little") + p2.to_bytes(2, "little") + bytes([nsec, at % 16, at // 16])
        body += data + bytes(nsec * SEC - len(data))
        at += nsec
    tracks = (at + 15) // 16
    img = bytearray(tracks * 16 * SEC)
    img[0:len(cat)] = cat
    s9 = 8 * SEC
    img[s9 + 0xE1] = at % 16                    # (the first free sector, track)
    img[s9 + 0xE2] = at // 16
    img[s9 + 0xE3] = 0x16                       # (80 tracks, two sides)
    img[s9 + 0xE4] = len(files)
    img[s9 + 0xE5:s9 + 0xE7] = (160 * 16 - at).to_bytes(2, "little")
    img[s9 + 0xE7] = 0x10                       # (TR-DOS's mark)
    img[s9 + 0xEA:s9 + 0xF4] = b" " * 10
    img[s9 + 0xF5:s9 + 0xFD] = label
    img[16 * SEC:16 * SEC + len(body)] = body
    with open(out, "wb") as f:
        f.write(img)
    print("%s  %d B: %s" % (out, len(img), ", ".join("%s %s" % (n.decode().strip(), k.decode()) for n, k, _, _, _ in files)))


if __name__ == "__main__":
    main()
