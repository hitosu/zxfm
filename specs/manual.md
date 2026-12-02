<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The manual, ZX/FM OWNER'S MANUAL

The manual tells someone who has just installed ZX/FM how it works, and stays the place to look things up. One
hand-written text, `manual/src/`, built into two outputs: `dist/manual/manual.html` (the page) and, with `--pdf`,
`dist/manual/zxfm-manual.pdf` (the PDF). Its cover names the version (`fw/VERSION`, VERSION 1.0) and the day it was built;
the page's header the version. `--work DIR` writes both into DIR instead (the tests: `tests/emulator/run.sh`);
written into `dist/`, the build runs `tools/check_dist.py` over it (no ROM there; the screenshots are pictures of the
screen).

## The sources

`manual/src/`, one HTML fragment a chapter, in the order of their names; each starts with the licence's comment (dropped by
the build).

| File | Chapter id | |
|---|---|---|
| `00-front.html` | `front` | the cover, about the manual, how it writes things (the note keys' numbers) |
| `01-glance.html` ... `04-first-steps.html` | `glance`, `install`, `panel`, `first-steps` | START |
| `05-menu.html` ... `13-ptfmzx.html` | `menu`, `tapes`, `snapshots`, `keys`, `screen`, `sound`, `machines`, `library`, `ptfmzx` (PT/FM/ZX, the AY tracker: its screens from `tools/manual_shots.js` given `build/programs`' PTFMZX.TAP and map) | USING ZX/FM |
| `A-maps.html` ... `E-shortcuts.html`, `Z-credits.html` | `maps-ref`, `messages`, `troubleshooting`, `specs`, `shortcuts`, `credits` | REFERENCE |

A chapter's number is its file's: 1 to 13, A to E; the front and the credits have none. The print page adds the
contents (after the front) and the index (last).

**The vocabulary** (both outputs render it):

| Source | Means |
|---|---|
| `<section class="chapter" id="ID" data-kind="front\|basics\|screen\|appendix">` + `<h2>` | a chapter |
| `<section class="topic" id="ID">` + `<h3>` | a topic: an entry of the contents, a side head in the PDF |
| `<ol class="steps">`, `<aside class="memo">`, `<aside class="note">` | numbered steps; a MEMO (a tip), a NOTE (a caution) |
| `<kbd>GLO</kbd>` | a button or knob by its print (`PLAY` the PLAY / STOP button, `SEL` the button, `SELECT` the knob); `KEYS` all the note keys |
| `<kbd class="n">01</kbd>` | a note key by its number, 01 (F3) to 27 (G5) from the left; `01-04` several; `note key` any |
| `<kbd class="z">ENTER</kbd>` | a key of the Spectrum's keyboard (none on the FM-1: it lights nothing) |
| `<span class="combo"><kbd>A</kbd> + <kbd>B</kbd></span>` | a combination: it lights as one |
| `<kbd>GLO</kbd> held` | a hold, in words |
| `<samp class="msg">` | a toast |
| `<figure data-shot="ID"><figcaption>` | a screenshot (`<div class="figs">` around several) |
| `<figure data-panel="ID ID ..." data-crop="keys\|full">` | the FM-1 drawn, with numbered callouts on the elements listed |
| `<table class="keys">` | a key table: the first cell names the keys, the row lights them |
| `<div data-keys-from="TOPIC">` | that topic's key tables copied in (appendix E gathers them so) |
| `{{BUILD}}` | the build's day |

## The build

`python3 -I tools/build_manual.py [--pdf] [--work DIR]` (after `python3 -I emulator/build.py`; `tests/emulator/run.sh`
runs both):

- **The screenshots:** `tools/manual_shots.js` runs the emulator's WebAssembly in node, as the page's worklet runs it
  (ZX/FM's own code draws every one), scripts each figure's state by its id (the menus, the overlays, the pages'
  pictures, the MAPS screen, the five fits, ZX/FM's demo tape made by `tools/zxfm_demo.py`), checks the machine's
  state where it matters, and writes `build/manual/shots/ID.png` (240 x 240); the pages show them at twice their size,
  pixel for pixel, in their colours (the Spectrum's colours are what several of them show).
- **The page** (`dist/manual/manual.html`, one file, everything inlined: `manual/web.css`, `manual/manual.js`, the
  images, the drawing): the header (ZX/FM, OWNER'S MANUAL, the Spectrum's four colours under it, DOWNLOAD PDF MANUAL),
  the contents in a sidebar with a search over the text (only the chapter being read shows its topics), the text, and
  **the FM-1 drawn in a column beside it**, sticky, its screen showing the current screenshot small (ZX/FM's demo where
  there is none), and **under it a strip of the chapter's screenshots** scrolling on its own, the current one (the
  last figure above the reading line, 45 % down the window, else the chapter's first) highlighted; a click on one takes
  the text there. HIDE THE FM-1 folds the drawing away (remembered by the browser), a key in the text clicked brings it
  back. A control of the drawing pointed at shows its name and kind on the drawing's screen (`12`, `NOTE KEY E4`).
  Below about 900 px: no drawing, the screenshots stand in the text, the contents a drawer.
- **The key lighting:** every key, combination and key table row gets a `data-k` (the drawing's elements it lights:
  `k-MASTER`, `k-SELECT`, `k-PRESETS`, `k-ALGORITHM`, `k-K1`-`k-K4`, `b-` and the button's name, `n-01`-`n-27`) and
  `tabindex="0"`; pointing at it, focusing it or tapping it lights them. **The drawing** (`tools/manual_panel.py`) is
  drawn from `panel/layout.js`'s numbers at build time, each note key labelled with its number.
- **The PDF** (`dist/manual/zxfm-manual.pdf`): a print page (`build/manual/print.html`, `manual/print.css`) printed by
  a headless Chrome, A4, in the system's sans-serif (Arial's metrics): a black band with the chapter's number, side
  heads in a wide left column, numbered steps with bold numerals, MEMO and NOTE boxes in one spot colour (red,
  `#C8102E`), the screenshots framed in black, the FM-1 as line art with numbered callouts, a ruled footer with the
  page number and the manual's name. The contents (after the front) and the index (last: the chapters' titles in
  bold, the topics' headings, the panel's names, a few words no heading names) take their page numbers from a first
  printing (`pdfinfo -dests`), filled in for the second; a place on another page in the second fails the build. Its
  links jump to their pages; its dates and identifiers are fixed, so the same sources give the same bytes.
- **Checks** (the build fails): a figure without its screenshot, a key the drawing has no element for, a key table row
  naming no key of the FM-1, a link inside a page leading nowhere, an id twice.

## Later

The web site's copy.
