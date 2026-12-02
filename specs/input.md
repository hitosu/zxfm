<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Input

The FM-1's controls as BASE, the built-in key map, has them ([maps.md](maps.md): the maps' text, other maps from the
library, KEYS > MAP).

## The note keys: the pages

PRESETS turns the note keys' pages: **GAME** (at power-on), **JOYSTICK**, then the keyboard's four rows (TYPING
ROWS). **A page change shows the keys' picture** over the picture's foot till a note key, a button or a knob (PRESETS aside: the next page) is used, whether it has a job or not: the page's name, then the FM-1's 27
keys as they lie (16 white, 11 black), each with what it is on that page (two characters one above the other: CS CAPS
SHIFT, SS SYMBOL SHIFT, EN ENTER, SP SPACE, DL DELETE, BK BREAK; < v ^ > a direction, F fire), the keys held lit. A key
is held while it is held; any number at once. A note key's LED is lit while it is down.

The keys by ID, 01-27 from the left (F3 to G5, the black keys among them):

```
   [ 02 ][ 04 ][ 06 ]      [ 09 ][ 11 ]      [ 14 ][ 16 ][ 18 ]      [ 21 ][ 23 ]      [ 26 ]
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| 01  | 03  | 05  | 07  | 08  | 10  | 12  | 13  | 15  | 17  | 19  | 20  | 22  | 24  | 25  | 27  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
```

**GAME** (keys only: QAOP for the right hand, the cursor keys in the middle, the usual action keys for the left):

```
   [ M  ][ X  ][ SS ]      [    ][ ^  ]      [    ][    ][    ]      [    ][ Q  ]      [ EN ]
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
| SP  |  Z  |     |     |  <  |  <  |  v  |  >  |  >  |     |     |  O  |  O  |  A  |  P  |  P  |
+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+-----+
```

| ID | | ID | | ID | |
|---|---|---|---|---|---|
| 01 | SPACE | 08, 10 | cursor left (CAPS SHIFT + 5) | 20, 22 | O |
| 02 | M | 11 | cursor up (CAPS SHIFT + 7) | 23 | Q |
| 03 | Z | 12 | cursor down (CAPS SHIFT + 6) | 24 | A |
| 04 | X | 13, 15 | cursor right (CAPS SHIFT + 8) | 25, 27 | P |
| 06 | SYMBOL SHIFT | | | 26 | ENTER |

The others do nothing on it.

**JOYSTICK** (GAME's places for the joystick): the right hand's QAOP places are the joystick's directions (20, 22
left; 23 up; 24 down; 25, 27 right), every key GAME uses left of them is fire (01-04, 06, 08, 10-13, 15), ENTER on
26. The joystick it is, in the menu (its JOYSTICK row): **KEMPSTON** (its port, 31; the default), **SINCLAIR 1** (6
left, 7 right, 8 down, 9 up, 0 fire), **SINCLAIR 2** (1 left, 2 right, 3 down, 4 up, 5 fire), **CURSOR** (5 left, 6
down, 7 up, 8 right, 0 fire) or **QAOP SPACE** (O left, P right, A down, Q up, SPACE fire); the page's name says which.

**TYPING ROWS** (four pages): the keyboard's rows on the ten lowest white keys, a row a page; on the four the black and
the upper keys are the same.

| Key | Page 1 | Page 2 | Page 3 | Page 4 |
|---|---|---|---|---|
| F3 G3 A3 B3 C4 D4 E4 F4 G4 A4 | 1 2 3 4 5 6 7 8 9 0 | Q W E R T Y U I O P | A S D F G H J K L ENTER | CAPS SHIFT Z X C V B N M SYMBOL SHIFT SPACE |

| Key | Every rows page |
|---|---|
| F#3 | CAPS SHIFT |
| G#3 | SYMBOL SHIFT |
| B4 | ENTER |
| C5 | SPACE |
| D5 | DELETE (CAPS SHIFT + 0) |
| E5 | BREAK (CAPS SHIFT + SPACE) |

## The buttons

| Button | Tap | Hold |
|---|---|---|
| GLO | the menu, opened (on its release) or closed (in a submenu: back) | 500 ms: the MAPS screen ([maps.md](maps.md#the-maps-screen)) |
| EDIT | in the menu: runs the action picked; in the TAPE overlay: AUTOLOAD from the block picked | |
| SAVE | save the machine into the current snapshot slot ([snapshots.md](snapshots.md)) | 500 ms: the SNAPSHOT overlay, SAVE mode |
| SEL | the Spectrum's ENTER (held while held) | |
| OCT+ | the Spectrum's ENTER, as SEL | |
| OCT- | the Spectrum's BREAK (CAPS SHIFT + SPACE, held while held); held at power-on the FM-1's update mode, before ZX/FM runs | |
| ARP | load the current snapshot slot | 500 ms: the SNAPSHOT overlay, LOAD mode |
| PLAY | the TAPE overlay ([below](#the-tape-overlay)); in it, the tape put in at the block picked | |
| REC | in the menu: a submenu opened; else a recording started or stopped: 48 BASIC's SAVE into a new tape file of the library ([tapes.md](tapes.md#writing-rec)) | |
| HOME | | 2 s: RESET (a toast "HOLD HOME: RESET" from 0.4 s, so a touch does nothing) |
| PRESETS (knob) | a click: the note keys' next page (left: the one before), the keys' picture | |
| SELECT (knob) | outside the menu and the overlays: the cursor up and down, as K4 | |
| K3 (knob) | a click: the cursor left (left) or right (right), a press each; from the third quick click in a row it is held (the computer repeats it) till the clicks stop ([maps.md](maps.md): STEP REPEAT 3) | |
| K4 (knob) | the same with the cursor up (left) and down (right) | |

The others do nothing yet. The lights: [the menu's](#the-menu) last paragraph. OCT- held at power-on is the device's update mode, before ZX/FM runs ([device.md](device.md)).

## The menu

**GLO** opens it, at its top on the row picked last there, and closes it. **SELECT** picks a row; **K1** or
**ALGORITHM** (the two alike) change a value row's value at once, a step a click, stopping at both ends; **EDIT** runs
an action row (the menu closes, but for DELETE); **REC** opens a submenu (a row with `>` at its right), and **GLO**
goes back from it to the row it came from. Eight rows show at once (a longer list scrolls: ^ and v in the title).
Three hint lines at its foot say so (SELECT ROW, K1/ALG VALUE, EDIT RUN / LOAD / PICK, REC OPEN, GLO CLOSE or BACK),
those that do nothing on the row picked dimmed ([screen.md](screen.md)). K1 or ALGORITHM turned on an action says EDIT
RUNS IT, on a submenu REC OPENS IT.

**What is a value and what a list:** a value row is a short setting, harmless and seen at once (JOYSTICK, OUTPUT, FIT
...). A choice that resets (the machine) or of many (the files, the maps) is a list instead: a row each, the one in use
marked IN USE, the list opening on it, EDIT taking the row picked. The top is an index of submenus only.

| Row | |
|---|---|
| FILES `>` | the library's files, a row each by name, the newest first (NO FILES when it is empty); on a file **EDIT** loads it (a tape put in and AUTOLOADed, a snapshot loaded, a disk put in drive A and the +2A / +3 started with it, [disks.md](disks.md); a map in use), **REC** opens its own actions, its name the title: **AUTOLOAD** / **LOAD** / **START THE +3 WITH IT** / **USE** (EDIT, as its kind is) and **DELETE** (EDIT: deleted, back to the files, the menu open) ([library.md](library.md)) |
| TAPE `>` | **AUTOLOAD** (EDIT) [below](#type); **TAPES AND BLOCKS** (EDIT): the TAPE overlay, as PLAY opens it; **TAPE TO ITS START** (EDIT); **TAPE SIGNAL**: STOPPED / PLAYING (the signal started or stopped by hand, for a loader AUTO PLAY does not see: it runs then till stopped; with no tape in, NO TAPE IN); **TAPE LOADS**: INSTANT / REAL / REAL+SOUND (the tape heard, at its own speed); **RECORDING**: OFF / ON (REC's job: 48 BASIC's SAVE into a new tape) ([tapes.md](tapes.md)) |
| DISK `>` | **EJECT THE DISK** (EDIT); **NEW DISK** (EDIT: a blank +3 disk made and put in, [disks.md](disks.md)) |
| SNAPSHOTS `>` | **SAVE** (EDIT: the machine into the current slot, as SAVE's tap); **LOAD** (EDIT: the current slot, as ARP's tap); **SLOT**: 1-8, the current one; **ALL SLOTS** (EDIT): the SNAPSHOT overlay ([snapshots.md](snapshots.md)) |
| MACHINE `>` | the machines, a row each: 16K, 48K, 128K, +2, PENTAGON, +2A/+3 (EDIT: that machine started, a reset; [machines.md](machines.md)); then **RESET** (EDIT), **NMI** (EDIT), **FAST**: OFF / ON (the machine as fast as it goes, silent), **SPEED**: 50% / 75% / 100% / 125% / 150% / 200% (the machine's time a half as that share of its own, its sound and the tape's signal with it, faster and higher or slower and lower, as on a Spectrum of another clock; kept with the settings, 100% at first), **PAUSE**: OFF / ON (the machine stands, the menu closed), **ZX PRINTER**: ON / OFF (the ZX Printer on the 16K, 48K, 128K and +2's edge connector, kept with the settings: [printer.md](printer.md)); then the ROMs' two, **OWNER'S ROMS** and **ZX/FM'S ROM** (EDIT: the machines run on that, a reset, kept with the settings; the one running IN USE, the owner's NOT SENT when the machine's are not in the library: it runs ZX/FM's) |
| KEYS `>` | **MAP** `>`: the key maps, a row each, BASE and the library's ([maps.md](maps.md)), EDIT puts the one picked in use; **JOYSTICK**: the JOYSTICK page's joystick (the maps' JOY, the page's / gamepad's): KEMPSTON, SINCLAIR 1, SINCLAIR 2, CURSOR, QAOP SPACE; **MAPS** (EDIT): the MAPS screen; **MACROS** `>`: RECORD, then the macros recorded, EDIT plays one, REC its PLAY, GIVE IT A KEY, DELETE ([maps.md](maps.md#macros-recorded-on-the-fm-1)) |
| SOUND `>` | **OUTPUT**: MONO / STEREO ABC / STEREO ACB / MUTED; **CHIP**: AY-3-8912 / YM2149; **TURBOSOUND**: OFF / ON, a second AY ([sound.md](sound.md)) |
| SCREEN `>` | **FIT**: FIT / STRETCH / CROP / ZOOM / BORDER; **FILTER**: AVERAGE / NEAREST / SHARP; **AFTERGLOW**: OFF / 15% / 25% / 50% / 75% (50% at power-on); **PALETTE**: SPECTRUM / GREYSCALE / GREEN / AMBER ([screen.md](screen.md)) |

Every function a key map can give an input has its row, so none is lost when a map takes its button for something
else (MUTE is OUTPUT's MUTED; PAGE and LAYER are the maps' own).

The machine stands while the menu is open (its sound silent), and goes on when it closes. **The options are kept:**
when the menu closes with one changed, the MACHINE, the MAP, JOYSTICK, OUTPUT, CHIP, TURBOSOUND, TAPE LOADS, FIT,
FILTER, AFTERGLOW and PALETTE are written to the library (a file of its own, not listed: [library.md](library.md)), and
the next power-on starts with them (the machine first: a reset).

**The lights:** with the menu or an overlay open, exactly the buttons that do something there are lit (GLO always: back
or closed; the note keys dark): in the menu EDIT on an action, REC on a submenu; in the TAPE overlay PLAY, EDIT, SEL;
in the SNAPSHOT overlay EDIT and the mode's SAVE / ARP (both in DELETE); on the MAPS screen GLO alone. Else: the buttons
the key map gives SAVE's and LOAD's jobs (BASE: SAVE and ARP) dim while the current slot holds a snapshot, PLAY dim with a tape in (blinking while its signal plays), REC while
recording, GLO dim, a note key while it is down; while the keys' picture shows, the note keys with a job on the page
dim. `tests/emulator`: the menu's lights on a submenu and on an action.

## The TAPE overlay

**PLAY** opens it (a tape whose signal runs is stopped where it is first), as the menu's TAPE > TAPES AND BLOCKS
does: the library's tapes, the one in first, then the others, the newest first ([library.md](library.md)); its title
the tape's name and which of how many; its rows the tape's blocks with data, numbered, each its line from the tape
(`Program: name`, `Bytes: name` from a header, `data 6912`, `turbo 1234`, ...), `>` at the one the tape stands
at: the block its signal plays (its leader or its data), with how far into it at the line's end (`42%`), else the next
it plays (between blocks, as INSTANT leaves it); the overlay opens on it. **SELECT** picks the tape, **ALGORITHM** or **K1** the block (eight show; the list scrolls). **PLAY** loads that tape
from that block: with a loader waiting (48 BASIC's LD-BYTES, a loader's edge loop, the signal running) it is put in
there, no reset (on the block the tape stands at, the signal goes on from the very pulse: `THE LOAD GOES ON`); with the
machine idle in BASIC's editor or the 128's menu (its PC in ROM, FLAGS' bit 7 clear: no program running) it is
AUTOLOADed from there; with a program running, it is put in there, no reset, for the program's next load (AUTO PLAY
starts the signal when a loader reads, INSTANT gives it to the ROM's loader first; the toast `AT 7: Bytes: name`). **EDIT** puts
it in and AUTOLOADs from that block. **SEL** is FAST FORWARD, with no reset: TAPE LOADS made INSTANT (the menu says
so); on the block the tape stands at (the one picked when the overlay opens), the ROM's loader waiting for its block
takes it at once (its LD-BYTES started again where INSTANT takes it: the tape searched at once), any other loader gets
the signal from the very pulse it stood at, FAST and silent (toast `FAST FORWARD`); on another block, the tape put in
there as PLAY does. **GLO** closes it, a signal it stopped going on from the very pulse. The machine stands while it is open. Three hint lines say so
(SELECT TAPE, ALG BLOCK, PLAY LOAD, EDIT AUTOLOAD, GLO CLOSE, SEL FAST FORWARD).

## TYPE

Text typed into the machine in its own time (the debug build's SysEx, AUTOLOAD), a key held 2 frames and let go 2
frames, as the machine's editor reads it:
- **The 48K's editor** (48 BASIC, on either model): its mode is read before each key from its system variables (FLAGS
  bit 3 clear: K mode; MODE 1: E mode; FLAGS2 bit 3: CAPS LOCK). A keyword at a statement's start is its key in K mode
  (PRINT: P), THEN, TO, AND and the other red words their SYMBOL SHIFT keys, the words under the keys through E mode
  (CAPS SHIFT + SYMBOL SHIFT first), and anything else character by character; a string's contents as they are
  (capitals with CAPS SHIFT). After a key the same key again waits 5 more frames; after ENTER the next key waits for K
  mode (5 frames at least, 100 at most).
- **The 128K's editor** (a 128K whose paging is not locked: 128 BASIC, the menu): letters as they are (the editor
  makes the keywords itself); after ENTER 60 frames.
- **On both,** the next key waits while FLAGS bit 5 says the editor has not taken the last one yet: 25 frames at most (a
  long line, reprinted at each key, is slower to take them; `tests/zx`: a 181-character line whole), 150 after a TYPE's
  first key and the first after ENTER (over a report the 128K's editor clears the screen and draws it again before it
  takes that key: 24 frames with nothing listed; `tests/zx`: PRINT typed right after a command, over a listing too).
- `\n` is ENTER; `\x01` waits 10 frames with no key.

**AUTOLOAD:** a reset (typing into a program that runs would do what that program does with keys) and the tape back to
its start; then the 48K: 90 frames for the ROM to start, `LOAD ""` and ENTER typed; the 128K: 80 frames for its menu,
then ENTER (Tape Loader, the menu's first item). With no tape in, the library's newest tape goes in first
([library.md](library.md)); with none there, the toast says so. A tape for the 128K on the 16K / 48K: the toast
`THIS TAPE NEEDS A 128K` instead ([tapes.md](tapes.md)).

## Later (the design)

Every function on the menu,
a USB keyboard, the page as a keyboard.
