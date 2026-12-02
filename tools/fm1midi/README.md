<!-- SPDX-License-Identifier: GPL-3.0-only
     Copyright (C) 2026 Vasily Kazantsev -->
# fm1midi: the FM-1 from the command line, on Windows

The FM-1 is a USB-MIDI device; this talks to it through Windows' own MIDI (WinMM), in C# that Windows PowerShell
compiles when it starts (`fmmidi.cs`), so nothing has to be installed. From WSL it runs through `powershell.exe`;
keep the folder on a Windows drive (a working directory on WSL's own disk is refused): e.g. C:\tmp\fm1midi.

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\tmp\fm1midi\midi.ps1 -List

| | |
|---|---|
| `-List` | the MIDI ports |
| `-Port P -Send 'F0 .. F7|..' -Listen MS` | messages out (hex, `|` between), then what comes back, for MS |
| `-Port P -Ident` | the identity (the installers' handshake): `FM-1_9089`, or `ota-FM-1_901` from the update loader |
| `-Port P -Step1 PKG.fwsc` | an install's first step on the running firmware: it reads the package's parts, stages its update loader and restarts into it (the loader's own MIDI port: `-List` shows it) |
| `-Port P -Serve PKG.fwsc` | the second step, on the loader's port: the loader reads the image and writes the firmware; run again to resume |
| `-Port P -ZxState` and the other `-Zx` commands | ZX/FM's debug build over SysEx: ../../specs/debug.md |
| `-Port P -ZxTest`, `-ZxReport FILE` | the first benchmark's app (`ZXFM_APP=zxdebug`): TEST, the report into FILE |
| `-Port P -Blind FRAMES` | the first step answered without seeing the requests (a firmware whose sending fails), each answer twice |

`usbls.ps1` lists the FM-1's USB devices (the firmware, the update loader, the chip's own USB mode 4C4A:8057);
`usbwatch.ps1 -Seconds N` prints each change. `../pkgcmp.py A.fwsc B.fwsc` compares two packages' first slot block,
update loader and boot area.

A port's number changes as devices come and go: give a part of its name (`-Port 'FM-1 ZX'`).
