# BASIC extenders on ZX/FM's own ROM

Status: **settled** (2026-12-02): option 3, the owner's ROMs with the message NEEDS THE OWNER'S ROMS; option 2 later
for the most called entries (1D50 first) as programs show the need. The spec: [../rom.md](../rom.md).

## The problem

Programs that add commands to 48 BASIC (Beta Basic, Laser Basic and its compiler, BASIC+, Basicode-3, The Parser,
YS MegaBasic, Disk Basic and others) do not call the ROM's documented routines only: they jump into the middle of the
original interpreter, its statement loop and its statement classes, with the interpreter's own state on the machine
stack. ZX/FM's own ROM runs 48 BASIC in C behind a handful of hand-overs, so those addresses hold nothing a program can
use. A survey of 43,949 programs found these entries among them (entry: programs, calls):

| entry | programs | what reaches it |
|---|---|---|
| 1D50 | 86 | FOR's search for its NEXT (report I) |
| 1A30 | 55 | the statement loop, a line's search |
| 1C8C | 47 | an expression's class (a number or a string fetched) |
| 1F3A | 39 | a statement's end checked |
| 1B5D | 30 | the statement loop, the next statement |
| 1C56 | 28 | a class's fetch |
| 1C1F, 2AFF | 27 | LET's assignment and its class |
| 1EC6 | 25 | NEXT's loop |
| 1CDE, 1DDA | 23 | a number fetched; NEXT |
| 1C79, 1DED | 21 | the classes' end; READ |
| 1B44, 1FFD | 19 | the statement loop's entry; a value printed |
| 1CBE, 1B6F | 17-18 | a class; the statement's return |

## The options

1. **A Z80-level statement layer.** ZX/FM's ROM gets the original's statement loop and classes as Z80 code of its own
   at the same addresses, each measured from outside as the rest of the ROM is, calling into the C interpreter for the
   statements themselves. Most faithful; the largest piece of work by far (the loop's stack layout, the class table's
   behaviour, the syntax pass and the run pass, each measured), and the C interpreter's speed partly given up for
   programs that use it.
2. **Shims entry by entry.** Each of the entries above answered by a hand-over that reads the state the program set
   (CH_ADD, the stack) into the C interpreter and back. Smaller steps, but each extender's use of an entry differs; the
   ones that replace the statement loop with their own would still fail.
3. **The owner's ROM for these programs.** ZX/FM already runs the owner's ROM files (MACHINE > OWNER'S ROMS); with them
   every extender works as on a Spectrum. ZX/FM's own ROM states plainly that BASIC extenders need the owner's ROMs, and
   the emulator tells it when a program jumps to one of these entries (a toast naming the setting).

## Recommendation

Option 3 for the first release: it costs little, every extender works with the owner's ROMs, and the message makes
the limit visible instead of a crash. Option 2 later for the most called entries (1D50 first), as titles show the need.
Option 1 only if extenders turn out to matter on ZX/FM's own ROM.

Built meanwhile (2026-12-02), as option 3's first part, easy to take back: the first jump into ZX/FM's ROM where it has
no routine, after a reset, puts up NEEDS THE OWNER'S ROMS.
