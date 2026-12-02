<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Snapshots

## Formats

| Format | |
|---|---|
| `.sna` 48K | 27 bytes of registers and the 48 KB of RAM (49,179 bytes); PC on the stack |
| `.sna` 128K | the same 27 bytes and 48 KB (pages 5, 2 and the paged one), then PC, the 7FFD value, a TR-DOS byte, the other five pages in order (131,103 bytes; 147,487 with the paged page twice) |
| `.z80` version 1 | a 48K's, its RAM run-length coded or not |
| `.z80` versions 2 and 3 | a 48K's (hardware 0 or 1; 3 in version 3) or a 128K's (hardware 3 or 4 in version 2; 4, 5, 6, 9 the Pentagon, 12 the +2, 7, 8 or 13 the +2A / +3 in version 3, its 1FFD value in byte 86 of an 87-byte header; the +2's flag in byte 37 too), each 16 KB page coded on its own; the 128K's 7FFD value; the AY's registers |

A snapshot is **checked whole before the machine is touched** (lengths, pages, codes): a bad one leaves the machine as
it was and says why (cut short, another machine, not a snapshot). Then it is decoded straight into the machine's pages.
The machine follows the snapshot's: a `.z80` names its machine (the 16K, the 48K, the 128K, the +2, the Pentagon, the +2A / +3),
and a different one is put in first (its ROMs, its timing), once the file has passed its checks; a 128K `.sna` keeps the
+2 or the Pentagon, else it is the 128K's (a +2A / +3's ROMs follow 1FFD, which a `.sna` does not hold). A +2A / +3
snapshot in a build without its ROMs is refused (another machine). The AY gets the snapshot's registers (a `.sna` and
a version-1 `.z80` have none: silent). Other machines' snapshots (a 16K, SamRam) are refused. A snapshot is a file of the
library, loaded from where it lies in the flash ([library.md](library.md)): an upload loads it, so does the menu's LOAD
THE FILE; up to 307 KB (every format above fits, the longer `.sna` too).

## Out to the computer

The machine as it is now goes out as a `.z80` (version 3, its pages not coded: 49,247 bytes a 48K's, 131,182 a
128K's, with 7FFD and the AY's registers): SysEx 32 ([debug.md](debug.md)); the emulator page's SAVE, the INTERFACE page's
GET A SNAPSHOT, the command-line tool's `-ZxSave FILE`. The machine stands while it is read (2-3 s on the FM-1) and
goes on after the last piece (or 3 s without a request).

## The slots

Eight slots a program, files of the library ([library.md](library.md)) named after it: **"<the program> n.Z80"**
(n 1-8), the program the name of the tape in (else the disk's, else the snapshot loaded last, kept by its name: an
uploaded `KNIGHT.SNA`, a slot's number dropped; a reset forgets it), its extension dropped (`THE_LAST 3.Z80`), else
`SLOT n.Z80`. One of them is the **current slot** (1 at power-on). A press of SAVE or ARP **freezes the machine at
once** (a snapshot is the moment of the press), till it is clear whether it is a tap or a hold:

- **SAVE tapped** saves the machine, any machine, into the current slot: a `.z80` version 3 with its pages coded (the
  format's run-length code: a 48K playing a demo ~29 KB of 49, a 128K at its menu ~4 KB of 131), made a piece at a
  time straight into the flash while the machine stands (~0.4 s for 29 KB on the FM-1), the toast SAVING, then SAVED:
  and its name. The new one is written whole before the old one is deleted; with no room beside it, the old one goes
  first (a power cut then loses it). **ARP tapped** loads the current slot back, the machine switching to its own
  (EMPTY: and the name, without one).
- **Held 500 ms**, either opens the **SNAPSHOT overlay**, in SAVE mode (SAVE held) or LOAD mode (ARP held): its title
  the mode (SAVE INTO, LOAD FROM, DELETE) and the program; its rows the eight slots, each its number and KB, or EMPTY,
  `>` at the current one; beside them **the picked slot's screen** at half size (128 x 96, each pixel the mix of the
  2 x 2 it covers, in the PALETTE chosen; only its 6,912 bytes decoded from the file: a 128K's shown screen, page 5 or 7),
  its machine under it (black and EMPTY for an empty slot). **SELECT** picks a slot, **K4** switches SAVE / LOAD / DELETE; **SAVE** (in
  SAVE or DELETE mode), **ARP** (in LOAD or DELETE mode) or **EDIT** does it, the slot picked becoming the current one;
  SAVE and LOAD close the overlay, DELETE leaves it open; **GLO** closes it. The machine stands while it is open.

**A snapshot keeps the disk** on the +2A / +3 with a disk in drive A (`ZXFMDSK1`, the disk's name, the cylinders under
the heads, a CRC: the same header bytes); loading it puts the disk in again, no reset (ITS DISK IS GONE: and the name,
when it is not in the library). `tests/emulator`: BORDER2.DSK booted, SAVE, EJECT THE DISK, ARP: the disk in again.
Else:

**A snapshot keeps the tape:** the tape in when it was saved, and where it stood (the block, and in a REAL load the very
pulse, the signal running or not), go into the snapshot file's header ([library.md](library.md), bytes 64-243), not into
the `.z80` (a snapshot read back to the computer is a plain `.z80`). Loading it (ARP, the overlay, FILES' LOAD THE
FILE) puts that tape in again where it stood, found in the library by its name and size: a game that loads its levels
from the tape loads the next one; a load saved halfway goes on. With that tape no longer in the library, the toast says
ITS TAPE IS GONE (the snapshot loaded all the same). `tests/emulator`: the demo tape at 4/4 saved with a slot, the tape
to its start, the slot loaded: 4/4. On the FM-1 (2026-11-25): the same with AGONIA.TAP.

The slots stay through RESET, a switch of machine, installs and power-off; the menu's FILES lists them with the rest
(EDIT loads one; REC: its LOAD and DELETE). GLO's SNAPSHOTS `>` does SAVE's and ARP's jobs from the menu (SAVE, LOAD, the
current SLOT, ALL SLOTS: the overlay), for a key map that gives those buttons others. SAVE and ARP are dim while the
current slot holds a snapshot (in the overlay, lit as the mode uses them: [input.md](input.md#the-menu)). `tests/emulator`: a tap's save and load on the 48K and the 128K; SAVE held, slot 2 saved
through the overlay; ARP held, loaded back.

A snapshot's load: the machine stands, the checks and the decoding run with the sound going on (silent; the lock only
for the model's reset and the AY's registers, a coded 48K's from the flash being longer than a half); the border takes
the snapshot's colour from its first frame.

The debug build takes a `.sna` or `.z80` sent from the computer into the library and loads it ([debug.md](debug.md)).

## Later (the design)

ZX/FM's own snapshot format in the library (the RAM's pages compressed better), `.szx`, saving from the page.
