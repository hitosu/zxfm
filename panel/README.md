<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# The virtual FM-1

PT/FM's panel (github.com/hitosu/ptfm, `panel/`), **as PT/FM has it**, unmodified: `layout.js` (where everything
is on the FM-1's panel), `device.js` (the controls, the screen and the LEDs: `PTFM.createDevice(container)`, its API
in its head) and `panel.css`. ZX/FM's emulator page (`../emulator/`) builds on its API. Taken at PT/FM's commit
83b314b; to take a newer one, copy the three files anew.
