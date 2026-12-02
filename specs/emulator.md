<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The emulator page

ZX/FM's firmware in a browser: the same app (`fw/app/zxfm.c`) and core, compiled a second time to WebAssembly with
`emulator/plat_web.c` in place of the device layer; no CPU is emulated. The screen, the LEDs and the sound are the
firmware's, on the virtual FM-1 (`panel/`, PT/FM's).

## The page

- **Opens from the file system** in Chrome or Edge: `dist/emulator/emulator.html` (`python3 -I emulator/build.py
  --release`; plain: `build/emulator/`), one file (its styles, scripts and the firmware written in).
  `emulator/index.html` is the same page from its parts (the firmware from `build/emulator/zxfm.wasm.js`).
- **No ROM of the Spectrum's is in it** ([machines.md](machines.md#the-roms)): the page starts on ZX/FM's own ROM
  ([rom.md](rom.md)) until the owner's `.rom` files are dropped on it (or OPENed), once: its library, kept by the
  browser, keeps them, and a reset starts the machine on them.
- **The first click or key switches it on** (browsers allow sound only after one; the sound runs the device's time).
- **The bar:** OPEN (a `.tap` or `.tzx`: put in and AUTOLOADed; a `.sna` or `.z80`: loaded; a `.dsk`: the +3 started
  with it; a `.trd` or `.scl`: the Pentagon booting it, on the owner's TR-DOS ROM when sent, else ZX/FM's own, [disks.md](disks.md); a `.zxmap`: the key map in use, [maps.md](maps.md); a `.zip`: its first tape or snapshot, `fw/web/zxzip.js`), AUTOLOAD, RESET, 48K, 128K, SAVE (the machine now as a `.z80`, downloaded), and what
  the last of them did. A file dropped on the page opens too.
  307 KB at most. It goes into the page's library by its name, as on the FM-1 ([library.md](library.md)): the user area
  in the page's memory (GLO's FILES work on it), **kept by the browser** (IndexedDB, `zxfm-emulator`): the worklet
  sends the image a second after its last change, and the next switch-on writes it in before the firmware starts, so
  the files are there after a reload or another day (not in a private window). **FILES** lists them (name, kind, size,
  the room) with a GET (the file saved to the computer, SysEx 26; a printout as a PNG) and a DELETE each, in a side
  panel on the right of the page (over the page when it is narrow; FILES again or CLOSE shuts it).
- **The computer's keyboard is the Spectrum's:** the letters and digits as they are, ENTER, SPACE; SHIFT is CAPS
  SHIFT, CTRL or ALT SYMBOL SHIFT; BACKSPACE DELETE (CAPS SHIFT + 0), ESC BREAK (CAPS SHIFT + SPACE), the arrows CAPS
  SHIFT + 5-8; `, . / ; ' - =` through SYMBOL SHIFT (N M V O P J L). Keys held together are held together.
- **A joystick:** a gamepad (the d-pad or the left stick, buttons 0-3 fire), or the arrows with CTRL or TAB its fire when
  the bar's ARROWS says JOYSTICK (else they are CAPS SHIFT + 5-8, CTRL SYMBOL SHIFT): the joystick chosen in GLO's menu (Kempston at first),
  SysEx 19.
- **The panel** works as the FM-1's controls ([input.md](input.md)): the note keys, the buttons, the knobs.
- The page's footer shows the firmware's state line once a second ([debug.md](debug.md), 01).

The page talks to the firmware as a computer does over USB ([debug.md](debug.md)): uploads (20-22), keys (11),
AUTOLOAD (13), RESET (12), the machine (14).

## The real FM-1

A real FM-1 is worked from the INTERFACE page ([interface.md](interface.md)); the emulator page keeps to its own machine.

## The platform (`emulator/plat_web.c`)

The firmware runs in an AudioWorklet (`emulator/worklet.js`); making the audio runs the device's time: `app_audio`
every 256 frames, `app_poll` every millisecond, the SysEx that came first. One core: the AY's halves are rendered in
place. The sound is asked of the browser at 44.1 kHz (resampled when the card runs at another rate). Up to 60 times a
second the changed rows of the screen and the LEDs go to the page.

## Tests

`tests/emulator/run.sh` builds the WebAssembly and runs it in node as the worklet does (`run.js`): switched on, ZX/FM's
own demo uploaded and AUTOLOADed on the 48K and the 128K; its title, the border's stripes, the AY's sound and the state
line checked, PNGs of the screen.

## Later (the design)

The page's frame (PT/FM's: the sidebar, ZOOM, MIDI, the real FM-1 as the controller),
an on-screen Spectrum keyboard, paste-to-type.
