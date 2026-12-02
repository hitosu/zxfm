<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The ZX/FM ROMs

ZX/FM's own system for every machine ([proposals/202611252250-zxfm-roms.md](proposals/202611252250-zxfm-roms.md)):
written from scratch, GPL-3.0, its measure compatibility with software written for Sinclair's and Amstrad's ROMs. A
machine takes the owner's ROMs when the library has them ([machines.md](machines.md#the-roms)), else ZX/FM's.

This spec grows with the stages; what is not here is not built yet.

## The hand-over

The ROM's Z80 code hands work to the firmware with **ED 0F n**: an undefined ED opcode (8 T-states on a real Z80, a
no-op), then n, the routine's number. The Z80 core's `Z80_HOOK_ED` (`fw/core/z80/z80_core.h`) passes it, in the
live instance only (`fw/core/zx/zx48.h`), to `zxos_trap(z, pc)` (`fw/core/zx/zxos.h`) when the code runs below
0x4000 and the ROM paged at 0x0000 is ZX/FM's (its start's hand-over, ED 0F 01, at 0x0004: `ZX_OWN_ROM()`). The
routine works on the machine's memory and registers as the Z80 sees them and gives the next pc: most return to their
caller (the address popped), the system's loops go on past n. The numbers are `ZT_*` in `zxos.h` and `T_*` in the
source; the build checks they agree. ED 0F in any other ROM, or in RAM, stays a no-op.

**Entries served by their address:** the original's entry points programs call (below, "Entry points") need no bytes:
the live instance's M1 hook (`zx48.h`) looks each fetch below 0x4000 up in a map of addresses (`zx_hookmap`, from
`ZO_HOOKS` in `zxos.h`) while the 48 BASIC page in use is ZX/FM's (`zx.hook_page`, set at a reset), and runs the
entry's routine (`zxos_hook` -> `zo_entry`) before the byte there is fetched. So entries a byte apart, or inside one
another's bytes, are served alike, and ZX/FM's own code must not lie at a hooked address. Such a routine takes no time
of its own: it adds the original's T-states and fetches (R) as measured (`zo_cost`); one reached through ED 0F (`T_ENTRY`,
41) counts its 8 T-states and 2 fetches off them.

## The 48K ROM

`fw/rom/zxfm48.asm`, built by the assembler (below) into `fw/core/zx/zxfm48_rom.h` (`zxfm48_rom[16384]` and its
addresses as `ZXA_*`), kept in the tree; `tests/zx/run.sh` builds it again and fails when the two differ:

    python3 -I tools/zxasm.py fw/rom/zxfm48.asm fw/core/zx/zxfm48_rom.h --name zxfm48_rom --prefix ZXA_ --size 16384

- **The Z80 half:** the start (0x0000: DI, the stack, the system set up), the restarts (RST 8 a report, 10 a character
  printed, 18 / 20 the BASIC character, 28 the calculator, 30 room made), **the interrupt** at 0x0038 in Z80 code
  (FRAMES counted, then the keyboard; its EI at 0x0051 and RET at 0x0052, where programs jump), NMI's RETN at 0x0066,
  the RET at 0x007C; **ZX/FM's own code off every address programs enter** (the census, below), in the spare part
  0x3801-0x3BFE with 0x3800, 0x38FF-0x3900, 0x39FF-0x3A00, 0x3AFF-0x3B00 and 0x3BFF-0x3C00 left 0xFF (the IM 2 vectors
  programs read there with I 0x37-0x3B): the loops the system waits in (the editor `MAIN`, a statement `WAIT_LP` /
  `RUN_LP`, WAIT-KEY's `WK_LP`, `BURN`, `OUT_RET`, +3DOS's `DOSW`), the 128's Tape Tester, the loops the
  entries served in C spend their time in (`BURN_RET`; BEEPER's `BP_RUN`, a turn an edge; LD-BYTES's `LD_RUN`, a turn
  a run of the sound) at 0x3801-; the tape's saver at its own speed (`SA_REAL`) at 0x3B01-; and
  at each entry point software calls a hand-over: KEY-SCAN 0x028E, KEYBOARD 0x02BF, BEEPER 0x03B5, SA-BYTES 0x04C2,
  LD-BYTES' end 0x053F, LD-BYTES 0x0556, PRINT-OUT 0x09F4, CLS 0x0D6B, CL-ALL 0x0DAF, the R channel's 0x0F81,
  KEY-INPUT 0x10A8, the report 0x1303 (ERR_SP's address at a start), REPORT-J 0x15C4, WAIT-KEY 0x15D4, CHAN-OPEN 0x1601,
  PIXEL-ADD 0x22AA, PLOT-SUB 0x22E5, STACK-A 0x2D28, STACK-BC 0x2D2B (USR's return), FP-TO-BC 0x2DA2; and at 0x33C3
  Z80 code, LDIR then RET (BC bytes from HL to DE: a TR-DOS disk's loader jumps there with its next address pushed;
  measured on the original). Every byte not written is 0xFF.
- **The character set** at 0x3D00 (CHARS 0x3C00) is ZX/FM's font (`fw/core/ui/zxfont.txt`: 0x7F the copyright sign)
  but for two codes, drawn in its manner as Spectrum BASIC means them: 0x5E the up arrow (the power sign) and 0x60 the
  pound sign (the file's `rom` glyphs; the firmware's own texts keep the caret and the backquote). `gen_font.py` makes
  it `zxfm_rom_font`, put in when the image goes into a machine (`zxos_font`, `zxos_rom_make`).
- **The system** (`zxos.h`): RAM cleared and the system variables at their documented addresses and values (PROG
  23755, RAMTOP 0xFF57 (0x7F57 on the 16K), UDG 0xFF58 with A-U's glyphs, ERR_SP 0xFF54 holding 0x1303, CHARS 0x3C00,
  the channels K S R P and the streams -3..3 as the 48K has them, IY 0x5C3A, IM 1, I 0x3F); the start line
  `@ ZX/FM v1.0` (the version, `fw/VERSION`'s: `tests/zx/run.sh` checks) at the screen's foot (`@`, not the copyright sign: also in the ROM's copy at 0x1539 and TR-DOS's
  start; the font's character 127 stays ©). NEW keeps RAMTOP, UDG and P_RAMT (the system started again through START:
  a 128K-class machine's NEW is its menu). A key down as the system starts waits to be let go.
- **Printing:** the upper screen and the lower one (DF_SZ lines at the foot, filled from the bottom), AT, TAB, the
  comma, the colour controls 16-21 (8 transparent), the block graphics, the user's graphics, CHARS, scrolling: a line
  ended on a screen's last line scrolls only when the next character comes, as the original's (S_POSN 24 - the line,
  S_POSNL 24 - the line counted from the lower screen's top, past the last kept there); the lower screen past its
  last line grows a line (DF_SZ + 1, the upper screen's position moved off the line it took) and scrolls up within;
  the lower screen's colours BORDCR's from CHAN-OPEN and a statement's start, a PRINT's colour items over them; the
  keywords spaced as the 48K lists them (a space before the commands and OR AND THEN TO ..., none after a space or at a
  line's start; after the functions; none around RND INKEY$ PI and <= >= <>).
- **The keyboard:** KSTATE's two slots, REPDEL 35 / REPPER 5 frames, LAST_K, FLAGS bit 5; the keys' legends in L, C
  (CAPS LOCK), E (the functions, with SYMBOL SHIFT their second ones) and G (block graphics, inverted with CAPS SHIFT,
  the user's A-U) modes; CAPS + SYMBOL SHIFT for E. MODE, FLAGS bit 3 and FLAGS2 bit 3 say the mode, as TYPE reads it.
- **Reports:** RST 8's code (ERR_NR), the machine stack at ERR_SP and its address (a program's own handler there is
  honoured); the report at 0x1303 prints `code message, line:statement` (the 48K's wording, 0-9 then A-R) at the foot,
  and the next key clears it (a key pressed before it is not taken). The statement counters after it, as the
  original's (measured, `tests/zx` stmt_host): 0 OK leaves OLDPPC / OSPPC as they were; STOP (9) and BREAK (L) move
  SUBPPC on to the next statement after printing it, and CONTINUE goes on from there (OLDPPC / OSPPC), or from the jump
  that was to be taken when BREAK came (NEWPPC / NSPPC: a NEXT going round, a GO TO), NSPPC cleared; the others keep
  the statement in OLDPPC / OSPPC. GO TO, GO SUB and RUN set NSPPC 0, which is the line's first statement. FLAGS
  bit 7 is set while a line runs and reset at a report (the editor checks syntax), as machine code reads it; bit 2
  is set from the start on, and bit 6 when USR hands over (its number evaluated): machine code started by RANDOMIZE
  USR sees FLAGS CC, as on the original. ERR_NR keeps the report while
  the editor waits, as the original's (measured): 48 BASIC's the code - 1 (0 OK 255), 128 BASIC's a-o 28-42; 0 at 48
  BASIC's start (the 48K's, NEW, 48 BASIC from the 128's menu), 255 at the 128's menu; a line run sets 255 (+3DOS's
  reports, not measured: 255). The key scan (in C) counts as the original's eight reads of the port for AUTO PLAY
  ([tapes.md](tapes.md)): a program back in BASIC stops the tape's signal as there.
- **The tape:** LD-BYTES at 0x0556 is the tape's INSTANT trap (`zxtape.h`), whichever machine; with no tape it waits
  (BREAK: report D); SA-BYTES goes to REC's recording. A loader of a program's own (REAL) reads the signal as ever.
  **TAPE LOADS REAL** (and REAL+SOUND), or no tape: LD-BYTES as the original's (`fw/core/zx/zxload.h`, "LD-BYTES"
  below): every port read, border write and memory write at the original's T-state, so the border's stripes, the
  sound and the time are its own; FAST FORWARD restarts a block still in its pilot or sync from LD-BYTES with the
  call's registers (`zo_ld_ff`) and lets the trap take it at once (the 128K's Tape Loader
  too). With TAPE LOADS REAL SA-BYTES hands over to SA_REAL  too). With TAPE LOADS REAL SA-BYTES hands over to SA_REAL
  (0x02C3-0x034E, after KEYBOARD), a Z80 saver written for ZX/FM: the pilot (8,063 half-waves of 2,168 T-states before a
  header, 3,223 before data), the syncs (about 665, 735), the flag, the bytes and their parity, each bit two half-waves
  of about 855 or 1,710 T-states (the second some 40 longer, a byte's last longer still: the loaders read them as the
  standard's), MIC and the border turning at each (red and MIC off at the first edge, then cyan and MIC on; blue and
  yellow; 8,064 edges in a header's pilot, 3,224 in data's, the first setting the level: measured); every SA-BYTES,
  trapped or real, ends with IX one past the block, DE FFFF, A 0 and F 51 (measured); SPACE heard where the pilot ends and
  between the bytes, as the original's (measured: BREAK held a second inside a header's pilot does not stop it, SPACE
  alone at its end does): it ends SAVE with D, no data after a header so cut; SAVE waits 52 frames between its header and its data then (the original's whole SAVE "real" of a one-line
  program: 7.88 s, ZX/FM's the same).
- **The calculator** (RST 28): the stack between STKBOT and STKEND, the literals exchange, delete, the four operations,
  to-power, negate, int, truncate, sgn, abs, sin cos tan asn acs atn ln exp sqr, duplicate, jump, jump-true, less-0,
  greater-0, stk-data, the constants 0 1 1/2 pi/2 10, the memory's st-mem / get-mem, end-calc; or, and (x AND y: x when
  y, else 0), the comparisons, str-&-no, strs-add (the joined string in the work space), code, len, peek, in, chr$
  (in the work space), not, n-mod-m (n MOD m, then INT (n / m)), dec-jr-nz (BREG counted down, and B with it: the comparisons after it read the count, and B leaves RST 28 as
  the count left it; measured), re-stack (a small
  integer in the full form), fp-calc-2 (BREG's literal: BREG is B at RST 28). **The comparisons follow B, not their
  literal's number** (measured: the same results for 0x09 and 0x0E): B's low four bits 9-E the numbers' <= >= <> > < =,
  1-6 the strings', 0 and F the numbers' =, 7 and 8 the strings' =; so a program calls them through fp-calc-2 (B the
  literal) or with B set. A number on the strings' way is read as a string's place and length; strings on the numbers'
  way (two small integer forms whose sign bytes differ, values alike) give <= >= <> 1, > < = 0. Not yet: the series,
  e-to-fp, get-argt, val, val$, str$, usr, read-in.
- **IM 2 into the ROM:** a program that points I at the ROM (I 0x00-0x3B) has its interrupt go where the original's
  sends it (measured for each I: the word at I * 256 + 0xFF, the bus being FF): ZX/FM's ROM holds the same 2 bytes there
  (I 0x23 to C181, I 0x28 to 7E5C, ...) only for the I values programs use (measured over 43,949 programs: 00-03 06 09
  0A 0B 0F 10 12 14-16 19 1C 1E 20 21 23 25 28 29 2B 2D 2E 30 35-37, and 38-3B, FFFF in ZX/FM's code areas; 3F reads the
  font's last byte, 0x3C as the original's); the others are filler. A filler run ending at a vector word ends with 0F, so
  no ED makes an instruction of the vector's byte. **The start's line as text at 0x1539** (programs print it from
  there, some 28 bytes of it): ZX/FM's own, padded with spaces to 28, its last byte's bit 7 set. **After the start** the
  alternate registers are the original's: AF' 0044 and BC' DE' HL' 174B 0006 107F (the 128K-class: 0A1A 0007 FFFF).
- **The original's other addresses:** ZX/FM's free space below 0x3800 is ED 0F ED 0F ... (`zxos_finish`), so a
  program entering the original's routines in the middle, or a snapshot saved while one ran, comes back to its caller
  as from a routine that did nothing, the address kept (`zxos.unknown`, the measure prints it).
- **A machine without its owner's ROMs** runs this one in every ROM slot ([machines.md](machines.md#the-roms)).

## BASIC

`fw/core/zx/zxbasic.h`, run by the hand-overs: the editor at each interrupt, a statement at a time (the Z80 between
two statements, so the interrupt, the sound and the picture go on). Sinclair BASIC's interface from its documentation:
the tokens 0xA5-0xFF, the program's lines (the number high byte first, the length, the text, ENTER), a number's text
followed by 0E and its 5-byte form, a DEF FN's parameters each followed by 0E and room for its value, the variables'
forms in VARS (a number, a long name, a string, a FOR's control, a number array, a character array), PPC / SUBPPC /
NEWPPC / NSPPC / NXTLIN / CH_ADD / DATADD / DEFADD, the edit line at E_LINE (a command runs from it, PPC -2), colour
controls inside a line passed over.

- **The editor:** the line typed in the lower screen (the cursor's mode letter flashing), DELETE, the cursor left and
  right, CAPS LOCK, E (the functions; with SYMBOL SHIFT the second ones and on the digits DEF FN, FN, LINE, OPEN #,
  CLOSE #, MOVE, ERASE, POINT, CAT, FORMAT; the digits alone a colour control in the line: PAPER, with CAPS SHIFT INK,
  0-7; BRIGHT / FLASH 0 1 on 8 9) and G; EDIT brings the current line (`>`) down, the cursor up / down moves it;
  ENTER: a line number first stores the line (ENTER alone after it deletes it) and lists the program with `>` at it,
  else the line runs as a command (the screen cleared first when it shows the listing). Words typed letter by letter
  become keywords too (the spaces around them dropped: the keyword prints its own); a space typed beside a keyword's
  key stays in the line, as the 48K's editor keeps it.
- **A program's lines as it runs:** GO TO, RUN and a line's end walk the lines from PROG until a "line number" whose
  high byte has bit 6 or 7 set (the variables' first byte, or their end), as the original runs a program: VARS is not
  asked (a file loaded with its program's length 0, its lines then under VARS, runs as on the original).
- **Expressions** by priority with two stacks (no recursion: the device's stacks are checked): OR 2, AND 3,
  comparisons 5, + - 6, * / 8, ^ 10, prefix NOT 4, minus 9, the functions 16; strings joined, compared and sliced
  (`a$(n TO m)`), `a$ AND n`; arrays' elements (`a(i,j)`, a character array's `t$(i)` row, `t$(i,j)`, `t$(i,
  n TO m)`); VAL, VAL$ and FN evaluate their string or definition in place (FN's parameters first in the name's
  lookup, through DEFADD); PEEK, IN, USR (a number or a graphic's letter), CODE, LEN, STR$, CHR$, INT, ABS, SGN, RND
  (SEED's 75 * (SEED + 1) mod 65537 - 1), INKEY$, PI, BIN, SIN COS TAN ASN ACS ATN LN EXP SQR, POINT, SCREEN$ (the
  character drawn, plain or inverse, in CHARS), ATTR.
- **A line's characters below 0x21** (but ENTER; the colour controls with their values) are passed over one at a
  time, before a statement's keyword and inside its expressions, as the original does (measured): a stray hidden
  number's 0x0E before digits is passed over and the digits then go on to the hidden number further on, past letters
  (`PRINT <0E>2DOX<0E 7>` prints 7: protected loaders hide their numbers so), and so is an ENTER right before the hidden
  number (`USR 0<0D><0E 23899>` calls 23899: a protected line seen in a disk utility); BIN with no digits is its hidden value. A
  statement's numbers are all evaluated before any is checked for its range (DRAW USR a, USR b runs the second USR
  first). A number's text with no hidden number before the statement's end (a TR-DOS command after REM: LOAD "x" CODE
  24576) is read from its text.
- **Statements:** PRINT (#stream, AT, TAB, the comma, ', the colours), LET (any place: a variable, an element, a
  character array's row or slice and a string's slice by Procrustes, kept their length, padded or cut), DIM, IF ...
  THEN, FOR ... TO ... STEP / NEXT, GO TO, GO SUB / RETURN, RUN, CLEAR (and RESTORE, CLS, the PLOT position), NEW,
  CONTINUE, STOP, POKE, OUT, BORDER, INK PAPER FLASH BRIGHT INVERSE OVER, RANDOMIZE, PAUSE, BEEP (through BEEPER: HL 437500 / f - 30.125, DE f
  * d rounded less one, so f * d cycles, as the original's; the original's calculation's 60,763 T-states spent first, so
  a tune's notes are as far apart),
  PLOT DRAW CIRCLE (their colours temporary; DRAW's arc: the centre from the chord and the angle, short lines turned in
  steps of about 4 pixels), CLS, LIST, READ / DATA / RESTORE (E: Out of DATA), DEF FN, INPUT (its
  prompts as PRINT's in the lower screen, a place each typed: an expression for a number, a string between quotes,
  LINE's as typed; a value of the wrong kind typed again; STOP first: H), LOAD / VERIFY / MERGE "name" (a program and
  its variables, LINE's start; CODE [start[, length]]; SCREEN$; "Program: name" and "Bytes: name" printed as headers
  pass, each on a new line, a new line after the one loaded, through channel S: a program that points S at a ROM
  address of the original's (POKE 23739,111) gets none, one of its own gets them), SAVE "name" (LINE n, CODE start,length, SCREEN$: "Start tape, then press any key.", the header, then the
  block, through SA-BYTES: REC records them), OPEN # / CLOSE # (K, S, P), COPY LPRINT LLIST (no printer: nothing),
  CAT FORMAT MOVE ERASE (no Microdrive: O).
- **USR** hands the Z80 to the machine code with STACK-BC (0x2D2B) as its return and BC its address (code that finds
  where it runs reads it), in the original's state, measured (protections decrypt with it): A the address's low byte,
  F 54, DE STKEND plus the statement's VAL strings as the work space holds them (each with its numbers' hidden forms and
  ENTER), HL 2D2B; HL' 2758, DE' 369B, BC' 1721; under the return the words 3365, FFFF, 10ED, the statement's five
  (RANDOMIZE's, GO SUB's and a command's 000D-or-the-waiting-operation 0009 1C85 1C10 1B52, PRINT's ... 0053 202F 1FED
  1FDB; the fifth word the character after USR's operand, or the operation waiting there as its priority and code) and
  1B76, SP 20 below ERR_SP (LET's own five words, brackets and an operation before USR not made). When it comes back
  (its RET to 2D2B, or through a stack the program made of the words 2D2B 3365 2758) the statement is run again from its
  start, each USR before the new one given its result, the items PRINT printed already not printed again; a program
  that set PPC and SUBPPC meanwhile (its own command line in E_LINE, CH_ADD past the first USR) gets that statement run
  instead.
- **The calculator's registers** at its end, measured: DE STKEND, HL the top number, B as the literals left it, C STKEND's
  high byte, A 33, F 65; R's steps as the original's for end-calc and the literals that only move numbers (the constants,
  st-mem, get-mem, exchange, delete, duplicate, negate, fp-calc-2) and for add, subtract and multiply on small integers
  (multiply: 91 and 2 a 1 bit of the first one's size), the rest of the arithmetic (divide, fractions) not counted; its
  time an estimate.
- **RST 10's numbers and lines**, measured: a control's numbers give A, F and R's steps as the original's (AT's column
  by the row in the lower screen, a constant in the upper; TAB's column by the spaces it prints, from
  tables measured from column 0 in each screen, within 4 steps where a time estimate meets an interrupt); a line's first character costs R 54
  more in the upper screen, 61 in the lower (71 after ENTER); OVER 1 one step less, INK 9 four more, PAPER 9 five; after a
  character BC' is the new position (the lower screen's row one less) and DE' its attribute. AT y in the lower screen
  keeps SPOSNL's row 24 - y and prints on line 24 - DF_SZ + y or the last (y past 22: the original's report B, here
  nothing); ENTER there scrolls. The word at 0x0053 is the original's (E1 6E): a protection takes it as its key.
- **Known limits (1.0):** the calculator's R steps for division and fractions are not the original's; ASN, ATN and EXP
  differ from the original's in their last bit on under 0.4 % of operands; TR-DOS's GO TO "name" CODE (a Magic
  snapshot's restore) is not made.
- **A routine ZX/FM's ROM lacks** (a jump into its free space, as BASIC extenders make): back to the caller at once;
  the first such jump after a reset puts up NEEDS THE OWNER'S ROMS (the owner's ROMs run those programs).
- **LOAD's header search entered at 0x075A** (menus and loaders jump there, their return address on the stack),
  measured: IX the header wanted (its kind and name, FF first any), each header read put at IX + 17 till one matches,
  nothing printed; then its block to HL, the found header's length (CODE longer than the wanted length, not 0: report
  R), back with IX past the block, DE 0, carry set (A, F's other bits and BC not the original's).
- **The editor CALLed at 0x0F2C** (adventure systems' input): E_LINE's line edited in the lower screen a key a frame,
  back to the caller at ENTER with the line in E_LINE and its ENTER, as the original's (measured); called from a typed
  command, the text goes at the line's end, not at K_CUR as on the original.
- **Its pace** is the original's, measured (`tests/zx/compat.c`'s pace table: 11 programs, 0.86-1.12 of the
  original's time): each statement charges its time in T-states, from a statement's own (4,500, NEXT 7,000 more, FOR
  8,000, ...) and its pieces' (a number 1,500, a variable 2,000, * 2,500, / 4,500, a character printed 1,700, a number
  printed 25,000, SIN 120,000, SQR 300,000, a pixel drawn 550, ...), times 1.4; up to 7,000 T-states at once, more
  in BURN's loop (0x00D0, 6,000 a turn) so that the interrupt, FRAMES and the keyboard go on.
- **Also:** SAVE / LOAD / VERIFY "name" DATA a() / a$() (an array on tape: the header's second number holds its name
  byte; LOAD makes it anew under the name given).
- **Statements and THEN:** RETURN, NEXT and a jump to a line's statement count the statement after THEN as one, as
  SUBPPC does (so a GO SUB inside a THEN comes back after it).
- **The GO SUB stack** is on the machine stack, as the original keeps it (measured): GO SUB puts 3 bytes, PPC and
  SUBPPC + 1, under the word at ERR_SP, moves that word and the stack under it 3 bytes down, ERR_SP with them; RETURN
  takes the entry above ERR_SP's word, report 7 when the stack's end marker (00 3E, at RAMTOP) is there. Machine code
  sees the entries where the original's would be, 0x1EED's GO SUB and BASIC's RETURN share them, and the depth is
  limited by the room only (report 4 when GO SUB's TEST-ROOM for 20 bytes would fail at the original's SP; the
  original's PRINT, which checks its own room, can fail a level earlier).
- **scroll?** (measured: the same program and keys on both ROMs): CLS sets SCR_CT 1; a scroll of the upper screen
  while a statement prints counts it down; one needed while it is 1 first asks `scroll?` on the lower line, SCR_CT
  then a screenful (24 - DF_SZ, 22); N, SPACE or STOP: `D BREAK - CONT repeats` at the printing statement (CONTINUE
  prints it again), another key: the scroll goes on, not counted, so the question comes again 22 lines later; `POKE
  23692,255` puts it off 254 lines. ZX/FM's printing is C inside the statement: the question stops the statement's
  output (`zo_sq`), the statement runs again after the answer, its characters printed before passed over (counted).
  LIST asks as well (48 BASIC's LIST lists from the print position, the screen not cleared, as the original's; 128
  BASIC's clears it first); the editor's own listing stops at a screenful. A scroll costs its Z80 time, about 7,300 T-states
  a line (the original's, measured: three frames a line printed in a scrolling loop, against 2.4 here).
- **The interrupt** is never jumped over: BASIC's time (each statement's, BURN's turns, the tape's and DOSW's waits)
  is spent up to the frame's end at most (`zo_spend`), the rest after the interrupt, so FRAMES and the keyboard keep
  up (FRAMES counted 592 in 592 frames of a FOR loop; it lost frames before).
- **The ZX Printer:** LPRINT, LLIST and COPY on it as the original's ([printer.md](printer.md#zxfms-rom)); 128 and +3
  BASIC's printer (RS232, Centronics) not there: waiting till BREAK (L).
- **The keyboard:** a let-go key's slot freed after its 5th interrupt, the press at that interrupt a new one (a press
  85 ms after the last counts, on both ROMs, measured); a key held at a report counts as seen (its repeat after REPDEL,
  as the original's: its report drops the key its interrupt took meanwhile); E mode with SYMBOL SHIFT: M INVERSE, N
  OVER (they were the other way round).

## Numbers

`fw/core/zx/zxnum.h`: the 5-byte form in integer arithmetic only (no floating point on the FM-1): an integer in
-65536..65535 as 00, its sign, low, high, 00; else the exponent + 128 and 32 bits of mantissa, its top bit the sign.
**The four operations and typed numbers bit for bit as the original's** (measured, black box: RST 28 on 40,000 random
operands and on probes, both ROMs side by side; 320 numbers typed into a program; `tests/zx` `calc_exact` keeps 74
operations and 33 numbers): two small integers give a small integer when it fits (-65536..65535), else a float, even a
whole one (2.0 * 3, 1.5 + 1.5, 6 / 3 are floats; a quotient always is); a sum or difference in two's complement with
guard bits, the operand of the smaller exponent shifted to the larger's (floored), rounded at the larger's last bit (a
tie up when positive, towards zero when negative), a carry's bit out rounded again the same way, then normalized (a
cancellation brings in zeros); a product rounded half up; a quotient of 33 bits rounded half up on its last, of 32
truncated. A typed number: the whole part v * 10 + d, each digit after the point times a scale divided by 10 at each
digit, added; E: times or divided by 10 as many times (28.0 is the small integer 28). **The functions**, black box as
the four operations (the original's results on chosen operands compared bit for bit, its own operations composed through
RST 28 to find what each is made of; scratch harnesses, not kept). What the original's are made of (measured): SQR x is x
^ 0.5; x ^ y is EXP (y * LN x) for every power, whole ones too; TAN x is SIN x / COS x; ACS x is -(ASN x - pi/2) (pi/2
81 49 0F DA A2); ASN is 2 ATN (x / (1 + SQR -(x * x - 1))) (1 - x x formed as -(x x - 1): the inner ATN's Z, left
in mem-0, then the original's on 99.3 % of operands); COS is not SIN shifted. **The series' constants are fitted**, black
box: a series leaves its values in the calculator's memory (mem-0 Z, mem-1 b2, mem-2 b1), and the original's, read after
each call on 20,000 operands, give the constants by least squares (each b is linear in them), then rounded to the 5-byte
form: so EXP's, ATN's and LN's (SIN's memory holds its values otherwise: not fitted). **EXP** found: t = x * 1/ln 2 (81 38 AA 3B 29), n = INT t, f = t - n; 2^f by a Chebyshev series in z = 2
(f - 0.5) summed from its last term (b = (2z b' - b'') + c, the result b0 - b2; 8 constants, `ZXN_EXPS`), times 2^n in the
float form (EXP 0 is 81 00 00 00 00). **ATN** found: |x| <= 1 an odd series x * S (z), z = (x + x) x - 1, S summed backwards as
EXP's, 12 constants (`ZXN_ATNS`); |x| > 1 pi/2 - ATN (1 / x), below -1 -pi/2 - ATN (1 / x)
(81 C9 0F DA A2; both exactly so). **LN** found: x = m 2^k with m in [0.8, 1.6) (m below 80 4C CC CC CD doubled); v = m - 1
exactly (a plain m - 1 would lose m's last bit below 1: the original's LN keeps its precision near 1 from both sides);
ln m = v C (z), C a Chebyshev series in z = 2.5 v - 0.5 summed backwards as EXP's, 12 constants (`ZXN_LNS`); then k * ln 2 (80 31 72 17 F8) + that, exactly so. ZX/FM composes as the original: SQR as x ^ 0.5, x ^ y as EXP (y * LN x), TAN, ACS and
ASN as above. **SIN and COS** found: the turn t = x * 1/(2 pi) (7E 22 F9 83 6E), w = t - INT (t + 1/2) in
[-1/2, 1/2); SIN folds past a quarter: 1/4 - (|w| - 1/4) with w's sign (so exactly: a plain 1/2 - |w| would lose |w|'s
last bit just under a half: every result next to the zeros from -3 pi to 12 pi bit for bit); COS takes -(|w| - 1/4);
both then z C (Z), C a Chebyshev series in Z = (z z - 1/32) 32 summed backwards as EXP's, 6 constants (`ZXN_SINS`, fitted to the
series' values the original leaves in mem-0..2 and rounded to short forms: bit for bit on all of 61,000 operands, 1e-3
to 1e8); past about 2^32 the turn is whole: SIN 0, COS 1; COS 0 is the float 1. **x ^ y's edges as the original's**: 0
^ 0 the integer 1, 0 to a positive power 0, to a negative one 6 Number too big; any negative base A Invalid argument, ^ 0
too; x ^ 0 a float 1. So, as there, SQR 25 is 5.0000000012 (`SQR 25=5` false), 10 ^ 2 - 100 is 2.98E-8, 3 ^ 2 - 9
3.73E-9, (-2) ^ 2 A Invalid argument. The same as the original's, bit for bit (4,000 operands each): LN 99.9 % (0.1-10), EXP 99.8 % (-5-5),
ATN 99.8 % (-1-1; 100 % past 1), ASN 99.6 %, ACS 99.9 %, SQR 99.8 % (0.01-100), SIN, COS (-9-9, and on to 1e8), TAN
(-1.5-1.5) 100 %, the rest within 2 ulps; whole powers 251 of 266 (before the fits). PRINT's form: an integer plainly; else 8 significant
digits rounded, trailing zeros dropped, a 0 before the point only between 0.1 and 1 (0.5, -0.25, .05, .001), E form at 1E8 and
over and under 1E-5
(1.0737418E+9, 1E-6). Decimal text with a point and an E exponent.

## Tests

`tests/zx/rom_host.c` (gcc with the sanitizers and clang, the same output): the start (the start line, K mode, the
system variables), a program typed and run (PRINT, BORDER, FOR, IF, GO SUB, strings, BEEP .5,9 at 440 Hz counted in
the sound), the reports' words, 48 BASIC's rest (arrays, READ / DATA / RESTORE, DEF FN, the maths and their print, INPUT typed),
ZX/FM's demo tape (a BASIC loader, LOAD "" CODE, RANDOMIZE USR, its machine code printing through RST 16 and
CHAN-OPEN, back to BASIC with `0 OK, 10:3`), the tapes in `ZXFM_PROGRAMS`, the 16K; the character set's up arrow and pound
sign (`PRINT CHR$ 94;CHR$ 96`); the 128's menu: its window's attributes, the cursor keys round from either end, the
Tape Tester's marker at column 1 with no signal and 16-19 on the demo tape's pilot tone, SPACE back, Options' Renumber
(GO TO, GO SUB, RESTORE past the last line left), Exit with the program kept, the Calculator (2+3, then 5*4), NEW back
to the menu, 48 BASIC (the paging locked), Tape Loader loading the demo tape, the +2's menu (no Tape Tester) and the
+2A's (`128 +2A`, Loader, +3 BASIC).

## The 128K-class machines

A 128K, +2, Pentagon or +2A / +3 without its owner's ROMs runs ZX/FM's 48K ROM in every ROM slot (`zxos_font`
finishes each page); its paging, AY and timing are the machine's. It starts at **its menu**, as the originals do, and
while the paging is not locked (port 7FFD bit 5) its BASIC is **128 BASIC's**:

- **The menu** (`zxos.h`, the 128's menus), drawn by ZX/FM in the ROM's character set where the originals draw theirs:
  a window of 14 columns from column 7, row 7, its title on black (attribute 0x47) with four slanted stripes (red,
  yellow, green, cyan: 0x42 0x72 0x74 0x6C 0x68, then 0x40), its items on white (0x78), the one picked on cyan (0x68),
  a line round them; `@ ZX/FM v1.0` at the foot. The 128K and the Pentagon: Tape Loader, 128 BASIC, Calculator, 48
  BASIC, Tape Tester; the +2: the same but the Tape Tester; the +2A / +3 (titled `128 +2A`, or `128 +3` with its
  drive): Loader, +3 BASIC, Calculator, 48 BASIC. The cursor keys (CAPS SHIFT 6 and 7) move round from either end,
  other keys do nothing, ENTER takes it; a key down as the menu comes up (ENTER after NEW) waits to be let go, as at
  any start. **Tape Loader** (and Loader, until +3DOS) runs LOAD "" (AUTOLOAD's way on the FM-1: ENTER at the menu);
  **128 BASIC** the editor; **48 BASIC** locks the paging and starts the system again (48 BASIC's start); NEW comes
  back to the menu.
- **The full screen** (`zxos.h`'s `zf_*`), as the original's (measured with the same keys on both): rows 0-20 the
  area, the program listed there (a line's number in 4 columns, its keywords in capitals) and a line to type after the
  listing; the cursor a flashing blue block (attribute CF) moved through the listing by the cursor keys, the column
  kept (the end of the line last typed, then where the cursor was put), a line edited where it stands and stored at
  ENTER (the cursor to the line after it, or a fresh one) or when the cursor leaves it changed; row 21 the mode's bar
  (`128 BASIC`, `+3 BASIC`, the stripes); a command runs from where it stands, its output under it, the bar and the
  cursor gone; the first key after its report draws the area again, that key on a fresh line. Not as the original: no
  syntax check (the original keeps the cursor, red (D7), on a line it cannot take; ZX/FM's stores the line as typed,
  as its editor at the foot does).
- **Options:** EDIT in 128 BASIC opens a window titled Options over the screen (put back as it closes): 128 BASIC
  (back), Renumber, Screen (the full screen, or the two rows at the foot as 48 BASIC's, in turn), Exit (the menu, the
  program kept). At the foot the cursor keys take the line above or below the current one into the edit line. **Renumber** numbers the lines from 10 in tens (nothing if the last would pass 9999) and makes
  the numbers written after GO TO, GO SUB, RUN, LIST, LLIST, RESTORE and LINE the new ones (a number with no line:
  the next line's; past the last: left); E_PPC follows its line.
- **The Calculator:** the editor, where ENTER prints the line in the upper screen and then PRINT's value of it (report
  `0 OK` as the original gives), the value becoming the next line to go on from (`5`, then `*4`); EDIT: Options with
  Calculator and Exit.
- **The Tape Tester:** a blue bar on row 8 with marks above it, a cyan marker on it, `Tape Tester` on the mode's bar
  at row 21. TESTER (Z80, 0x00E0) reads the EAR bit 1,100 times (about a frame), counting its changes, and hands the
  count over: the marker at 1 + count / 2 (no signal: column 1; the ROM's pilot tone, 2,168 T-states a change: column
  17-18; data further right). Any key: the menu.

- **Typing:** keywords spelled out, letter by letter (no K mode; `zxt_mode` 'T', TYPE types the letters), turned into
  tokens at ENTER, with 128 BASIC's own two: SPECTRUM (0xA3) and PLAY (0xA4), listed as words (in 48 BASIC these
  codes stay the graphics T and U).
- **PLAY** a$ [, b$ ...] (up to 8 strings; the first three the AY's channels A B C, the others MIDI's: read, not
  sounded): the notes a-g, A-G (an octave up), # and $ before them, the lengths 1-12 (1 semiquaver ... 9 semibreve,
  10-12 triplets), & a rest, _ a tie, O the octave (0-8, 5 by default: c middle C), T the tempo (60-240 crotchets a
  minute, 120; the first string's), V the volume (0-15), U the envelope (its volume), W its shape (0-7: the AY's 0 4 11
  13 8 12 14 10), X its period, M the mixer (tones 1 2 4, noises 8 16 32), N a separator, ( ) repeated once, ) alone
  from the start for ever, H stop, ! comments !, Y Z MIDI's (read). The AY's periods from its clock (1.7734 MHz). The
  statement runs a frame at a time (the interrupt, the screen and BREAK going on: BREAK silences, report D); a wrong
  letter or number: Q (Parameter error).
- **The RAM disk:** SAVE ! / LOAD ! (a program with its LINE, CODE, SCREEN$, DATA), CAT ! (the names, the room left),
  ERASE !, in RAM pages 1 3 4 6 as one run of 64 KB: each file a tape header's 17 bytes then its bytes, 0xFF after
  the last; cleared at a start; the same name saved again replaces the file. SAVE ! DATA a$() with a$ a string (no
  such array) saves the string, its name byte a string's in the header, and LOAD ! DATA b$() of it makes b$ that
  string, as the 128's RAM disk does (a program keeping its texts so: Carols).
- **Tape Loader's program:** stopped with a report, the next key is the menu again (on the screen cleared white, no
  start line), as the original's; 128 BASIC's commands stay in 128 BASIC.
- **SPECTRUM** locks the paging (7FFD 0x30): 48 BASIC from then on (K mode, PLAY and SPECTRUM gone), as on the 128.
- **The +2A / +3's drives** (`zxos.h`'s +3 BASIC part in `zxbasic.h`, `fw/core/zx/zxdos.h`), measured against the
  reference +3 ROMs with a disk in drive A (the same commands on both, the disks each writes read by the other): a
  name may begin with its drive, `a:` the disk, `m:` the RAM disk (the 128's `!` is not the +3's: C), `t:` the
  tape; none, the default: A at the start with a disk in, else T; `LOAD "t:"` (a drive alone, LOAD or SAVE) makes
  it the default. On drive A: LOAD / VERIFY / MERGE "name" [CODE / SCREEN$ / DATA] (`b Wrong file type`, `File not
  found`; a name with `*` or `?`: the first that fits; a file with no header: bytes), SAVE (the same name's old file
  kept as .BAK, an older .BAK gone), CAT [`"d:name"`] (the names sorted, `AA      .     17K`, a line, `148K free`, a
  line; `No files found`; M: holds 58K, as the +3's), ERASE (`*` too), MOVE "a" TO "b" (`File already exists`), COPY "a" TO "b" (or TO `"m:"`: its
  line `aa              M:aa`, a line, `  1 file copied.`), FORMAT "a:" (the +3's spec and an empty directory).
  +3DOS's errors printed in their words (`File not found, 0:1`: codes 64 on, zo_report), 128 BASIC's lettered (b, d,
  e, h, k, n as measured). The menu's foot: `Drives A: and M: available.` (`Drive M: available.` without a disk). The
  Loader: a bootable disk (its first sector's 512 bytes sum to 3) has that sector put at FE00 in RAM 4 7 6 3 (1FFD
  07, 7FFD 03) and run at FE10, SP FE00, interrupts off; else its DISK file (`LOAD "disk"`); else the tape (the
  default made T, `Insert tape and press PLAY` / `To cancel - press BREAK twice` under).
- **zxdos.h:** drive A is the controller's disk (`zxfdc.h`: its image, the sectors written over it), read and written
  a sector at a time in C. Its format from the spec in track 0's first sector (type 0 or 3; else the +3's own: 40
  tracks of 9 sectors of 512 from R 1, a reserved track, 1 KB blocks, 2 of directory; a CPC disk by its sectors' IDs
  0x41 / 0xC1), 8-bit block numbers (255 blocks, 64 entries at most), user 0's files, each beginning with its 128-byte
  header (`PLUS3DOS`, 1A, 1, 0, the length with the header, the +3 BASIC header at 15, at 127 the sum of the 127
  before it). A write goes into the controller's RAM a sector at a time, and waits a frame (`PH_DSAVE`) while 16 are
  waiting there, which the app keeps in the library then ([disks.md](disks.md)); the data first, the directory last.
- **+3DOS's calls** (`zxdos.h`'s second half, the +3 manual's part 27 of chapter 8): ROM 2's page has the jump table
  at 0100h, a hand-over at each of its 53 entries (ZT_DOS: `zd_call`, the routine from its place; `zxos_font` puts
  them in ROM 2's page only), carry set done, else A the error. Files 0-15 on drive A (OPEN's access, create and open
  actions, .BAK; CLOSE writes the header and the entries, ABANDON, REF HEAD: IX its 8 bytes in page 7 at FF00h; READ
  and WRITE with page C at C000h, page 2 at 8000h, page 5 at 4000h; BYTE READ / WRITE, soft EOF; GET / SET POSITION,
  GET EOF), CATALOG (13-byte entries after the one given, sorted), FREE SPACE, DELETE, RENAME, BOOT, SET DRIVE / USER
  (A and M, user 0), SET ATTRIBUTES, REF XDPB (page 7, FFC0h), the DD routines on the controller's disk (READ / WRITE /
  CHECK SECTOR in C, FORMAT, READ ID, LOGIN, SEL FORMAT, L XDPB, DRIVE STATUS, EQUIPMENT; L READ and L WRITE hand
  their command bytes to the controller itself), the rest answered done. A write that fills the controller's RAM goes
  on through DOSW (0068h: ZT_DOSW, the time passing so the app keeps the sectors). Not done: drive B, M: through the
  calls, OPEN DRIVE; ALERT is never called. Measured: a program that keeps BANKM / BANK678, pages ROM 2 and page 7,
  opens, reads, makes a file with its header, writes, closes and asks the free space gives the same on the reference
  +3 ROMs (`tests/zx/rom_host.c`'s `p3dos_calls`).
- **Not yet:** Options' Print, the syntax check, the Calculator on the full screen (it edits at the foot), the RS232
  (LPRINT goes to the printer's channel: nothing), the calculator's 128 entries, COPY from M: to the disk.

## Channels of a program's own

A program may point a channel's output (CHANS) at its own routine: RST 16 jumps to it with A, as on the original; BASIC's
PRINT and LPRINT through such a channel queue their characters (`zb_out`, up to 512 a statement) and, the statement
done, hand each to the routine on the Z80 (A the character, CURCHL its channel; its return OUT_RET, 0x00D8: the next).
The printer's channel P (FLAGS bit 1) goes to the ZX Printer ([printer.md](printer.md)).

## Entry points

What programs call in the original 48 BASIC ROM was counted: 43,949 files (30,709 titles) of a Spectrum software
archive, each run on the original ROMs for a minute (a tape loaded with LOAD "" or the 128's Tape Loader, a disk
booted, a snapshot loaded; keys pressed now and then), every entry into the ROM from code in RAM logged with how it came
(CALL, RST, JP, a RET to a pushed address, an interrupt), its registers, and the ROM bytes read as data. Ranked by
titles, 249 addresses are entered by 20 titles or more. ZX/FM's ROM serves them in that order; each is measured on the
original as a black box (`tests/zx/entry_host.c`: the same registers and memory given to both ROMs, the entry CALLed,
then the registers, flags, memory changed, T-states and R compared) and written to that behaviour, never to the
original's code.

The same as the original's in registers, flags, memory, T-states and R, and in the bytes they leave on the stack below
its pointer (entry_host's cases, required by the test; the room under the stack filled first, so each byte written is
seen): KEY-SCAN 0x028E (a model of its scan: 59 T-states and 9 fetches a half-row, -2 / +2 a half-row with keys, 27 /
4 a bit looked at, 24 / 5 a key, its ends 41 / 6 no key or one, 53 / 8 CAPS SHIFT first, 65 / 10 SYMBOL SHIFT first,
88 / 15 two keys, 82 / 10 a third: a program that times it or keys on R after it sees the original's), K-TEST 0x031E,
K-DECODE 0x0333 (every main key in every mode, shift and FLAGS2's CAPS LOCK; its tables at the original's addresses,
0x022C-0x028D), KEYBOARD 0x02BF (KSTATE's two sets: a held key's count down and freeing, the repeat by REPDEL and
REPPER, a new key into the second set when both are free, LAST_K K-DECODE's code in MODE and FLAGS' mode, FLAGS bit
5; each of its nine ways out with its own registers and time), the interrupt 0x0038 (its pushes in the original's
order, its CALL's return address and KEYBOARD's left on the stack, its time by FRAMES' carries: 882 T-states and 119
fetches with no key), BEEPER 0x03B5 (each of the port's writes at its T-state: HL the half-cycle, 4 HL + 118
T-states, DE + 1 cycles; the first 229 - 16 (L & 3) T-states in, the end 60 after the last; BORDCR read 85 T-states
in), LD-BYTES 0x0556 and the points programs enter it at (0x053F its end, 0x0557, 0x0559, 0x0561, 0x0562, 0x0569-0x056C,
0x0580 the pilot, 0x058F the sync, 0x05A3 and 0x05A9 the bytes, 0x05E3 and 0x05E7 the edge waits: see "LD-BYTES"),
BREAK-KEY 0x1F54, PIXEL-ADD 0x22AA, BORDER's end 0x229B (its OUT 8 T-states in, BORDCR written 13 before its
end), CL-ADDR past its subtraction 0x0E9E (A the line), TEMPS 0x0D4D, CL-SET 0x0DD9 (the lower screen's line 16 - B -
DF_SZ; with the printer in use P_POSN C and PR_CC 5B00 + 33 - C, B and TV_FLAG not looked at), CLS 0x0D6B, CL-ALL 0x0DAF, CLS-LOWER 0x0D6E (DF_SZ 2 to 24: the lines cleared, DF_SZ 2 after), the temporary
colours made permanent 0x1CAD, NUMERIC 0x2D1B, the letter test 0x2C8D (carry set for A-Z and a-z: Z80 code in
ZX/FM's ROM, its flags and times as measured for every A and F), a statement's end 0x2048 (zero set for ENTER or ':':
Z80 code too, as measured for every A and F), the room test 0x1F05 (BC bytes on the calculator stack with 80 to spare
below SP: DE STKEND + BC, HL that + 80 - SP, carry set; else report 4: Z80 code, its registers and time as measured),
CHAN-OPEN past the stream 0x1615 (HL the channel: made current, its flags; R's DE kept), JP (HL) 0x006F (Z80 code),
BC-SPACES RST 30 (BC bytes made at STKBOT, the calculator stack moved up, WORKSP kept; the room's last byte a copy of
the one below it, the others as they were; DE its first, HL its last, F LDDR's; 2,380 T-states and 21 a stacked byte
without contention), a 1-character string of A 0x35D0 (a byte made at STKBOT, the string stacked, FLAGS bit 6
reset; HL the byte, DE STKEND, BC 1), GO TO from the calculator stack 0x1E67 (FIND-INT2; past 61439 report B; NEWPPC
the line, NSPPC 0, in run mode or not; A H with CP F0's flags, D 0), CL-SCROLL of the whole screen 0x0DFE (B 17,
then 0x0E00), the print position stored 0x0ADC (the printer P_POSN C and PR_CC HL; the lower screen ECHO_E and S_POSNL
BC, DF_CCL HL; the upper S_POSN BC, DF_CC HL; carry kept), past a number's hidden form 0x18B6 / 0x18BA (Z80 code),
RANDOMIZE from the calculator stack 0x1E4F (FIND-INT2, then RANDOMIZE's end; 5 T-states less for 0 than that end
entered directly) and SEED from FRAMES 0x1E56, as Z80 code each fitted to the original's flags and times for every A
and F: a small integer's sign and value from HL 0x2D7F (C the sign byte s, E (low XOR s) - s, D (high + s + that
borrow) XOR s), a letter or digit 0x2C88 (NUMERIC, then on into the letter test), ')' or a statement's end 0x2045, the
current channel's letter 0x21D6 (HL its address, zero set for K), a '#' stream 0x2070 (else back with carry set; '#':
the expression after it in run mode, FIND-INT1, the stream opened as CHAN-OPEN does, FLAGS bit 6 set, the carry reset;
its time about the original's), the hidden forms of numbers taken out of a line 0x11A7 (Z80 code through RECLAIM-2,
HL to the ENTER), a block graphic's pattern 0x0B38 (MEMBOT's 8 bytes from B's low 4 bits: rows 0-3 bits 0 and 1,
rows 4-7 bits 2 and 3, 0F the right half, F0 the left; A the lower half's byte, B (B >> 4) | (B AND 1) << 4), PO-ATTR's
part with HL the attribute 0x0BE4 (ATTR_T through MASK_T, INK 9 and PAPER 9), ')' else ENTER printed when running
0x1FF2 and back from the caller's caller while checking syntax 0x1FC3 (Z80 code: CALL 0x2530 into GET_PC), a print
position item 0x204E (Z80 code: ';', ',' the comma control through RST 10 when running, a quote ENTER when running;
then the next character, zero set, and at a statement's end or ')' back from the caller's caller), GET-CHAR RST 18 and
NEXT-CHAR RST 20 (CH_ADD on first) (the character at CH_ADD, the codes below 21 but ENTER passed over, 10-15 with a
value, 16 and 17 with two; HL and CH_ADD at it, F CP 21's or at ENTER CP 0D's; 69 / 130 T-states, each code passed
over 148, 213 with a value, 214 with two, 164 for 18-20), STACK-BC past its IY 0x2D2F (IY kept, 14 T-states less),
the lower screen's position to its last line 0x0D94 (TV_FLAG bit 0 set, then CL-SET with BC 1721), the line number
at E_LINE's start 0x19FB (BC it, 0 for none, BREG then B; CH_ADD past its digits; past 9999 report C with X_PTR
there; MEMBOT's mem-0 the number, mem-1 it less its last digit, mem-2 10; A C, DE MEMBOT, HL STKEND; F as measured,
fitted without its reason; the time about), a colour item from the calculator stack 0x2207 (TVDATA A, FIND-INT1, then
0x2211's work with D the value; BC and HL as FIND-INT1 leaves them, E STKEND's low byte), 0x20A0 (DF_CC the cell at
S_POSN, SCR_CT 19 - S_POSN's line, then CLS-LOWER), the print position from B the line and C the column 0x0A9B
(the upper screen S_POSN and DF_CC; the lower ECHO_E, S_POSNL and DF_CCL on its line B, the lower screen grown and
scrolled a line at a time while B is past its last; A and E C, D 0; times as measured, the growth's without
contention), GO SUB's end 0x1EF9 (Z80 code: HL pushed and ERR_SP at it, DE pushed, GO TO from the calculator stack,
LD BC,20 and on into TEST-ROOM, whose RET goes to that DE; its CALL's bytes are the I 1E vector's word), SCREEN$
0x2538 (line C, column B, no range checked: CHARS' 96 characters tried against the cell, each plain or inverse by its
first row; found, a 1-character string made at STKBOT and stacked; else an empty one at the cell, its first byte the
cell's first + 1; the time by the rows each character matched, as measured without contention), CL-SET with BC 1821
0x0DD6 (the channel's home), CL-ADDR past its first step 0x0E9F (the line's thirds from D, its rows from A; DE kept),
BREAK-KEY's second half 0x1F5A (Z80 code: port FEFE through RRA), a digit printed 0x15EF (E 30, A + 30 through RST 10),
STK-TO-BC's second half 0x2314 (FP-TO-A, report B past 255; C 01 or FF by the sign, B 0), STACK-BC's end 0x2D34
(A E D C B stacked as they are; B kept), a stream off the calculator stack opened 0x207C (FIND-INT1, report O for a
stream not open, CHAN-OPEN's work, the carry reset), a line number at HL printed in 4 places 0x1A28 (its two bytes
high first, HL on one, leading zeros as spaces, the thousands '0' + n / 1000; its time per place as measured),
SCF and RET 0x0603 (Z80 code), RST 10's body past its JP 0x15F2 (10 T-states and R 1 less), STACK-BC's LD IY's last
byte 0x2D2E (5C, LD E,H, then 0x2D2F), the free room 0x1F1A (Z80 code: TEST-ROOM for 0 bytes, BC = HL), PO-ATTR's
part with D the mask and E the colour 0x0BE8, GO SUB 0x1EED (Z80 code: the caller's return into DE, SUBPPC + 1 and
PPC onto the stack, SP odd, then 0x1EF9; 8 T-states short of the original's), DE the K channel's input address
0x1113 (Z80 code, carry set), LDDR and RET 0x1661 (Z80 code), ENTER's own step 0x0A4F (BC the position stored as the
channel's, ENTER as RST 10 prints it, the lower screen grown when needed; 841 / 947 T-states, a growth 22,165),
GO TO's line already in HL 0x1E6C (as 0x1E6A, BC kept), NEWPPC HL and NSPPC D 0x1E73 (Z80 code), a channel's
addresses at HL 0x0D9F (DE its output, 10A8 its input, CL-SET with BC 1721) and 0x0DCF (DE its output, CL-SET with
BC 1821), SET-MIN at HL 0x16B3 (as 0x16B0, the editing area at HL), HL E_LINE - 1 0x2BEC (Z80 code), OVER's end
0x2220 (D past 1 report K; P_FLAG bit 0 from A's bit 0; B 01, C A, A 01, HL 5C92), CHAN-OPEN 0x1601 (each channel's flags: K and S through TEMPS), CH_ADD's
helpers 0x0074 / 0x0077 / 0x0078 / 0x007B, SKIP-OVER 0x007D / 0x007F, the RETs programs CALL for their own address
(0x0052, 0x007C, 0x1792) and 0x1FC6 (POP HL; RET Z; JP (HL)); in registers and memory PR-STRING 0x203C and RST 10
(through RST 10: a channel of the program's own gets each character, on the other register set as the original's: HL
its routine's address, DE CURCHL + 1, BC the other set's, and above the caller's return the words 2758 and 15FE; its RET
to 0x15FE pops 2758 into HL, then EXX and RET there give the caller its registers back (measured; a modem program pops
those words); its time too for a character, a control code, AT and TAB printed plainly). The channels' first records
lie at 0x15AF as the original's (K, S, R, P and 80: programs copy them back from there). ECHO_E follows the lower screen's position and TVDATA a control code and AT's / TAB's first
number, as the original's.

The same in all of those as well: PRINT-OUT's control codes with their numbers 0x0A90 (INK, PAPER, FLASH, BRIGHT,
INVERSE, OVER with 8 and 9, report K; AT on the upper screen), SET-MIN 0x16B0, SET-WORK 0x16BF, SET-STK 0x16C5, STK-FETCH
0x2BF1, STK-PNTRS 0x35BF, STK-STORE 0x2AB6 / 0x2AB2 / 0x2AB1, STACK-NUM 0x33B4, TEST-ZERO 0x34E9, RANDOMIZE's end 0x1E52
(TEST-ROOM's flags, report 4), STACK-BC 0x2D2B and STACK-A 0x2D28 when CALLed (0 0 C B 0 onto the stack; IY 0x5C3A, AF
0x3334, BC 0x005C, DE STKEND, HL the number; USR's return to 0x2D2B stays USR's), FP-TO-BC 0x2DA2, FP-TO-A 0x2DD5,
FIND-INT1 0x1E94, FIND-INT2 0x1E99 (but their time on the calculator's path, and BC past their range), PIXEL-ADD's inside
0x22B0 / 0x22B1 / 0x22B2, BORDER 0x2294 / 0x2297, HL=HL*DE 0x30A9, PAUSE 0x1F3D and its end 0x1F4F (ZX/FM's own loop: the
interrupt's return address on the stack is ZX/FM's), MAKE-ROOM 0x1655, RECLAIM-1 0x19E5, RECLAIM-2 0x19E8 (the 14
pointers moved; their time uncontended), CL-LINE 0x0E44 (B lines from the bottom cleared in ATTR_P, or BORDCR when
TV_FLAG bit 0 is set; the time by B as measured from the top border), CL-SCROLL 0x0E00 (the B lines over the bottom one
each take the line under it, pixels and attributes, then the bottom line as CL-LINE leaves it), PLOT-SUB 0x22E5 (COORDS,
the pixel set, reset by INVERSE, XORed by OVER, then the cell's attribute as PO-ATTR makes it; the time by the pixel's
bit and the colours' 9s). In registers and text: PO-MSG 0x0C0A, ZX/FM's own loop through RST 10 (message A of the table
at DE, each message's last byte with bit 7 set, a table's first entry its leader: message A is A + 1 entries in; BC the
print position after it, A and F as the original's leave them by the last character); a call with DE at one of the
original's tables (the keywords 0x0095, the tape's messages 0x09A1, the reports 0x1391, 0x1536: ", " then the start's
line) prints ZX/FM's own text of that message. The keywords' table itself is in ZX/FM's ROM at 0x0095-0x0204 (the
user's decision: programs read it as data), written from ZX/FM's keyword list (a leader, then RND to COPY, each last
character's bit 7 set): byte for byte as programs read the original's, the I 00 and I 01 IM 2 vectors with it; the
other tables (0x09A1, 0x1391) are not there. PO-ABLE 0x0AD9 in
all for a character, a block graphic and a UDG (A printed at B C / HL, the position kept on as PRINT-OUT keeps it); a
keyword there not yet (its leading space). BEEP 0x03F8 in registers and in each of the port's writes but the first's
time (the pitch and the duration off the calculator stack, BEEPER as BASIC's BEEP gives it; the calculation's time as
an average, within 300 T-states). The same in all: LINE-ADDR 0x196E (from PROG, each line's number compared high byte
with B then low with C, the first not below it the line, DE the one before; a high byte from 0x40 on ends it), the
calculator's exchange 0x343C, the colour items 0x2211 (A 10 INK, 11 PAPER, 12 FLASH, 13 BRIGHT, 14 INVERSE, any other
OVER; D the value into ATTR_T / MASK_T / P_FLAG as PRINT's colour controls set them, 8 transparent, 9 the contrast;
report K past the item's range), 0x039A (A XOR 0F, then back), 0x162C (JP (HL)), 0x3008 (every flag but the carry
reset, nothing else), 0x22DF (PLOT with BC its point: PLOT-SUB then TEMPS; PLOT-SUB 0x22E5 keeps COORDS before its
range check, also when y is past 175 and report B follows), 0x0CD2 (the whole screen scrolled as CL-SCROLL with B 23
does it, then 0x0CD5's work), DRAW-LINE 0x24BA (from COORDS, C |dx| and B |dy|, E and D their signs; n the longer, m
the shorter, a count from n / 2 adding m each of n steps, at n or more taking n off and stepping both ways, else along
the longer; each point through PLOT-SUB; x past 0-255 report B before the point, y past 175 B after COORDS has it; A
and C the count after, B 0, H n, L m; 82 or 77 T-states, 156 a step along, 167 both ways, 10 more a point at x 255,
PLOT-SUB's own: without contention; BASIC's DRAW steps the same way, the points before one off the screen drawn), 0x2477
(DRAW x,y off the calculator stack: y, then x, each FP-TO-A, BREG |y|; DRAW-LINE, then TEMPS), 0x24B7 (STK-TO-BC, then DRAW-LINE: 39 T-states less than the two entered one after
the other, 36 for y below 0), 0x22DC (STK-TO-BC, then PLOT at BC: the same 39 / 36 less), 0x0E88 (whatever A, F, D
and E: HL and BC C's bits 0-2 x 2000 + B x 20; A H rotated right three times, less 1, OR 50; D it, E L; F S Z P/V A's,
bit 5 C's bit 0, bits 3 and 4 B's bits 6 and 7, carry C's bit 3; 116 T-states), 0x0E9B (CL-ADDR from B: the line 24 - B from the top, HL its first byte, D the line, E
kept, A H with OR's flags; 70 T-states), 0x22CE (POINT with B y and C x: past 175 report B, else the pixel's bit
stacked through STACK-A; 993 + 17 (x AND 7) T-states), 0x22F0 (PLOT-SUB's tail:
A rotated right B times, 0 being 256, the mask; the byte at HL combined as PLOT-SUB's, PO-ATTR on HL's cell; 238
T-states and 17 a turn without contention), 0x19B8 (NEXT-ONE: HL a line or a variable; DE the next, BC the size,
HL kept; A and F as measured by kind), STK-TO-BC 0x2307 (y then x off the calculator stack, each FP-TO-A: B |y|, C
|x|, D and E their signs, BREG |y|; the stack's words below as the original's), 0x0555 (a RET), 0x0A8A with a colour control (PRINT-OUT's control parameters, programs' channels jump there: DE the
channel's output address, TVDATA the control, A its value: INK to BRIGHT jumped to the colour items, INVERSE and OVER
called; AT in range 0x0A9B's work, the lower screen grown as there, 119 T-states more; TAB printed, its registers
after not as the original's (AF, HL: the last space's) nor its time), 0x0A5F in memory (PRINT's comma on the current channel, BC not used; BC the position after, D 0; HL and time
not), 0x03D4 (BEEPER's loop entered with the caller's registers: the port A XOR 10 at the first edge, bit
4 turned at each; after an edge leaving bit 4 clear it ends if DE is 0, else DE down by one; the first edge 1,079 + 16
C + 1,024 (B - 1) T-states in (B and C 0 as 0: B 0 the edge 1,024 sooner than B 1), half-cycles of 118 + 1,024 H +
16 L + 4 for each NOP before 03D4 that IX enters at; AF 0044, B H, C the last value out, DE 0; 0x03D1-0x03D3 are those
NOPs, entered too), 0x1634 (the K
channel's flags: TV_FLAG bit 0 set, FLAGS bit 5 reset, FLAGS2 bit 4 set; then TEMPS), 0x1642 (the S channel's: TV_FLAG bit 0 reset, then TEMPS), 0x1FF8 (ENTER printed: RST 10 with A 0D,
BC DE HL kept; the lower screen's growth makes DF_CC again from S_POSN, as the original's, and RST 10 charges each
growth's time as 0x0A9B measured; with FLAGS bit 1 set, whatever the channel, the ENTER is the printer's, as the
original's: its line printed, a run of 8 rows, 2,787,253 T-states with the ZX Printer attached, 9,534 and nothing
changed without it; AF 0018, BC DE HL kept, the interrupts off through it and enabled at its end), 0x0D34 (jumped to by an adventure
engine to quit: the machine starts again, 439 T-states before the start's own; whatever the registers, the stack, DF_SZ
and TV_FLAG), 0x0EDF in registers and memory (the printer's buffer 5B00-5BFF cleared, PR_CC's low byte 00 and its
high byte kept, then CL-SET with BC 0021 on the current channel; time without contention), 0x107F (where ERR_SP points
while the original's editor or INPUT runs, so in a snapshot taken then: a report there sounds the rasp, BEEPER with HL
1A90 and DE RASP, ERR_NR FF, and ZX/FM's editor goes on, its own report address at ERR_SP from then), 0x2530 (BIT 7 of FLAGS, then
back), 0x192A (one digit of HL by -BC, HL the rest, printed through RST 10 as '0' + it and E made '0'; a 0 prints
E, or nothing when E has bit 7 set; ZX/FM's own code for it, time but RST 10's as the original's), 0x0802 (a block loaded through LD-BYTES, a failure report R). In registers (B aside): LOOK-VARS 0x28B2 (measured on whole programs, `tests/zx` stmt_host: the name at CH_ADD, CH_ADD
after it ('(' not passed); C its first letter's 5 bits + 60 a one-letter number, 20 a longer one, 40 a string, an
array nothing more; FLAGS bit 6 set for a number; A the next character; found while running: HL the variable (a
longer name's: one on), DE the name's start, carry reset; else HL the start, DE the start + 1, carry set; not a
letter: report C). In registers:
SCANNING 0x24FB (run mode: a number as EXPT-1NUM leaves it; a string its place and length on the calculator stack, a
literal alone pointing into the text, any other made room for at STKBOT and copied there (a literal's slice too, which
the original points into the text); FLAGS bit 6 reset; F 4A after ENTER, else 22 and the next character's bit 7),
EXPT-1NUM 0x1C82 (run mode: the numeric expression at CH_ADD through ZX/FM's own evaluator, its value onto the
calculator stack, FLAGS bit 6 set, CH_ADD at the character after it; A and C that character, F 18, DE 0078, HL
CH_ADD; a string report C; syntax checking only passes over the expression, the hidden forms of its numbers not
written as the original's are), 0x1C7A (two such expressions with a comma between, both onto the calculator stack; DE
002C; no comma: report C, X_PTR at the character found), 0x36AF (the calculator's INT called directly: BREG B, the top number the integer at or below it; A 33 F 65, C 5C, DE
STKEND, HL the number), 0x335B (the calculator's entry, CALLed or RET to with the literals after: RST 28's work). In registers and memory: 0x0C3B (A printed through RST 10, DE and HL kept, BC the print
position, after 09 the column one on though the position kept is not; keywords as RST 10 prints them). Machine code going on with the program instead of returning from its USR (measured
on whole programs, `tests/zx` stmt_host): 0x1B76 (BREAK first: report L) and 0x1B7D: the statement it ran from is
left as it stands (not finished, not run again); a jump the code set (NSPPC not FF) is taken, else the character at
CH_ADD decides: `:` the next statement, ENTER the next line (or the command's end, 0 OK), anything else report C (USR
in the middle of an expression); SP, IY and the interrupt as the code leaves them. In registers and time, memory but for the word under the new stack: 0x1EB7, CLEAR's
work with BC its number (report M past P_RAMT or under STKEND + 100; the variables gone, RESTORE, RAMTOP BC, ERR_SP and
SP BC - 3 with the word under the return address there (the caller's error address), CLS, COORDS 0; F as P_RAMT - BC
leaves it; BC that word, HL the return address). In registers, memory and the tape's signal: 0x0708, adventure systems' SAVE (ZX/FM's own
SA_708: the header at IX given type 3 and BC as its start, "Start tape, then press any key." on the lower screen till a
key, BREAK report D; the header, a second's gap, then the header's length of bytes from BC, through SA-BYTES; its time
from the call to the first edge not yet the original's). In registers and memory: OUT-NUM-1 0x1A1B (BC printed without padding, its thousands as
'0' + BC / 1000, BC FFF6 after; from 32768 on "0" alone, BC kept; its time within 130 T-states). In registers but the E
form, and text: PRINT-FP 0x2DE3 (the number off the stack, as PRINT shows it). In the result: the calculator's
subtraction 0x300F, addition 0x3014 and multiplication 0x30CA on the numbers at HL and DE (the result at HL, bit for
bit; the second number's bytes, the other registers and the time not yet).

**LD-BYTES** (`fw/core/zx/zxload.h`): measured on the original's bus (each port read, port write and memory write with its
T-state; the ULA's contention off, then on) and made as a timed state machine: each access at the original's T-state,
its contention through the bus's own functions, its fetches counted for R, its registers, flags and stack bytes as it
leaves them. The edge wait reads the port 0x7FFE every 59 T-states, B one up before each (at 0: back, Z set); an EAR
level not C's bit 5 is an edge: the border ((C AND 7) OR 8) written 60 T-states after the read, C's bits turned. Its
calls: the first edge (a timeout tries again; SPACE ends it), a second's wait (HL 0x0415 rounds of B's count down),
256 pilot pulse pairs from B 0x9C, each over 0xC6 (else from the first edge again), halves from B 0xC9 till one under
0xD4 (the sync), then each byte's 8 bits as pulse pairs from B 0xB0 (a byte's first 0xB2), a 1 over 0xCB; the flag
first (another: back), the bytes stored at IX or (VERIFY) compared, DE counted down, H their XOR, the parity last;
its end (0x053F, pushed first) AF kept, the border from BORDCR, SPACE read (report D), interrupts on. A program's call
into its middle starts there with the program's registers and stack (0x0562: no end pushed, its RET back to the
program, interrupts left off). `tests/zx/entry_host.c` compares every bus access of both ROMs (106,000 a block) on
standard blocks, VERIFY, a flag or checksum wrong, silence, no tape, loads into the screen, the stack in contended RAM,
and turbo blocks across each limit; ZX/FM's runs it a turn a run of the sound from `LD_RUN`'s loop, its next turn
timed to its next access.

**Contention.** The ULA delays an access to its RAM (0x4000-0x7FFF, the system variables' too) or port while it draws
the picture's lines. BEEPER, BORDER's end and LD-BYTES make their contended accesses at the original's T-states, so their time
and their port's writes are the original's wherever in the frame they are called (the test calls them from each T-state
of a picture line). The other entries' times are the original's as measured from a call in the frame's top border (the
test's start, the interrupt's place): their own contended accesses (system variables, the screen) are not timed one by
one yet, so a call among the picture's lines can differ by their contention.

ZX/FM's own editor and TR-DOS prompt take a key from KEYBOARD's record of the key it took (its number and shifts),
decoded as the editor reads keys, not from LAST_K, which holds the original's code for the mode in use.

Not yet the same: AT printed in the lower screen past its lines (the original grows the lower screen, DF_SZ; ZX/FM's
ignores the AT); RST 10's time for a keyword, a comma and a scroll; the entries further down the ranking.

## The measure

`tests/zx/compat.c` runs each program the same way on the reference ROMs (`ZXFM_REFS`) and on ZX/FM's, side by side
(`tests/zx/run.sh` -> `build/tests/zx/compat.txt`): a tape LOAD "" typed on the 48K (the 128K models too with
`--128`), 25 s with a key at 10 s; a snapshot loaded, 10 s. A row: the blocks loaded, how it ended (running, the pc in
the ROM or in RAM; or a report, read with that ROM's characters), the addresses of the original ROM entered where
ZX/FM's has no routine (`[?340F x1]`: its free space returns to the caller, `zxos.unknown`), the share of the screen's
memory that came out the same. The corpus: ZX/FM's demo tapes, `ZXFM_PROGRAMS`, the files under `ZXFM_CORPUS`
(read as data). 2026-11-26, the 48K and the 128K (`--128`, Tape Loader from either ROM's menu), 22 files: ZX/FM's
demo (the .tap, the .tzx, the turbo), AGONIA, THE LAST, 128DEMO, ANTARES2, MUSIC MAKER, 8-BIT BACH (its picture whole:
LOAD's messages kept off it by POKE 23739,111), 128 MUSIC and CAROLS on the 128K (its texts kept on the RAM disk as
strings), the snapshots: as on the originals, the screens 94-100 % the same (the rest the characters' shapes); three
stop with the same report on both (a program's own error; MR JONES side 1 on the 128K back to the menu at the next
key, as the original's); GYRON waits for its next blocks on both. MR JONES side 2's loader jumps into the original
calculator's middle (0x340E, a stack of the calculator's own addresses: a decoder made of its routines): it stops
with report 4 (not an interface ZX/FM's ROM can offer). A snapshot saved while the original ROM was in the middle of
a routine (BEEPER 0x03D4, PIXEL-ADD 0x22B1) goes on in its caller.

## The assembler

`tools/zxasm.py` (Python 3, its standard library only) assembles the ROMs' Z80 code in two passes into a C header
that the firmware and the emulator include.

    python3 -I tools/zxasm.py SRC.asm OUT.h [--bin OUT.bin] [--lst OUT.lst] [--name NAME] [--prefix PREFIX]
                              [--size N] [--fill 0xFF] [-D NAME[=VALUE]]...

- **The header:** the licence lines, a line naming the source, `static const uint8_t NAME[SIZE] = { ... };` (16 bytes
  a line), then `#define PREFIX<NAME> 0x1234u` for each global name, labels and EQUs alike (in capitals, any character
  but a letter or a digit as `_`; a negative EQU as `(-N)`). NAME is OUT's file name unless `--name` gives one,
  PREFIX NAME in capitals and `_`. Two names that come out the same are an error.
- **The image** starts at 0x0000 and ends at the last byte written, or is `--size` bytes (a byte past it is an error);
  bytes never written are `--fill` (0xFF). `--bin` writes it raw, `--lst` a listing (address, bytes, the line).
  `-D` gives a name for IF, IFDEF and expressions (1 without a value).
- **Errors** name the file and the line and show the line: an unknown instruction or operand, an undefined or doubly
  defined name, JR / DJNZ or (IX+d) out of reach, a value too large for its byte (-128..255) or word (-32768..65535),
  a byte written twice (ORG areas overlapping), a failed ASSERT. After any error the exit status is 1 and nothing is
  written.

**Instructions.** The Z80's documented set, every form, and the undocumented IXH IXL IYH IYL (in LD, the 8-bit
arithmetic, INC, DEC), SLL (also SL1, SLI), IN F,(C) (also IN (C)), OUT (C),0 and the DDCB forms that copy their result
into a register, written `RLC (IX+d),B` and `SET 3,(IY-1),A`.

- Mnemonics and registers in any case. The A of the 8-bit arithmetic may be left out (`SUB B`, `ADD B`); `JP HL`
  is `JP (HL)`; `EX HL,DE`, `EX HL,(SP)` and `EX AF,AF` are accepted.
- An operand in parentheses as a whole is memory: `LD A,(5+3)` reads 0x0008, `LD A,(5+3)*2` loads 16. `(IX)` is
  `(IX+0)`; d is -128..127.
- JR and DJNZ reach -128..+127 from the next instruction (JR's conditions NZ Z NC C); RST takes its address (0x00,
  0x08 ... 0x38); IM 0, 1 or 2; a bit 0-7.

**Syntax.**

- `;` starts a comment.
- A label is a name followed by `:`, or a name at column 0 (a word at column 0 that is a mnemonic or a directive is
  that instruction). `.name` is local to the global label before it (an address label; an EQU does not open a scope)
  and reachable elsewhere as `global.name`. Names are case-sensitive; a register's or a condition's name is none.
- **Directives:** `ORG`; `DB` (also `DEFB`, `BYTE`, `DM`, `DEFM`: values and strings); `DC` (as DB, bit 7 set on
  the last byte of each string); `DW` (also `DEFW`, `WORD`); `DS n[,fill]` (also `DEFS`; fill 0); `ALIGN n[,fill]`
  (without a fill the bytes are skipped, not written); `NAME EQU expr`, `NAME = expr`; `ASSERT expr[,"message"]`;
  `INCBIN "file"[,offset[,length]]` and `INCLUDE "file"` (relative to the source naming them); `IF expr`,
  `IFDEF NAME`, `IFNDEF NAME`, `ELSE`, `ENDIF`; `END` (the rest is not read). A label on ORG or ALIGN takes the
  address after it.
- **Strings** in double quotes, or single quotes (one character in single quotes is a value): printable ASCII and the
  escapes `\" \' \\ \0 \n \r \t \xHH`.
- **Numbers:** decimal; hexadecimal `$1F`, `0x1F`, `1Fh` (a digit first: `0FFh`); binary `%101`, `0b101`, `101b`;
  characters `'A'`.
- **Expressions,** in C's precedence: unary `- + ~ !`; `* / %` (dividing toward zero, as C); `+ -`; `<< >>`;
  `< <= > >=`; `== !=`; `&`; `^`; `|`; `&&`; `||`; parentheses; `$` (the address of the line's first byte);
  `LOW()` and `HIGH()`.
- **Forward references:** an instruction's or data's value may name anything in the source, an EQU too. ORG, DS, ALIGN,
  IF and INCBIN take values known where they stand: names defined above them (an EQU above included once the names it
  uses are).

**Tests.** `tests/zx/asm_test.py`: a table of instruction lines and their encodings for every group and prefix, the
directives and expressions, error cases that must fail, the command line; with `ZXFM_REFS`, every opcode of a
reference's opcode lists assembled from its mnemonic. `tests/zx/asm_run.asm` and `asm_host.c`: a program run on
ZX/FM's Z80 core, each instruction group's results checked against the same work done in C. Both in `tests/zx/run.sh`.
