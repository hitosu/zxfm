#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# tests/z80/run.sh: the Z80 core's host tests. The smoke test (gcc with the sanitizers, then clang), then ZEXDOC and
# ZEXALL when ZXFM_REFS names the folder of reference material and they are in its zexall/, and the per-instruction
# test data in its fuse/z80/tests/ (each skipped when missing).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/build/tests/z80"
mkdir -p "$out"
cf="-std=c99 -O2 -Wall -Wextra -Werror -I$root/fw/core"
gcc $cf -fsanitize=undefined,address -fno-sanitize-recover=all "$here/smoke.c" -o "$out/smoke-gcc"
"$out/smoke-gcc"
clang $cf "$here/smoke.c" -o "$out/smoke-clang"
"$out/smoke-clang"
gcc $cf "$here/cpm.c" -o "$out/cpm"
gcc $cf "$here/fusetests.c" -o "$out/fusetests"
fd="${ZXFM_REFS:-}/fuse/z80/tests"
if [ -n "${ZXFM_REFS:-}" ] && [ -f "$fd/tests.in" ]; then
    "$out/fusetests" "$fd/tests.in" "$fd/tests.expected" "$out/fuse.diff" || { echo "differences: $out/fuse.diff"; exit 1; }
else
    echo "fuse tests: skipped (no \$ZXFM_REFS/fuse/z80/tests/tests.in)"
fi
for t in zexdoc zexall; do
    com="${ZXFM_REFS:-}/zexall/$t.com"
    if [ -n "${ZXFM_REFS:-}" ] && [ -f "$com" ]; then
        echo "== $t"
        "$out/cpm" "$com"
    else
        echo "$t: skipped (no \$ZXFM_REFS/zexall/$t.com)"
    fi
done
