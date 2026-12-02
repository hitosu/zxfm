#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# tests/emulator/run.sh: the emulator's WebAssembly built (emulator/build.py, needs ZXFM_REFS's ROMs) and run in node
# as the page's worklet runs it (run.js): ZX/FM's own demo on the 48K and the 128K. Pictures in build/tests/emulator/.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/build/tests/emulator"
mkdir -p "$out"
if [ -z "${ZXFM_REFS:-}" ] || [ ! -f "$ZXFM_REFS/fuse/roms/48.rom" ]; then echo "emulator: skipped (no \$ZXFM_REFS/fuse/roms/48.rom)"; exit 0; fi
python3 -I "$root/emulator/build.py" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" "$out/zxfm-demo.tap" > /dev/null
python3 -I "$root/tools/zxfm_trd.py" "$out/zxfm-boot.trd" > /dev/null
node "$here/run.js" "$root/build/emulator/zxfm.wasm" "$out/zxfm-demo.tap" "$out"
# the manual (tools/build_manual.py): its screenshots scripted on the same WebAssembly, its links and figures checked
# (into the work folder: dist/manual/ is written only by a build of its own)
python3 -I "$root/tools/build_manual.py" --work "$out/manual"
# dist/ holds only ZX/FM's own work (tools/check_dist.py): the check finds a ROM where one is (raw in a file, and in
# base64 in a page, as the one-file pages carry their WebAssembly), and none in the emulator's page (no ROM is in
# ZX/FM), the manual or dist/
probe="$out/check_dist_probe"
rm -rf "$probe"; mkdir -p "$probe/raw" "$probe/page"
{ printf 'junk before'; cat "$ZXFM_REFS/fuse/roms/48.rom"; printf 'junk after'; } > "$probe/raw/app.bin"
{ printf '<script>window.X = "'; base64 -w0 "$ZXFM_REFS/fuse/roms/128-1.rom"; printf '";</script>'; } > "$probe/page/page.html"
for d in raw page; do
    if python3 -I "$root/tools/check_dist.py" "$probe/$d" > "$out/check_dist.txt" 2>&1; then
        echo "check_dist: the ROM in $d NOT FOUND"; exit 1
    fi
    echo "check_dist: a ROM found ($d: $(grep -o 'a piece of .*' "$out/check_dist.txt"))        ok"
done
python3 -I "$root/tools/check_dist.py" "$root/build/emulator"
python3 -I "$root/tools/check_dist.py" "$out/manual"
python3 -I "$root/tools/check_dist.py"
