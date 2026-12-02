# ZX/FM: main context

**ZX/FM** is a firmware for the **M-VAVE FM-1** synth that turns it into a ZX Spectrum. The design is
`specs/proposals/202611242057-zxfm.md`. This file is the main context for anyone working here, people and AI agents
alike: the state and how to work, not a history.

**This repository is public.** Nothing in it (specs, proposals, code, comments, this file) refers to work or folders
outside it. What was learned elsewhere is stated as plain fact ("measured on the FM-1").

## State

- **The design is settled** (the proposal). The specs of what is built are `specs/` (its README lists them); they
  lead.
- **Version 1.0** (`fw/VERSION`), ready for its release: the release build (FM-1_9088, `dist/firmware/`) installed and
  started on the FM-1; the manual says VERSION 1.0.
- **Runs on the FM-1** (the release build FM-1_9088 and the debug build FM-1_9089): the 16K (PC-tested), the 48K, the 128K, the +2, the Pentagon 128 and the +2A / +3 (its drive A: Disks below) at their own speed, the floating bus, the beeper, the AY
  on core 2 (or the YM2149; TurboSound's two), tapes (`.tap`, `.tzx`) INSTANT through the ROM's loader and REAL as the
  cassette's signal for custom loaders (AUTO PLAY by a loader's edge loop, FAST while it plays; REAL+SOUND heard; FAST
  FORWARD from the TAPE overlay), REC (the ROM's SAVE into a new tape file), `.sna` / `.z80` snapshots in and a `.z80` out, the
  library in the user area (tapes and snapshots kept by name in the flash, played and loaded from where they lie:
  `fw/core/zx/zxlib.h`, `specs/library.md`), AFTERGLOW (the frame before under each, 50% at first), five
  fits (FIT with the border's strips, STRETCH, CROP, ZOOM, BORDER) and three filters (AVERAGE, NEAREST, SHARP), the note keys' pages (GAME at power-on: QAOP, the cursor keys, SPACE M Z X SS, ENTER; JOYSTICK: the same places as the joystick, its type Kempston, Sinclair 1 /
  2, Cursor, QAOP) with the keys' picture at a page change, GLO's menu (SELECT a row, K1 / ALGORITHM its value, EDIT an action, REC a submenu, GLO back, the controls' hints at
  its foot), the TAPE overlay on PLAY (any tape of the library put in at any block, no reset),
  snapshot slots on SAVE / SEL (Snapshots below), RESET on HOME held 2 s, the machine standing while the
  menu is open, OUTPUT MONO / STEREO ABC / STEREO ACB / MUTED, the sound to the computer as USB audio. The computer drives and reads it over SysEx (`specs/debug.md`, `tools/fm1midi`): typing, keys, buttons, knobs, tape and snapshot uploads, snapshots
  out, the frame and the LCD read back.
  Measured: core 1 1.1-2.4 ms of a 5.8 ms half, core 2 0.3-0.6 ms, no half late; the LCD 40-50 frames a second (only the rows that changed go out).
- **The device layer is PT/FM's** (`fw/ptfm/`, unmodified, and `fw/ptfm.patch`): its start check, its update loader
  (in ZX/FM's font), USB, update path and drivers. OCT- held at power-on always reaches update mode.
- **The Z80 core** (`fw/core/z80/`: `z80.h` the state, `z80_core.h` the instructions, included by the file that runs
  them) passes ZEXDOC, ZEXALL and a reference's 1,356 per-instruction tests (registers, memory, T-states and every bus
  access, event for event: `tests/z80/fusetests.c`).
- **ZX/FM's font** (`fw/core/ui/zxfont.txt`, bold 8 x 8; `fw/tools/gen_font.py`: the app's `zxfm_font`, the device
  layer's screens (`--device`), the update loader's glyphs (`--loader`), and with `--png --rom` a preview beside the
  48K ROM's set and a count of glyphs that came out the same: keep it 0).
- **The emulator page** (`emulator/`, `specs/emulator.md`): the same app compiled to WebAssembly on a web platform of
  its own, on PT/FM's virtual FM-1 (`panel/`): `python3 -I emulator/build.py [--release]` -> `build/emulator/emulator.html`
  (one file; `--release` also `dist/emulator/`). Tried in a headless Chrome and in node, not yet by a person.
- **The install page** (`build/release|debug/install.html`, made by `fw/build.sh`, kept in `dist/firmware/` and
  `dist/debug/`; `specs/install.md`): INSTALL (the package inside, over Web MIDI with the update scripts) and LIBRARY
  (`fw/web/zxlink.js`: list, upload, GET, delete, the blocks' strip; ADD THE DEMO TAPES: the demo and PT/FM/ZX inside
  the page). Tested in node (`tests/web/run.sh`: a simulated FM-1's update side, ZX/FM's WebAssembly for the
  library), not yet from Chrome on an FM-1.
- **Disks:** the +2A / +3's drive A, a uPD765 on 2FFD / 3FFD (`fw/core/zx/zxfdc.h`, `specs/disks.md`), `.dsk`
  images read where they lie, writes kept beside them (RAM, then a changes file "#name" of kind 6 when the motor
  stops), there when a disk was in at the start; a `.dsk` uploaded or LOADed starts
  the +3 with it and its Loader. On the FM-1: a test disk booted. The Pentagon's Beta 128 (`fw/core/zx/zxbeta.h`, a
  WD1793 timed as a turning disk, its tracks as TR-DOS formats them; TR-DOS the owner's ROM, 5.04 / 5.03, else ZX/FM's
  own: `fw/rom/zxfmtrd.asm` + `fw/core/zx/zxtrd.h`, the boot, from 15619 and its prompt CAT, LIST, LOAD, RUN, SAVE,
  ERASE, NEW, MOVE, FORMAT (track 0), RETURN, `*"B:"`, 0x3D13's functions, measured against 5.04 (the writes against
  5.03) by `tests/zx/beta_host.c`; COPY, MERGE and the rest not yet): a `.trd` / `.scl` uploaded or
  EDITed boots on the Pentagon (TR-DOS from its start); on the FM-1: ZX/FM's own test disk (`tools/zxfm_trd.py`) booted
  on 5.04. Open: 5.04's SAVE (disks.md).
- **Snapshots:** 8 slots a program, the SNAPSHOT overlay (SAVE / ARP held; each slot's screen), a snapshot keeping
  its tape (the file header's own bytes, `zxlib_extra`).
- **Key maps** (`fw/core/zx/zxmap.h`, `specs/maps.md`): every input through one engine, maps as text (kinds PRESS,
  TAP / HOLD / LONG / DOUBLE, TOGGLE, REPEAT, KNOB, COMBO, DUAL, ONESHOT; keys, joysticks, functions, pages, layers;
  parents), BASE built in (`zxmap_base.h`: the pages GAME, JOYSTICK, the four rows; the buttons), `.zxmap` files in
  the library (kind 5), KEYS > MAP, a program's own map (named as its tape), macros (TYPE / KEY / WAIT / joystick /
  function steps in the machine's frames), the MAPS screen (GLO held). `tests/zx/map_host.c` holds BASE to the tables
  the firmware had before. On the FM-1: BASE's pages and buttons, a map uploaded and picked, a macro, the MAPS screen.
- **The manual** (`manual/src/`, `specs/manual.md`): `python3 -I tools/build_manual.py [--pdf]` -> `dist/manual/manual.html`
  (and `zxfm-manual.pdf`, printed by a headless Chrome),
  its screenshots by `tools/manual_shots.js` on the emulator's WebAssembly; built by `tests/emulator/run.sh` too (into its
  work folder, `--work`).
  Texts are mine (the user's rule): keep them in step with the specs when a behaviour changes.
- **ZX/FM's own ROM** (`specs/rom.md`, its proposal `specs/proposals/202611252250-zxfm-roms.md`): written here from
  scratch, run by a machine whose owner's ROMs are not in the library or when MACHINE's ZX/FM'S ROM row is picked. Its
  Z80 half `fw/rom/zxfm48.asm` (`tools/zxasm.py` -> `fw/core/zx/zxfm48_rom.h`, kept in the tree, checked by the
  tests), its C half `fw/core/zx/zxos.h` (the system, the editor, the hand-overs ED 0F n), `zxbasic.h` (BASIC),
  `zxnum.h` (the 5-byte numbers): 48 BASIC whole, scroll? and the ZX Printer included, at the original's pace;
  on the 128K-class machines the 128's menu (Tape Loader, 128 BASIC, Calculator, 48 BASIC, Tape Tester; Options with
  Renumber), 128 BASIC's typing, PLAY, the RAM disk, SPECTRUM; on the +2A / +3 its own +3DOS (`fw/core/zx/zxdos.h`:
  drive A's files from +3 BASIC and from machine code through ROM 2's jump table, a bootable disk, the DISK program). On the FM-1: the 128K on it, a typed
  program, AGONIA from tape, 8-BIT BACH's PLAY heard over USB audio, no half late.
- **The ZX Printer** (`specs/printer.md`, `fw/core/zx/zxprint.h`): the hardware on port 0xFB of the 16K / 48K / 128K /
  +2 (MACHINE > ZX PRINTER), the owners' ROMs and ZX/FM's printing on it alike, the paper kept as PRINTOUT n.PRN
  (library kind 8), the pages' GET a PNG (`fw/web/zxprn.js`), FILES' EDIT on one the printout viewer. On the FM-1: a
  printout shown.
- **Key maps:** BASE's SELECT / K4 the cursor up and down, K3 left and right (KNOB STEP REPEAT 3: a click a press, from
  the third quick click held), SEL and OCT+ ENTER, OCT- BREAK, ARP snapshot LOAD (`specs/maps.md`). Macros recorded
  on the FM-1 (KEYS > MACROS: RECORD, GLO, a key for it; `MY MACROS.ZXMAP`). On the FM-1: one recorded and played.
- **SAVE at its own speed** (TAPE LOADS REAL, `specs/tapes.md`): the owner's ROM's SA-BYTES or ZX/FM's SA_REAL, the
  block recorded as it returns, BREAK and SPACE as the original's. On the FM-1: both ROMs recorded.
- **The calculator's functions** measured against the original (`specs/rom.md`): SIN, COS, TAN 100 %, LN, ACS 99.9 %, ATN,
  EXP, SQR 99.8 %, ASN 99.6 % bit for bit, the rest within 2 ulps.
- **After 1.0:** REC from the MIC signal (other programs' savers), TR-DOS's rest (COPY between drives, the Magic
  button's snapshots), two drives, the sets (machine files, presets), a USB keyboard, TurboSound FM, BASIC extenders on
  ZX/FM's own ROM (`specs/proposals/202612020730-basic-extenders.md`), CSW tapes; the known limits in `specs/rom.md`.

## Tests

- `tests/zx/run.sh` also builds `map_host.c` (the key maps) and `lib_host.c` (the library); first, with no ROM needed,
  the assembler (`asm_test.py`, `asm_run.asm` + `asm_host.c`) and ZX/FM's own ROM (`rom_host.c`: its start, BASIC,
  the reports, stage 2, the 128's PLAY and RAM disk, the demo tape, the tapes in `ZXFM_PROGRAMS`), then the measure
  against the reference ROMs (`compat.c` -> `build/tests/zx/compat.txt`, its pace table; `ZXFM_CORPUS` adds a folder).
- `tests/z80/run.sh`: the Z80 (gcc with the sanitizers, clang), ZEXDOC / ZEXALL and the per-instruction tests when
  `ZXFM_REFS` holds them.
- `tests/zx/run.sh`: the machines on the PC (needs `ZXFM_REFS`'s ROMs): the benchmark's programs, the 48K typing and
  running BASIC, BEEP's sound, snapshot round trips, the 128K's menu and 128 BASIC, tapes loaded INSTANT from the
  folder `ZXFM_PROGRAMS` names (the ones it knows; else skipped), the library on a flash of the PC's (`lib_host.c`:
  uploads, the mount, replacements, cuts, power cuts, the room); built with gcc and clang, their outputs compared.
- `tests/device/run.sh`: the device layer's screens and the update loader's, in ZX/FM's font, as PNGs.
- `tests/emulator/run.sh`: the emulator's WebAssembly in node (ZX/FM's own demo on both models, the joystick, GLO's
  menu, AFTERGLOW, the library).
- On the FM-1: `tools/fm1midi` (install, then the SysEx commands); `tools/lcd2png.py` turns the LCD read back into a
  PNG.

## Written here, from scratch

Everything that emulates (the Z80, the machines, the sound chips, the disk controllers, the tape and snapshot
formats, the screen) is written here, for this hardware, from the chips' documentation and measured behaviour. Other
emulators are references in the tests and a source of ideas, never of code. Their test data and programs stay outside
this repository: the tests find them in the folder `ZXFM_REFS` names (`zexall/zexdoc.com`, `zexall/zexall.com`, ...)
and say "skipped" for what is missing.

## Layout

| Path | |
|---|---|
| `fw/` | the firmware: `app/` (ZX/FM on the device layer: `zxfm.c`; `zxdebug.c` the first benchmark's TEST), `core/` (the FM-1's and the emulator's alike: `z80/`, `zx/` the machines, sound, tapes, snapshots, screen and keys, ZX/FM's own ROM's C half, `ui/` the font), `rom/` (ZX/FM's own ROM's Z80 half), `ptfm/` (PT/FM's device layer, unmodified), `ptfm.patch` (ZX/FM's changes to it), `tools/` (the generators), `build.sh` |
| `interface/` | the interface page (specs/interface.md): `index.html`, `build.py` (one file: build/interface/, `--release` dist/interface/) |
| `emulator/` | the emulator page: `plat_web.c` (the device layer for a browser), `worklet.js`, `main.js`, `index.html`, `build.py` |
| `panel/` | the virtual FM-1: PT/FM's panel, unmodified (its README) |
| `specs/` | the settled specs; `proposals/` the record of each decision |
| `manual/` | the manual: `src/` (its chapters), `web.css` (the page), `print.css` (the PDF), `manual.js` |
| `tests/` | the host tests: `z80/`, `zx/`, `device/`, `emulator/`, `web/` |
| `tools/` | `fm1midi/` (the FM-1 from Windows' command line: installs, SysEx), `zxfm_demo.py` (ZX/FM's own demo tape: `.tap`, a `.tzx` of five block kinds, a turbo tape with a loader of its own), `tzx2tap.py`, `lcd2png.py`, `pkgcmp.py`, `build_manual.py` + `manual_shots.js` (the manual), `check_dist.py` (`dist/` only ours), `zxasm.py` (the Z80 assembler: ZX/FM's ROM) |
| `dist/` | the built files kept (committed): only ZX/FM's own work, no ROM (`tools/check_dist.py`): `firmware/` (the release, FM-1_9088: `fw/build.sh --release`), `debug/` (`fw/build.sh --debug`), `emulator/` (`emulator/build.py --release`), `manual/`, `programs/` (`programs/build.py --dist`) |
| `site/` | the site (specs/site.md), https://hitosu.github.io/zxfm/: `index.html` the landing, `img/` (the hero, og.jpg), `screens/` (ZX/FM's screens), `fonts/` (Archivo, ZXFM Pixel), `tools/` (`site_shots.js`, `hero.html`, `images.py`, `pixfont.py`), `assemble.sh` (the pages out of `dist/`), published by `.github/workflows/pages.yml` |
| `build/` | what the builds and tests make (ignored) |
| `fmhub.json` | the firmware's card in The Firmware Hub's catalogue of FM-1 firmwares, read from `main` every three hours: its fields only; `what` plain English, no links, 300 characters at most; `kinds` one of synth, groove, drums, chords, tracker, other; `sounds` none, own, CC0, public domain or licensed with its source; `play` / `cheat` the emulator and the manual on the site (`site/`); no `sounds` (none carried) |
| `img/card.png` | the card's picture in The Firmware Hub's catalogue, 480 x 480: `python3 -I site/tools/images.py card`, four real screens of `site/screens/` (the logo, MACHINE, the demo's plasma, PT/FM/ZX) |
| `fw/VERSION` | ZX/FM's version (1.0): the firmware's own (the device layer's `PTFM_VERSION`, "1.0 DEV" in a bring-up build) and the install page's |

`fw/web/`: the install page's template (`install.html`), ZX/FM's library client (`zxlink.js`) and the update scripts
(`fm1pkg.js`, `fm1ota.js`).

## Working agreements

- **Specs speak in one voice:** decisions stated plainly. A proposal is the record of a decision; once it is settled,
  its specs lead, and a change goes into the spec.
- **Other FM-1 firmwares are never named,** in code, comments, specs or pages: code taken from one is credited by its
  author's copyright line (the licence headers, the install page's credits). The only such words left are bytes that
  must match: the update loader's marker and the port names the installer looks for.
- **Every file** starts with `SPDX-License-Identifier: GPL-3.0-only` and `Copyright (C) 2026 Vasily Kazantsev`.
- **Package identities:** `FM-1_9088` (the release) and `FM-1_9089` (the debug build): 90 and 88, "ZX" in ASCII, free
  on the firmware catalogue the FM-1's firmwares are listed in (checked 2026-11-26); kept in one place in the build.
- **Verify on the PC first:** host tests, rendered WAVs, PNG screenshots; say what was and was not tried on the FM-1.
- **`dist/` holds only ZX/FM's own work:** no ROM, nobody else's data. Every build that writes there runs
  `tools/check_dist.py` (each file, and the base64 the one-file pages carry, searched for pieces of the ROMs in
  `ZXFM_REFS`). **No ROM of the Spectrum's is in ZX/FM:** the machines take their owner's from the library
  (`fw/core/zx/zxrom.h`, `specs/machines.md`), else run ZX/FM's own (`specs/rom.md`); the tests send the ROMs of
  `ZXFM_REFS` as an owner would. ZX/FM's ROM is written without the originals' code: their ROMs are test references
  only (`compat.c`), never read as a disassembly.

## The device's compiler (JieLi clang 4, pi32v2)

- No libc, no heap, no floats (the build has no FPU flags; a float divide can trap), no 64-bit division; a 32 x 32 to
  64-bit multiply is one instruction.
- A call in a hot loop spills most registers around it: the Z80's bus is macros, expanded in the core.
- A taken jump costs ~6 cycles, a cache-line miss from the flash ~465. The Z80's instance runs from the flash: measured
  as fast there as in RAM (its loop stays in the code cache).
- `memset` / `memcpy` go by words only when both ends are aligned: align what is copied often.
- **A direct call reaches only +-4 MB:** code in RAM (0x01C0xxxx) cannot call code in the flash (0x0200xxxx), nor the
  other way: the link fails ("relocation truncated"). Code in RAM calls only code in RAM (helpers inlined, or a
  copy in RAM); the flash calls it through a pointer.
- **One very long function breaks the compiler's backend** ("fixup_extend_jump_imm17m2 : imm out of range"): a branch
  inside it no longer reaches. The Z80's instance is ~40 KB at -O2: helpers it uses at many places are called, not
  inlined at each. Values a helper changes go in and out by value (a local whose address is taken leaves the
  registers).
- Undefined behaviour shows as different results between compilers: new code is built with gcc's sanitizers and with
  clang (`-Werror`), and the two are compared. Clang warns about a macro's local shadowing its argument
  (`uint32_t a_ = (a_)`); gcc does not.
