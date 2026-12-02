<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The install page

One HTML file, nothing fetched (it opens from the disk): Chrome or Edge on a computer, Web MIDI with SysEx, the FM-1
on USB. `fw/build.sh` makes it beside the package: `build/debug/install.html` with the debug build inside
(`fw/tools/make_installer.py PACKAGE OUT [--version TEXT]`: the template `fw/web/install.html`, the
update scripts `fw/web/fm1pkg.js` and `fw/web/fm1ota.js` and ZX/FM's `fw/web/zxlink.js` inlined as classic scripts,
the package in base64 with its identity, size and SHA-256). The page checks its package before it offers it. No ROM
is in it: `fw/build.sh --debug` puts it into `dist/debug/`; LIBRARY takes the owner's `.rom` files
([machines.md](machines.md#the-roms)).

## INSTALL

INSTALL ZX/FM: an FM-1 left in the update mode (an install cut short, OCT- held at power-on) is written at once and
waited for; else the running firmware (ZX/FM, PT/FM, another) hands over to the update loader, which writes the
package (only the 4 KB blocks that differ), and the FM-1 comes back as ZX/FM. Its steps and a bar show where it is;
each failure says what to do (the cable, another page holding the MIDI port, the update mode of another firmware:
refused, nothing written). ZX/FM's library stays through an install.

**CLEAN INSTALL** (a switch under INSTALL, red when on; the button then says CLEAN INSTALL ZX/FM): the install also
empties the library, every file in it (tapes, snapshots, disks and their changes, key maps, ROMs, printouts) and
ZX/FM's settings: `zxlink.js`'s `clear()`, the newest file deleted (SysEx 24, index 0) till none is left. Before
the install when the FM-1 runs ZX/FM (then the new firmware starts on default settings; the library not emptied:
nothing installed), and again when ZX/FM is back (an FM-1 that was in its update mode or on another firmware: an
older library ZX/FM finds; its settings then in use till the FM-1 is switched off and on, the page says so).

## LIBRARY

CONNECT finds an FM-1 running ZX/FM by its port's name ("FM-1 ZX/FM"), and after an install the page connects by
itself. Then: the files (the newest first: name, kind, size) with GET (the file's bytes back, saved here: SysEx 26) and
DELETE (a second press within 3 s; by its name, SysEx 24), the room, and a strip of the library's 103 blocks, each
file in its colour, the settings grey ([library.md](library.md)). ADD FILES, or files dropped on the card: `.tap`,
`.tzx` (tapes), `.sna`, `.z80` (snapshots), `.dsk` (+3 disks), `.trd`, `.scl` (TR-DOS disks), `.zxmap` (key maps, [maps.md](maps.md)), or a `.zip` holding them (`fw/web/zxzip.js`: its tapes and snapshots
taken out, stored or deflated, through the browser's own decompression; the eight World of Spectrum downloads tried
all came apart, a two-sided one into its two tapes), one after another (SysEx 20-22; the last one sent is put in or
loaded, as an upload does). **ADD THE DEMO TAPES** (shown when the page carries them: `make_installer.py --programs
build/programs`, as `fw/build.sh` makes it): ZX/FM's own ZXFM-DEMO128.TAP, PTFMZX.TAP and PTFMZX.ZXMAP into the
library, older files of the same names deleted first, added only (nothing put in: AUTOLOAD starts the demo). `fw/web/zxlink.js` is the library's client (the state, upload, files, delete, get, layout), the
same for any page that talks to ZX/FM.

## Tests

`tests/web/run.sh` (after `fw/build.sh`; `ZXFM_REFS`): the page made from the package, its meta and scripts
checked; INSTALL against a simulated FM-1 (another firmware running, the loader, ZX/FM back, every byte served the
package's; an install going on from the update mode; another firmware's update mode refused); LIBRARY against ZX/FM
itself, the emulator's WebAssembly behind simulated MIDI ports (found, an upload, the list, GET the same bytes, the
layout, a file that is no tape refused, DELETE, CLEAN INSTALL's emptying).

## Later (the design)

The sets (machine files, palettes, key presets) chosen on the page and the owner's ROMs kept in the browser, sent
with an install; the machine builder; rename, BACK UP / RESTORE,
the disk images in LIBRARY; SETTINGS (the global settings, each program's, the key-map and macro editors);
KEYBOARD (the PC's keyboard, gamepads, paste-to-type).
