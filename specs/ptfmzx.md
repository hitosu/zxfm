<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# PT/FM/ZX: a small AY tracker for the 128K

The design and its record: [proposals/202612011013-ptfmzx.md](proposals/202612011013-ptfmzx.md).

A tracker that runs on the Spectrum 128K itself (any Spectrum with paging at 7FFD and an AY at FFFD / BFFD), written
from scratch in Z80 and assembled by `tools/zxasm.py`. One song at a time, three tracks (the AY's three tone channels)
or six on TurboSound's two AYs, songs saved and loaded on tape. Its player is a separate piece of code that other programs include (ZX/FM's demo plays
its song with it). On the FM-1 a key map of its own makes the note keys play notes and the knobs change values.

No samples, no ornaments separate from instruments.

## Parts

| Path | What |
|---|---|
| `programs/ptfmzx/player.asm` | the player: `PFZ_INIT` (HL the song), `PFZ_PLAY` (once a frame), `PFZ_SETPOS` (A a position), `PFZ_MUTE` (both chips' volumes with six tracks); each uses AF BC DE HL IX, never the alternate set, IY kept |
| `programs/ptfmzx/song.asm` | the song as the editor keeps it, unpacked; `SM_CLEAR`, `SM_PACK` (to the binary form), `SM_UNPACK` |
| `programs/ptfmzx/tracker.asm` | the editor |
| `programs/ptfmzx/build.py` | the tape `PTFMZX.TAP`: a BASIC loader, then one block from 6000 (the song it starts with, then from 8000 the editor, the player and ZX/FM's 8 x 8 font) |
| `programs/ptfmzx/PTFMZX.zxmap` | the FM-1's map while the tape is in ([maps.md](maps.md), a program's own map) |
| `programs/ptfmzx/songs/` | the songs in the text form (the demo's song among them) |
| `tools/ptfmzx.py` | the text form compiled to `.pfz` (or onto a tape as a CODE block at 6000, named after the song); the reference player: each frame's AY registers |

`programs/build.py --dist` puts `PTFMZX.TAP`, `PTFMZX.ZXMAP` and `PTFMZX-DEMO-SONG.TAP` (the demo's song on a tape, for
SYM + L) into `dist/programs/`.

## The song

Notes C-1 to B-8 (96; A-4 440 Hz on the 128K's AY clock, 1,773,400 Hz). A song has a name (16 characters), 3 or 6
tracks, a speed
(frames a row, 1-31), an order list (1-128 positions, a loop position), up to 64 patterns of 1-64 rows, and up to 31
instruments of 1-64 steps. The editor keeps 16 patterns (8 with six tracks) and 32 steps an instrument; a song loaded
with more loses the rest.

**A pattern** holds, for each track and row, a note (or nothing, or OFF), an instrument (1-31, or nothing: the last
one stays), a volume (0-F, or nothing: F at a note with an instrument) and one command with a byte:

| Command | Meaning |
|---|---|
| 0xy | arpeggio: the note, +x, +y semitones, a frame each |
| 1xx | slide up xx a frame (the tone period lowered by xx) |
| 2xx | slide down xx a frame |
| 3xx | glide to the note at xx a frame (the note given does not restart the instrument) |
| 4xy | vibrato: speed x, depth y |
| 8xx | the hardware envelope's shape (low 4 bits) and the envelope on for this track |
| 9xx | the envelope's period, its high byte (low byte 0) |
| Fxx | speed xx |

**An instrument** is a list of steps, one a frame, with a loop step (or none: the last step holds). Each step: volume
0-15, tone on / off, noise on / off, the buzz on / off, noise period 0-31, a semitone offset (-48..+47) and a fine
offset to the tone period (-128..127). The buzz puts the track on the hardware envelope, its period the note's / 16,
a saw restarted at the note's first step.

The volume heard: the step's volume times the row's volume / 15, rounded down. OFF ends the note (volume 0). The
noise period is the AY's one register: the last track (C, then B, then A) whose step has noise on sets it.

The player writes R0-R12 every frame, R13 only when a command or the buzz sets it. Three tracks write no chip select.

**Six tracks (TurboSound):** tracks A-C play on the first AY, D-F on the second, each chip with its own noise period,
envelope (8xx, 9xx, the buzz) and mixer as above, the speed and the rows shared. Each frame the player picks the second
chip (0xFE to FFFD), writes its registers, then picks the first (0xFF) and writes its own, leaving the first picked.
PLAY takes at most about 22,300 T-states (three tracks: about 9,300). On a machine without TurboSound, D-F's writes go
to the one AY first and A-C's then overwrite them: A-C are heard (a shape D-F's 8xx or buzz writes to R13 reaches it
too).

## The binary form (.pfz)

All words little-endian, offsets from the song's start.

    0  "PFZ" 1                         magic and version
    4  tracks (3 or 6)
    5  speed
    6  order length, loop position
    8  word: the order list's offset (a byte a position: a pattern's number)
    10 word: the patterns' table (a word a pattern: its offset)
    12 word: the instruments' table (a word an instrument, 1-31: its offset)
    14 the song's name, 16 bytes (spaces after)

A pattern: its rows (1-64), then each track's stream. A stream holds, row by row:

| Byte | Meaning |
|---|---|
| 00-5F | a note (C-1 + n); ends the track's row |
| 60 | OFF; ends the row |
| 61-7F | instrument 1-31 (then more for this row) |
| 80-8F | volume 0-F (then more) |
| 90-9F | command 0-F, then its byte (then more) |
| A0-DF | 1-64 rows with nothing more (ends this row and skips the rest) |

With six tracks a pattern has six streams (A-F). An instrument: its steps (1-64), its loop step (FF: none), then 4 bytes a step: volume (bits 0-3) with tone off (bit
4), noise on (bit 5) and the buzz (bit 6); the noise period; the semitone offset (signed); the fine offset (signed).

## The editor

The 128K's screen, 32 columns of ZX/FM's 8 x 8 font. The top two lines: the song (its name, PLAY / STOP, the position
and its pattern, the speed, the octave, the instrument), then the tracks' titles with the step (`STEP n`) beside C's.
The bottom two: the keys, or once the last thing done (`TRACK COPIED`, `PASTED`, `SAVED`, `NOT LOADED`, `SONG TOO
BIG TO PLAY OR SAVE`...). Between them a page of the pattern's rows, the three tracks side by side; the page flips when
the cursor leaves it, and while the song plays the cursor and the page follow it. A cell is nine characters
(`C-401F310`: note, instrument, volume, command and its byte) told apart by their colours (white, cyan, green, magenta,
yellow); the cursor's row on blue, the beats bright, the cursor's field black on white.

A note entered while nothing plays is heard on its track's channel, its volume from 15 down a step a frame.

**The pattern's page** (SYMBOL SHIFT is SYM):

| Keys | |
|---|---|
| Z-M, Q-P | notes: two octaves from the octave shown, as a piano's keys (S D G H J, 2 3 5 6 7 9 0 the sharps) |
| 1 | OFF |
| 0-9, A-F | the other fields' values (hex) |
| CAPS SHIFT + 5 6 7 8 | the cursor |
| CAPS SHIFT + 0 | the field cleared |
| SPACE | the song from the cursor's position, or stop |
| ENTER | the cursor's pattern again and again |
| SYM + Z / X | the octave |
| SYM + C / V | the instrument |
| SYM + W / E | the speed |
| SYM + O / P | the position |
| SYM + J / K | the position's pattern |
| SYM + N | a position after this one (its pattern the next free) |
| SYM + M | this position out |
| SYM + I | the order loops here |
| SYM + D / F | the step: 0-15 rows an entry moves the cursor on (1 at the start), round the pattern; the cursor keys still move one |
| SYM + B | the mark at the cursor's row (again on its row: cleared) |
| SYM + G | the cursor's track copied: all the pattern's rows, or with a mark the rows from it to the cursor (the mark then gone) |
| SYM + H | the pattern copied |
| SYM + Y | the cursor's track cut (copied, then cleared; a mark as for G) |
| SYM + U | pasted: a track into the cursor's track (as many rows as both have; marked rows from the cursor's row on), a pattern over this one (its rows too) |
| SYM + 1 | undo: the pattern as it was before its last change (with six tracks the half the cursor is in; a six-track pattern's paste has none); again: the change again |
| SYM + Q | a row inserted in the cursor's track at its row (the rest down, the last lost) |
| SYM + A | the cursor's track's row out (the rest up, the last blank) |
| SYM + R | 3 or 6 tracks (the song stops). To six: refused while the order names patterns 8-15 (`PATTERNS 8-15 IN THE ORDER`), else patterns 8-15's cells become D-F of patterns 0-7. To three: D-F become patterns 8-15, each with its pattern's rows. Either way nothing is lost |
| SYM + T | the instrument's page |
| SYM + S | SAVE: the song packed onto tape, a CODE block at 6000 named after the song (its first 10 characters) |
| SYM + L | LOAD: the tape's next CODE block, at most 7,936 bytes; a song (`PFZ` first) or `NOT LOADED` |

Keys held repeat after 16 frames, then every 3.

**Six tracks on the screen:** three tracks are shown at a time, A-C or D-F, the ones the cursor is in (the titles say
which); the cursor moves on from C's last field to D's first. A note entered on D-F is heard on the second chip. A
pattern copied with six tracks holds D-F too, pasted into a six-track song.

**The instrument's page:** the instrument's steps, a row each (`ST V T N B NP SEM FINE`: the step, volume, tone, noise,
the buzz, noise period, semitones, fine). 0-F the values (0 / 1 for tone, noise and the buzz), SYM + J / K a field's
value down / up, SYM + I the loop step here, SYM + C / V the instrument, SYM + T back to the pattern. A step past the
last is made as a copy of it; an instrument without steps gets one (volume 15, tone).

## On the FM-1

`PTFMZX.ZXMAP` (its parent BASE):

| Input | |
|---|---|
| keys C4-G5 | the piano: Z S X D C V G B H N J M, then Q 2 W 3 E R 5 T |
| F3 / G3 | OFF / the field cleared |
| A3 / B3 | a row inserted / taken out (SYM + Q / A) |
| F#3 / G#3 | the mark / undo (SYM + B / 1) |
| PLAY | SPACE |
| SEL | BASE's ENTER: the pattern again and again |
| OCT- / OCT+ | the octave |
| ENV | the instrument's page |
| FX | the order's loop here (on the instrument's page its loop step) |
| LFO | tap: a new position; held: 3 or 6 tracks |
| SEQ / EDIT | LOAD / SAVE (REC first, to keep it on a tape) |
| ARP | tap: the track copied; held: the pattern copied; two taps: the track cut |
| HOME | tap: pasted; held 2 s: RESET (BASE's) |
| SELECT / K1 | the cursor's row / field |
| K2 / K3 / K4 | the instrument / the position / the position's pattern (on the instrument's page the field's value) |
| ALG | the speed |
| PRESETS | the step |

## Tests

`tests/zx/ptfmzx_host.c` (in `tests/zx/run.sh`): the Z80 player run on ZX/FM's Z80 core frame by frame against
`tools/ptfmzx.py`'s registers, for the test song and every song in `programs/ptfmzx/songs`; `SM_PACK` / `SM_UNPACK`
back to the same bytes. `tests/zx/prog_host.c`: the tape loaded on ZX/FM's own 128K; SPACE plays and stops; Q enters
C-5 with the instrument; SYM + L loads a song's tape; SYM + G and U paste track A into B; the step (2 rows an entry);
a row inserted and taken out again; a six-track song loaded (`tests/zx/ptfmzx_test6.txt`, also played against the
reference on both chips), a note on D heard on the second chip, the song sounding there, SYM + R to three tracks and
back with D-F kept; A's rows 2-4 marked, copied and pasted at B's row 10, undone, done again.

## Later

- More than one step of undo; a marked range across tracks.
- A 48K with an AY interface; the +3's disk.
