<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Key maps

One engine for the FM-1's inputs (`fw/core/zx/zxmap.h`): the 27 note keys, the buttons and the 7 knobs, each a line of
a **map** saying what it does: a Spectrum key, a joystick's direction, a function of ZX/FM, a page or a layer. Maps are
text. **BASE** is built in (`fw/core/zx/zxmap_base.h`: the buttons, the knobs, and the note keys' pages GAME,
JOYSTICK and the keyboard's four rows: [input.md](input.md)); the library's `.zxmap` files add maps or replace one
of BASE's by its name. **GLO is not in the maps:** it always opens the menu.

**The map in use:** BASE at first; GLO's **KEYS > MAP** lists the maps, EDIT putting the one picked in use (BASE, then the maps of the library's files
that can be in use: those with pages of their own or a parent's, as `PARENT BASE` gives; BASE's page maps and a map
with no parent cannot); a `.zxmap` uploaded, or taken from FILES (EDIT), is in use at once (the first such map it defines;
but an uploaded map named as a tape, disk or snapshot in the library is that program's own: it is not chosen, only in
use while its program is in, and a choice of it made before goes back to BASE;
the toast `MAP: NAME`, or `MAP LINE 3: NOT AN INPUT` when a line of it was refused). It is kept with GLO's options
(the settings' pairs 0x40 + i, its name's characters: [library.md](library.md); an upload's at once) and found by its
name at the next start; gone from the library, BASE. The state line says `MAP NAME` while it is not BASE; the keys' picture's title begins
with its name (`TEST KEYS: GAME`).

**A program's own map:** a map that can be in use named as the program in (its tape's name, else its disk's, else the
snapshot's loaded last with neither in, the extension dropped:
`MAP THE_LAST` for `THE_LAST.TAP`) is in use while that program is in (the toast `MAP: THE_LAST`); another program
in, or none, the map chosen again. A tape put in while a program runs, with no reset (the TAPE overlay's PLAY: a
song for a tracker, a game's side B), leaves that program the one in: its map stays in use till AUTOLOAD, a reset, a
snapshot or an upload brings another (`tests/emulator`: the demo running, another tape in, its map kept). A reset (RESET, a machine picked) puts the program's map away while its program
stays in: the map chosen is in use till a tape is put in (the same one too), AUTOLOAD runs or the program's map is
sent again. The settings keep the map
chosen, not the program's. A map chosen before a file of its name came (a tape, a disk, a snapshot) is that program's
own from then: the choice goes back to BASE (`tests/emulator`). `tests/emulator`: a map
ZXFM-DEMO uploaded (chosen), BASE chosen in the menu, another tape in (BASE), the demo tape back (ZXFM-DEMO), the
map's file deleted (BASE).

## The text

A line a thing; words split by spaces, `"..."` one word; a line starting with `#` a comment; any case.

| Line | |
|---|---|
| `MAP name` | a map begins (the rest of the line its name, 23 characters at most); its lines follow it |
| `PARENT name` | the map takes every input it does not name itself from that one (and its parents) |
| `TITLE text` | the keys' picture's title on its page (else its name) |
| `PAGES name ...` | the note keys' pages, turned by PAGE+ / PAGE- (8 at most); the first at the start |
| `INPUT [KIND] ACTION ...` | what an input does |

**Inputs:** the note keys by their IDs **01-27** from the left (F3 to G5; also by their names F3, F#3 ... G5), the
buttons **OCT- OCT+ FX SEL ENV LFO EDIT HOME SAVE ARP SEQ PLAY REC** (GLO the menu's), the knobs **SELECT ALG K1 K2
K3 K4 PRESETS** (a knob's line is KNOB or NONE); two keys or buttons joined by `+` (`05+07`) for a COMBO (an input
may be in several).

**Kinds** (times: a hold 500 ms, a long hold 2 s, a double tap's second within 250 ms, a combo's partner within 50
ms; a tap's key held 60 ms):

| Line | |
|---|---|
| `01 KEY Q` (`PRESS`) | held while held; a function at the press. `PRESS a HOLD b`: b added at 500 ms (fire, then more); `LONG c` at 2 s |
| `SAVE TAP a HOLD b LONG c DOUBLE d` | let go before 500 ms: a (a key for a moment); held: b; 2 s: c; two taps: d (a single tap then waits 250 ms). Any clause may be left out (`HOME LONG RESET`) |
| `02 TOGGLE KEY Y` | a press latches it, the next lets it go |
| `03 REPEAT 10 KEMPSTON FIRE` | pressed and let go at a rate while held (1-50 a second; 10); a function fired at that rate |
| `K1 KNOB JOY LEFT JOY RIGHT [PULSE 100 \| LEVER \| MOTION 150 \| STEP [REPEAT n]]` | a knob's left and right turns: a function a click; a key or a direction PULSE held ms a click (the clicks adding up), LEVER held from a click till a click back, MOTION held while turning (ms after the last click), STEP a press a click (40 ms down, then 100 ms up, so the computer takes each as a new press: measured on 48 BASIC's and 128 BASIC's editors, either ROM, which take a press 85 ms after the last at the soonest; the clicks queued, 16 at most). **REPEAT n** (2-99): from the n-th quick click in a row (each within 150 ms of the one before) the clicks are a repeat, not presses: the n-th's press (after those waiting) is held till 150 ms after the last click, so the computer repeats the key itself (48 BASIC after 0.7 s, then 10 a second). A click the other way drops what the first way had waiting |
| `K1 MOUSE X 2`, `K2 MOUSE Y -2` | the knob moves the mouse (a Kempston's, or an AMX's with `MOUSE AMX`): its X (or Y) count changes by the step (1-64, either sign) a click |
| `05+07 COMBO KEY BREAK` | both within 50 ms: its action while both are held (each alone waits that long, then does its own) |
| `09 DUAL KEY ENTER KEY CAPS` | a tap: the first; held with another input, or past 500 ms: the second (a shift, a layer) |
| `16 ONESHOT KEY SYM` | that key goes with the next key pressed, only |
| `01 NONE` | nothing (its parent's line taken away) |

**Actions:**

| Action | |
|---|---|
| `KEY k`, `KEY CAPS+5` | the Spectrum's keys, three at most: A-Z, 0-9, ENTER, SPACE, CAPS (CS), SYM (SS, SYMBOL); CAPS SHIFT with a key: LEFT, DOWN, UP, RIGHT (5-8), DELETE (0), BREAK (SPACE), EDIT (1), CAPSLOCK (2), TRUEVIDEO (3), INVVIDEO (4), GRAPH (9), EXTEND (SYMBOL SHIFT) |
| `JOY d` | the menu's joystick (KEYS > JOYSTICK): d LEFT, RIGHT, UP, DOWN or FIRE |
| `KEMPSTON d`, `SINCLAIR1 d`, `SINCLAIR2 d`, `CURSOR d`, `QAOP d` | that joystick, whatever the menu says |
| `MOUSE LEFT`, `MOUSE RIGHT`, `MOUSE MIDDLE` | the mouse's button (a Kempston has no middle one; an AMX's EXECUTE, CANCEL and MOVE) |
| `PAGE name`, `PAGE+`, `PAGE-` | the note keys' page: that one, the next, the one before (the keys' picture shown) |
| `LAYER name` | that map over the rest while held (or latched, with TOGGLE) |
| a function | MENU, TAPE (the TAPE overlay), REC, FAST (the machine as fast as it goes, silent, till the next), SAVE, LOAD (the current snapshot slot), SAVE-SLOTS, LOAD-SLOTS (the SNAPSHOT overlay in that mode), SLOT+, SLOT- (the current slot; a toast names it), PAUSE, RESET, NMI, MUTE, AUTOLOAD, PAN-, PAN+ (CROP's and ZOOM's pan, [screen.md](screen.md)) |

**Macros:** a map file's `MACRO name` block, its steps on the lines after it (indented or not) till the next MAP or
MACRO; a map's line runs it with the action `MACRO name` (`"..."` for a name with spaces): pressed, it runs once
(pressed again while it runs, it stops; the toast `MACRO: NAME`, the state line's `MACRO NAME` while it runs);
`REPEAT MACRO name` runs it again and again while held. The steps run in the machine's time, counted in its frames
(the machine standing, a macro waits):

| Step | |
|---|---|
| `TYPE text` | the text typed as TYPE types it ([input.md](input.md#type): the 48K's keywords by its editor's mode, the 128K's letter by letter), the rest of the line as written, quotes too (`TYPE LOAD ""`); the next step when it is typed |
| `KEY k [frames]` | the keys held (2 frames, or the frames given), then 2 frames let go |
| `WAIT frames` | (1-3000) |
| `KEMPSTON UP [frames]`, `JOY FIRE 6` ... | a joystick's direction held (2 frames, or those given) |
| a function, `PAGE ...` | done at once (`TAPE`, `RESET`, `AUTOLOAD` ...) |

```
MACRO LOAD TAPE
  TYPE LOAD ""
  KEY ENTER
MAP MINE
PARENT BASE
OCT+ MACRO "LOAD TAPE"
```

At most 16 macros, 256 steps, 2 KB of TYPE's text. `tests/emulator`: `01 MACRO "BORDER RED"` (TYPE BORDER 2, KEY
ENTER) on the 48K: the border red; on the FM-1 (2026-11-25) the same.

**Macros recorded on the FM-1** (GLO > KEYS > MACROS): **RECORD** (EDIT) closes the menu and records, the machine going
on, the toast `RECORDING MACRO 1: GLO STOPS` kept up meanwhile: the Spectrum's keys as the machine gets them from the
inputs (the map's keys, a joystick made of keys, the computer's; not TYPE's, a macro's own or the Kempston joystick and
mouse), each change at its frame. A set of keys held is a `KEY` step for its frames (3 keys at most, the shifts
first), a pause between two a `WAIT` (the KEY's own 2 frames let go counted in it), the wait before the first key and
the pause after the last left out; 120 steps at most (it stops there, the question then `MACRO FULL: PRESS A KEY FOR IT`). **GLO** stops it: no key held at
all, `NOTHING RECORDED`; else it is kept and the machine stands, the toast `MACRO 1: PRESS A KEY FOR IT` up: the next
note key or button pressed gets it (`MACRO 1 ON 05`; the press does nothing else), GLO none (`MACRO 1 KEPT, NO KEY`).
They are kept in the library's `MY MACROS.ZXMAP`, written anew at each change: `MAP MY MACROS`, `PARENT` the map in
use when it was made, a line for each key given (`05 MACRO "MACRO 1"`: a key or a macro given again replaces its line),
then the `MACRO` blocks; a key given makes MY MACROS the map in use (KEYS > MAP shows it; another program's own map
takes over as ever). MACROS lists, after RECORD, MY MACROS's macros, the key each is on at the right: **EDIT** plays one
(the menu closes), **REC** opens its actions: **PLAY**, **GIVE IT A KEY** (as after a recording), **DELETE** (its block
and its key's line out; the menu stays open). The names `MACRO 1`, `MACRO 2` ..., the smallest free; all the maps'
macros share the limits above (a recording without room: `NO ROOM FOR A MACRO`). The file is a map file as any: the
install page sends and gets it, its text editable. `tests/zx` map_host: a recording's runs into steps and read back, the
file's edits; `tests/emulator`: `BORDER 2` and ENTER recorded, given to 05, then 05 on a fresh 48K: the border red.

**The Kempston mouse** answers on its ports (FADF the buttons, 0 down: bit 0 right, 1 left; FBDF X; FFDF Y; the low
byte DF, A8 and A10 picking) only while the map in use, its parents or its pages have a MOUSE line or action; else
those ports read as before (the floating bus), so a program looking for a mouse finds none. The counts wrap at 256.
`tests/emulator`: `K1 MOUSE X 2` three clicks, BASIC's `IN 64479` 6; `01 MOUSE LEFT` held, `IN 64223` 253; on the
FM-1 (2026-11-25) the X the same.

**The AMX mouse** instead, when the map in use or one of its parents has the line `MOUSE AMX` (`MOUSE KEMPSTON` the
usual): its interface as measured with AMX's own software (its control program: I E9, IM 2, the PIO's vectors D0 and
D2, mode 1, the interrupt word 87; its counts and its buttons' status read back). A Z80 PIO: data A on port 1F (X),
data B on 3F (Y), their control on 5F and 7F (the vector, the mode, the interrupt control word and a mask, interrupts
on or off); each step of the knobs latches its sign into its port's data (bit 0: 0 right or up, 1 left or down) and asks
for an interrupt, the port's vector on the bus (IM 2), A before B, none while one is in service till its RETI; the
steps waiting are given as the ports are free (at most 1,000). Its buttons on DF, 0 down: bit 7 EXECUTE (`MOUSE LEFT`),
6 MOVE (`MOUSE MIDDLE`), 5 CANCEL (`MOUSE RIGHT`), the others 1. While it is in, port 1F is the PIO's, not the Kempston
joystick's, and the Kempston mouse is out; on the Pentagon, while the Beta 128's ROM is in, 1F, 3F, 5F and 7F are the
disk controller's ([disks.md](disks.md#the-pentagons-beta-128)); it comes in (and goes) with the map, its PIO as at power-on then (a program
sets it up after). `tests/zx`: live_host's own program sets the PIO up as AMX's does and counts the steps and reads
the buttons (nothing without the AMX); map_host `MOUSE AMX` and `MOUSE MIDDLE`. AMX Art (the owner's tape) ran on it:
its pointer follows the knobs, a drag with EXECUTE picks a tool.

**Which line an input takes, at its press** (kept till it is let go, whatever changes meanwhile): the layers held; the
map in use and its parents, up to the one that has the pages (a program's own lines over the page's); the page now
and its parents; then the one with the pages and its parents. A NONE ends the search: the input does nothing.

- **A tap of SAVE or LOAD** (a TAP line whose tap or hold is one of the snapshot functions) **freezes the machine at
  once**, till it is clear whether it is a tap or a hold: a snapshot is the moment of the press.
- **A long hold under way** says so from 0.4 s (`HOLD HOME: RESET`), so a touch does nothing unseen.
- The menu and the overlays keep their own controls (SELECT, K1, K4, EDIT, GLO): the maps rest while one is open, and
  an input held when it closes does nothing till it is let go.

**Errors:** a line that cannot be read is left out (the first one's line and why: the upload's toast); a parent not
found, or parents in a loop: BASE; a page or a layer named but not written: nothing. At most 32 maps, 400 lines, 8
pages, 16 words a line.

## The MAPS screen

**GLO held** 500 ms (a tap is the menu), or GLO's KEYS > MAPS (EDIT): the whole screen, the machine standing, in the
128's menu's look (as GLO's menu, [screen.md](screen.md)). On top, in a black bar with the 128's stripes, the map in
use and its parents (`MAPS: KNIGHT LORE<BASE`), the page; the note keys as the page makes them (the
keys' picture); then every input that does something, a row each, its line as a map has it (`SAVE    TAP SAVE HOLD
SAVE-SLOTS`), coloured by where it comes from, on white: **red** a map of the library's, **blue** the page's, **black**
BASE's. **SELECT** picks a row (on cyan; its whole line below a rule, two rows of 30), **ALGORITHM** turns the page
(for real: as PRESETS), **GLO** closes. `tests/emulator`: GLO held, SELECT, ALGORITHM (its pictures), GLO; the
lines printed read back the same (`tests/zx`). On the FM-1 (2026-11-25): GLO tapped the menu, held the screen,
SELECT.

## BASE

```
MAP BASE
# the buttons and the knobs everywhere; the note keys by page
PAGES GAME JOYSTICK ROWS1 ROWS2 ROWS3 ROWS4
PRESETS KNOB PAGE- PAGE+
ALG     KNOB PAN- PAN+
SELECT  KNOB KEY UP KEY DOWN STEP REPEAT 3
K3      KNOB KEY LEFT KEY RIGHT STEP REPEAT 3
K4      KNOB KEY UP KEY DOWN STEP REPEAT 3
SAVE    TAP SAVE  HOLD SAVE-SLOTS
ARP     TAP LOAD  HOLD LOAD-SLOTS
SEL     KEY ENTER
OCT+    KEY ENTER
OCT-    KEY BREAK
PLAY    PRESS TAPE
REC     PRESS REC
HOME    LONG RESET

MAP GAME
# QAOP for the right hand, the cursor keys in the middle, the usual action keys for the left
01 KEY SPACE
02 KEY M
03 KEY Z
04 KEY X
06 KEY SYM
08 KEY LEFT
10 KEY LEFT
11 KEY UP
12 KEY DOWN
13 KEY RIGHT
15 KEY RIGHT
20 KEY O
22 KEY O
23 KEY Q
24 KEY A
25 KEY P
26 KEY ENTER
27 KEY P

MAP JOYSTICK
# GAME's places: the directions where QAOP are, fire on every key GAME uses left of them
01 JOY FIRE
02 JOY FIRE
03 JOY FIRE
04 JOY FIRE
06 JOY FIRE
08 JOY FIRE
10 JOY FIRE
11 JOY FIRE
12 JOY FIRE
13 JOY FIRE
15 JOY FIRE
20 JOY LEFT
22 JOY LEFT
23 JOY UP
24 JOY DOWN
25 JOY RIGHT
26 KEY ENTER
27 JOY RIGHT

MAP ROWS
# the keyboard's rows on the ten lowest white keys, a row a page; the black and the upper keys the same on each
02 KEY CAPS
04 KEY SYM
19 KEY ENTER
20 KEY SPACE
22 KEY DELETE
24 KEY BREAK

MAP ROWS1
PARENT ROWS
TITLE KEYS: 1 2 3 4 5 6 7 8 9 0
01 KEY 1
03 KEY 2
05 KEY 3
07 KEY 4
08 KEY 5
10 KEY 6
12 KEY 7
13 KEY 8
15 KEY 9
17 KEY 0

MAP ROWS2
PARENT ROWS
TITLE KEYS: Q W E R T Y U I O P
01 KEY Q
03 KEY W
05 KEY E
07 KEY R
08 KEY T
10 KEY Y
12 KEY U
13 KEY I
15 KEY O
17 KEY P

MAP ROWS3
PARENT ROWS
TITLE KEYS: A S D F G H J K L ENT
01 KEY A
03 KEY S
05 KEY D
07 KEY F
08 KEY G
10 KEY H
12 KEY J
13 KEY K
15 KEY L
17 KEY ENTER

MAP ROWS4
PARENT ROWS
TITLE KEYS: CS Z X C V B N M SS SP
01 KEY CAPS
03 KEY Z
05 KEY X
07 KEY C
08 KEY V
10 KEY B
12 KEY N
13 KEY M
15 KEY SYM
17 KEY SPACE
```

## A map of a program's own

```
MAP KNIGHT LORE
PARENT BASE
# the directions where QAOP are on GAME, jump and pick up on the left
20 KEMPSTON LEFT
22 KEMPSTON LEFT
25 KEMPSTON RIGHT
27 KEMPSTON RIGHT
23 KEMPSTON UP
24 KEMPSTON DOWN
01 KEMPSTON FIRE
03 KEY P
K4 KNOB SLOT- SLOT+
```

Its lines win over the page's (GAME's 20 is O, here the joystick's left); every other key is GAME's, the buttons
BASE's, and PRESETS still turns BASE's pages.

## Tests

`tests/zx` (`map_host.c`, gcc and clang): BASE read without an error; its six pages against the tables the firmware
had before the maps, each of the 27 keys alone, all at once and 200 chords: the same keys and joystick; PRESETS
turning them; SAVE frozen till its tap or hold is told, SAVE-SLOTS at 500 ms; HOME's long hold, RESET once at 2 s;
every kind on a map of the test's (KNOB STEP: slow clicks a press each, three quick ones held till the clicks stop,
the clicks queued, the other way dropping them; printed back); BASE's K3, K4, SEL and FX; a program's map over the page;
the errors. `tests/emulator`: a `.zxmap` uploaded
(its 01 Q, not SPACE), KEYS > MAP back to BASE, the choice through a fresh start. On the FM-1 (2026-11-25): the pages
and their pictures, HOME's toast, SEL held, a `.zxmap` uploaded and in use, its picture, KEYS > MAP.

## Later (the design)

The joystick and the mouse recorded into macros, the MAPS screen drawn as the panel (the controls where they
sit) and its layers,
the timings as settings, a USB keyboard, the page's keyboard and gamepads through the maps, a map editor on the
install page.
