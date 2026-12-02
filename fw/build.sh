#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# fw/build.sh [--debug | --release]: ZX/FM's debug build, build/debug/zxfm-debug.fwsc (FM-1_9089), on PT/FM's device layer;
#   --release: the same firmware as the release, build/release/zxfm.fwsc (FM-1_9088, its version fw/VERSION's alone),
#   and into dist/firmware/ (the package and its install page) after the same checks;
#   --debug also into dist/debug/ (the package and its install page, committed): tools/check_dist.py first looks at the
#   plain app image (the package is encrypted) and dist/ for any piece of a ROM. No ROM is in ZX/FM: the machines take
#   theirs from the library (fw/core/zx/zxrom.h); only the first benchmark's app (ZXFM_APP=zxdebug) carries the 48K's.
#   It puts a tree together in build/tree: fw/ptfm/ (PT/FM's firmware layer, as it stands) with fw/ptfm.patch on top,
#   ZX/FM's app (fw/app/) and core (fw/core/z80, fw/core/zx) beside it, and the 48K ROM's header made from
#   ZXFM_REFS; then PT/FM's own build runs there (its fw/build.sh --bringup: the device layer with one app in place
#   of its own), with every check it makes (the start check and the update loader by their pins, RAM, stacks, ...).
#   JIELI_TOOLCHAIN  JieLi's Linux toolchain for the pi32v2 (default ~/.jieli/toolchain)
#   AC79_SDK         JieLi's AC79 SDK, AC79NN_SDK_V1.2.1_2023-12-13 (default ~/fw-AC79_AIoT_SDK)
#   JIELI_DOCKER     1 (the default): the compiler in an offline debian:bookworm-slim container; 0: natively
#   ZXFM_REFS        the reference material: fuse/roms/48.rom for zxdebug's build, the ROMs check_dist looks for
#   SOURCE_DATE_EPOCH (optional) the build's time: the same sources then give the same package
#   ZXFM_APP         the app: zxfm (the default: the 48K, fw/app/zxfm.c) or zxdebug (TEST, the benchmark)
# The version: fw/VERSION (the firmware's own, and the install page's).
set -e
cd "$(dirname "$0")/.."
DIST=0
REL=0
[ "${1:-}" = "--debug" ] && DIST=1
[ "${1:-}" = "--release" ] && DIST=1 && REL=1
if [ $REL = 1 ]; then                       # (the device layer's build reads these: fw/ptfm.patch)
    export ZXFM_PRODUCT=FM-1_9088 ZXFM_RELEASE=1
else
    unset ZXFM_PRODUCT ZXFM_RELEASE
fi
T=build/tree
rm -rf "$T"
mkdir -p "$T"
cp -a fw/ptfm/. "$T"/
patch -s -p1 --no-backup-if-mismatch -d "$T" < fw/ptfm.patch
cp fw/VERSION "$T/fw/VERSION"              # (ZX/FM's version, fw/VERSION: the firmware's PTFM_VERSION, "1.0 DEV" here)
mkdir -p "$T/fw/app" "$T/fw/zx/gen"
APP=${ZXFM_APP:-zxfm}
[ -f "fw/app/$APP.c" ] || { echo "build.sh: no fw/app/$APP.c"; exit 1; }
cp "fw/app/$APP.c" "$T/fw/app/"
cp -a fw/core/z80 fw/core/zx "$T/fw/zx/"
cp fw/tools/gen_font.py fw/core/ui/zxfont.txt "$T/fw/zx/"     # (the device's and the loader's fonts: ZX/FM's)
if [ "$APP" = zxdebug ]; then              # (the first benchmark's app: the 48K's ROM built in, for build/ only)
    [ -n "${ZXFM_REFS:-}" ] && [ -f "$ZXFM_REFS/fuse/roms/48.rom" ] || { echo "build.sh: zxdebug needs ZXFM_REFS/fuse/roms/48.rom"; exit 1; }
    [ $DIST = 1 ] && { echo "build.sh: zxdebug carries a ROM: never into dist/"; exit 1; }
    python3 -I fw/tools/gen_rom.py "$ZXFM_REFS/fuse/roms/48.rom" "$T/fw/zx/gen/zx_rom48.h"
fi
python3 -I fw/tools/gen_font.py "$T/fw/zx/gen/zxfm_font.h" > /dev/null
sh "$T/fw/build.sh" --bringup
if [ $REL = 1 ]; then B=build/release; P=zxfm.fwsc; D=dist/firmware; else B=build/debug; P=zxfm-debug.fwsc; D=dist/debug; fi
mkdir -p $B
cp "$T/build/fw/zxfm-debug.fwsc" $B/$P
echo "build.sh: $B/$P"
python3 -I programs/build.py > /dev/null      # (ZX/FM's own programs: inside the page for ADD THE DEMO TAPES)
python3 -I fw/tools/make_installer.py $B/$P $B/install.html --version "$(cat fw/VERSION)" --programs build/programs > /dev/null
echo "build.sh: $B/install.html (the install page, the package inside)"
if [ $DIST = 1 ]; then
    mkdir -p $B/plain
    cp "$T/build/fw/ptfm.bin" $B/plain/app.bin   # (the app's plain image: check_dist reads it, the package's is encrypted)
    python3 -I tools/check_dist.py $B/plain
    mkdir -p $D
    cp $B/$P $B/install.html $D/
    python3 -I tools/check_dist.py
    echo "build.sh: $D/$P, $D/install.html"
fi
