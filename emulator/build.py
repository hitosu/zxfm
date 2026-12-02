# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's emulator: the app (fw/app/zxfm.c) on emulator/plat_web.c, compiled to WebAssembly, and its page.

    python3 -I emulator/build.py [--release]   (from zxfm/) build/emulator/zxfm.wasm.js and build/emulator/emulator.html

zxfm.wasm.js is the firmware as a classic script (window.ZXFM_WASM); emulator.html is emulator/index.html with every
stylesheet and script it loads written in, the firmware before main.js: one file to open from the file system. No ROM
is in it: the machines take theirs from the page's library (the owner's .rom files, dropped on the page once, kept by
the browser). --release also copies both into dist/emulator/, after tools/check_dist.py found no piece of a ROM in
them. Needs clang and lld with the wasm32 target."""
import base64
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EMU = ROOT / "emulator"
OUT = ROOT / "build" / "emulator"
CFLAGS = ["--target=wasm32", "-O2", "-std=gnu11", "-ffreestanding", "-fno-builtin", "-nostdlib", "-Wall",
          "-Wno-unused-function", "-Werror"]
LDFLAGS = ["-Wl,--no-entry", "-Wl,--initial-memory=8388608", "-Wl,-z,stack-size=1048576"]
HEADER = "/* SPDX-License-Identifier: GPL-3.0-only\n * Copyright (C) 2026 Vasily Kazantsev */\n"


def generate(gen):
    gen.mkdir(parents=True, exist_ok=True)
    stale = gen / "zx_rom48.h"                   # (a ROM header an older build made: never compiled in again)
    if stale.exists():
        stale.unlink()
    subprocess.run([sys.executable, "-I", str(ROOT / "fw" / "tools" / "gen_font.py"), str(gen / "zxfm_font.h")],
                   check=True, stdout=subprocess.DEVNULL)


def page():
    """build/emulator/emulator.html: index.html with its stylesheets and scripts written in, the firmware before
    main.js"""
    def read(href):
        path = (EMU / href).resolve()
        if ROOT not in path.parents:
            sys.exit(f"emulator/build.py: {href} is outside the repository")
        return path.read_text(encoding="utf-8")

    def inline(js):
        return "<script>\n" + re.sub(r"</(script)", r"<\\/\1", js, flags=re.I).replace("<!--", "<\\!--") + "\n</script>"

    def scripts(m):
        own = inline(read(m.group(1)))
        if m.group(1) != "main.js":
            return own
        return inline((OUT / "zxfm.wasm.js").read_text(encoding="utf-8")) + "\n" + own

    html = (EMU / "index.html").read_text(encoding="utf-8")
    html = re.sub(r'<link rel="stylesheet" href="([^"]+)">', lambda m: "<style>\n" + read(m.group(1)) + "\n</style>", html)
    html = re.sub(r'<script src="([^"]+)"></script>', scripts, html)
    left = re.findall(r'<(?:script|link)\b[^>]*\b(?:src|href)="[^"]*"', html)
    if left or "window.ZXFM_WASM = " not in html:
        sys.exit(f"emulator/build.py: the page is not whole: {left or 'no firmware'}")
    (OUT / "emulator.html").write_text(html, encoding="utf-8")
    print(f"emulator.html  {OUT / 'emulator.html'}  ({len(html.encode('utf-8')) // 1024} KB, one file)")


def main():
    gen = OUT / "gen"
    generate(gen)
    core = ROOT / "fw" / "core"
    plat = ROOT / "fw" / "ptfm" / "fw" / "core"
    inc = ["-I" + str(EMU / "include"), "-I" + str(plat), "-I" + str(core), "-I" + str(gen)]
    files = [ROOT / "fw" / "app" / "zxfm.c", EMU / "plat_web.c", EMU / "libc.c"]
    wasm = OUT / "zxfm.wasm"
    r = subprocess.run(["clang", *CFLAGS, *inc, *map(str, files), *LDFLAGS, "-o", str(wasm)], cwd=ROOT)
    if r.returncode:
        sys.exit("emulator/build.py: the WebAssembly did not build")
    data = wasm.read_bytes()
    body = json.dumps({"wasm": base64.b64encode(data).decode()}, separators=(",", ":"))
    (OUT / "zxfm.wasm.js").write_text(f"{HEADER}/* ZX/FM's firmware built for the emulator (emulator/build.py) */\n"
                                      f"window.ZXFM_WASM = {body};\n", encoding="utf-8")
    print(f"zxfm.wasm.js   {OUT / 'zxfm.wasm.js'}  ({len(data)} B of WebAssembly)")
    page()
    if "--release" in sys.argv[1:]:
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "check_dist.py"), str(OUT)], check=True)
        dist = ROOT / "dist" / "emulator"
        dist.mkdir(parents=True, exist_ok=True)
        for f in ("emulator.html", "zxfm.wasm.js"):
            (dist / f).write_bytes((OUT / f).read_bytes())
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "check_dist.py")], check=True)
        print(f"dist           {dist}  (emulator.html, zxfm.wasm.js)")


if __name__ == "__main__":
    main()
