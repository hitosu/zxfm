# ZX/FM

**ZX/FM**: a ZX Spectrum for the M-VAVE FM-1 synthesizer. An emulator written from scratch for the FM-1, with a ROM
of its own: the Sinclair and Amstrad models and the Pentagon 128, their sound, tapes, disks and snapshots, and every
choice a setting.

<p>
<img src="site/screens/menu.png" width="240" height="240" alt="GLO's menu: files, tapes, disks, snapshots, machines, keys, sound, screen">
<img src="site/screens/basic-run.png" width="240" height="240" alt="48 BASIC on ZX/FM's own ROM: a program run, seven colours">
<img src="site/screens/keys-game.png" width="240" height="240" alt="The GAME page: the note keys as QAOP, the cursor keys and the action keys">
<img src="site/screens/ptfmzx.png" width="240" height="240" alt="PT/FM/ZX, the AY tracker, playing a song">
<img src="site/screens/demo-plasma.png" width="240" height="240" alt="ZX/FM's 128K demo: a plasma">
<img src="site/screens/demo-3d.png" width="240" height="240" alt="ZX/FM's 128K demo: a cube drawn by the Z80">
</p>

**https://hitosu.github.io/zxfm/**: install it, try it in the emulator, read the manual, work the FM-1 from the
computer.

**Current version: 1.0** (2026-12-02).

**Video** on YouTube: [INTRODUCING ZX/FM for FM-1](https://youtu.be/uRYS1nhyIKs).

**Status:** ZX/FM runs on the FM-1: the 16K, 48K, 128K, +2, +2A / +3 and Pentagon 128 at their own speed; the beeper,
the AY or YM2149 on the FM-1's second core, TurboSound; tapes (`.tap`, `.tzx`: loaded at once or at their own speed,
recorded with REC), snapshots (`.z80`, `.sna`: eight slots a program), TR-DOS and +3 disks; key maps and macros; all
kept in the FM-1's library. Its own programs come with it: a 128K demo, and **PT/FM/ZX**, an AY tracker for the 128K.
`dist/firmware/install.html` installs it and adds them (ADD THE DEMO TAPES).

**Its own ROM:** the machines run on ZX/FM's own ROM, written here from scratch with its own 48 and 128 BASIC, TR-DOS
and +3DOS ([specs/rom.md](specs/rom.md)). No ROM of the original machines is part of ZX/FM: their owner can send
them into the FM-1's library (or drop them on the emulator page), and the machines take theirs from there.

**Other firmwares:** ZX/FM keeps its library where other FM-1 firmwares keep their data: installing ZX/FM over
another firmware (PT/FM among them) loses what that one kept on the FM-1, so back it up first. The FM-1's update
mode stays (OCT- held at power-on), and any firmware can be installed again.

## What is here

| Folder | What |
|---|---|
| `specs/` | the specifications ([specs/README.md](specs/README.md)); the design: [specs/proposals/202611242057-zxfm.md](specs/proposals/202611242057-zxfm.md) |
| `fw/` | the firmware: `core/` (the Z80, the machines, the ROM's hand-overs, the library), `app/` (the FM-1's side: the menu, the keys, the screen), `rom/` (ZX/FM's own ROM and TR-DOS, in Z80), `ptfm/` (PT/FM's device layer it runs on), `web/` (the install page) |
| `emulator/` | the firmware in a browser on a virtual FM-1 (`panel/`), with sound |
| `interface/` | the interface page: a real FM-1's files, machine, screen and keyboard from the computer |
| `manual/` | the manual, built into a web page and a PDF (`tools/build_manual.py`) |
| `programs/` | ZX/FM's own programs: the 128K demo and PT/FM/ZX, the AY tracker |
| `dist/` | the built files, only ZX/FM's own work (`tools/check_dist.py`: no ROM): `firmware/` the release and its install page, `debug/` the debug build, `emulator/emulator.html` the emulator in one file, `interface/`, `manual/`, `programs/` the tapes |
| `site/` | the web site, https://hitosu.github.io/zxfm/ ([specs/site.md](specs/site.md)): the landing, its pictures and the tools that make them, and `assemble.sh`, which puts it together with the pages above for `.github/workflows/pages.yml` to publish |
| `tools/`, `tests/` | build scripts, the assembler, host tests |

## Licence

GPL-3.0-only ([LICENSE](LICENSE)). Copyright (C) 2026 Vasily Kazantsev.

- ZX/FM runs on PT/FM's device layer (`fw/ptfm/`, GPL-3.0-only), which builds on SLOOP / Felucca by Leo Kuroshita
  (@kurogedelic), Hügelton Instruments (GPL-3.0-only). Files taken from it keep their copyright lines.
- The second core's start and hold follow work by Charles Vestal, Kerem Kilic and zednaked (GPL-3.0-only); the files
  that follow it carry their copyright lines.
- The keys' reading follows the method and measurements of Charles Vestal's fm1-velocity; the files carry the credit.
- The firmware packages carry three files of JieLi's AC79 SDK (Apache-2.0).
- The site's Archivo font is SIL OFL 1.1 (`site/fonts/Archivo-LICENSE.txt`); ZX/FM's own 8 x 8 font is part of ZX/FM.
- Each file's header names its licence.

No warranty: custom firmware is installed at your own risk. No ROM of the original machines is included. M-VAVE, FM-1
and ZX Spectrum are trademarks of their owners; ZX/FM is not affiliated with them.
