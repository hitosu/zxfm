<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The interface page

A page to work a real FM-1 running ZX/FM from the computer, over USB MIDI (Web MIDI with SysEx: the browser asks):
`interface/index.html`, made one file by `interface/build.py` (`fm1ota.js`'s pack7 / unpack7, `zxlink.js`, `zxzip.js`,
`zxprn.js` inlined as classic scripts) into `build/interface/interface.html`, with `--release` also
`dist/interface/interface.html`. On the site: `interface/` ([site.md](site.md)). Chrome or Edge.

- **CONNECT** finds the port of an FM-1 running ZX/FM ("FM-1 ZX/FM") and asks its state; the state line then every
  2 s ([debug.md](debug.md), 01).
- **Files:** the library's files (name, kind, size, the room; SysEx 23), each with **GET** (its bytes saved to the
  computer, SysEx 26; a printout as a PNG, `zxprn.js`) and **DELETE** (by its name, SysEx 24); files dropped on the
  page, or **SEND FILES** (several; every tape, snapshot, disk, map and ROM of a `.zip`), go into the library and
  **only there**: a tape is not put in, a snapshot not loaded, a disk not started (the upload's kind with bit 6, SysEx
  20; the FM-1 says `ADDED: NAME`); a map is in use at once and a ROM read, as any upload of theirs. Then the list
  again.
- **AUTOLOAD**, **RESET**, **48K**, **128K** (SysEx 13, 12, 14); **GET A SNAPSHOT**: the FM-1's machine as a `.z80`
  (SysEx 32), downloaded; **CAPTURE SCREEN**: the FM-1's LCD as it is now (SysEx 31, 240 x 240; the FM-1 draws nothing
  till its last piece, so the picture is one moment's, the overlays and the menu with it), shown under the keyboard
  (THE FM-1'S SCREEN) at twice its size, **SAVE PNG** saving it at 240 x 240.
- **KEYBOARD TO IT** (on after CONNECT): the computer's keyboard as the Spectrum's, as on the emulator page
  ([emulator.md](emulator.md)), and a gamepad as the joystick chosen in GLO's menu (SysEx 11, 19).
- **A Spectrum's keyboard** on the page: the 48K's four rows, each key down while held (SysEx 11); CAPS SHIFT and
  SYMBOL SHIFT stay down when clicked, till clicked again.

One request at a time (`zxlink.js`'s queue); keys go without waiting for an answer.

`tests/web`: the page one file, its scripts compile; an upload only added (`zxlink.js` against ZX/FM's WebAssembly):
listed, no tape put in.

## Later

- The FM-1's screen mirrored on the page, live (SysEx 31 is a still: ~260 pieces a picture).
- A disk's files listed, a tape's blocks.
