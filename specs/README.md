<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# ZX/FM's specs

What ZX/FM does now, settled. The design and the order of work are the first proposal
([proposals/202611242057-zxfm.md](proposals/202611242057-zxfm.md)); a part's spec is written when its work starts, and
from then on the spec leads: a change goes into the spec. Each spec ends with what the design adds later.

| Spec | |
|---|---|
| [machines.md](machines.md) | the six machines: memory, paging, ports, timing, contention, the ROMs |
| [rom.md](rom.md) | the ZX/FM ROMs: ZX/FM's own system and BASIC for every machine |
| [sound.md](sound.md) | the beeper, the AY, how a half of sound is made, core 2 |
| [screen.md](screen.md) | the LCD's picture (FIT AVERAGE, the border's strips), the firmware's texts, toasts, the menu |
| [input.md](input.md) | the default map, the menu, RESET's hold, TYPE, AUTOLOAD |
| [tapes.md](tapes.md) | tapes (.tap, .tzx): INSTANT, REAL, AUTO PLAY, FAST, the tape a loop |
| [snapshots.md](snapshots.md) | .sna and .z80 in, a .z80 out, the snapshot slot |
| [library.md](library.md) | the files in the user area: tapes and snapshots kept by name, read where they lie |
| [device.md](device.md) | the device layer, the build, the package, the update loader, RAM |
| [debug.md](debug.md) | the debug build: its SysEx commands, the command-line tool, the figures |
| [install.md](install.md) | the install page: INSTALL, LIBRARY |
| [disks.md](disks.md) | the +2A / +3's drive: its controller, `.dsk` images |
| [printer.md](printer.md) | the ZX Printer: the hardware, ZX/FM's ROM printing on it, printouts in the library |
| [maps.md](maps.md) | key maps: what each input does, as text; BASE |
| [manual.md](manual.md) | the manual: its sources, its build, its screenshots |
| [emulator.md](emulator.md) | the emulator page: the firmware in a browser on the virtual FM-1 |
| [interface.md](interface.md) | the interface page: a real FM-1's files, its machine and its keys from the computer |
| [site.md](site.md) | the site: the landing, the pages it links, The Firmware Hub's card |
| [ptfmzx.md](ptfmzx.md) | PT/FM/ZX: the AY tracker for the 128K, its player, its song format, its FM-1 map |
