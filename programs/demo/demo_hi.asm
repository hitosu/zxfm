; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
;
; ZX/FM's demo: the code that must run above 8000, in memory the ULA does not contend (build.py includes it after the
; data and checks it is there). Code in 4000-7FFF waits for the ULA's idle T-states, so its floating bus reads would
; always land on them and read FF.

; the bottom border's first 24 lines in bars too, moving the other way (from the main loop, after the part's frame:
; the floating bus says where the beam is: screen bytes in the paper, FF in the border; a frame whose work ended
; outside the paper gets none, so no frame is lost; no floating bus (the +2A / +3, the Pentagon): never any)
BOTTOM_BARS:
        CALL FB_FF
        RET Z
BW_1:   CALL FB_FF                      ; (on till the paper's end)
        JR NZ,BW_1
        LD A,(FRAMES)
        CPL
        JP BB_GO
FB_FF:  LD B,10                         ; (Z: 10 reads in a row gave FF: 37 T apart (5 mod 8), 370 T, more than a line;
FF_L:   IN A,($FF)                      ; in the paper at least 3 in a row fall in a line's 128 T of fetches and one of
        INC A                           ; them on a fetch)
        RET NZ
        NOP
        DJNZ FF_L
        RET
