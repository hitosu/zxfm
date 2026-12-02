# ZX/FM

**ZX/FM**: a ZX Spectrum for the M-VAVE FM-1 synthesizer: the Sinclair and Amstrad models and the Pentagon 128,
their sound (the beeper, the AY and the YM2149, TurboSound), tapes, TR-DOS and +3 disks, snapshots, and every
choice a setting.

**Status:** version 1.0 (`fw/VERSION`). The design is
[specs/proposals/202611242057-zxfm.md](specs/proposals/202611242057-zxfm.md), the specs of what is built
[specs/](specs/README.md). On the FM-1, ZX/FM runs the 16K, the 48K, the 128K, the +2, the +2A / +3 and the Pentagon
128 with the beeper, the AY and TurboSound; tapes (loaded at once or as their signal, recorded), snapshots (8 slots a
program), +3 disks (read and written), key maps and macros, all sent from a computer into the FM-1's library. The same
firmware runs in a browser (the emulator page, `emulator/`); the install pages: `dist/firmware/install.html` (the
release, FM-1_9088: `fw/build.sh --release`) and `dist/debug/install.html` (the debug build, FM-1_9089), each able to add
ZX/FM's own demo and PT/FM/ZX to the library (ADD THE DEMO TAPES). The manual: `dist/manual/manual.html` and `dist/manual/zxfm-manual.pdf` (`python3 -I
tools/build_manual.py --pdf`).

`dist/` holds only ZX/FM's own work, no ROM (`tools/check_dist.py` checks it): `dist/debug/` the debug build and its
install page (`fw/build.sh --debug`), `dist/emulator/emulator.html` (`python3 -I emulator/build.py --release`),
`dist/manual/`. The Spectrum's ROMs (Amstrad's) are not part of ZX/FM: their owner sends them into the FM-1's library
(or drops them on the emulator page), and the machines take theirs from there. Without them, or when chosen, the
machines run ZX/FM's own ROM, written here from scratch with its own BASIC (`fw/rom/`, `fw/core/zx/zxos.h`,
`specs/rom.md`).

Licence: GPL-3.0-only ([LICENSE](LICENSE)). Copyright (C) 2026 Vasily Kazantsev.
