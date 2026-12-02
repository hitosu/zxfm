<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The screen

The LCD is 240 x 240; the Spectrum's picture 256 x 192 and its border.

## The fits

GLO's menu, SCREEN `>`: **FIT** picks how the picture fills the LCD, **FILTER** how FIT and STRETCH make 256 columns
240, **AFTERGLOW** below, **PALETTE** the picture's colours: SPECTRUM (the 8 at 0xD7, the bright ones at 0xFF),
GREYSCALE, GREEN, AMBER (a monochrome monitor's: each colour's index its brightness, black, blue, red, magenta, green,
cyan, yellow, white, at 0xD7 or 0xFF; GREEN a quarter of red and blue, AMBER three quarters of green, an eighth of
blue); the firmware's own screens (the menu, the overlays, the toasts) keep their colours. FIT, SHARP, SPECTRUM at
power-on (or as kept: [input.md](input.md#the-menu)).

| FIT | |
|---|---|
| **FIT** | the table below: the width at 15/16, the 192 lines and 24 lines of border above and below at 1:1 |
| **STRETCH** | the width as FIT, the 192 lines at 1.25 (each LCD row the line at 4/5 of it): the LCD filled, no border, the aspect not kept |
| **CROP** | 1:1: 240 of the 256 columns (the 8 at each side cut), the lines as FIT |
| **ZOOM** | 1.25 both ways (nearest): the middle 192 columns, the 192 lines filling the 240 |
| **BORDER** | everything at 0.75 (nearest): 320 x 240 (32 columns of side border each side, the 24 lines above and below) as 240 x 180, rows 30-209, black above and below; each line's side border in the colour the border had on it |

FILTER works on every scaling: FIT's and STRETCH's columns (16 to 15), ZOOM's columns and STRETCH's and ZOOM's lines
(4 to 5), BORDER's columns and lines (4 to 3). A row mixing two lines is drawn from both.

| FILTER | 16 to 15 | 4 to 5 | 4 to 3 |
|---|---|---|---|
| **AVERAGE** (the area each output covers) | output j: (15 - j) / 16 of source j, (j + 1) / 16 of j + 1 | a, a 1/4 + b 3/4, b 1/2 + c 1/2, c 3/4 + d 1/4, d | a 3/4 + b 1/4, b 1/2 + c 1/2, c 1/4 + d 3/4 |
| **NEAREST** | the 16th dropped | a, a, b, c, d | a, b, c |
| **SHARP** (one output in each group blended) | the 8th: half the 8th, half the 9th (the cells' seam); the rest as they are | a, a 1/2 + b 1/2, b, c, d | a, b 1/2 + c 1/2, d |

**The pan:** CROP and ZOOM show part of the 256 columns: the functions PAN- and PAN+ (BASE: **ALGORITHM**, outside
the menu and the overlays) move it a cell (8 pixels; 10 on the LCD in ZOOM) a click, CROP's first cell 0-2 (1, the
middle, at power-on), ZOOM's 0-8 (4); at an edge a toast says so (`PAN: THE LEFT EDGE`), in another fit `PAN: IN CROP
AND ZOOM`. Not kept: the middle at power-on. `tests/emulator`: a line of text moved by 8 pixels in CROP, 10 in ZOOM,
and back.

## FIT

| LCD rows | |
|---|---|
| 0-23 | the border's 24 lines just above the picture, each in the colour the border had on that line |
| 24-215 | the picture's 192 lines, the width at 15/16: of each 16 source pixels, output pixel j takes (15 - j) / 16 of pixel j and (j + 1) / 16 of pixel j + 1 |
| 216-239 | the border's 24 lines just below |

The side borders are not shown. FLASH swaps ink and paper every 16 frames. The colours: the 8 at 0xD7 of 0xFF, the 8
bright ones at 0xFF, as RGB565. On the 128K the picture is page 5's or page 7's, as port 7FFD says.

**Frames:** the machine hands each finished frame to the main loop (two buffers: the newest not read yet, the one the
main loop drew last, kept till it takes the next); the main loop draws the newest, 10 bands of 24 rows. **Only the rows
that changed go out:** each row's hash (FNV-1a over its 240 pixels) is kept, 240 of them, and a row whose hash is the
one sent before is not sent again (runs of changed rows go out together, a lone unchanged row between two with them);
every row after the screen was lost. The rows' pixels are not kept: the picture's sources are (the frames, the
overlays), and the LCD's colours are more than the Spectrum's 16 (FIT's averages, AFTERGLOW's mixes, the overlays).
While no new frame comes (a paused machine), the last picture is drawn again when an overlay changes, when the screen
was lost, and every 0.5 s. Measured on the FM-1 (frames drawn a second, the machine at 50): a still BASIC screen 50,
THE_LAST 40-42 with AFTERGLOW 50% and 50 without; every row sent each time, 23 and 19 / 26.

## The firmware's texts

ZX/FM's own font (`fw/core/ui/zxfont.txt`, 8 x 8, bold), its rows doubled (8 x 16), 30 characters a row.

- **Toasts:** a line for 2 s, centred in the bottom border strip (rows 220-235), white on black: what a function did
  (SAVED, RESET: 48K, TAPE IN, a page's keys, ...). A new one replaces the one showing.
- **AFTERGLOW** (the menu; 50% at power-on): a CRT's phosphor still glowing: each picture drawn over the frame before
  it (the machine's, 20 ms earlier, not the picture shown before: the LCD does not draw every one of the 50 frames a second), that
  one at 15%, 25%, 50% or 75% where the two differ (OFF: none). Two frames only: it never adds up. A program that draws
  something every other frame (a sprite multiplexed, a colour alternating) shows it steady at that strength, where
  without it the LCD would catch it in some pictures and not others. The frame before is kept beside each of the two
  frame buffers (the machine's side copies it as a frame ends); the rows are mixed as they are drawn (only those whose
  32 bitmap bytes and 32 attributes, or border colour, differ between the two: elsewhere the mix changes nothing), the
  overlays over them. While the LCD is read back (the debug build's SysEx 30 / 31) the picture stands on the frame being read.
- **The menu** (GLO): a box centred on the picture (rows 19-212) in the 128's menu's look, ZX/FM's own drawing: a
  black title bar, its words bright white (ZX/FM and the model, or the submenu's name; ^ and v yellow after them while
  rows lie above or below), the 128's four colour stripes (red, yellow, green, cyan, slanted) at its right; under it
  the rows black on bright white in a thin black frame, eight at a time (a name; a value row's value at the right,
  blue, a submenu's `>` blue), the row picked on bright cyan, and three hint lines in the 8 x 8 glyphs: the controls'
  names blue, what they do black, those that do nothing on the row picked grey ([input.md](input.md)).
- **The TAPE overlay** (PLAY): the same box: the tape's name (its extension dropped when it does not fit) and which of
  how many in the bar, eight of its blocks (`>` where the tape stands: the block its signal plays, how far into it at
  the line's end in red, `42%`, else the next it plays; the number, its line), the block picked on cyan, three hint
  lines ([input.md](input.md#the-tape-overlay)).
- **The SNAPSHOT overlay** (SAVE or SEL held): the same box: its mode in the bar, the eight slots (empty ones grey), the
  picked slot's screen at half size, its machine (blue) and the program the slots are named after under it.

The device layer's own screens (a crash, a freeze, the update loader's) are drawn in the same font
([device.md](device.md)).

## Later (the design)

BLEND, ULAplus; the rate's setting; a whole-frame buffer sent while the CPU works on;
a status line.
