#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# tests/zx/run.sh: the assembler and ZX/FM's own ROM (no other ROM needed), then the 48K machine on the PC
# (bench_host.c, live_host.c, ...) on the reference ROM in ZXFM_REFS (fuse/roms/48.rom), skipped without it; built with
# gcc (the sanitizers) and clang. Pictures in build/tests/zx/.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/build/tests/zx"
mkdir -p "$out"
cf="-std=c99 -O2 -Wall -Wextra -Werror -I$root/fw/core"
# the assembler (tools/zxasm.py): its encodings, errors and command line (asm_test.py), then asm_run.asm assembled and
# run on the Z80 core, its results checked in C (asm_host.c)
python3 -I "$here/asm_test.py"
python3 -I "$root/tools/zxasm.py" "$here/asm_run.asm" "$out/asm_run.h" --name asm_run --prefix AR_ --lst "$out/asm_run.lst"
gcc $cf -I"$out" -fsanitize=undefined,address -fno-sanitize-recover=all "$here/asm_host.c" -o "$out/asm-gcc"
clang $cf -I"$out" "$here/asm_host.c" -o "$out/asm-clang"
"$out/asm-gcc" | tee "$out/asm-gcc.txt"
"$out/asm-clang" > "$out/asm-clang.txt"
cmp "$out/asm-gcc.txt" "$out/asm-clang.txt" && echo "assembler run: gcc and clang the same"
# PT/FM/ZX's player (programs/ptfmzx/player.asm) on the Z80 core against tools/ptfmzx.py's reference player, frame by
# frame: the test songs (three tracks, six on TurboSound's two chips) and every song in programs/ptfmzx/songs
python3 -I "$root/tools/zxasm.py" "$here/ptfmzx_run.asm" "$out/ptfmzx_run.h" --name ptfmzx_run --prefix PR_
python3 -I "$root/tools/zxasm.py" "$here/ptfmzx_pack.asm" "$out/ptfmzx_pack.h" --name ptfmzx_pack --prefix PP_
gcc $cf -Wno-unused-function -I"$out" -fsanitize=undefined,address -fno-sanitize-recover=all "$here/ptfmzx_host.c" -o "$out/ptfmzx-gcc"
for s in "$here/ptfmzx_test.txt" "$here/ptfmzx_test6.txt" "$root"/programs/ptfmzx/songs/*.txt; do
    [ -f "$s" ] || continue
    b=$(basename "$s" .txt)
    python3 -I "$root/tools/ptfmzx.py" "$s" "$out/$b.pfz" > /dev/null
    python3 -I "$root/tools/ptfmzx.py" "$s" --regs "$out/$b.regs"
    "$out/ptfmzx-gcc" "$out/$b.pfz" "$out/$b.regs"
    "$out/ptfmzx-gcc" --pack "$out/$b.pfz"
done
# ZX/FM's own programs on ZX/FM's own 128K (prog_host.c): the demo and PT/FM/ZX, from their tapes
python3 -I "$root/programs/demo/build.py" "$out/zxfm-demo128.tap" --work "$out/demo" > /dev/null
python3 -I "$root/programs/ptfmzx/build.py" "$out/ptfmzx.tap" --work "$out/ptfmzx" > /dev/null
python3 -I "$root/tools/ptfmzx.py" "$here/ptfmzx_test.txt" "$out/ptfmzx-test-song.tap" > /dev/null
python3 -I "$root/tools/ptfmzx.py" "$here/ptfmzx_test6.txt" "$out/ptfmzx-test6-song.tap" > /dev/null
gcc $cf -Wno-unused-function -I"$out/gen" -fsanitize=undefined,address -fno-sanitize-recover=all "$here/prog_host.c" -o "$out/prog-gcc" -lm
"$out/prog-gcc" "$out" "$out/zxfm-demo128.tap" "$out/ptfmzx.tap" "$out/ptfmzx-test-song.tap" "$out/ptfmzx-test6-song.tap"
# ZX/FM's own 48K ROM: fw/core/zx/zxfm48_rom.h as tools/zxasm.py makes it from fw/rom/zxfm48.asm; then rom_host.c: its
# start, BASIC, the reports, ZX/FM's demo tape and the tapes in ZXFM_PROGRAMS loaded through it, the 16K
python3 -I "$root/tools/zxasm.py" "$root/fw/rom/zxfm48.asm" "$out/zxfm48_rom.h" --name zxfm48_rom --prefix ZXA_ --size 16384 \
    --lst "$out/zxfm48.lst"
V=$(cat "$root/fw/VERSION")           # (the start's line names the version: the ROM's copy, the boot's, the message's, TR-DOS's)
for f in fw/rom/zxfm48.asm fw/core/zx/zxos.h fw/core/zx/zxtrd.h; do
    grep -q "ZX/FM v$V" "$root/$f" || { echo "FAILED: $f's start line does not say ZX/FM v$V (fw/VERSION)"; exit 1; }
done
[ "$(grep -c "@ ZX/FM v$V" "$root/fw/core/zx/zxos.h")" = 2 ] || { echo "FAILED: zxos.h's two start lines are not both v$V"; exit 1; }
cmp "$out/zxfm48_rom.h" "$root/fw/core/zx/zxfm48_rom.h" || { echo "FAILED: fw/core/zx/zxfm48_rom.h is not fw/rom/zxfm48.asm's (run: python3 -I tools/zxasm.py fw/rom/zxfm48.asm fw/core/zx/zxfm48_rom.h --name zxfm48_rom --prefix ZXA_ --size 16384)"; exit 1; }
mkdir -p "$out/gen"
python3 -I "$root/fw/tools/gen_font.py" "$out/gen/zxfm_font.h" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" "$out/zxfm-demo.tap" > /dev/null
rtapes="$out/zxfm-demo.tap"
[ -n "${ZXFM_PROGRAMS:-}" ] && rtapes="$rtapes $(ls "$ZXFM_PROGRAMS"/*.tap "$ZXFM_PROGRAMS"/*.TAP 2>/dev/null || true)"
gcc $cf -Wno-unused-function -I"$out/gen" -I"$here" -fsanitize=undefined,address -fno-sanitize-recover=all "$here/rom_host.c" \
    -o "$out/rom-gcc" -lm
clang $cf -Wno-unused-function -I"$out/gen" -I"$here" "$here/rom_host.c" -o "$out/rom-clang" -lm
"$out/rom-gcc" "$out" $rtapes | tee "$out/rom-gcc.txt"
"$out/rom-clang" "$out" $rtapes > "$out/rom-clang.txt"
cmp "$out/rom-gcc.txt" "$out/rom-clang.txt" && echo "ZX/FM ROM: gcc and clang the same"
rom="${ZXFM_REFS:-}/fuse/roms/48.rom"
if [ -z "${ZXFM_REFS:-}" ] || [ ! -f "$rom" ]; then echo "zx bench (host): skipped (no \$ZXFM_REFS/fuse/roms/48.rom)"; exit 0; fi
# the original's entry points programs call, on ZX/FM's ROM against the original 48K ROM (a test reference, run, never
# read): entry_host.c, each entry's registers, memory, T-states and R as required there
gcc $cf -Wno-unused-function -I"$out/gen" -I"$here" "$here/entry_host.c" -o "$out/entry-gcc"
"$out/entry-gcc" "${ZXFM_REFS}/fuse/roms" | grep -v "^    \|^      " | tee "$out/entry-gcc.txt"
grep -q "^FAILED" "$out/entry-gcc.txt" && exit 1
# machine code going on with the program (0x1B76 / 0x1B7D) and the statement counters after reports, against the
# original's: stmt_host.c
gcc $cf -Wno-unused-function -I"$out/gen" -I"$here" "$here/stmt_host.c" -o "$out/stmt-gcc"
"$out/stmt-gcc" "${ZXFM_REFS}/fuse/roms" | tee "$out/stmt-gcc.txt" | tail -1
grep -q "^FAILED" "$out/stmt-gcc.txt" && { cat "$out/stmt-gcc.txt"; exit 1; }
gcc $cf -fsanitize=undefined,address -fno-sanitize-recover=all "$here/bench_host.c" -o "$out/bench-gcc"
"$out/bench-gcc" "$rom" "$out"
clang $cf "$here/bench_host.c" -o "$out/bench-clang"
"$out/bench-clang" "$rom" "$out" > "$out/clang.txt"
"$out/bench-gcc" "$rom" "$out" > "$out/gcc.txt"
cmp "$out/gcc.txt" "$out/clang.txt" && echo "gcc and clang: the same"
# the 48K live (live_host.c): TYPE, the beeper, snapshots, ZX/FM's own demo, and the tapes in ZXFM_PROGRAMS (*.tap);
# with ZXFM_CORPUS, its .tzx tapes loaded with the general loop skipping and without (the same)
python3 -I "$root/tools/zxfm_demo.py" "$out/zxfm-demo.tap" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" --tzx "$out/zxfm-demo.tzx" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" --turbo "$out/zxfm-demo-turbo.tzx" > /dev/null
python3 -I "$root/tools/zxfm_demo.py" --g19 "$out/zxfm-demo-g19.tzx" > /dev/null
tapes="$out/zxfm-demo.tap $out/zxfm-demo.tzx $out/zxfm-demo-turbo.tzx $out/zxfm-demo-g19.tzx"
[ -n "${ZXFM_PROGRAMS:-}" ] && tapes="$tapes $(ls "$ZXFM_PROGRAMS"/*.tap "$ZXFM_PROGRAMS"/*.TAP 2>/dev/null || true)"
gcc $cf -Wno-unused-function -fsanitize=undefined,address -fno-sanitize-recover=all "$here/live_host.c" -o "$out/live-gcc" -lm
clang $cf -Wno-unused-function "$here/live_host.c" -o "$out/live-clang" -lm
"$out/live-gcc" "$rom" "$out" $tapes | tee "$out/live-gcc.txt"
"$out/live-clang" "$rom" "$out" $tapes > "$out/live-clang.txt"
cmp "$out/live-gcc.txt" "$out/live-clang.txt" && echo "live: gcc and clang the same"
# the measure (compat.c): the demo tapes, the tapes and snapshots in ZXFM_PROGRAMS and the files under ZXFM_CORPUS (a
# folder: its .tap, .tzx, .z80, .sna, read as data) on the reference ROMs and on ZX/FM's, side by side: compat.txt
gcc $cf -Wno-unused-function -I"$out/gen" -I"$here" "$here/compat.c" -o "$out/compat" -lm
list="$out/corpus.txt"
printf '%s\n' "$out/zxfm-demo.tap" "$out/zxfm-demo.tzx" "$out/zxfm-demo-turbo.tzx" > "$list"
for d in "${ZXFM_PROGRAMS:-}" "${ZXFM_CORPUS:-}"; do
    [ -n "$d" ] && find "$d" -type f \( -iname '*.tap' -o -iname '*.tzx' -o -iname '*.z80' -o -iname '*.sna' \) | sort >> "$list"
done
"$out/compat" "$(dirname "$rom")" --128 @"$list" > "$out/compat.txt"
cat "$out/compat.txt"
# the library in the user area (lib_host.c: zxlib.h on a flash of the PC's)
gcc $cf -Wno-unused-function -fsanitize=undefined,address -fno-sanitize-recover=all "$here/lib_host.c" -o "$out/lib-gcc"
clang $cf -Wno-unused-function "$here/lib_host.c" -o "$out/lib-clang"
"$out/lib-gcc" | tee "$out/lib-gcc.txt"
"$out/lib-clang" > "$out/lib-clang.txt"
cmp "$out/lib-gcc.txt" "$out/lib-clang.txt" && echo "library: gcc and clang the same"
# the input maps (map_host.c: zxmap.h, BASE against the tables before the maps, each kind of line)
gcc $cf -Wno-unused-function -fsanitize=undefined,address -fno-sanitize-recover=all "$here/map_host.c" -o "$out/map-gcc"
clang $cf -Wno-unused-function "$here/map_host.c" -o "$out/map-clang"
"$out/map-gcc" | tee "$out/map-gcc.txt"
"$out/map-clang" > "$out/map-clang.txt"
cmp "$out/map-gcc.txt" "$out/map-clang.txt" && echo "maps: gcc and clang the same"
# the Pentagon's Beta 128 (beta_host.c: zxbeta.h's WD1793 on ZX/FM's own TR-DOS disk, tools/zxfm_trd.py; ZX/FM's own
# TR-DOS on a disk of files; then, with the owner's TR-DOS ROMs from ZXFM_CORPUS and the 128K's from ZXFM_REFS, the disk
# booted, ZX/FM's TR-DOS measured against 5.04, 5.03's SAVE)
python3 -I "$root/tools/zxfm_trd.py" "$out/zxfm-boot.trd" > /dev/null
python3 -I "$root/tools/zxfm_trd.py" "$out/zxfm-files.trd" --code game:32768:1000 --code data:40000:3000 > /dev/null
trdos=""                                 # (TR-DOS 5.04 and 5.03 by their CRC-32s, anywhere under ZXFM_CORPUS)
trdos3=""
if [ -n "${ZXFM_CORPUS:-}" ] && [ -f "${ZXFM_REFS:-}/fuse/roms/128-0.rom" ]; then
    find_rom() {
        python3 -I -c 'import os, sys, zlib
for d, _, fs in sorted(os.walk(sys.argv[1])):
    for f in sorted(fs):
        p = os.path.join(d, f)
        if f.lower().endswith(".rom") and os.path.getsize(p) == 16384 and zlib.crc32(open(p, "rb").read()) == int(sys.argv[2], 16):
            print(p); sys.exit()' "$ZXFM_CORPUS" "$1"
    }
    trdos=$(find_rom BA310874)
    [ -n "$trdos" ] && trdos3=$(find_rom 10751ABA)
fi
gcc $cf -Wno-unused-function -I"$out/gen" -fsanitize=undefined,address -fno-sanitize-recover=all "$here/beta_host.c" -o "$out/beta-gcc"
clang $cf -Wno-unused-function -I"$out/gen" "$here/beta_host.c" -o "$out/beta-clang"
"$out/beta-gcc" "${ZXFM_REFS:-}/fuse/roms" "$out" "$out/zxfm-boot.trd" "$out/zxfm-files.trd" ${trdos:+"$trdos"} ${trdos3:+"$trdos3"} | tee "$out/beta-gcc.txt"
"$out/beta-clang" "${ZXFM_REFS:-}/fuse/roms" "$out" "$out/zxfm-boot.trd" "$out/zxfm-files.trd" ${trdos:+"$trdos"} ${trdos3:+"$trdos3"} > "$out/beta-clang.txt"
cmp "$out/beta-gcc.txt" "$out/beta-clang.txt" && echo "beta: gcc and clang the same"
