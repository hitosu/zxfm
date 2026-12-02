#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's install page: fw/web/install.html with the update scripts (fm1pkg.js, fm1ota.js) and zxlink.js inlined as
classic scripts (a page opened from the disk: Chrome refuses modules there) and the package (base64), its identity,
size and SHA-256 beside it for the page's own check. The same inputs give the same page, byte for byte.

  fw/tools/make_installer.py PACKAGE.fwsc OUT.html [--version TEXT] [--roms TEXT] [--programs DIR]

--programs DIR: ZX/FM's own programs from DIR (programs/build.py's build/programs) inside the page, for its ADD THE DEMO
TAPES: the demo, PT/FM/ZX and its key map (PROGRAMS); without it the button is not shown.
"""
import base64
import hashlib
import json
import re
import sys
from pathlib import Path

WEB = Path(__file__).resolve().parents[1] / "web"
BLOCKS, BLK, KEEP = 20, 0x30, 0x2F
IDENTITIES = {"FM-1_9088": False, "FM-1_9089": True}   # the release, the debug build ("ZX": 90, 88)
PROGRAMS = ("ZXFM-DEMO128.TAP", "PTFMZX.TAP", "PTFMZX.ZXMAP")   # (the order sent: the map after its tape)


def product_of(raw):
    """the package identity: one marker byte after each of the first 20 blocks (fm1pkg.js productOf)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


def strip_module(src):
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def make(pkg, out, version="", roms="", programs=""):
    product = product_of(pkg)
    if product not in IDENTITIES:
        raise SystemExit(f"make_installer: package identity {product!r}, not ZX/FM's")
    if b"FELUCCA-LOADER-1" not in pkg:              # the update loader's marker
        raise SystemExit("make_installer: no update loader in the package")
    html = (WEB / "install.html").read_text(encoding="utf-8")
    lib = "\n".join(strip_module((WEB / n).read_text(encoding="utf-8")) for n in ("fm1pkg.js", "fm1ota.js", "zxlink.js", "zxzip.js", "zxprn.js"))
    meta = json.dumps({"product": product, "debug": IDENTITIES[product], "version": version, "roms": roms,
                       "size": len(pkg), "sha256": hashlib.sha256(pkg).hexdigest()})
    progs = [{"name": n, "data": base64.b64encode((Path(programs) / n).read_bytes()).decode()} for n in PROGRAMS] \
        if programs else []
    for mark in ("/*LIB*/", "/*META*/", "/*PKG*/", "/*PROGS*/"):
        if html.count(mark) != 1:
            raise SystemExit(f"make_installer: the template needs {mark} once")
    for mark, text in (("/*LIB*/", lib.replace("</script", "<\\/script")), ("/*META*/", meta),
                       ("/*PKG*/", base64.b64encode(pkg).decode()), ("/*PROGS*/", json.dumps(progs))):
        html = html.replace(mark, text)
    Path(out).write_text(html, encoding="utf-8")
    return out


if __name__ == "__main__":
    args, opts = [], {"--version": "", "--roms": "", "--programs": ""}
    it = iter(sys.argv[1:])
    for a in it:
        if a in opts:
            opts[a] = next(it, "")
        else:
            args.append(a)
    if len(args) != 2:
        raise SystemExit(__doc__)
    print(make(Path(args[0]).read_bytes(), args[1], opts["--version"], opts["--roms"], opts["--programs"]))
