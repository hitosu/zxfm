<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The site

ZX/FM's pages on the web, published by GitHub Pages from this repository's `main` (Settings > Pages > Source: GitHub
Actions): `.github/workflows/pages.yml` runs `site/assemble.sh`, which puts them together out of what was pushed;
nothing is built there.

| Path | What |
|---|---|
| `/` | the landing, `site/index.html` with `site/img/`, `site/screens/`, `site/fonts/` |
| `install/` | `dist/firmware/install.html` (the release, FM-1_9088: [install.md](install.md)) |
| `emulator/` | `dist/emulator/emulator.html` ([emulator.md](emulator.md)) |
| `interface/` | `dist/interface/interface.html` ([interface.md](interface.md)) |
| `manual/` | `dist/manual/manual.html` and `zxfm-manual.pdf` ([manual.md](manual.md)) |
| `img/card.png` | the card's picture (`img/card.png`) |

A preview: `sh site/assemble.sh OUT`, then serve OUT (`python3 -m http.server`) and open it; `tools/check_dist.py OUT`
finds no piece of a ROM.

## The landing

One page, dark ("studio night", as PT/FM's landing at hitosu.github.io/ptfm/), for a phone first and a computer:

1. **The hero:** the FM-1 running ZX/FM (its demo's logo on the screen), `ZX/FM` in ZX/FM's own font in the
   Spectrum's bright red, yellow, green, cyan and white, the four colour stripes, A ZX SPECTRUM FOR THE FM-1, one line
   on what it is, the four buttons (INSTALL first, lit as PLAY's LED), the licence and the version (`fw/VERSION`).
2. **What it is:** an emulator written from scratch with its own ROM; a row of figures (the models, TurboSound,
   no original ROM needed, the library, the snapshot slots, USB).
3. **Features:** a real ZX/FM screen each, all on ZX/FM's own ROM (nothing of the original ROMs on the page): GLO's
   menu, its own ROM, the seven models, the 128K, the AY, tapes, snapshots, the keys' GAME and JOYSTICK pages, key
   maps, PT/FM/ZX, the demo.
4. **The video,** INTRODUCING ZX/FM for FM-1 on YouTube (`youtu.be/uRYS1nhyIKs`): a 16:9 panel of eight real
   screens (the 128K's menu and the demo's parts), dimmed, under a play button lit as PLAY's LED; the first press puts
   YouTube's player (`youtube-nocookie.com`) in the panel's place, nothing from YouTube before; a press with a modifier
   key, or without scripts, opens YouTube as a link. WATCH ON YOUTUBE below it.
5. **The four pages,** a card each: INSTALL (with ADD THE DEMO TAPES), EMULATOR, MANUAL, INTERFACE.
6. **The footer:** the repository, the licence, the root page; custom firmware at one's own risk; no original ROM
   included; not affiliated with M-VAVE or the ZX Spectrum's owners.

- **Support:** the same small pill as PT/FM's landing (GitHub Sponsors).
- **Fonts:** Archivo (SIL OFL 1.1, `site/fonts/Archivo-LICENSE.txt`) and ZXFM Pixel / ZXFM Pixel Prop, ZX/FM's own
  8 x 8 font (`fw/core/ui/zxfont.txt`, GPL-3.0-only) as outline webfonts. Nothing is loaded from elsewhere.
- **Nothing is loaded from elsewhere** until the video is played.

## Its pictures (`site/tools/`)

| Tool | Makes |
|---|---|
| `site_shots.js` | `site/screens/*.png`: `node site/tools/site_shots.js build/emulator/zxfm.wasm build/programs site/screens` (after `emulator/build.py` and `programs/build.py`): the emulator's WebAssembly run without a browser, on ZX/FM's own ROM, BASIC typed, the menu, the 128K, the demo's parts by their time after AUTOLOAD, the overlays, PT/FM/ZX with its map |
| `hero.html`, `images.py hero` | `site/img/hero.webp`, `hero-phone.webp`, `og.jpg`: the FM-1 in 3D from `panel/layout.js` with a screen of `site/screens/` (`?screen=demo-logo`, the default), rendered in a browser (three.js, served from the repository's root: `/site/tools/hero.html?w=2400&h=1350`), its canvas saved as PNG (SAVE PNG), then cut |
| `pixfont.py` | `site/fonts/zxfm-pixel*.woff2` from `fw/core/ui/zxfont.txt` |

The screens are made again when what they show changes (the demo's times with the demo).

## The Firmware Hub's card

`fmhub.json` at the root: The Firmware Hub's card of ZX/FM, read from `main` every three hours: `what` (plain
English, no links, 300 characters at most), `author`, `kinds` (`other`), `play` (the emulator), `cheat` (the
manual), `image` (`img/card.png`, 480 x 480: `site/tools/images.py card`, four of `site/screens/` (the logo, MACHINE, the demo's plasma, PT/FM/ZX),
saved optimised), `color`. No `sounds`: ZX/FM carries no sounds. A listing also needs a GitHub release with the
`.fwsc` and, for a new firmware, the `verify` code the hub sends.

## Later

- More videos: a card each under the first, as PT/FM's.
