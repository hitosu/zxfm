<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The machines

Six machines of two models: the **16K** (the 48K's hardware with 16 KB of RAM: its ROM and timing, nothing at
0x8000-0xFFFF, which reads 0xFF and takes no writes) and the **48K**; the **128K**, the **+2** (the 128K's hardware with its own ROMs, Amstrad's
menu), the **Pentagon 128** (the 128K's memory, paging and AY, its own timing: no contention) and the **+2A / +3**
(Amstrad's gate array: port 1FFD, four ROMs, all-RAM maps; its disk drive when a disk is in at its start,
[disks.md](disks.md), else none, so its ROM says +2A) of the 128K's model.
GLO's MACHINE `>` lists them, the one in use marked, EDIT starting the one picked (a reset; [input.md](input.md#the-menu)); a snapshot for another switches too (a `.z80`'s hardware: 0-3 the 48K (byte 37's bit 7 set: the 16K, as ZX/FM's own `.z80` of a 16K says), 4-6 the
128K, 7, 8 and 13 the +2A / +3 (with 1FFD in byte 86), 9 the Pentagon, 12 the +2; a 128K `.sna` keeps the 128K-class
machine there). The 48K at power-on.

## Memory

16 KB pages. The 48K: its ROM at 0x0000, 48 KB of RAM from 0x4000. The 128K: two ROMs (ROM 0 the 128 editor's,
ROM 1 48 BASIC's) at 0x0000, eight RAM pages: page 5 at 0x4000, page 2 at 0x8000, any page at 0xC000. Writes to the
ROM are lost. A reset clears the model's RAM (the 48K leaves the pages only the 128K sees alone), resets the Z80 (NMOS), the border white, the AY's registers 0.

**Port 1FFD** (the +2A / +3; decoded when A15, A14, A13 and A1 are 0 and A12 is 1; 7FFD there when A15 and A1 are 0
and A14 is 1; both locked by 7FFD's bit 5): bit 0 the all-RAM maps, then bits 1-2 pick one (pages 0 1 2 3, 4 5 6 7,
4 5 6 3, 4 7 6 3 at 0x0000, 0x4000, 0x8000, 0xC000); without it, bit 2 is the ROM's high bit (with 7FFD's bit 4: ROM 0
the editor's, 1 +3 BASIC's, 2 +3DOS, 3 48 BASIC's, the INSTANT trap's). Bits 3 and 4 (the disk's motor, the printer)
do nothing.

**Port 7FFD** (the 128K; decoded when A15 and A1 are both 0): bits 0-2 the page at 0xC000, bit 3 the screen (page 5,
or 7), bit 4 the ROM (0 or 1), bit 5 locks the paging until a reset.

## Ports

| Port | Out | In |
|---|---|---|
| the ULA (A0 = 0) | bits 0-2 the border, 3 MIC, 4 EAR | the keyboard: the half-rows whose address line (A8-A15) is 0, ANDed, bits 0-4; bit 6 EAR in (1: no tape signal) |
| FFFD (A15 = 1, A14 = 1, A1 = 0) | the AY's register selected | the selected register (its unused bits 0, as the AY-3-8912 keeps them) |
| BFFD (A15 = 1, A14 = 0, A1 = 0) | the selected register written | |
| a port with A5, A6, A7 = 0 (31) | | the Kempston joystick: bits 0 right, 1 left, 2 down, 3 up, 4 fire (1 pressed); always there |
| a port with A2 = 0, A0 = 1 (0xFB): the ZX Printer (16K, 48K, 128K, +2; MACHINE > ZX PRINTER ON) | bit 7 the stylus, 2 the motor off, 1 slow | bit 0 the encoder, 7 a stylus at the paper's edge, 6 low ([printer.md](printer.md)) |

**The floating bus:** any other port (A0 = 1) reads what the ULA fetches at the read's T-state: in each 8 T-states of a
picture line from the first contended one + 3 (14,338 on the 48K, 14,364 on the 128K and the +2), a bitmap byte, its
attribute, the next column's two, then 0xFF for four; 0xFF in the borders. The Pentagon and the +2A / +3 read 0xFF
(`tests/zx`: the fetches at their T-states). The AY answers on the 48K too: its interface on the same ports, on by
default (programs that look for an AY find one).

## Timing

| | 48K | 128K, +2 | Pentagon | +2A / +3 |
|---|---|---|---|---|
| clock | 3.5 MHz | 3.5469 MHz | 3.5 MHz | 3.5469 MHz |
| T-states a frame | 69,888 | 70,908 | 71,680 | 70,908 |
| a line | 224 | 228 | 224 | 228 |
| lines | 312 | 311 | 320 | 311 |
| the picture's first line | 64 | 63 | 80 | 63 |
| the first contended T-state | 14,335 | 14,361 | none: no contention | 14,365 |
| the delays in each 8 | 6 5 4 3 2 1 0 0 | the same | | 1 0 7 6 5 4 3 2 |
| contended | 0x4000-0x7FFF | and odd pages at 0xC000 | | pages 4-7, wherever they are |
| cycles without MREQ, ports | contended | contended | | not |
| INT | 32 T-states | 36 | 32 | 32 |
| the AY's clock | 1.7734 MHz (an interface) | 1.7734 MHz | 1.75 MHz | 1.7734 MHz |

The +2A / +3's first contended T-state is the documented one; no test of ours measures it yet.

**48K software on the +2A / +3** runs from its menu's 48 BASIC (ROM 3 paged, the paging locked), but not all of it, as on
the real machine: ROM 3 is not the 48K's ROM byte for byte. A program whose IM 2 vector table is the 48K ROM's run of
FF bytes (0x386E-0x3CFF) gets 00 00 there instead and jumps to 0 (`tests/zx`: THE_LAST, I 0x3A, 00 00 at 0x3AFF: 48
BASIC's start again after its load). Such programs run on the 48K, the 128K, the +2 and the Pentagon.

**Contention:** while the ULA fetches the picture (192 lines, 128 T-states each), a memory access to 0x4000-0x7FFF (on
the 128K also an odd page at 0xC000) waits 6, 5, 4, 3, 2, 1, 0, 0 T-states by its place in each 8. Ports: the high
byte's page contends the first T-state of an I/O cycle; the ULA's ports (A0 = 0) the other three as one; any other
port with a contended high byte each of them.

The machine runs at its own speed, a half of sound at a time ([sound.md](sound.md)): the T-states of 256 samples at
the codec's rate (~44,145 Hz), the remainder carried from half to half. Each finished frame goes to the screen.

## The ROMs

**No ROM is part of ZX/FM** (its builds, its pages, this repository): the machines take theirs from the library, the
owner's `.rom` files (kind 7, [library.md](library.md)) sent from the install page's LIBRARY, the emulator page or
the tool (`-Kind rom`). A file is whole 16 KB parts: one ROM, or several in a row (a 32 KB 128K, a 64 KB +3).
`fw/core/zx/zxrom.h` knows each part by its CRC-32 (Amstrad's images as the Spectrum emulators carry them: the 48K's
DDEE531F; the 128K's E76799D2, B96A36BE; the +2's 5D2E8C66, 98B1320B; the +2A / +3's 4.0, 17373DA2, F1D1D99E, 3DBF351D,
04448EAA; the Beta 128's TR-DOS 5.04, BA310874, and 5.03, 10751ABA, the Pentagon's disk interface's, not needed to start it:
[disks.md](disks.md#the-pentagons-beta-128)): only these numbers are in ZX/FM. An upload with no part it knows is refused (`NOT A SPECTRUM ROM ZX/FM
KNOWS`); the parts found are read again whenever the library's ROM files change (their places, sizes, numbers), the
newest of a part taken, read in place and copied into the machine's memory at a reset (so a file may move or go
afterwards). The 48K needs its ROM; the 128K and the Pentagon the 128K's two; the +2 its two; the +2A / +3 its four.

**Without them** a machine runs **ZX/FM's own ROM** ([rom.md](rom.md)): `fw/core/zx/zxfm48_rom.h` in every ROM slot of
the machine (the 128K-class ones start at its 128 menu; their paging, AY and timing as always), its character set ZX/FM's font
with the Spectrum's up arrow and pound sign (`zxos_font`). At power-on the machine kept starts, on its ROMs or on ZX/FM's (toast `ZX/FM 48K: ZX/FM'S
OWN ROM`); the state line says ` ZX/FM ROM` after the model. ROMs that come while it runs change nothing until a
reset (toast `ROMS IN: RESET STARTS ON THEM`; a program may be running). MACHINE's list marks a machine without its
ROMs `ZX/FM ROM` (picking it: `ZX/FM ROM: 128K`); RESET says `RESET, ZX/FM ROM: 48K`; a snapshot for such a machine
runs on ZX/FM's ROM. MACHINE's last two rows choose: **OWNER'S ROMS** (the default: theirs when sent, else ZX/FM's)
or **ZX/FM'S ROM** (always ZX/FM's, the owner's kept), a reset, kept with the settings. A disk without the +2A / +3's ROMs
runs on ZX/FM's ROM's own +3DOS ([rom.md](rom.md)): FILES' EDIT on a `.dsk` and NEW DISK as with them. A `.rom` in
FILES: EDIT starts its machine. `tests/emulator`: ZX/FM's ROM at a fresh start (BASIC: BORDER 2 typed and run), a file
of no known ROM refused, the machine going on when its ROM comes, the 48K picked then on its own; `tests/web`: a `.rom`
through LIBRARY. On the FM-1 (2026-11-25, before ZX/FM's ROM): all nine sent, the +2A / +3 from four files.
Their terms: the proposal, part 12.

## Later (the design)

ZX/FM's own TR-DOS's prompt and the rest of its commands ([disks.md](disks.md#zxfms-own-tr-dos)), the Pentagon's 512 / 1024, machines as files chosen in sets at install, the +2A / +3's floating bus (port 0FFD),
the Z80's CMOS variant as a setting.
