#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# ZX/FM's site as GitHub publishes it (specs/site.md): the landing (site/) and the pages it links, out of what the
# repository holds (dist/); nothing is built. The workflow (.github/workflows/pages.yml) runs it; so does a preview:
#   sh site/assemble.sh OUT
set -eu
[ $# -eq 1 ] || { echo "usage: sh site/assemble.sh OUT"; exit 2; }
R=$(cd "$(dirname "$0")/.." && pwd)
OUT=$1
rm -rf "$OUT"
mkdir -p "$OUT/img" "$OUT/fonts" "$OUT/screens" "$OUT/install" "$OUT/emulator" "$OUT/manual" "$OUT/interface"
V=$(cat "$R/fw/VERSION")
sed "s/@VERSION@/$V/g" "$R/site/index.html" > "$OUT/index.html"
cp "$R/img/card.png" "$R/site/img/"* "$OUT/img/"
cp "$R/site/fonts/"* "$OUT/fonts/"
cp "$R/site/screens/"*.png "$OUT/screens/"
cp "$R/dist/firmware/install.html" "$OUT/install/index.html"
cp "$R/dist/emulator/emulator.html" "$OUT/emulator/index.html"
cp "$R/dist/interface/interface.html" "$OUT/interface/index.html"
cp "$R/dist/manual/manual.html" "$OUT/manual/index.html"
cp "$R/dist/manual/zxfm-manual.pdf" "$OUT/manual/"
touch "$OUT/.nojekyll"
echo "site: $OUT (ZX/FM $V)"
