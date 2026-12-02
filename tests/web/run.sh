#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# tests/web/run.sh: the install page in node (install_test.mjs): the page made from the debug build's package
# (fw/build.sh first), the update protocol against a simulated FM-1, the library against ZX/FM's WebAssembly (the
# emulator's: emulator/build.py, needs ZXFM_REFS's ROMs).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/build/tests/web"
mkdir -p "$out"
pkg="$root/build/debug/zxfm-debug.fwsc"
if [ ! -f "$pkg" ]; then echo "install page: skipped (no build/debug/zxfm-debug.fwsc: fw/build.sh)"; exit 0; fi
if [ -z "${ZXFM_REFS:-}" ] || [ ! -f "$ZXFM_REFS/fuse/roms/48.rom" ]; then echo "install page: skipped (no \$ZXFM_REFS/fuse/roms/48.rom)"; exit 0; fi
python3 -I "$root/programs/build.py" > /dev/null
python3 -I "$root/fw/tools/make_installer.py" "$pkg" "$out/install.html" --programs "$root/build/programs" > /dev/null
python3 -I "$root/emulator/build.py" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" "$out/zxfm-demo.tap" > /dev/null
node "$here/install_test.mjs" "$pkg" "$out/install.html" "$root/build/emulator/zxfm.wasm" "$out/zxfm-demo.tap"
# INTERFACE (interface/build.py): one file, its scripts compile (its SEND's "only added": install_test.mjs's LIBRARY)
python3 -I "$root/interface/build.py" > /dev/null
node -e 'const h=require("fs").readFileSync(process.argv[1],"utf8");const s=[...h.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m=>m[1]);s.forEach(x=>new Function(x));console.log("INTERFACE: one file, "+s.length+" scripts compile")' "$root/build/interface/interface.html"
