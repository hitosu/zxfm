# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""tools/check_dist.py: dist/ holds only ZX/FM's own work. Every file there, and every long base64 run inside one (the
one-file pages carry their WebAssembly so), is searched for pieces of the ROMs in ZXFM_REFS (fuse/roms/*.rom): none
may be there. Exits 1 naming the file and the ROM.

    python3 -I tools/check_dist.py [DIR]        (DIR: dist/ by default)

Without ZXFM_REFS's ROMs: skipped."""
import base64
import binascii
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PIECE = 64                                              # bytes a piece
STEP = 1024                                             # a piece every STEP bytes of each ROM


def pieces(rom):
    """the ROM's pieces worth looking for: not fills (a run of one value or a few could be anything)"""
    return [rom[at:at + PIECE] for at in range(0, len(rom) - PIECE, STEP) if len(set(rom[at:at + PIECE])) >= 24]


def blobs(data):
    yield data
    for m in re.finditer(rb"[A-Za-z0-9+/]{4096,}={0,2}", data):
        s = m.group(0)
        s = s[:len(s) - len(s) % 4]
        try:
            yield base64.b64decode(s)
        except (ValueError, binascii.Error):
            pass


def shown(p):
    p = p.resolve()
    return str(p.relative_to(ROOT)) if p.is_relative_to(ROOT) else str(p)


def main():
    d = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist"
    refs = os.environ.get("ZXFM_REFS", "")
    roms = sorted((Path(refs) / "fuse" / "roms").glob("*.rom")) if refs else []
    if not roms:
        print("check_dist: skipped (no $ZXFM_REFS/fuse/roms/*.rom)")
        return
    ps = [(r.name, p) for r in roms for p in pieces(r.read_bytes())]
    files = sorted(f for f in d.rglob("*") if f.is_file()) if d.exists() else []
    bad = []
    for f in files:
        for b in blobs(f.read_bytes()):
            hit = next((n for n, p in ps if p in b), None)
            if hit:
                bad.append("%s: a piece of %s" % (shown(f), hit))
                break
    if bad:
        sys.exit("check_dist: not ZX/FM's own:\n  " + "\n  ".join(bad))
    print("check_dist: %d files in %s, no piece of the %d ROMs" % (len(files), shown(d), len(roms)))


if __name__ == "__main__":
    main()
