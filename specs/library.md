<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The library

Tapes and snapshots live in the FM-1's **user area**, the flash outside the firmware's slot: two regions,
0x93000-0xE0000 (308 KB, 77 blocks of 4 KB) and 0xE5000-0xFF000 (104 KB, 26 blocks), 412 KB, read where they lie
(`fw/core/zx/zxlib.h`). Installs never touch it: the files stay through installs, restarts and power-off. ZX/FM takes
the whole area: what another firmware kept there (PT/FM's library) is not a file to it, counts as free and is erased
as files are written.

## Files

A file is kept as it was uploaded (`.tap`, `.tzx`, `.sna`, `.z80`), whole 4 KB blocks in a row inside one region,
so its bytes lie in one stretch: a tape plays from there (INSTANT copies its blocks from the flash, REAL reads its
bytes there), a snapshot loads from there. Its first 256 bytes are its header:

| Bytes | |
|---|---|
| 0-7 | `ZXFMLIB1` |
| 8 | the kind: 1 a tape, 2 a snapshot, 4 a disk (`.dsk`, `.trd`, `.scl`, [disks.md](disks.md)), 5 a key map (`.zxmap`, text, [maps.md](maps.md)), 6 a disk's changes (`#` and its name: the sectors written on it, [disks.md](disks.md#writes); not listed), 7 a machine's ROMs (`.rom`, whole 16 KB parts, [machines.md](machines.md#the-roms)), 8 a printout of the ZX Printer (`PRINTOUT n.PRN`, 32 bytes a row, [printer.md](printer.md#printouts)), 3 ZX/FM's settings (SETTINGS: GLO's options, written when the menu closes with one changed; listed last and not shown: FILES, the TAPE overlay, SysEx 23 and the state line's FILES leave it out) |
| 12-15 | the size |
| 16-19 | the bytes' CRC-32 |
| 20-23 | the upload's number (the newest the highest) |
| 24-55 | the name (as uploaded, 0-padded; a longer one than 32 characters its first 15, `~`, its last 16, so names that differ at their ends, Side A and Side B, stay apart) |
| 56-59 | the CRC-32 of bytes 0-55 |
| 60 | 0xFF; 0x00 deleted (that byte programmed alone) |
| 64-255 | the file's own (0xFF when unused; moving a file keeps them): a snapshot's tape, [snapshots.md](snapshots.md#the-slots): `ZXFMTAP1`, the tape's name (32), its state as 34 words, a CRC-32 of those 176 bytes |

The numbers are little-endian; the bytes follow from 256 (a page's start: copied a word at a time). A file is 307 KB at
most (the larger region, its header taken off).

- **Written as an upload comes** (SysEx 20-22, [debug.md](debug.md)), a piece at a time, each block erased before it
  is written; the header last, once every byte is in: an upload cut short (a lost connection, 3 s without a piece, a
  power cut) leaves no file, only blocks free again.
- **Recorded tapes** (REC, [tapes.md](tapes.md#writing-rec)) are files like the uploaded ones, written anew with each
  block SAVE gives.
- **A name again replaces the file:** the new one is written whole, then the old one deleted. Two of a name after a
  power cut between: the newer counts, and the start deletes the older.
- **The start** (a mount, ~20 ms) walks the blocks for headers, each checked with both CRCs: a file whose bytes do not
  match is not a file. The list is kept in RAM, the newest first.
- **Where a file goes:** one bigger than the second region (26 blocks) at the end of the first region's last run
  that holds it, so big files gather at the first region's end; a smaller one into the tightest free run that holds it,
  in either region (the second's first when as tight). The free room stays in long runs.
- **No room:** a file needs its blocks free in a row in one region. When they are free but not in a row, room is
  **made** first (MAKING ROOM, the machine standing): of every window of the blocks needed in one region, the one whose
  files are the fewest blocks and can all go, whole, into free runs outside it (the largest first, each into the first
  run that holds it, in either region); its largest file moved there, then again, till the window is free. Each move
  is the file's copy written whole, header last, with its own number (the order stays), then the old one deleted (after
  a power cut the two are the same and the start keeps one); the tape in stays in at its block. When no window can be
  cleared (a file too big to go anywhere stands in every one) the upload is refused (NO ROOM: DELETE A FILE). Measured
  on the FM-1: 188 KB free, 103 KB the most in a row, a 131 KB snapshot in after two tapes moved to the second region,
  the whole upload 5.1 s. `tests/zx`: a 30-block file where moving files down cannot help (a file moved into the other
  region), and the placement keeping a 128K snapshot's room after THE_LAST and four tapes.
- **Erases and programs** silence the sound around them (the machine stands during an upload or a save anyway); the
  state line's LATE can count a half then: the first one after an erase's 17 ms can find the DMA moving on.
- A file that is not what its kind says (not a tape ZX/FM reads, not a snapshot) is deleted again at the upload's end.

## On the FM-1

SAVE writes the machine into it as SLOT.Z80, ARP loads that back ([snapshots.md](snapshots.md)).
GLO's menu, FILES ([input.md](input.md#the-menu)): the files, a row each by name, the newest first; **EDIT** on one puts a
tape in and AUTOLOADs it, loads a snapshot, puts a disk in (the +2A / +3 started with it) or puts a map in use; **REC**
opens its actions (the same, and **DELETE**: deleted, the tape going out when it was its file). TAPE > **AUTOLOAD** with
no tape in takes the library's newest tape; PLAY's TAPE overlay lists the tapes and their blocks. An upload puts its tape in or
loads its snapshot, as before; the machine stands while a file comes in. Nothing is in at power-on. The state line
says FILES and the KB FREE.

## From the computer

SysEx 20 carries the file's name, 23 lists the files, 24 deletes one ([debug.md](debug.md)); the tool's `-ZxUpload`
(named after its file), `-ZxFiles`, `-ZxDelete N` (by the name file N has now), `-ZxGet N [-Out FILE]` (file N's
bytes to the PC, SysEx 26; the emulator page's FILES: GET), so a tape recorded on the FM-1 leaves it as it was saved. An upload is checked before it goes into
the library (a tape whole, a snapshot of a format ZX/FM reads): one that is neither is refused and an old file of its
name stays. SAVE waits while an upload comes in (the library has one writer). The emulator page keeps a library of its own in its memory, the
same way, while it is open ([emulator.md](emulator.md)).

## Later (the design)

Compressed tapes (TZX blocks), a back up and restore of the whole library on the install page, files kept in pieces
(no need for blocks in a row).
