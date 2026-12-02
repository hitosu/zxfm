; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
; zxfmtrd.asm: ZX/FM's own TR-DOS (specs/disks.md, specs/proposals/202611261755-trdos.md), its Z80 half: the Beta 128
; interface's ROM, paged in by a fetch from 0x3D00-0x3DFF with 48 BASIC's ROM in, out by one from RAM. At each entry
; point a hand-over, ED 0F n, that the firmware runs as routine n (fw/core/zx/zxtrd.h, numbered after ZX/FM's ROM's
; in zxos.h: the same numbers, checked there); the interrupt's answer and the RET at 0x3D2F are Z80 code. Written from
; scratch: none of TR-DOS's bytes; the bytes never written are 0xFF. Built by tools/zxasm.py into
; fw/core/zx/zxfmtrd_rom.h:
;   python3 -I tools/zxasm.py fw/rom/zxfmtrd.asm fw/core/zx/zxfmtrd_rom.h --name zxfmtrd_rom --prefix ZTR_ --size 16384

T_TRD_BOOT   EQU 35                 ; (0x0000: the interface's ROM run from its start: TR-DOS set up, "boot" run)
T_TRD_ENTER  EQU 36                 ; (0x3D00, RANDOMIZE USR 15616: TR-DOS's prompt)
T_TRD_CMD    EQU 37                 ; (0x3D03, RANDOMIZE USR 15619: the command after REM :, then back)
T_TRD_FN     EQU 38                 ; (0x3D13: a function by C)
T_TRD_KEY    EQU 39                 ; (the prompt: a key at each interrupt, ENTER the command line)
T_TRD_W      EQU 40                 ; (a save waiting for room for its writes: again till it is done)
T_KEYBOARD   EQU 8                  ; (48 BASIC's: the keyboard read, zxos.h)
FRAMES       EQU 23672

        ORG $0000
BOOT:   DI                      ; a reset with the interface's ROM in (its boot switch): the system set up, "boot" run
        LD SP,$5CB6
        DB $ED,$0F,T_TRD_BOOT   ; (bytes 4-6: the firmware knows the image by them)

        ORG $0019               ; the byte programs read to tell TR-DOS's version (function 13h's copy of 0013-0022, its
        DB $07                  ; 7th byte): 07 as on 5.03 and 5.04 (BD another layout; else a commander resets)

        ORG $0038               ; the interrupt with the ROM in (IM 1), as 48 BASIC's: FRAMES counted, the keyboard read
INT:    PUSH AF                 ; (the prompt waits here for its keys)
        PUSH HL
        LD HL,FRAMES
        INC (HL)
        JR NZ,INT_KEY
        INC HL
        INC (HL)
        JR NZ,INT_KEY
        INC HL
        INC (HL)
INT_KEY: DB $ED,$0F,T_KEYBOARD
        POP HL
        POP AF
        EI
        RET

        ORG $0068               ; a save waiting for room for its writes (zxtrd.h): again till it is done
TRDW:   DB $ED,$0F,T_TRD_W

        ORG $0100               ; TR-DOS's prompt (RANDOMIZE USR 15616, a boot with no "boot"): the editor's line its
PROMPT: EI                      ; command line, a key at each interrupt; RETURN back to the caller (the stack untouched)
PR_LP:  HALT
        DB $ED,$0F,T_TRD_KEY
        JR PR_LP

; TR-DOS's inner routines loaders call through the RET at 0x3D2F (PUSH the address, JP 3D2F), written from what each
; does on TR-DOS 5.04 measured as a black box (the ports written, the registers and the memory after)
        ORG $1FEB
SYS_ON: LD A,($5D16)            ; port FF's copy with the controller's lines on (OR 3C), kept and written (measured on 5.04:
        OR $3C                  ; A and F as that OR leaves them)
        LD ($5D16),A
SYS_A:  OUT ($FF),A             ; the interface's port FF (the drive, the side, the controller running)
        RET

        ORG $2740
SEEK_D: IN A,($1F)              ; SEEK to track D (the status kept in 5CCD, E made D, the data register D, the command 1B,
        LD E,D                  ; its end waited for by CMD_W); a drive not ready (status bit 7) then waits 3,135,115 T
        LD ($5CCD),A            ; more and leaves BC 0; then 5D0F 07, back with A 07, F 04, DE HL as CMD_W leaves them
        LD A,D                  ; (measured on 5.04 as a black box: the ports' order and times, the registers, the
        NOP                     ; memory; its paths with other system variables, TR-DOS's retries, not followed)
        OR 0
        OUT ($7F),A
        LD A,$1B
        CALL CMD_W
        LD A,($5CCD)
        AND $80
        JR NZ,SD_NR
        NOP
        NOP
        NOP
        NOP
        LD A,0
        LD A,0
SD_FIN: LD A,7
        LD ($5D0F),A
        PUSH HL
        LD HL,$0704
        EX (SP),HL
        POP AF
        RET
SD_NR:  LD BC,55045             ; (the not-ready wait: 26 T a count)
SD_W1:  DEC BC
        LD A,B
        OR C
        JR NZ,SD_W1
        NOP
        NOP
        NOP
        LD BC,0
SD_W2:  DEC BC
        LD A,B
        OR C
        JR NZ,SD_W2
        JR SD_FIN

        ORG $1E3A
TRK_A:  OUT ($3F),A             ; the track register (A): measured on 5.04, every register kept
        RET

        ORG $2090
RD_POP: PUSH AF                 ; READ SECTOR (the sector register as set), its 256 bytes into HL on (C 7F: the data
        LD A,$80                ; port); then the word on top of the stack taken, plus one, into HL, and back to the
        OUT ($1F),A             ; address under it; BC, DE, A kept, F 42 (measured on 5.04: a loader's own loop enters
RP_LP:  IN A,($FF)              ; here with its loop's address pushed)
        AND $C0
        JR Z,RP_LP
        JP M,RP_END             ; (INTRQ: the end)
        INI
        JR RP_LP
RP_END: POP AF
        POP HL
        INC HL
        PUSH BC
        LD B,A
        LD C,$42
        PUSH BC
        POP AF
        POP BC
        RET

        ORG $2076
ST_5E:  IN A,($1F)              ; the controller's status read, then A 5E, F 08 whatever it and A were; BC DE HL and memory
        NOP                     ; kept; 70 T (measured on 5.04 as a black box, called through 0x3D2F / 0x3D30 by
        NOP                     ; commanders)
        NOP
        NOP
        NOP
        NOP
        LD A,$5E
        OR A
        RET

        ORG $2D87
WR_SEC: IN A,($1F)              ; a sector written (measured on 5.04, through 0x3D2F): the status read, WRITE SECTOR (A0) to
        LD A,D                  ; the controller, HL's bytes to port 7F as it asks for them (DRQ), till its end (INTRQ);
        DEC A                   ; back with HL kept, C 7F, D one less, A 0, F 54. D 01: the status read alone, back with
        JR Z,WS_ONE             ; D kept, A 0, F 54 (measured in a title's run)
        LD A,$A0
        OUT ($1F),A
        PUSH HL
        LD C,$7F
WS_LP:  IN A,($FF)
        AND $C0
        JR Z,WS_LP
        JP M,WS_END
        LD A,(HL)
        OUT (C),A
        INC HL
        JR WS_LP
WS_END: POP HL
        DEC D
WS_ONE: AND 0
        RET

        ORG $2A53
OUT_C:  OUT (C),A               ; a controller's register (C: 1F 3F 5F 7F)
        RET

        ORG $2F0C
SYS_A2: OUT ($FF),A             ; port FF again (a loader's last call, A 0)
        RET

        ORG $2F1B
SEC_RD: PUSH HL                 ; sector E + 1 of the track the head is on into HL: the sector register, READ SECTOR,
        LD A,E                  ; its 256 bytes as they come (DRQ), till INTRQ; back: HL kept, D 14, BC 007F, A 0, F 54
        INC A
        OUT ($5F),A
        LD A,$80
        OUT ($1F),A
        LD C,$7F
SR_LP:  IN A,($FF)
        AND $C0
        JR Z,SR_LP
        JP M,SR_END             ; (INTRQ: the end)
        INI
        JR SR_LP
SR_END: POP HL
        LD D,$14
        XOR A
        AND A
        RET

        ORG $2F4D
SYS_SK: OUT ($FF),A             ; port FF (A), C to the data register, C made 0, 327,869 T, then on into SEEK_W (measured
        LD A,C                  ; on 5.04 as a black box: the ports' times, the registers)
        OUT ($7F),A
        JP SK_DLY

        ORG $2F55
SEEK_W: LD A,$1B                ; SEEK (the data register's track) to the controller, then WAIT_L; 2F59 WAIT_L: its end
        OUT ($1F),A             ; waited for (INTRQ: port FF read every 30 T), then 327,925 T from the last read to the
WAIT_L: IN A,($FF)              ; return; back with A 0, F 42, BC DE HL kept (measured on 5.04 as a black box)
        AND $80
        JR Z,WAIT_L
        PUSH BC
        LD BC,12609             ; (26 T a count)
WL_D:   DEC BC
        LD A,B
        OR C
        JR NZ,WL_D
        POP BC
        NOP
        NOP
        NOP
        LD A,0
        LD A,1
        DEC A
        RET
SK_DLY: LD C,0                  ; (2F4D's wait: 26 T a count)
        PUSH HL
        LD HL,12608
SK_DL:  DEC HL
        LD A,H
        OR L
        JR NZ,SK_DL
        POP HL
        NOP
        NOP
        JP SEEK_W

        ORG $2FC1
CMD_D0: LD A,$D0                ; FORCE INTERRUPT (D0) to the controller (measured on 5.04: A D0, F kept)
CMD_A:  OUT ($1F),A             ; a command to the controller, not waited for
        RET

        ORG $3EF5
WAIT_I: IN A,($FF)              ; the command's end waited for (INTRQ): back with A 80, F 90
        AND $80
        JR Z,WAIT_I
        RET

        ORG $3F33
SEC_OK: IN A,($1F)              ; a sector's end checked: the status into B, A its error bits (7F): none: back with A 0,
        LD B,A                  ; F 54 (33 T; measured on 5.04 after a read, status 00 or 80); some: back NZ with them
        AND $7F                 ; (5.04 goes into its retries and the error's question there: not followed)
        RET Z
        RET

        ORG $3FE5
RD_DAT: IN A,($FF)              ; a read's data from port C into HL on as it comes (DRQ), till INTRQ: back with A 80, F 90
        AND $C0                 ; (measured on 5.04: HL past the bytes, B C kept)
        JR Z,RD_DAT
        RET M
        IN A,(C)
        LD (HL),A
        INC HL
        JR RD_DAT

        ORG $3D00
ENTER:  DB $ED,$0F,T_TRD_ENTER  ; 15616
CMD:    DB $ED,$0F,T_TRD_CMD    ; 15619

        ORG $3D13
FN:     NOP                     ; 15635; 3D14 is an entry too (measured on 5.04: the same function, 4 T less; a loader
FN1:    DB $ED,$0F,T_TRD_FN     ; jumps there)

        ORG $3D2F
RET_:   NOP                     ; (a RET with the ROM in: what a program pushed before jumping here; 14 T to the address
        RET                     ; pushed, as on 5.04: measured, 4 T more than a RET alone)

        ORG $3D9A
CMD_W:  OUT ($1F),A             ; a command to the controller, then its end waited for (INTRQ), port FF read every 532 T,
        LD ($5D02),HL           ; the first 513 T after the command; HL and DE kept in 5D02 / 5D04: back with A 80, F 90
        LD ($5D04),DE           ; (measured on 5.04: the reads' times, the registers and the memory)
        PUSH BC
        LD B,33
CW_P:   DJNZ CW_P
        POP BC
        LD A,0
        LD A,0
CW_LP:  IN A,($FF)
        AND $80
        JR Z,CW_D
        RET
CW_D:   PUSH BC
        LD B,35
CW_DL:  DJNZ CW_DL
        POP BC
        NOP
        NOP
        NOP
        JR CW_LP
