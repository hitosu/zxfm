<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# PT/FM's firmware layer

ZX/FM runs on PT/FM's device layer: its start check (`fw/stub`, pinned by `stub.lock`), its update loader
(`fw/loader`, pinned by its SHA-256 in `fw/tools/build.py`), its USB, update path and the loader it keeps staged, its
drivers and its build. This folder holds those files **as PT/FM has them**, unmodified, laid out as in PT/FM's
repository (github.com/hitosu/ptfm): `fw/device`, `fw/hal`, `fw/stub`, `fw/loader`, the build's tools in `fw/tools`
(but the install page's maker: ZX/FM makes its own page), the five headers of PT/FM's `fw/core` the device layer includes, and PT/FM's two
tests of the device layer's own screens (`fw/tests/`: the update loader's, the red ones; ZX/FM's `tests/device/run.sh`
builds them). The device layer's screens and the update loader's are drawn in ZX/FM's font (`fw/tools/gen_font.py`
--device, --loader), not PT/FM's Terminus.

ZX/FM's changes to them are `../ptfm.patch` alone: the identity (FM-1_9089), the app's file and its flags, the
package's name, the USB names ("FM-1 ZX/FM", serial "ZXFM"), the app's pool first in RAM, the app's hook for the
stack check, a check that reads PT/FM's player skipped, no install page, ZX/FM's font for the device's screens and the
update loader's (the loader's pin with it: its code and layout PT/FM's byte for byte, only its glyph table and two lines
of text differ), the screens' texts ZX/FM. `../build.sh` applies it in `build/tree`, never here.

Taken from PT/FM at commit 83b314b (after 1.0; its start check and update loader the same as 1.0's). To take a newer
PT/FM: copy the same files anew, then rebuild; the patch must still apply, and the build's pins say whether the start
check or the loader changed (a changed start check is an install with nothing to fall back on).
