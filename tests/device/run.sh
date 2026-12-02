#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# tests/device/run.sh: the device layer's own screens drawn on the PC in ZX/FM's fonts, as the panel shows them: the
#   update loader's (fw/ptfm's ldr_screen_test.c: each screen, its bar against the share it says) and the red ones
#   (crash_screen_test.c: every line in its box, clear of the others), built from the tree fw/build.sh leaves in
#   build/tree (run that first). PNGs and a sheet of them in build/tests/device/.
set -e
cd "$(dirname "$0")/../.."
T=build/tree
[ -f "$T/build/fw/gen_dev/fonts.h" ] && [ -f "$T/build/fw/loader/ldr_font.h" ] || { echo "run.sh: build first (fw/build.sh)"; exit 1; }
OUT=$PWD/build/tests/device
rm -rf "$OUT"
mkdir -p "$OUT/loader" "$OUT/crash" "$OUT/crash_debug"
CC=${CC:-gcc}
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
(cd "$T" && $CC $SAN -Wno-unused-function -Ibuild/fw/loader -o "$OUT/ldr_screen_test" fw/tests/ldr_screen_test.c)
"$OUT/ldr_screen_test" "$OUT/loader"
(cd "$T" && $CC -std=c11 $SAN -Wno-unused-function -DPTFM_BRINGUP -Ibuild/fw/gen_dev '-DPTFM_VERSION="ZXFM"' \
    '-DPTFM_BUILD="1AE36E8F"' -o "$OUT/crash_screen_test" fw/tests/crash_screen_test.c)
"$OUT/crash_screen_test" "$OUT/crash"
(cd "$T" && $CC -std=c11 $SAN -Wno-unused-function -DPTFM_BRINGUP -Ibuild/fw/gen_dev '-DPTFM_VERSION="ZXFM 11-25 00:20 DEBUG"' \
    '-DPTFM_BUILD="1AE36E8F"' -o "$OUT/crash_screen_test_d" fw/tests/crash_screen_test.c)
"$OUT/crash_screen_test_d" "$OUT/crash_debug"
python3 -I tests/device/sheet.py "$OUT"
