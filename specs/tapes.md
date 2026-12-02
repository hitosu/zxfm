<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Tapes

One tape at a time, a `.tap` (each block a 16-bit length, then its flag byte, data and checksum) or a `.tzx` (its
blocks by their IDs), a file of the library in the flash, played from where it lies ([library.md](library.md)): an
upload puts it in, so do EDIT on a tape in the menu's FILES and TAPE > AUTOLOAD (with no tape in, the newest tape).
A tape is taken when every block is whole and one holds data; the PLAY LED is lit while a tape is in, and blinks while
its signal runs. A tape whose BASIC programs use 128 BASIC's words (PLAY, SPECTRUM; outside strings, REMs and numbers),
put in or AUTOLOADed on the 16K or the 48K, says so: the toast `THIS TAPE NEEDS A 128K` (4 s, instead of the usual one);
the machine stays as it is (48 BASIC stops at those words with C Nonsense in BASIC, as the original 48K does; MACHINE
picks a 128K-class machine). A tape sent to the FM-1 from a page goes into the library and is put in, never started
(AUTOLOAD starts it; the emulator page's OPEN, on its own machine, AUTOLOADs).

## INSTANT (the default)

When 48 BASIC's LD-BYTES (0x0556) is about to run, with 48 BASIC's ROM paged in (the 48K's, the 128K's ROM 1) and a tape
in, the machine does what the routine would have done with the tape's next block that holds data (a `.tap`'s block; a
`.tzx`'s standard 10, turbo 11 or pure data 14, or a generalized data block 19 whose data are bytes as they stand: two
data symbols, the second's pulses longer than the first's, whole bytes), at once:
- A holds the flag byte wanted, DE the length, IX where, carry set LOAD (clear VERIFY);
- the block is the one wanted and whole when its flag is A, its checksum right and its length DE + 2: its data go to
  IX on (VERIFY compares them instead), IX moves past them, DE becomes 0;
- its data copied a page's stretch at a time (a 48 KB block inside one half: measured on the FM-1, a 29 KB block's
  half 3.3 ms of 5.8);
- carry set when the block was the one wanted and whole, clear when not; then on through the routine's own end
  (SA/LD-RET, 0x053F: the border as it was, interrupts on again, BREAK seen) to its caller, as the ROM's routine
  returns. A search for a block the tape does not hold stops with BREAK there.
- When the signal had already begun a block (a custom loader stopped and the ROM's loader asked), that block is the
  one given.

Any program that loads through the ROM loads at once (the 48K's LOAD, the 128K's Tape Loader, a BASIC loader's LOAD ""
CODE).

## REAL: the tape's signal

A custom loader (a turbo or protected tape) reads the EAR bit itself: for it the tape plays as a cassette does, pulse
by pulse at its T-state on EAR in (bit 6 of the ULA's port), brought up to date at each read of the port:

| Block | The signal |
|---|---|
| a `.tap`'s, `.tzx` 10 | the standard timings: a pilot of 2,168 T (8,063 pulses before a header, 3,223 before data), syncs of 667 and 735, a bit two pulses of 855 (0) or 1,710 (1), the highest bit first; then the pause (a `.tap`'s 1 s) |
| 11 turbo | its own pilot, syncs, bits, pilot's length and the last byte's bits used (1-8) |
| 12 pure tone, 13 pulse sequence | its pulses |
| 14 pure data | its bits, no pilot or syncs |
| 15 direct recording | its samples, a bit each, as levels |
| 19 generalized data | its pilot's symbols (each repeated as its stream says), then its data's (as many bits a symbol as the data's alphabet needs, the highest first), then its pause; a symbol's pulses each an edge but the first, which follows the symbol's rule (an edge, none, low, high), a 0 ending it early |
| 20 pause | the signal low that long; 0 stops the tape |
| 24 / 25 loop | its blocks again, as many times as it says |
| 2A | stops the tape on a 48K |
| 2B | the level set |
| others (texts, groups, information, jumps and calls, the old C64 / emulation / snapshot blocks) | nothing |

(`tests/zx`: the demo written as block 19s, `tools/zxfm_demo.py --g19`: INSTANT, REAL and FAST load it as its standard
tape.) A pause starts with the edge that ends the last pulse, then 1 ms, then the signal low for the rest of it. The timings
are the 48K's T-states (3.5 MHz), scaled to the model's clock.

**AUTO PLAY:** the signal starts when a loader polls the port: 8 times in a row a read from the same instruction as
the read before, within 1,000 T-states of it, with B one more or one less (a loader's edge loop counts its time in B,
as the ROM's does; a loop waiting for a key does not). It stops where it is after 32 reads in a row that are not so (a
program reading its keys; only a run of 8 resets the count, so the ROM's key scan, whose B steps FE to FD once, does
not; the ROM's loader misses at most one read an edge pair, where it takes B back between bits), or
after 5 s without a loader's read; reading nothing at all (the ROM's loader waits about a second unread once it hears a
leader) stops nothing. A loader that counts in another register does not start it: the menu's TAPE SIGNAL: PLAYING starts the
signal by hand (it then runs till stopped so, a stop block, or the tape's end, whoever reads it). A program waiting in
a DJNZ loop around a read of the port (a key wait with a time-out, with no HALT) looks like a loader to it: with a tape
in, the signal starts (and FAST); TAPE TO ITS START stops it.
A tape whose blocks make no signal at all stops it at once. Unread for more than a frame,
a leader, a tone or a pause waits, as a cassette paused (its next change comes at the next frame's start), so a program
busy between blocks finds the next one where it was; a block's data (its sync, data, pulse sequences, direct recording)
plays on to each frame's end, as a cassette's would, so a loader that waits unread while blocks it does not want go by
(the ROM's, a second after each edge it hears while it looks for its header) sees them pass at the tape's own speed
(`tests/zx`: THE_LAST, whose BASIC asks first for a file near the tape's end).

**TAPE LOADS: INSTANT / REAL / REAL+SOUND** in the menu (TAPE >): REAL leaves the ROM's loads to the signal too (the
trap off), the owners' ROMs and ZX/FM's alike (ZX/FM's ROM's LD-BYTES, as the original's: [rom.md](rom.md)). **REAL+SOUND** is REAL heard, as a cassette played into a Spectrum: the signal's level goes into the sound
(the speaker's level for it 5,000 of EAR's 12,000; the tape's end stops the signal, as a cassette's, the tape at its
start again: a loader asking starts it there; each edge logged at its T-state beside the port's changes, bit 5 of
the beeper's events, so it is band-limited as they are), no FAST (it plays at its own speed), and the tape plays on
between blocks while the program is busy (plain REAL waits for its reads): the demo's load 13 s on the FM-1, its
pilot heard at 807 Hz.

**Edge skipping:** the ROM's edge loop (LD-SAMPLE: `INC B; RET Z; LD A,n; IN A,(FE); RRA; RET NC; XOR C; AND 20H;
JR Z`), or a loader's copy of it in memory the ULA does not contend, found by the loader detection at its `IN`, runs
in C while a pass would only count: each pass's read at its T-state with the port's contention, its EAR the level C
waits on, no key of its half-row down, B not wrapping, the run's end not near; B, R, A, F, Q and MEMPTR left as the
passes leave them; the pass that differs is the Z80's own. Exact: the demo through the ROM's loader from its signal
starts on the same frame with the same registers and RAM, 848,181 passes run in C (`tests/zx`). Measured on the FM-1:
that load 9.8 s (15 s without).

**Loop skipping (any loader):** a loop around a read of the ULA's port (`IN A,(n)` or `IN r,(C)`, in memory the ULA
does not contend, I outside it too) is learned from two passes in a row: from one read to the next one of B C D E H L IXH IXL IYH IYL steps by one and
nothing else changes (every other register, the shadow ones, SP and I included), nothing is written to memory, the read gives
the same value, and the pass's rest (the read's end to the `IN`'s next fetch) and R's step are the same. From then
on passes run in C while each would be the same: its read at its T-state with the port's contention, the same value
(no key of its half-row, the level unchanged), the counter not reaching 00 or FF, the run's end not near, each read
given to AUTO PLAY as the Z80's would be; the counter and R are left as the passes leave them, and the pass that
differs is the Z80's own; after it the loop is learned again. Exact: 13 protected 48K tapes (several kinds of speed
lock, a bleeping loader, a searching loader, ...) give the same Z80, RAM and AUTO PLAY counts frame by frame for
12,000 frames with and without it, a 128K one the same at its end. A loader's code between its edges, and the two
passes learned after each edge, still run on the Z80: about 45 % of such a load is skipped; on the FM-1 a speed-locked
tape of 183 s loads in 101 s under FAST FORWARD.

**Loaders that read the ROM:** many protected loaders read the ROM's own bytes (as keys or checksums) or call its
routines: they load only on the owner's ROM (MACHINE > OWNER'S ROMS); on ZX/FM's ROM their tape never starts.

**FAST:** while the signal runs, the machine runs more of its time a half, silent: on the FM-1 another half's T-states
while the time so far and one more such run stay under 4.3 ms of the half's 5.8 (about 2-3x; up to 9x), in the
browser 5x. The picture goes on (the border's loading stripes). When FAST ends the AY's registers are given to the
sound again (the envelope's shape only when it changed: writing it restarts the envelope).

**The tape is a loop:** asked for a block after its last, it starts again from its first (a program that loads an
early file after a late one finds it, as a cassette wound back by hand); a program asking for a block the tape does
not hold looks for it round and round, as on a real tape, until BREAK. AUTOLOAD and TAPE TO ITS START put the tape back
to its start and stop its signal.

On the PC, `tools/tzx2tap.py IN.tzx OUT.tap` keeps a `.tzx`'s standard-speed blocks (what INSTANT needs) and says what it
left out.

## The TAPE overlay

PLAY opens it ([input.md](input.md#the-tape-overlay)): any tape of the library put in at any of its blocks with data
without a reset (`zx_tape_list`, `zx_tape_label`, `zx_tape_seek`: a block's place, its line, the tape put there with
its signal stopped), or AUTOLOADed from there. A signal running is stopped while it is open and goes on from the very
pulse when it closes. **FAST FORWARD** (SEL) on the block the tape stands at: INSTANT for this load only (TAPE LOADS keeps its mode,
which comes back when the tape has been quiet 2 s: no signal running, no block taken; the menu shows the mode kept,
and a choice there ends the FAST FORWARD), the machine as fast as it goes meanwhile (on the FM-1 up to 32 more runs a
half while 4.8 ms of its 5.8 are left; silent), and 48 BASIC's
LD-BYTES waiting for its block (its pc from LD-BREAK to LD-SYNC, or in LD-EDGE called from there, SA/LD-RET on the
stack) started again from its entry (`zx_tape_ff`: A and F from AF', the block whose leader plays handed by the trap,
the signal stopped), so the tape is searched at once; any other loader gets the signal on, FAST (`tests/zx`: THE_LAST
from its REAL search, the intro 12 frames later).

## Writing: REC

**REC** starts a recording, REC again stops it (its LED lit meanwhile; the state line says REC); the menu's TAPE >
RECORDING does the same. While it records, 48
BASIC's SA-BYTES (0x04C2, the ROM's SAVE, also the 128K's through 48 BASIC's ROM) is trapped: its block (A the flag, IX
where, DE how long) is taken straight from the machine's memory, at once, whatever TAPE LOADS says. The machine waits at
SA-BYTES (interrupts off, marking time) while the main loop appends the block to the recording, a tape file of the
library: named after its first header (`hello` gives `hello.TAP`; a name taken: `hello 2.TAP`, ...), else `REC 7.TAP`.
The file is written anew with each block (the old one's bytes read where they lie in the flash, the new block after
them, as a `.tap` block: its length, the flag, the bytes, the checksum; the old one deleted once the new one is
whole), toast `SAVED: hello.TAP` (`NO ROOM: NOT SAVED`). The machine goes on through SA/LD-RET (the border back,
interrupts on) once SPACE is up: SA/LD-RET reads SPACE as BREAK, and a key pressed for "Start tape, then press any
key" is often still down when an instant save is done. `tests/emulator`: SAVE "hello" with SPACE for the key,
hello.TAP of 38 bytes, loaded back, its program runs; on the 128K, 128 BASIC's SAVE "h128" (ROM 1 paged for SA-BYTES):
h128.TAP, 38 bytes.

**With TAPE LOADS REAL** (or REAL+SOUND) a SAVE runs at its own speed, as on a Spectrum with a recorder: the owner's
ROM's SA-BYTES itself (ZX/FM's ROM: its SA_REAL, [rom.md](rom.md)), the pilot's 5 s before a header, the stripes,
MIC heard with REAL+SOUND. REC notes the block at SA-BYTES (A, IX, DE, where it returns to and the stack then) and lets
it run; where it returns, the machine waits there (interrupts off, memory as the save left it) while the block is
taken from memory as the INSTANT trap takes it, when MIC and EAR changed as often as the whole block needs (its pilot's
8,063 half-waves before a header, 3,223 before data, and 16 a byte, the flag and the parity too; a byte's worth
spared). A save broken off (BREAK or SPACE: the report raised, the stack found above SA-BYTES' call at a frame's end, or
SA-BYTES back short) records nothing of that block: toast `SAVE STOPPED: NOT RECORDED` (a header saved before it
stays). On a 128K whose ROM 0 is paged (ZX/FM's ROM: its 128 BASIC's SAVE) the block is noted where SA-BYTES hands
over to SA_REAL. A reset or a snapshot loaded forgets a save under way. `tests/emulator`: SAVE "real" on both ROMs, 38 bytes in 7.88 s (the header after 4.8 s),
loaded back; BREAK held inside the header's pilot goes unheard, in the data it stops it, SPACE alone at the pilot's end
too; the 128K on ZX/FM's ROM: 128 BASIC's SAVE "r128" recorded.

## Later (the design)

Compressed tapes (TZX blocks), more loops skipped (delay loops; a loop's passes skipped without learning it again
after each edge), the signal recorded from MIC (other programs' savers). CSW (its own files and block 18) waits for a
way to keep it: its compressed form (Z-RLE) needs a 32 KB window to inflate that the RAM does not spare beside the
machines, and inflated a game's recording runs to about a megabyte, more than the library's 412 KB.
