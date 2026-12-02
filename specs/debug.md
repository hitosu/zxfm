<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The debug build

FM-1_9089 answers the computer over SysEx, so it can be driven and read from a command line: `tools/fm1midi` (Windows,
its README). Every message is `F0 7D 50 54 5A cmd ... F7`, 7-bit bytes; every command is answered with the same head
and command.

| cmd | Sent | Does | Answer |
|---|---|---|---|
| 01 | | the state | a line of text: the model (on ZX/FM's own ROM, then ` ZX/FM ROM`), FRAME, PC, TAPE block / blocks, PLAYING (FAST) while its signal runs, TYPING, MUTED, REC (recording), TS (TurboSound on), DISK (a disk in drive A), MACRO name (a macro running), MAP name (the key map in use, when not BASE; these two last
before LCD, their names having spaces), LCD (frames drawn in the last second, the last draw's ms, the rows it sent; EVERY with 25's 1), FILES (the library's) and FREE (its KB), HALF US (the last half), MOST, LATE, CORE2's state, its last half's and its most us |
| 02 | | the toast | its words while one is up, else nothing |
| 10 | text | TYPE ([input.md](input.md)) the text, `\n` ENTER | |
| 11 | key, up | a Spectrum key (its number: half-row x 5 + bit) down (0) or up (1), held beside the panel's keys | |
| 12 | | RESET | |
| 13 | | AUTOLOAD | |
| 14 | m | the machine: 0 the 48K, 1 the 128K, 2 the +2, 3 the Pentagon, 4 the +2A / +3 (a reset) | the machine |
| 15 | | GLO tapped | |
| 16 | b, ms (2) | a button (`plat.h`'s order: OCT- OCT+ FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC) held ms (60 at least) | |
| 17 | k, n | a knob (SELECT ALGORITHM K1 K2 K3 K4 PRESETS) turned n clicks (7-bit two's complement) | |
| 18 | n, ms (2) | a note key (0 F3 .. 26 G5) held ms (60 at least) | |
| 19 | d | the joystick held: Kempston's bits (0 right, 1 left, 2 down, 3 up, 4 fire), made the joystick chosen in the menu (Kempston's port, or the keys of Sinclair 1 / 2, Cursor, QAOP); held until the next 19 | |
| 20 | kind, size (3), name | an upload begins, into the library ([library.md](library.md)); the kind's bit 6: into the library only (a tape not put in, a snapshot not loaded, a disk not started: `ADDED: NAME`; [interface.md](interface.md)); kind 1 a tape (`.tap`, `.tzx`), 2 a snapshot (`.sna`, `.z80`), 4 a disk (`.dsk`, `.trd`, `.scl`), 5 a key map (`.zxmap`: in use at once), 7 a machine's ROMs (`.rom`: a machine waiting for them starts; none known: refused, 3); size in 7-bit bytes, low first, 307 KB at most; its name (up to 96 characters, fitted to 32: [library.md](library.md); none: TAPE 7, SNAPSHOT 8, the upload's number), a file of that name replaced; the machine stands till it ends (or 3 s without a piece) | 0 ready, 1 refused, 2 no room |
| 21 | seq (2), data | a piece: 448 bytes packed 8 into 7 (low bits first), in order, written into the flash; a piece sent again is taken already | seq, 0 or 1 refused |
| 22 | | the upload ends: checked (a tape whole, a snapshot ZX/FM reads: neither is not put in, an old file of its name kept), the file whole (its header written), then the tape inserted, or the snapshot loaded (checked whole before the machine changes) | 0, or why not (1 cut short, 2 another machine, 3 not a snapshot / not a tape, 5 the flash failed, 9 no upload) |
| 25 | e | the LCD: 1 every row at every draw (to compare), 0 only the rows that changed (the default) | |
| 23 | i (2) | the library's file i, the newest first | i, kind, size (3), its name; past the last: i, 0, the KB free (2), the most one file can take (2) |
| 24 | i (2), name | the library's file i deleted; with a name, the file of that name wherever the list has it now (the tape goes out when it was its file) | 0, or 1 |
| 26 | f (2), i (2) | the library's file f (as 23 lists it) read back: piece i of its bytes (448 a piece) | i (2), more, the piece packed |
| 27 | | the library's layout (`-ZxLayout` draws it): every file's kind, first block (2) and blocks, in the list's order (the settings last), then the blocks in all (2) | that |
| 30 | i (2) | the frame read back: piece i of its 6,960 bytes (the picture's 6,912, the border's 24 lines above and 24 below), the frame taken at piece 0 | i, more, the piece packed |
| 32 | i (2) | the machine as a `.z80` (version 3, pages not coded): piece i; the machine stands from piece 0 to the last (or 3 s without a request) | i, more, the piece packed |
| 31 | i (2) | the LCD read back: piece i of its 115,200 bytes (240 x 240, RGB565 low byte first), the picture, the toast and the menu as they were at piece 0 | i, more, the piece packed |

## The tool

`tools/fm1midi/midi.ps1 -Port 'FM-1 ZX'` with: `-ZxState`, `-ZxType TEXT`, `-ZxReset`, `-ZxAuto`, `-ZxMachine 16|48|128|+2|pentagon|+3`,
`-ZxGlo`, `-ZxButton NAME [-Hold MS]`, `-ZxKnob NAME [-Clicks N]`, `-ZxNote N [-Hold MS]`, `-ZxSave FILE` (a `.z80`), `-ZxUpload FILE -Kind tap|snap|disk|map|rom [-Only]` (named after its file; `rom` the owner's ROMs; `-Only` into the library only), `-ZxFiles`, `-ZxDelete N`, `-ZxGet N [-Out FILE]` (file N's bytes, SysEx 26), `-ZxLayout` (the library's blocks, a character each), `-ZxRecord FILE [-Seconds N]` (the FM-1's USB audio into a WAV), `-ZxShot FILE` (the
frame; `tests/zx`'s live_host `--render FILE OUT.png` draws it), `-ZxLcd FILE` (`tools/lcd2png.py FILE OUT.png`); an
install is `-Step1 PKG.fwsc` on the running firmware, then `-Serve PKG.fwsc` on the update loader's port.
