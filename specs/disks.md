<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Disks

## The +2A / +3's drive

The +3's disk controller, a uPD765A as its data sheet describes it (`fw/core/zx/zxfdc.h`), on ports 2FFD (its main
status) and 3FFD (its data), with drive A: a `.dsk` image (CPCEMU's standard "MV - CPC" and "EXTENDED CPC DSK") of
the library, read where it lies in the flash, **its writes kept over it** (below). Drive B is not there.

- **Commands:** SPECIFY, SENSE DRIVE STATUS (ST3: ready with a disk in, two-sided, track 0), RECALIBRATE, SEEK (done
  at once: a SENSE INTERRUPT STATUS then gives their ST0 and the cylinder), READ ID (the track's sectors in turn, as
  they pass under the head), READ DATA (READ DELETED DATA and READ TRACK the same), WRITE DATA and WRITE DELETED DATA
  (the CPU's bytes into the sector, 512-byte sectors), FORMAT TRACK (the image's sectors of that track filled with the
  filler byte: the image's layout kept, the IDs sent not); others are invalid (ST0 0x80).
- **No timing:** a byte is always ready, the main status says so (RQM, DIO, EXM, CB as the phase is).
- **No TC:** the +3 has none, so a read runs off the last sector asked (EOT) and ends with ST0's abnormal end and
  ST1's END OF CYLINDER, which +3DOS takes as done.
- **The controller is there when a disk was in at the machine's start:** then +3DOS finds drive A (the menu says
  "Drives A: and M: available"). Without, the ports read 0xFF, as a +2A's: an empty drive's answers (a READ ID not
  ready) sent +3DOS to "Drive not ready" in the middle of a tape's program (`tests/zx`: ZX/FM's demo on the +3).
  So a disk is put in with a start of the +2A / +3:

## On ZX/FM

**DISK > NEW DISK** makes a blank +3 disk in the library, `DISK n.DSK` (a standard `.dsk` of 40 tracks of 9 sectors of
512, filled 0xE5, +3DOS's spec in track 0's first sector: one side, 40 tracks, a reserved track, 1 KB blocks, two
directory blocks), written a piece at a time (no buffer), and puts it in drive A, the +3 started at its menu (nothing to
boot; `NEW DISK IN: name`). `tests/emulator`: made, `10 BORDER 6` saved on it as NEW, `LOAD "NEW"`: yellow; on the
FM-1 (2026-11-25) the same.

A `.dsk` uploaded (the install page's LIBRARY, the emulator page, SysEx 20 kind 4), or EDIT on one in the menu's FILES:
the disk in drive A, the machine the +2A / +3 started with it, then its menu's Loader (+3DOS runs the disk's DISK, or
its boot sector), the toast `DISK IN: name`; the state line says DISK. DISK > **EJECT THE DISK** takes it out
(+3DOS then finds the drive not ready). The library keeps a disk as any file ([library.md](library.md)): a +3 disk of
180 KB (40 tracks of 9 sectors) takes 192 KB, in one run of the first region. A disk moved or deleted in the library
is put in again where it lies, or taken out. In a build without the +3's ROMs a disk is refused.

`tests/zx` makes a +3 disk (the +3's format: one reserved track, 1 KB blocks, two directory blocks; one file, DISK, a
BASIC program with +3DOS's header that starts at line 10: `10 BORDER 2`): the Loader runs it (the border red after 56
frames), +3 BASIC's CAT lists it (`DISK . 1K`, `172K free`). `tests/emulator`: the same disk uploaded: the
+2A / +3, its Loader, the border red; EJECT THE DISK. On the FM-1 (2026-11-25): the same, uploaded (194,816 B), booted.

## Writes

The image in the library is never changed: **the sectors written are kept over it**, newest first:

- **In RAM** (`zxf_ram`, 32 sectors) as they are written; reads take them there first.
- **In the library**, a file of the disk's own: `#` and the disk's name (a name of 32: `#`, its first 22, `~` and its
  CRC-32 in hex, so one name is one disk's; kind 6, not listed; [library.md](library.md)):
  `ZXFMCHG1`, a count, then a record a sector (the track: cylinder x sides + side; R; N; 0; its 512 bytes). Written
  (all the kept ones a newer write leaves out, then those in RAM; the old file replaced whole) **when the drive's motor
  has been stopped a second** (+3DOS stops it a little after its last access: 1FFD's bit 3), when 16 are waiting in
  RAM (half: a track's FORMAT, 9 sectors, fits in what is left between two of the main loop's passes), before the disk goes out (EJECT THE DISK, another disk, a snapshot loaded); the toast `DISK: CHANGES KEPT`; the
  machine stands meanwhile. Given back to the controller when the disk goes in (an upload, FILES' EDIT, a slot that
  keeps it, room made).
- A disk sent again is a fresh disk: its changes go. A disk deleted: its changes too. **GET** (SysEx 26: the install
  page's, the tool's `-ZxGet`) reads the disk back with its changes in, those kept and those still in RAM: a `.dsk` any
  emulator reads as it now is.

`tests/zx`: +3 BASIC's `SAVE "TEST" CODE 16384,600` writes 3 sectors, CAT lists TEST (171K free); the changes as the
app writes them, the disk in again with them: CAT lists TEST. `tests/emulator`: +3 BASIC saves `10 BORDER 4` as TEST
(4 KB fewer free: the changes file), EJECT, the slot loaded (its disk in again), `LOAD "TEST"`: the border green. On
the FM-1 (2026-11-25): the same, the disk in again from FILES (then LOAD THE FILE); `-ZxGet` of it: TEST in its directory.
`tests/emulator` too: GET's directory with TEST, the image as sent without.

**FORMAT TRACK** keeps each of the track's sectors as a change (`tests/zx`: cylinder 3 formatted with 0xAA straight
through the controller, its sector 5 read back 0xAA): a whole disk formatted makes a changes file of 360 x 516 bytes,
more than the library may have room for (`DISK: NO ROOM FOR ITS CHANGES`); DISK > NEW DISK makes a formatted one instead.

## The Pentagon's Beta 128

The Pentagon's disk interface (`fw/core/zx/zxbeta.h`): a WD1793 on ports 1F (command, status), 3F (track), 5F
(sector), 7F (data), and the interface's port FF (written: the drive in bits 0-1, the controller's reset in bit 2 at 0,
HLT in bit 3, the side in bit 4, 0 for the upper; read: INTRQ in bit 7, DRQ in bit 6, the rest 0). Its ROM (TR-DOS: the
owner's, 5.04 or 5.03, found by its CRC-32 among the library's `.rom` files, [machines.md](machines.md#the-roms), with the
owner's 128K ROMs; else ZX/FM's own, below) is paged in by an instruction fetched from 3D00-3DFF while 48 BASIC's ROM
is in, and out by one fetched from RAM; the ports answer only while it is in. Drive A only: a `.trd` image (TR-DOS's own: 256-byte sectors, 16 a track, its
tracks in order, side 0 then side 1 of each cylinder; TR-DOS's mark 0x10 at track 0's ninth sector, byte 0xE7) or an
`.scl` (its files packed: track 0, the catalogue and the disk's sector, made from its headers, its files from track 1
on), read where it lies, **its writes kept over it** as a +3 disk's (below; a record a 256-byte sector).

- **As the data sheet:** a command written while one runs is ignored (FORCE INTERRUPT aside); RESTORE, SEEK and STEP
  move the head by the track register's difference (6, 12, 20, 30 ms a step, the rate bits; V: 15 ms more); the head
  loads with a type I's h, unloads with neither h nor V and 15 turns after the last command's end, and the interface
  wires READY to it: a read or write with the head unloaded ends at once, NOT READY; FORCE INTERRUPT gives a type I's
  status, INTRQ at once (I3) or at the next index pulse (I2); reading the status clears INTRQ.
- **Timed as a turning disk** (300 turns a minute, 32 us a byte), **each track as TR-DOS's FORMAT writes it**
  (measured on 5.04 and 5.03): the sectors in the order 1 9 2 10 3 11 4 12 5 13 6 14 7 15 8 16, an ID every 376
  bytes from the 26th after the index pulse, each sector's data 44 bytes after its ID's mark, the IDs' side byte 0 on
  both sides. READ ADDRESS gives the next ID to come (its CRC as on a disk); READ SECTOR and WRITE SECTOR wait for their
  sector (E: 15 ms more; its ID seen first: a command given after the ID has passed waits a turn), a byte each byte's
  time, the command busy until the CRC has passed; a sector not there: RECORD NOT FOUND after 5 turns. The type I
  status shows the index pulse (4 ms a turn), track 0 and the head loaded.
- **LOST DATA as the data sheet has it:** a byte read not taken before the next comes is passed over; a byte to write
  not given in time is a 0; a write's first byte not given by its data mark ends the command, nothing written. The
  bits are in the status at the end.
- WRITE TRACK takes TR-DOS's format stream (an ID after F5 F5 F5 FE, a sector's 256 bytes after F5 F5 F5 FB) and keeps
  each sector it writes, ending at the second index pulse; **with no byte given by the first index pulse it ends there,
  LOST DATA, nothing written** (TR-DOS writes a keyword's code to the command register at times, 0xF7 RUN or 0xF8 SAVE:
  on the chip a WRITE TRACK that ends so). READ TRACK is not there (RECORD NOT FOUND).

**On ZX/FM:** a `.trd` or `.scl` uploaded (kind 4, as a `.dsk`), or EDIT on one in FILES: the disk in drive A, the
machine the Pentagon, the interface's ROM run from its start with 48 BASIC's chosen (as its boot switch does): TR-DOS
starts and runs the disk's `boot`; the toast `DISK IN: name`; the state line says PENTAGON and DISK. **Which
TR-DOS:** the owner's when the owner's TR-DOS ROM and 128K ROMs are all in the library and MACHINE's ROM row says
OWNER'S ROMS (TR-DOS calls into 48 BASIC's own routines: it runs only beside the owner's 48 BASIC); else ZX/FM's own,
beside ZX/FM's ROMs (the state line adds ZX/FM ROM): a TR-DOS disk always boots. A Pentagon on ZX/FM's ROMs always
has ZX/FM's TR-DOS in its interface. Its changes are kept when the head has been unloaded a second. While the interface's ROM
is in, ports 1F, 3F, 5F, 7F and FF are its alone (an AMX mouse's PIO shares 5F and 7F: [maps.md](maps.md)).

`tools/zxfm_trd.py` makes ZX/FM's own TR-DOS disks (8 KB: a `boot`, `10 BORDER 2`; `--code NAME:ADDR:LEN` adds CODE
files). `tests/zx` (`beta_host.c`): the controller alone on it (the steps' times, a command written while one runs
ignored, the IDs in TR-DOS's order and their CRCs, a sector's bytes 32 us apart, a write kept over the image, RECORD NOT
FOUND after 5 turns, the head's unload and NOT READY, FORCE INTERRUPT, the interface's reset, WRITE TRACK with no byte
given, a sector not read: LOST DATA), then with TR-DOS 5.04 (found by its CRC-32 under `ZXFM_CORPUS`) the disk booted
(red) and RUN typed at its prompt; ZX/FM's TR-DOS (below); with 5.03, SAVE. `tests/emulator`: the same disk sent
without the ROM, booted on ZX/FM's TR-DOS: red; with it (an AMX map in use), on the owner's: red. On the FM-1
(2026-11-26): ZX/FM's disk sent with TR-DOS 5.04, booted from FILES (`0 OK, 10:1`, the border red), the AMX ART map in
use.

**Open:** TR-DOS 5.03's FORMAT on this controller makes a single-sided disk (18, 1264 free): it finds the drive
single-sided; what it tests is not found (black-box). TR-DOS 5.04's SAVE (5.03's works, long files too): after a file's data it reads sector 9 again and again, each
turn with two READ ADDRESSes, and goes on only once a pass falls later on the disk (in 20 seconds or more), then runs off
into RAM. Black-box only (its code is not read): not found what in the controller differs from a drive's.

## ZX/FM's own TR-DOS

Written from TR-DOS's manual, its disk format and TR-DOS 5.04 measured as a black box (registers in; then the
registers, the memory, the screen and the disk), never from its code (the proposal
[proposals/202611261755-trdos.md](proposals/202611261755-trdos.md)). **It runs beside ZX/FM's own 48 BASIC**, whose
work it calls in C: a 16 KB image for the interface's slot (`fw/rom/zxfmtrd.asm` -> `fw/core/zx/zxfmtrd_rom.h`, by
`tools/zxasm.py`) with hand-overs (ED 0F n) at its entry points, its work in `fw/core/zx/zxtrd.h` on the disk a sector
at a time (the controller left where 5.04 leaves it after a sector: the head on its track, the registers, the head
loaded, the last command in 5CFE).

- **Its variables:** 112 bytes inserted before the channels at the first call (CHANS 5D26 and PROG 5D3B after a boot,
  as 5.04's; BASIC's pointers moved with them): 5CC2 a RET (C9: the way back into 48 BASIC's ROM), 5CC8-5CCB the drives'
  kinds (FF), 5CDD-5CEC a file's 16 bytes (the descriptor), 5CF4-5CF5 the sector and track after the last read,
  5CFA-5CFD the step rates (08 for A), 5CFE the controller's last command, 5D06 the characters a search compares (9),
  5D0C FF, 5D0E FE while `boot` runs, 5D0F-5D10 the error word, 5D11 where the command was read, 5D16 the port FF as
  written, 5D17 AA, 5D1E the file found last, 5D25 FF.
- **0x0000 (a reset with its ROM in):** 48 BASIC set up, the variables, its title (`* TR-DOS (ZX/FM) *`, in 48 BASIC's
  character set), then `boot` run (a BASIC file named `boot`: in with its variables, the screen cleared, started at its
  start line, else at its first), else 48 BASIC's editor under the title.
- **0x3D03 (`RANDOMIZE USR 15619: REM : command`):** RUN and LOAD (`"name"`, none: `boot`; a BASIC file in with its
  variables, the screen cleared (as 5.03 and 5.04 do, LINE or not), run from its start line, else 0 OK; `CODE` at its address, or the one given, and the length given; RUN on CODE starts it), RETURN.
  As on 5.04: **the line ends with the RANDOMIZE** (the report's statement is its, `0 OK, 10:1`); an error is silent
  and the program goes on; BC back 0 (RANDOMIZE's seed the frame count), after RETURN 0x10; 5D0F-5D10 00 FF after a file
  found, after none 01 00 when the one before had found one, else 00 00. **A command spelled in letters** after the REM
  (`REM :load"CC_2"code30000`, typed with the keys' letters, not their keywords) is read as at the prompt, its
  keywords and numbers made (5.04 takes it); a BASIC file's start line is the word after its AA (the byte before not
  checked: 5.04 runs a file whose byte there is 0x94).
- **SAVE** (from 15619 and the prompt; measured on 5.03, whose SAVE runs on this controller, and the same disk left
  behind: catalogue, sector 9, the files' bytes): `SAVE "name"` [`LINE n`] the program and its variables (the entry: their
  length, the program's; the bytes followed by 80 AA and the line, 0 without LINE: no start when LOADed, RUN runs it),
  `CODE start,length`, `SCREEN$` (CODE 16384,6912); the sectors from sector 9's first free one on (E1 / E2), the entry
  after the catalogue's last, sector 9's first free, files (E4) and free sectors (E5 / E6) brought up to date; a name
  and kind already there: refused, silent (5.03's). While the controller's RAM is nearly full of changes the save waits
  in TRDW (0x0068 of its image: a hand-over again and again, the time going on) for the app to keep them, then goes on.
- **ERASE "name" [CODE]**: the last file's entry ends the catalogue (its first byte 0), its sectors free again (sector 9's
  first free place its, the files one fewer); another's marked deleted (01), sector 9's deleted count (F4) up. **NEW
  "new","old" [CODE]**: the old file named new, its kind kept (CODE after the new name: BASIC's `C Nonsense in BASIC` on
  5.03; a name of that kind there: refused). **MOVE**: nothing when no file is deleted; else the files kept moved up over
  the deleted ones, their data a sector at a time and their entries; the old entries from the new count to the old last
  get 00 and the first free place (one a moved file left also no sectors; their other bytes as they were); sector 9's
  first free place, files, deleted count 0, free sectors with the deleted ones' back. Each measured on 5.03 and the
  same disk left behind; each waits in TRDW for room as SAVE does. **FORMAT "label"**: track 0 written anew (the catalogue
  empty; sector 9 as 5.03 writes it: the first free place track 1, no files, TR-DOS's mark, 9 spaces at EA, the label),
  as a disk of 80 tracks, two sides (16, 2544 free: the Beta's drives); the other tracks left as they were (a real
  FORMAT writes them all, 2,560 sectors whose changes would not fit the FM-1's library; the catalogue says nothing is
  there).
- **Inner routines programs enter through 3D2F** (PUSH it; JP 3D2F), each measured on 5.04 (registers, ports, memory)
  and made at its address in the image: 1FEB port FF's copy (5D16) OR 3C, kept and written; 1FF3 / 2F0C OUT (FF),A;
  2A53 OUT (C),A; 2076 the status read, then A 5E and F 08 whatever it was (70 T); 2FC1 FORCE INTERRUPT (A D0) then
  2FC3 OUT (1F),A; 3EF5 the end waited for (A 80, F 90); 3FE5 a read's
  data from port C into HL on till its end (A 80, F 90); 2F1B and 2090 a sector read (above); 3D9A a command (A) to
  1F, HL and DE kept in 5D02 / 5D04, its end waited for with port FF read every 532 T, the first 513 T after the
  command (A 80, F 90); 2740 SEEK to track D (the status read first and kept in 5CCD, E made D, D to 7F, 1B through
  3D9A; a drive not ready, status bit 7, then waits 3,135,115 T more and leaves BC 0; 5D0F 07; A 07, F 04), its times
  as 5.04's; 2F55 SEEK (1B) to the data register's track, then 2F59: its end waited for (port FF every 30 T), then
  327,925 T to the return (A 0, F 42, BC DE HL kept). 2F4D port FF (A), C to the data register, C 0, 327,869 T, then on into 2F55; 3F33 a read's end checked: the
status into B, A its bits 0-6: none, back with A 0, F 54 (33 T); some, back NZ with them (5.04 goes into its retries and
its error's question: not followed, and not needed: a `.trd` or `.scl` image holds no failed sector, so a read fails only
when a program asks on purpose for a sector past 16, which no title of the census does). 0x3D13's function 18 (C 12h; 321 titles call it): on drive A the variables set
for a disk's work, measured on 5.04 whatever the registers, no port touched: 5D16 bits 2-5 set (its bits 6-7 kept),
the next sector and track 1 / 0, 5D02 5D25, 5D04 the descriptor, 5D07 01, 5D08 the descriptor's first byte, 5DC1 /
5DC2 / 5DC5 0, DE the descriptor; with another drive in 5D16, 5.04 says Disc error (a drive ZX/FM has not: nothing).
`tests/zx`'s beta_host compares it. Functions 5 and 6 (sectors read, written) leave as 5.04 does: 5D00 the last
sector's place in memory, 5D02 and 5D04 5CFA, 5CFF its sector, after a write 5CCE FF (measured; FRAMES aside: 5.04's
reads take their time, ZX/FM's none). Every function first keeps HL at 5D02 and DE at 5D04 (functions that set their
own there then do); function 2 the track register from logical track A (A / 2, no SEEK; DE, 5D02 and 5D04 5CFA), 3 the sector 5CFF from A, 4 the buffer 5D00 from HL, 16h side 0 (port FF and 5D16
3C), 17h side 1 (port FF 5D16's value with bit 4 clear, 5D16 kept); 0, 0Dh, 0Fh, 10h and 11h do nothing more; 19h and 1Ah give DE 3D16; 1 sets 5D16 to 3C with the drive (drive A: the head's track into the track
register, as a READ ADDRESS finds it); 18h, on drive A, sets the variables for track 0's sector 9 in the buffer (the next
sector and track 9 / 0, 5CFF 8, 5D00 and 5D02 5D25, 5D04 5CC8, 5D16 as 12h; DE 5CC8; no port touched) (all measured on
5.04; TR-DOS's streams (measured on 5.03): OPEN #n,"name",W, PRINT #n, CLOSE #n write a sequential file of kind # (16
sectors kept, 2000 at its bytes 9-10, its length at 11-12); OPEN #n,"name",R and INPUT #n read it back a line (to ENTER)
a value, past its end report 8; OPEN #n,"name",RND,len makes an empty file of kind # at once (16 sectors, length 0) and
PRINT #n to it writes nothing, as on 5.03 (its records' forms not found); one stream at a time; COPY, GO TO, PEEK and
POKE not made; COPY neither (one drive: 5.03's COPY then waits for disks swapped by hand). Function 7 prints the catalogue as CAT does and comes back (5.04's keyboard wait after it not followed); 9, 0Ch and
15h, which no title in the census calls, are not made). A BASIC file loaded leaves 5CF4 past the 4 bytes after the program (80 AA and the
start line), as 5.04 reads them: a loader reads on from there. 2D87 is 5.04's sector write (the status read, WRITE SECTOR, the bytes from HL to port 7F as asked, HL kept, C 7F, D one
less, A 0, F 54); with D 01 the status read alone, back with D kept, A 0, F 54 (measured in a title's run). The census's other 3D2F targets (30F3, 1E22, 1E2D, 1DBC, 3D97, 306E, ...) are
TR-DOS 5.04's own calls into the 48K ROM, the same on every disk from its boot: ZX/FM's TR-DOS needs none of them. The RET at 3D2F takes 14 T to the address pushed, as 5.04's; a jump to 3D30 lands on that RET too. The image's byte at 0019 is 07, as
on 5.03 and 5.04: programs copy 0013-0022 with function 13h and read it to tell the version (a commander resets on
another value). 1E3A OUT (3F),A (the track register, every register kept). Not yet: and 2740's paths
  with other system variables (its retries).
- **0x3D13, the functions by C** (3D14 the same, 4 T less: 5.04's 3D13 is a 4 T byte before it, and loaders jump to 3D14; back: A FF, F 98, BC the word at 5D0F, HL ERR_SP (every function, measured: FF50
  after a boot, the value poked into 23613 otherwise), IX kept): 01 the drive (A); 05 / 06 B sectors
  from track D, sector E, to / from HL (DE 0100 after; 5CF4-5CF5 the next); 08 entry A into the descriptor (DE 5CED);
  0A the descriptor's name searched (5D06 characters; found: C, 5D0F and 5D1E its number, DE 5CE6; else FF, DE 5CDD);
  0E the file found last (5D1E): its entry into the descriptor, then loaded (A 0 at its address, 3 DE bytes at HL,
  FF all at HL; DE its end); 0B the descriptor's name and kind saved, HL its start, DE its length (DE 0100 back); 13 16
  bytes from HL into the descriptor (DE 5CED); 14 the descriptor to HL (DE after).
- **Inner routines loaders enter** (PUSH the address; JP 3D2F, the RET there going in), Z80 code at the same places,
  written from each one's effect measured on 5.04: 1FF3 and 2F0C `OUT (FF),A`, 2A53 `OUT (C),A`, 2FC3 `OUT (1F),A`
  (not waited for), 3EF5 the command's end waited for (INTRQ; A 80, F 90), 2F1B sector E + 1 of the track the head is on
  read into HL (the sector register, READ SECTOR, its bytes as DRQ comes, till INTRQ; HL kept, D 14, BC 007F, A 0, F 54),
  2090 the sector selected read into HL on (C 7F), then the word on top of the stack plus one into HL and back to the
  address under it (BC, DE, A kept, F 42: a loader's own loop enters it with its loop's address pushed, as Black Raven's
  does; called out of such a loop, 5.04's goes into retries with sector numbers read from memory: not mirrored). Others
  as more disks show them.
- **0x3D00 (`RANDOMIZE USR 15616`): the prompt**, also after a boot with no `boot` (under the title) and after CAT
  from 15619 (as 5.04): `A>` (the drive's letter) before the editor's line, the loop in the interface's ROM (PROMPT at
  0x0100: HALT, a hand-over at each interrupt; its interrupt at 0x0038 counts FRAMES and reads the keyboard as 48 BASIC's),
  the stack as the caller left it. ENTER runs the line: **CAT** (the screen cleared; `3 File(s)`, `0 Del. File`, a
  blank line, the files two to a line, `A:boot    <B>  1:game    <C>  4`, deleted ones left out), **LIST** (`Title:
  ZXFMBOOT  Disk Drive: A`, `3 File(s)` and the disk's kind `80 Track D. Side` from column 16, `0 Del. File(s)` and
  `Free Sector 2527`, a blank line, `  File Name    Start Length Line`, then a line a file: its name, kind, sectors,
  start and length in 5 digits, a BASIC file's start line; the print position left after the last), **LOAD / RUN** as
  from 15619 (a BASIC file leaves the prompt and runs), **`*"B:"`** the drive (the line kept, a command may follow it on
  the line; drives B-D have no disk: CAT, LIST, LOAD, RUN there `No disk`), **RETURN** back to the caller (BC 0x10; after a
  boot with no `boot` or after a CAT, 48 BASIC's start: the screen cleared, its start message). A line not a command is
  passed over; a command it cannot read: `*ERROR*`. A message goes over the line with a blank line between, the line
  kept to be put right. **Any line entered** (even empty) makes the caller's line end there when RETURN goes back: `10
  PRINT "x": RANDOMIZE USR 15616: PRINT "y"` with a line entered at the prompt goes on at line 20, without `y` (5.04's).
- `tests/zx` (`beta_host.c`): one session on a disk of files (`boot`, a CODE `game` and `data`) on ZX/FM's ROMs: the
  boot, LOAD CODE from a program and typed, a file not there, 0x3D13's 05 08 13 0A 0E 14 01, the prompt (CAT, LIST,
  LOAD, B>, RETURN back into a program, RUN "boot", a boot with no `boot`: the screens read as text); SAVE's session
  against 5.03's (LINE, none, CODE, SCREEN$, 40 sectors with the app's keeping of the changes simulated, a name there,
  the prompt, ERASE, NEW, MOVE, 0B: the disk the same); the inner routines through 3D2F; a report (no check) of every
  `.trd` / `.scl` under `ZXFM_CORPUS` booted on ours and on 5.04, the state 30 s on (running in RAM, at the prompt,
  in BASIC); with TR-DOS 5.04 in
  `ZXFM_CORPUS` the same session there and every item compared (the system's pointers, the report, TR-DOS's
  variables, the bytes loaded, the registers back; the frame count and 5.04's own scratch bytes left out): the same.
- **MERGE "name"**: the file's lines and variables merged into the program's (48 BASIC's MERGE), the screen kept;
  **VERIFY "name" [CODE [start[,length]]]**: the file compared with memory (CODE at its start or the one given, BASIC at
  PROG), nothing said (5.04's), 5D0F 0D when they differ, else 0. Both measured on 5.04 (from 15619 and the prompt).
- **Not yet:** COPY, GO TO, PEEK, POKE (passed over at the prompt), SAVE of DATA,
  the streams, the prompt's `O.K.` after a load, the error marker in the kept line, CAT and LIST on drives B-D.

## Later (the design)

Fills kept as one byte (a whole disk's FORMAT), two drives on either interface, ZX/FM's own TR-DOS (the owner's
TR-DOS ROM then not needed).
