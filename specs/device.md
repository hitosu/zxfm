<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The device

## The device layer

ZX/FM runs on PT/FM's device layer (`fw/ptfm/`, its README): the start check, the update loader, USB, the update
path, the drivers and the build, as PT/FM has them; ZX/FM's changes to them are `fw/ptfm.patch` alone. ZX/FM is the
app on that layer (`fw/app/zxfm.c`, on `plat.h` and `app.h`): `app_audio` makes each half of sound (the machine
runs there), `app_poll` is the main loop's pass (the controls, the screen), `app_sysex` takes the computer's SysEx in
the main loop's context.

- **OCT- held at power-on** starts the update loader's update mode before ZX/FM runs, whatever ZX/FM does: an install
  always has a way in. A firmware that is not whole (its mark or its CRC-32 wrong) does the same; a second time
  without the firmware starting between, or with no loader kept, the chip's own USB mode.
- **The update loader** is PT/FM's, its code and protocol byte for byte, its glyphs ZX/FM's font (its USB identity
  stays `ota-FM-1_901`; the build pins its SHA-256). A firmware keeps the loader it finds staged when it is one of the
  two (their marks), so installs between ZX/FM and PT/FM work both ways.
- **USB:** the product "FM-1 ZX/FM", serial "ZXFM"; USB-MIDI, SysEx both ways.
- **The device layer's screens** say ZX/FM (ZX/FM CRASH, ZX/FM FROZE, ZX/FM STOPPED), in ZX/FM's font
  (`fw/tools/gen_font.py --device`, `--loader`). The update loader's failure lines say FIRMWARE (FIRMWARE DID NOT
  START, FIRMWARE IS NOT WHOLE): the loader stays staged under PT/FM too when PT/FM is installed through its update
  mode.
- **Two cores:** core 1 runs the machine (in the audio context) and the main loop; core 2 the AY's halves
  ([sound.md](sound.md)), started by the device a moment after power-on.

## The build

`fw/build.sh` (needs `JIELI_TOOLCHAIN`, `AC79_SDK` and `ZXFM_REFS`) puts the tree together in `build/tree`: the
device layer copied, the patch applied, the app (`ZXFM_APP`: `zxfm` the default; `zxdebug` the first benchmark's TEST)
and `fw/core/z80`, `fw/core/zx` beside it, the font's header generated (`gen_font.py`; `gen_blep.py`'s table is
kept in the tree; `fw/tools/gen_rom.py` only for `zxdebug`, which carries the 48K's ROM: `build/` only), then the device
layer's build. The result: `build/debug/zxfm-debug.fwsc`, identity **FM-1_9089** (the debug build; 90 and 88, "ZX" in
ASCII, the release's), with its install page beside it, `build/debug/install.html` ([install.md](install.md));
`tools/fm1midi` installs it too ([debug.md](debug.md)). No ROM is in it ([machines.md](machines.md#the-roms)):
`fw/build.sh --debug` also puts both into `dist/debug/`, after `tools/check_dist.py` found no piece of a ROM in the
app's plain image (the package's is encrypted) or `dist/`. `fw/build.sh --release` builds the same firmware as the
release: `build/release/zxfm.fwsc`, identity **FM-1_9088**, its version `fw/VERSION`'s alone (1.0; the debug
build's "1.0 DEV"), and puts it with its install page into `dist/firmware/` after the same checks. The two differ
only in the identity and the version (`fw/ptfm.patch`: the device layer's build reads `ZXFM_PRODUCT` and
`ZXFM_RELEASE`).

The build's checks (the device layer's): the image fits the slot (about 163 KB now, 414 KB left), the RAM's spare
zone, the stack's depth per context with ZX/FM's hooks, the start check and the loader as pinned.

The user area (the flash outside the slot, 412 KB) is ZX/FM's library ([library.md](library.md)), through the device
layer's `plat_flash_*` (an erase or a program silences the sound around it).

## RAM

| | |
|---|---|
| the machine's pages | 160 KB: ROM 0, the eight RAM pages, ROM 1 (the 48K uses four) |
| the tape / upload buffer | 128 KB |
| the ROM's write sink | 16 KB (writes to the ROM land there) |
| the LCD's band | 11.5 KB (24 rows of 240) |
| the two frames, the frame shown, the frame read back | 7 KB each |
| the AY's writes and samples | 2 halves of 1,024 writes and 256 samples |

The Z80's code stays in the flash: measured on the FM-1 as fast there as from RAM. About 12 KB of RAM is free beyond
the spare the build keeps.

## Measured on the FM-1

The machine at its own speed, core 1: a half (5.8 ms) takes 1.1-2.4 ms (the 48K and the 128K, games and demos), at
most 4.6 ms while a 29 KB block loads INSTANT in one half; no half late. Core 2: 0.3-0.6 ms a half for the AY. The LCD:
25 frames a second.
