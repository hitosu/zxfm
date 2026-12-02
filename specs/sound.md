<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# Sound

16-bit, at the codec's rate (~44,145 Hz), made a half (256 samples, 5.8 ms) at a time in the audio context, while the
machine runs that half's T-states. **SOUND** in the menu: **MONO** (the default: the same samples on both channels;
the FM-1's speaker plays one of them), **STEREO ABC** (the AY's A leans left, C right, B in the middle: left = the
mono + (A - C) / 2, right = the mono - (A - C) / 2; the beeper in the middle; the mono sum unchanged), **STEREO ACB**
(the same with B right, C in the middle: (A - B) / 2; zxay.h's acb, both chips), **MUTED**. `tests/zx`: a tone on B
alone, ABC's side 0, ACB's -B / 2; on A alone both A / 2.

## The beeper

Every change of the ULA port's EAR or MIC bit is logged with its T-state. The speaker's level is EAR's 12,000 plus
MIC's 1,500 (EAR the loud one); each change goes in as a **band-limited step** at its place within the sample (32
places a sample, 16 taps: a windowed sinc's integral, `fw/tools/gen_blep.py` makes the table), so the edges come out
without aliasing. A DC blocker after (the level is never centred). Integer arithmetic only.

## The AY

The AY-3-8912 as its data sheet describes it, written here: three tone generators (12-bit periods), the noise (a
5-bit period, a 17-bit shift register), the mixer (register 7), three amplitudes of 4 bits or the envelope's, the
envelope (a 16-bit period, its 16 shapes), all counting at the chip's clock / 16. The clock is 1.7734 MHz (the
Pentagon's 1.75). The amplitude's 16 steps are about 3 dB apart: 0, 42, 60, 84, 119, 169, 239, 338, 477, 675, 955, 1,350,
1,909, 2,700, 3,818, 5,400 a channel; the output is A + B + C.

Each write to the AY is logged with its T-state; the half's writes are played tick by tick, each at its moment, and
each output sample is the mean of the ticks it spans (a box filter); with it, the same mean of (A - C) / 2 for the
stereo. The AY's samples are mixed into the beeper's before its DC blocker; the stereo's difference has a DC blocker
of its own (both round toward zero: no offset is left behind). While the machine stands (the menu, a snapshot read)
both are silent.

**Core 2** renders the AY's half while core 1 runs the next half of the machine: the AY sounds one half (5.8 ms)
after the beeper. When core 2 is not running (it starts a moment after power-on; it stops on a fault), core 1 renders
it in place, the same samples. Measured on the FM-1: core 2's job 410-584 us a half with music playing; core 1's half
1.1-2.4 ms (the machine and the beeper), no half late.

## The YM2149

GLO's menu, SOUND > **CHIP**: AY-3-8912 (the default), **YM2149** or **NONE** (no sound chip on any machine: FFFD and
BFFD as on a Spectrum without one, nothing of it in the sound; kept through resets and with the other options, so a
program can be tried as on a 48K with no interface). The YM2149 is Yamaha's twin of the AY, on both chips (TurboSound's
second too); kept with the other options. The YM differs where its data sheet says: its envelope takes **32 steps a
cycle** (each half as long: the cycle as long as the AY's), its levels **1.5 dB apart** (`ZXAY_YM[32]`: its odd ones
the AY's 16, so a fixed amplitude n is level 2n + 1, 0 silent); the tones, the noise and the mixer are the same. The
AY's samples are the same as before the switch (its envelope's loop takes one step a tick as it did). `tests/zx`: an
envelope's cycle with the channel always on holds 16 levels on the AY, 31 on the YM; `tests/emulator`: the same BASIC
envelope sounds on both (rms 183 / 162). On the FM-1 (2026-11-25), recorded over USB: the envelope alone (the mixer off, R13 14, a step 18.5 ms on the AY),
2 s: the AY 114 steps (~108 expected), the YM2149 223 (~216), rms 216 / 167 (the YM's levels between the AY's).

## TurboSound

GLO's menu, SOUND > TURBOSOUND: a second AY on the same ports, as NedoPC's TurboSound has it. A write of 0xFF to FFFD
picks the first chip, 0xFE the second (other values select a register of the chip picked; each chip keeps its own
selected register); BFFD writes the picked chip's register, FFFD reads it back. Each write is logged with its chip (bit
30 of the port's event), and core 2 renders both chips' halves, the second's samples (and its ABC side) added to the
first's. Off, 0xFE and 0xFF select registers 14 and 15 of the one chip, as a plain AY does. Kept with the other options.
`tests/zx`, `tests/emulator`: a tone set on the second chip from BASIC, then the first's A silenced: on, heard (rms
2678); off, every write was the first's: silent. TurboSound FM (two YM2203) is later.

## The tape heard

With TAPE LOADS: REAL+SOUND the tape's signal joins the beeper as a third source beside EAR and MIC (5,000 of the 16-bit
scale; [tapes.md](tapes.md)).

## USB audio

The FM-1 is a recording device on the computer too ("Line (FM-1 ZX/FM)" on Windows: the device layer's USB audio
input, UAC1, 44.1 kHz, 16-bit stereo): each half's mix, the speaker's own (stereo with STEREO ABC, silent when MUTED),
handed to it in blocks of 64 frames; it streams only while the computer records. Measured on the FM-1: THE_LAST
recorded 6 s, no gap, peaks at -10.7 dBFS; no half late. The tool records it: `-ZxRecord FILE -Seconds N`
([debug.md](debug.md)).

## Later (the design)

TurboSound FM, a comparison with a reference AY in the tests.
