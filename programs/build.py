# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's own programs, built: the demo (programs/demo) and PT/FM/ZX (programs/ptfmzx) on tapes, PT/FM/ZX's key map
for the FM-1 and its demo song on a tape of its own. Into build/programs; with --dist into dist/programs too (then
tools/check_dist.py: no piece of a ROM).
  python3 -I programs/build.py [--dist]"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def run(*a):
    r = subprocess.run([sys.executable, "-I"] + list(a))
    if r.returncode:
        raise SystemExit(r.returncode)


def main(argv):
    out = os.path.join(ROOT, "build", "programs")
    os.makedirs(out, exist_ok=True)
    run(os.path.join(HERE, "demo", "build.py"), os.path.join(out, "ZXFM-DEMO128.TAP"), "--work", os.path.join(out, "demo"))
    run(os.path.join(HERE, "ptfmzx", "build.py"), os.path.join(out, "PTFMZX.TAP"), "--work", os.path.join(out, "ptfmzx"))
    run(os.path.join(ROOT, "tools", "ptfmzx.py"), os.path.join(HERE, "ptfmzx", "songs", "demo.txt"),
        os.path.join(out, "PTFMZX-DEMO-SONG.TAP"))
    shutil.copyfile(os.path.join(HERE, "ptfmzx", "PTFMZX.zxmap"), os.path.join(out, "PTFMZX.ZXMAP"))
    if "--dist" in argv:
        d = os.path.join(ROOT, "dist", "programs")
        os.makedirs(d, exist_ok=True)
        for f in ("ZXFM-DEMO128.TAP", "PTFMZX.TAP", "PTFMZX-DEMO-SONG.TAP", "PTFMZX.ZXMAP"):
            shutil.copyfile(os.path.join(out, f), os.path.join(d, f))
        run(os.path.join(ROOT, "tools", "check_dist.py"))
        print("programs/build.py: dist/programs: ZXFM-DEMO128.TAP, PTFMZX.TAP, PTFMZX-DEMO-SONG.TAP, PTFMZX.ZXMAP")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
