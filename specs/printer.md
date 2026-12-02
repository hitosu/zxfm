<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The ZX Printer

Sinclair's ZX Printer, on the edge connector of the 16K, the 48K, the 128K and the +2 (`fw/core/zx/zxprint.h`): what
programs and the ROMs print on it lands in the library as a printout, which the install page and the emulator page
give back as a picture.

## The printer

It works as the hardware does, on any port with A2 low (0xFB; with A0 low too, the ULA answers): a belt of two styli
crossing the paper, a pixel row a pass while the motor runs, the paper fed on all the while.

| | |
|---|---|
| written | bit 7 the stylus on (a dot burnt where the stylus is), bit 2 the motor off, bit 1 slow |
| read | bit 0 the encoder (the stylus at its next dot), bit 7 a stylus at the paper's left edge (a pass starts), bit 6 low (a printer there); bits 1-5 high |
| a pass | 4,000 T-states of the edge, then 256 dots of 1,000 T-states (2,000 slow), 280,000 in all (560,000 slow): 80 ms a row, 50 characters a second, the printer's own figure |

A dot is the pass's next of its 256 once the stylus reaches it (bit 0 high till a write takes it); a dot not written
is white. The original 48K ROM's COPY prints the screen on it exactly (its 176 rows, in 733 frames, its last two rows
slow, the interrupt off, BREAK seen at every row), and its LPRINT and LLIST work as on a Spectrum with the printer
(both measured).

**MACHINE > ZX PRINTER** (ON at first, kept with the settings): OFF, the port answers as nothing there (the floating
bus): COPY, LPRINT and LLIST print nothing at once, as on a Spectrum without one. The +2A / +3 and the Pentagon have no
ZX Printer (their own printer ports are not there yet).

## ZX/FM's ROM

ZX/FM's ROM prints to it as the original does (measured: the same programs on both ROMs, the paper read back against
each ROM's own font; [rom.md](rom.md)):

- 48 BASIC's channel P: a character's 8 rows into PR_BUFF (0x5B00, 32 bytes a row), PR_CC 0x5B00 + the column,
  P_POSN 33 - it; a full line printed when the next character comes, ENTER prints the line (empty or not), the line
  under way printed at the report (P_POSN 33 after 0 OK and 9 STOP, kept after the others, as the original's);
  INVERSE and OVER, the comma, TAB, AT's column, block graphics and UDGs as on the screen.
- A line is a run of the printer: its rows at the printer's pace (the first 259,152 T-states, then 280,000 each, the
  last two 559,877, the motor's stop 25,041: the original ROM's on this printer), the interrupt off (FRAMES stands
  still), BREAK seen at every row: D BREAK - CONT repeats at the statement. The rows of a statement wait for its end
  (64 rows, 8 lines); a statement printing more stops, its rows go out, and it runs again from its start, what it
  printed passed over (scroll?'s way).
- COPY: the screen's upper 176 rows, one run. LLIST [n]: the program to stream 3, E_PPC n as LIST n's, its line with
  `>`.
- 128 BASIC and +3 BASIC send LPRINT, LLIST and COPY to their RS232 or Centronics printer, not there: the statement
  waits till BREAK, L BREAK into program (as the originals with nothing plugged in). 48 BASIC on the 128K and the +2
  prints on the ZX Printer.

## Printouts

The firmware takes the paper's rows (a ring of 256) and appends them to the current printout, a file of the library
([library.md](library.md), kind 8): `PRINTOUT n.PRN`, 32 bytes a row, the first row first, the leftmost dot bit 7, 1
a black dot. It writes once the printer has stood a second, or its ring is half full (the machine stands meanwhile);
the file written anew with its old rows read where they lie, as REC's tapes are; the toast `PRINTED: PRINTOUT 1.PRN`.
A new printout starts after 10 s without printing, or past 2,048 rows (64 KB). FILES lists it; its action row says SHOW
IT, and EDIT on it shows it: **the printout viewer**, the whole screen in the 128's menu's look (the file's name on the
black bar, its hints under the paper): the paper's rows one to a screen row (206 shown), its 256 dots narrowed to 240
pixels (a pixel black when any dot under it is), the paper grey (white 7) on white past its end; SELECT scrolls 8 rows a
click, ALGORITHM a page, GLO closes; at the foot where the view is (`1-206 OF 400`). The machine stands meanwhile; the
file is read where it lies in the flash and found again by its name at each pass. The install page's GET and the emulator page's give it as a PNG (`fw/web/zxprn.js`: 256 pixels wide, black
on white, a pixel a dot).

## Tests

`tests/zx` (`rom_host.c` printer): COPY's 176 rows equal to the screen's bytes, in the original's time; LPRINT's lines,
`;`, the comma, INVERSE (E mode's M: the key table had M and N the other way round, found by the printer's
comparison), OVER; ten lines in one statement (the queue refilled, the statement run again, the lines in order); LLIST
20 with its `>`; BREAK at a row (D, the report kept while BREAK is held: a key held at a report counts as seen, its
repeat after REPDEL, as the original's); 128 BASIC's LPRINT waiting, BREAK: L. `tests/emulator`: an LPRINT on the 48K
becomes PRINTOUT 1.PRN of 8 rows in the library, read back with SysEx 26, its PNG 8 rows high; FILES, EDIT on it: the
viewer, its 8 rows with the text's dots, GLO closes it (`emu-printout-view.png`).

## Later

- The +2A / +3's Centronics port (port 0FFD, 1FFD's strobe) and the 128's RS232 (the AY's port A) as a text printer:
  what programs send them kept as a file.
- The Alphacom 32 and the Timex printers (the ZX Printer's protocol).
