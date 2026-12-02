#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's INTERFACE page (specs/interface.md): interface/index.html with fm1ota.js (pack7 / unpack7), zxlink.js,
zxzip.js and zxprn.js inlined as classic scripts (a page opened from the disk: Chrome refuses modules there): one file.
  python3 -I interface/build.py [--release]     (from zxfm/) build/interface/interface.html; --release also
                                                dist/interface/interface.html (tools/check_dist.py run on dist/)"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "fw" / "web"


def strip_module(src):
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def main(argv):
    html = (ROOT / "interface" / "index.html").read_text(encoding="utf-8")
    if html.count("/*LIB*/") != 1:
        raise SystemExit("interface/build.py: the page needs /*LIB*/ once")
    lib = "\n".join(strip_module((WEB / n).read_text(encoding="utf-8")) for n in ("fm1ota.js", "zxlink.js", "zxzip.js", "zxprn.js"))
    html = html.replace("/*LIB*/", lib.replace("</script", "<\\/script"))
    out = ROOT / "build" / "interface"
    out.mkdir(parents=True, exist_ok=True)
    (out / "interface.html").write_text(html, encoding="utf-8")
    print(f"interface.html  {out / 'interface.html'}  ({len(html) // 1024} KB, one file)")
    if "--release" in argv:
        dist = ROOT / "dist" / "interface"
        dist.mkdir(parents=True, exist_ok=True)
        (dist / "interface.html").write_text(html, encoding="utf-8")
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "check_dist.py")], check=True)
        print(f"dist            {dist}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
