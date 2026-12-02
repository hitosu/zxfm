# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""A .tzx's standard-speed blocks (ID 10) as a .tap, for INSTANT loading through the ROM's loader. Any other block that
carries data (turbo, pure data, direct recordings: a custom loader's) is named and left out; the result says whether
the tape came whole.
  tzx2tap.py IN.tzx OUT.tap"""
import struct
import sys

# the length of each block's body after its ID: a fixed count, or (fixed head, size of its length field, its offset)
FIXED = {0x12: 4, 0x20: 2, 0x22: 0, 0x23: 2, 0x24: 2, 0x25: 0, 0x27: 0, 0x2A: 4, 0x2B: 5, 0x5A: 9}
DATA = {0x11: "turbo-speed data", 0x14: "pure data", 0x15: "direct recording", 0x18: "CSW recording",
        0x19: "generalized data"}


def blocks(d):
    if d[:8] != b"ZXTape!\x1a":
        raise SystemExit("tzx2tap: not a .tzx")
    i = 10
    while i < len(d):
        bid = d[i]
        i += 1
        if bid == 0x10:
            n = struct.unpack_from("<H", d, i + 2)[0]
            yield bid, d[i + 4:i + 4 + n]
            i += 4 + n
        elif bid in FIXED:
            yield bid, None
            i += FIXED[bid]
        elif bid == 0x11:
            n = d[i + 15] | d[i + 16] << 8 | d[i + 17] << 16
            yield bid, None
            i += 18 + n
        elif bid == 0x13:
            yield bid, None
            i += 1 + 2 * d[i]
        elif bid == 0x14:
            n = d[i + 7] | d[i + 8] << 8 | d[i + 9] << 16
            yield bid, None
            i += 10 + n
        elif bid == 0x15:
            n = d[i + 5] | d[i + 6] << 8 | d[i + 7] << 16
            yield bid, None
            i += 8 + n
        elif bid in (0x18, 0x19):
            yield bid, None
            i += 4 + struct.unpack_from("<I", d, i)[0]
        elif bid in (0x21, 0x30):
            yield bid, None
            i += 1 + d[i]
        elif bid == 0x26:
            yield bid, None
            i += 2 + 2 * struct.unpack_from("<H", d, i)[0]
        elif bid == 0x28 or bid == 0x32:
            yield bid, None
            i += 2 + struct.unpack_from("<H", d, i)[0]
        elif bid == 0x31:
            yield bid, None
            i += 2 + d[i + 1]
        elif bid == 0x33:
            yield bid, None
            i += 1 + 3 * d[i]
        elif bid == 0x35:
            yield bid, None
            i += 20 + struct.unpack_from("<I", d, i + 16)[0]
        else:
            raise SystemExit(f"tzx2tap: block {bid:#04x} at {i - 1}: not known")


def main():
    d = open(sys.argv[1], "rb").read()
    out, left = bytearray(), []
    for bid, data in blocks(d):
        if data is not None:
            out += struct.pack("<H", len(data)) + data
        elif bid in DATA:
            left.append(DATA[bid])
    open(sys.argv[2], "wb").write(out)
    print(f"{sys.argv[2]}: {len(out)} B" + (f"; left out (a custom loader's): {', '.join(left)}" if left else "; whole"))


if __name__ == "__main__":
    main()
