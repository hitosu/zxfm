; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
;
; PT/FM/ZX's player: a song in the binary form (.pfz) on the AY at ports FFFD / BFFD, three tracks.
;   PFZ_INIT   HL the song: the player set to its start (nothing written to the AY)
;   PFZ_PLAY   once a frame: the next frame's registers written (R0-R12 each time, R13 when a command sets it)
;   PFZ_SETPOS A a position: the song from there at the next PLAY (after INIT)
;   PFZ_MUTE   the volumes 0 (both chips' with six tracks)
; Three tracks: the AY's channels, no chip select written. Six (TurboSound): tracks D-F on the second chip, picked by
; 0xFE to FFFD, then the first again by 0xFF; each chip its own noise period, envelope and mixer.
; Each uses AF BC DE HL IX (not the alternate set; IY kept, as the ROM's interrupt wants it). What it does is tools/ptfmzx.py's reference player, frame
; for frame (tests/zx/ptfmzx_host.c checks the two against each other).

C_PTR   EQU 0                           ; (a track's state, IX on it)
C_SKIP  EQU 2
C_NOTE  EQU 3
C_INS   EQU 4
C_STEP  EQU 5
C_ON    EQU 6
C_VOL   EQU 7
C_CMD   EQU 8                           ; (FF: none this row)
C_PAR   EQU 9
C_FRESH EQU 10
C_ARP   EQU 11
C_SLIDE EQU 12                          ; (a word, signed)
C_VIB   EQU 14
C_ENV   EQU 15
CH_LEN  EQU 16

PFZ_INIT:
        LD (PZ_BASE),HL
        INC HL
        INC HL
        INC HL
        INC HL
        LD A,(HL)
        LD (PZ_TRK),A
        INC HL
        LD A,(HL)
        LD (PZ_SPEED),A
        INC HL
        LD A,(HL)
        LD (PZ_OLEN),A
        INC HL
        LD A,(HL)
        LD (PZ_LOOP),A
        INC HL
        LD DE,PZ_ORDER                  ; the three tables' offsets made addresses
        LD B,3
PI_T:   PUSH BC
        LD C,(HL)
        INC HL
        LD B,(HL)
        INC HL
        PUSH HL
        LD HL,(PZ_BASE)
        ADD HL,BC
        EX DE,HL
        LD (HL),E
        INC HL
        LD (HL),D
        INC HL
        EX DE,HL
        POP HL
        POP BC
        DJNZ PI_T
        LD HL,PZ_CH                     ; the tracks cleared: volume 15, no command
        LD B,6*CH_LEN
        XOR A
PI_C:   LD (HL),A
        INC HL
        DJNZ PI_C
        LD HL,PZ_C2                     ; (the second chip's noise, envelope and mixer)
        LD B,5
PI_C2:  LD (HL),A
        INC HL
        DJNZ PI_C2
        LD IX,PZ_CH
        LD B,6
        LD DE,CH_LEN
PI_V:   LD (IX+C_VOL),15
        LD (IX+C_CMD),$FF
        ADD IX,DE
        DJNZ PI_V
        LD (PZ_NOISE),A
        LD (PZ_R11),A
        LD (PZ_R12),A
        CALL PZ_LOAD                    ; (A 0: the first position)
        LD A,1
        LD (PZ_DELAY),A
        RET

; the position A to play from next (after PFZ_INIT)
PFZ_SETPOS:
        CALL PZ_LOAD
        LD A,1
        LD (PZ_DELAY),A
        RET

PFZ_MUTE:
        LD A,(PZ_TRK)
        CP 6
        JR C,PM_1
        LD BC,$FFFD                     ; (six tracks: the second chip's, then the first's)
        LD A,$FE
        OUT (C),A
        CALL PM_1
        LD BC,$FFFD
        LD A,$FF
        OUT (C),A
PM_1:   LD BC,$FFFD
        LD A,8
PM_L:   OUT (C),A
        LD B,$BF
        LD E,0
        OUT (C),E
        LD B,$FF
        INC A
        CP 11
        JR NZ,PM_L
        RET

; the position A: its pattern's rows and the three streams
PZ_LOAD:
        LD (PZ_POS),A
        LD HL,(PZ_ORDER)
        LD E,A
        LD D,0
        ADD HL,DE
        LD A,(HL)
        ADD A,A
        LD E,A
        LD HL,(PZ_PTAB)
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD HL,(PZ_BASE)
        ADD HL,DE
        LD A,(HL)
        LD (PZ_ROWS),A
        XOR A
        LD (PZ_ROW),A
        INC HL
        LD IX,PZ_CH
        LD A,(PZ_TRK)
        LD B,A
PL_T:   LD E,(HL)
        INC HL
        LD D,(HL)
        INC HL
        PUSH HL
        LD HL,(PZ_BASE)
        ADD HL,DE
        LD (IX+C_PTR),L
        LD (IX+C_PTR+1),H
        LD (IX+C_SKIP),0
        LD DE,CH_LEN
        ADD IX,DE
        POP HL
        DJNZ PL_T
        RET

PFZ_PLAY:
        PUSH IY
        CALL PZ_PLAY
        POP IY
        RET
PZ_PLAY:
        LD A,$FF
        LD (PZ_R13),A
        LD (PZ_C2+3),A                  ; (the second chip's R13 too)
        LD HL,PZ_DELAY
        DEC (HL)
        JR NZ,PP_OUT
        LD A,(PZ_SPEED)
        LD (HL),A
        LD A,(PZ_ROWS)
        LD HL,PZ_ROW
        CP (HL)
        JR NZ,PP_RD
        LD A,(PZ_POS)                   ; the pattern's end: the next position (the loop's after the last)
        INC A
        LD HL,PZ_OLEN
        CP (HL)
        JR C,PP_LD
        LD A,(PZ_LOOP)
PP_LD:  CALL PZ_LOAD
PP_RD:  LD IX,PZ_CH
        CALL PZ_READ
        LD IX,PZ_CH+CH_LEN
        CALL PZ_READ
        LD IX,PZ_CH+2*CH_LEN
        CALL PZ_READ
        LD A,(PZ_TRK)
        CP 6
        JR C,PP_R3
        CALL PZ_SWAP                    ; (tracks D-F with the second chip's state)
        LD IX,PZ_CH+3*CH_LEN
        CALL PZ_READ
        LD IX,PZ_CH+4*CH_LEN
        CALL PZ_READ
        LD IX,PZ_CH+5*CH_LEN
        CALL PZ_READ
        CALL PZ_SWAP
PP_R3:  LD HL,PZ_ROW
        INC (HL)
PP_OUT: LD IX,PZ_CH
        CALL PZ_CHIP
        LD A,(PZ_TRK)
        CP 6
        JR C,PZ_WR
        CALL PZ_SWAP                    ; six tracks: D-F's registers, written to the second chip; then the first's
        LD IX,PZ_CH+3*CH_LEN
        CALL PZ_CHIP
        LD A,$FE
        CALL PZ_WSEL
        CALL PZ_SWAP
        LD A,$FF
PZ_WSEL:
        LD BC,$FFFD
        OUT (C),A
        JR PZ_WR

; the registers of three tracks (IX the first) into PZ_REGS, with the chip's noise, mixer and envelope
PZ_CHIP:
        XOR A
        LD (PZ_MIX),A
        LD IY,PZ_REGS
        LD C,1                          ; (the track's tone bit in the mixer; its noise bit C << 3)
        CALL PZ_OUT
        LD DE,CH_LEN
        ADD IX,DE
        LD IY,PZ_REGS+2
        LD C,2
        CALL PZ_OUT
        LD DE,CH_LEN
        ADD IX,DE
        LD IY,PZ_REGS+4
        LD C,4
        CALL PZ_OUT
        LD A,(PZ_NOISE)
        LD (PZ_REGS+6),A
        LD A,(PZ_MIX)
        LD (PZ_REGS+7),A
        LD A,(PZ_R11)
        LD (PZ_REGS+11),A
        LD A,(PZ_R12)
        LD (PZ_REGS+12),A
        RET

; the chip picked: R0-R12 from PZ_REGS, then R13 when set
PZ_WR:  LD HL,PZ_REGS
        LD D,0
PP_W:   LD BC,$FFFD
        OUT (C),D
        LD B,$BF
        LD A,(HL)
        OUT (C),A
        INC HL
        INC D
        LD A,D
        CP 13
        JR NZ,PP_W
        LD A,(PZ_R13)
        CP $FF
        RET Z
        LD B,$FF
        OUT (C),D
        LD B,$BF
        OUT (C),A
        RET

; a track's row from its stream (IX the track)
PZ_READ:
        LD (IX+C_CMD),$FF
        LD (IX+C_FRESH),1
        LD (IX+C_ARP),0
        LD A,(IX+C_SKIP)
        OR A
        JR Z,PR_0
        DEC (IX+C_SKIP)
        RET
PR_0:   LD L,(IX+C_PTR)
        LD H,(IX+C_PTR+1)
PR_L:   LD A,(HL)
        INC HL
        CP $60
        JR C,PR_NOTE
        JR Z,PR_OFF
        CP $80
        JR C,PR_INS
        CP $90
        JR C,PR_VOL
        CP $A0
        JR C,PR_CMD
        SUB $A0
        LD (IX+C_SKIP),A
        JP PR_END
PR_INS: SUB $60
        LD (IX+C_INS),A
        JR PR_L
PR_VOL: SUB $80
        LD (IX+C_VOL),A
        JR PR_L
PR_OFF: LD (IX+C_ON),0
        JP PR_END
PR_CMD: SUB $90
        LD (IX+C_CMD),A
        LD C,A
        LD A,(HL)
        INC HL
        LD (IX+C_PAR),A
        LD B,A
        LD A,C
        CP 8
        JR NZ,PR_C9
        LD (IX+C_ENV),1                 ; 8xx: the envelope's shape, the track on it
        LD A,B
        AND 15
        LD (PZ_R13),A
        JR PR_L
PR_C9:  CP 9
        JR NZ,PR_CF
        XOR A                           ; 9xx: the envelope's period, xx 00
        LD (PZ_R11),A
        LD A,B
        LD (PZ_R12),A
        JR PR_L
PR_CF:  CP 15
        JR NZ,PR_L
        LD A,B                          ; Fxx: the speed (0 ignored)
        OR A
        JR Z,PR_L
        AND 31
        JR NZ,PR_CF1
        INC A
PR_CF1: LD (PZ_SPEED),A
        LD (PZ_DELAY),A
        JR PR_L
PR_NOTE:
        LD C,A
        LD A,(IX+C_CMD)
        CP 3
        JR NZ,PR_N1
        LD A,(IX+C_ON)
        OR A
        JR Z,PR_N1
        PUSH HL                         ; 3xx with a note sounding: the pitch kept, the slide the difference
        LD A,(IX+C_NOTE)
        CALL PZ_PER
        LD L,(IX+C_SLIDE)
        LD H,(IX+C_SLIDE+1)
        ADD HL,DE
        PUSH HL
        LD A,C
        CALL PZ_PER
        POP HL
        OR A
        SBC HL,DE
        LD (IX+C_SLIDE),L
        LD (IX+C_SLIDE+1),H
        LD (IX+C_NOTE),C
        POP HL
        JR PR_END
PR_N1:  LD (IX+C_NOTE),C
        XOR A
        LD (IX+C_STEP),A
        LD (IX+C_SLIDE),A
        LD (IX+C_SLIDE+1),A
        LD (IX+C_VIB),A
        LD (IX+C_ON),1
        LD A,(IX+C_CMD)
        CP 8
        LD A,0
        JR NZ,PR_N2
        INC A
PR_N2:  LD (IX+C_ENV),A
PR_END: LD (IX+C_PTR),L
        LD (IX+C_PTR+1),H
        RET

; DE the tone period of note A
PZ_PER: PUSH HL
        LD L,A
        LD H,0
        ADD HL,HL
        LD DE,PZ_PERIODS
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        POP HL
        RET

; a track's frame (IX the track, IY its two period bytes in PZ_REGS, C its tone bit): the period, the volume (IY+8),
; the mixer's bits and the noise
PZ_OUT: LD A,(IX+C_ON)
        OR A
        JP Z,PO_SIL
        LD A,(IX+C_INS)
        OR A
        JP Z,PO_SIL
        ADD A,A
        LD E,A
        LD D,0
        LD HL,(PZ_ITAB)
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD A,D
        OR E
        JP Z,PO_SIL
        LD HL,(PZ_BASE)
        ADD HL,DE
        LD A,(HL)
        LD (PZ_INSN),A
        INC HL
        LD A,(HL)
        LD (PZ_INSLP),A
        INC HL
        LD A,(IX+C_STEP)                ; (an instrument shorter than the step reached: its loop, else its last)
        LD B,A
        LD A,(PZ_INSN)
        DEC A
        CP B
        LD A,B
        JR NC,PO_SOK
        LD A,(PZ_INSLP)
        CP $FF
        JR NZ,PO_SK1
        LD A,(PZ_INSN)
        DEC A
PO_SK1: LD (IX+C_STEP),A
PO_SOK: ADD A,A
        ADD A,A
        LD E,A
        LD D,0
        ADD HL,DE
        LD A,(HL)
        LD (PZ_SV),A
        INC HL
        LD A,(HL)
        LD (PZ_SNP),A
        INC HL
        LD A,(HL)
        LD (PZ_SSEMI),A
        INC HL
        LD A,(HL)
        LD (PZ_SFINE),A
        LD A,(IX+C_CMD)                 ; the row's command, past its first frame
        CP $FF
        JR Z,PO_FX
        LD A,(IX+C_FRESH)
        OR A
        JR NZ,PO_FX
        LD L,(IX+C_SLIDE)
        LD H,(IX+C_SLIDE+1)
        LD E,(IX+C_PAR)
        LD D,0
        LD A,(IX+C_CMD)
        CP 1
        JR NZ,PO_C2
        OR A                            ; 1xx: up (the period lowered)
        SBC HL,DE
        JR PO_SL
PO_C2:  CP 2
        JR NZ,PO_C3
        ADD HL,DE                       ; 2xx: down
        JR PO_SL
PO_C3:  CP 3
        JR NZ,PO_C4
        LD A,H                          ; 3xx: the slide toward 0, not past it
        OR L
        JR Z,PO_FX
        BIT 7,H
        JR NZ,PO_C3N
        OR A
        SBC HL,DE
        JR NC,PO_SL
        LD HL,0
        JR PO_SL
PO_C3N: ADD HL,DE
        BIT 7,H
        JR NZ,PO_SL
        LD HL,0
        JR PO_SL
PO_C4:  CP 4
        JR NZ,PO_FX
        LD A,E                          ; 4xy: the vibrato's phase on by x
        RRCA
        RRCA
        RRCA
        RRCA
        AND 15
        ADD A,(IX+C_VIB)
        AND 63
        LD (IX+C_VIB),A
        JR PO_FX
PO_SL:  LD (IX+C_SLIDE),L
        LD (IX+C_SLIDE+1),H
PO_FX:  LD A,(PZ_SSEMI)                 ; the note: + the step's semitones, + the arpeggio's, 0-95
        LD L,A
        RLA
        SBC A,A
        LD H,A                          ; (HL the step's semitones, signed)
        LD E,(IX+C_NOTE)
        LD D,0
        ADD HL,DE
        LD A,(IX+C_CMD)
        OR A
        JR NZ,PO_NA
        LD A,(IX+C_ARP)                 ; 0xy: +0, +x, +y by the frame
        LD B,A
        INC A
        CP 3
        JR C,PO_A1
        XOR A
PO_A1:  LD (IX+C_ARP),A
        LD A,B
        OR A
        JR Z,PO_NA
        LD A,(IX+C_PAR)
        DEC B
        JR NZ,PO_A2
        RRCA
        RRCA
        RRCA
        RRCA
PO_A2:  AND 15
        LD E,A
        LD D,0
        ADD HL,DE
PO_NA:  BIT 7,H
        JR Z,PO_N0
        LD HL,0
PO_N0:  LD A,H
        OR A
        JR NZ,PO_N95
        LD A,L
        CP 96
        JR C,PO_N1
PO_N95: LD A,95
PO_N1:  CALL PZ_PER                     ; the period: + the step's fine offset, + the slide, + the vibrato
        LD A,(PZ_SFINE)
        LD L,A
        RLA
        SBC A,A
        LD H,A
        ADD HL,DE
        LD E,(IX+C_SLIDE)
        LD D,(IX+C_SLIDE+1)
        ADD HL,DE
        LD A,(IX+C_CMD)
        CP 4
        JR NZ,PO_PC
        PUSH HL
        LD A,(IX+C_VIB)                 ; the triangle: phase - 16 under 32, else 47 - phase
        CP 32
        JR NC,PO_V1
        SUB 16
        JR PO_V2
PO_V1:  LD B,A
        LD A,47
        SUB B
PO_V2:  LD E,A
        RLA
        SBC A,A
        LD D,A                          ; (DE the triangle, signed)
        LD A,(IX+C_PAR)
        AND 15
        LD HL,0
        JR Z,PO_V4
        LD B,A
PO_V3:  ADD HL,DE
        DJNZ PO_V3
PO_V4:  SRA H                           ; (times the depth, / 8 rounded down)
        RR L
        SRA H
        RR L
        SRA H
        RR L
        EX DE,HL
        POP HL
        ADD HL,DE
PO_PC:  BIT 7,H                         ; 0-4095
        JR Z,PO_P1
        LD HL,0
        JR PO_P2
PO_P1:  LD A,H
        CP 16
        JR C,PO_P2
        LD HL,4095
PO_P2:  LD (IY+0),L
        LD (IY+1),H
        LD A,(PZ_SV)                    ; the volume: the step's times the row's / 15 (envelope: 16)
        AND 15
        ADD A,A
        ADD A,A
        ADD A,A
        ADD A,A
        ADD A,(IX+C_VOL)
        LD L,A
        LD H,0
        LD DE,PZ_VOLTAB
        ADD HL,DE
        LD B,(HL)
        LD A,(IX+C_ENV)
        OR A
        LD A,B
        JR Z,PO_V6
        LD A,16
PO_V6:  LD B,A
        LD A,(PZ_SV)                    ; the buzz (bit 6): the envelope, its period the note's / 16, a saw from its start
        BIT 6,A
        LD A,B
        JR Z,PO_V7
        LD L,(IY+0)
        LD H,(IY+1)
        LD DE,8
        ADD HL,DE
        SRL H
        RR L
        SRL H
        RR L
        SRL H
        RR L
        SRL H
        RR L
        LD A,L
        LD (PZ_R11),A
        LD A,H
        LD (PZ_R12),A
        LD A,(IX+C_STEP)
        OR A
        JR NZ,PO_V8
        LD A,(PZ_R13)
        CP $FF
        JR NZ,PO_V8
        LD A,8
        LD (PZ_R13),A
PO_V8:  LD A,16
PO_V7:  CALL PO_VSET
        LD A,(PZ_SV)                    ; the mixer: tone off (bit 4), noise on (bit 5)
        BIT 4,A
        JR Z,PO_M1
        LD A,(PZ_MIX)
        OR C
        LD (PZ_MIX),A
PO_M1:  LD A,(PZ_SV)
        BIT 5,A
        JR NZ,PO_M2
        LD A,C
        ADD A,A
        ADD A,A
        ADD A,A
        LD B,A
        LD A,(PZ_MIX)
        OR B
        LD (PZ_MIX),A
        JR PO_ST
PO_M2:  LD A,(PZ_SNP)
        LD (PZ_NOISE),A
PO_ST:  LD A,(IX+C_STEP)                ; the next step: on, else the loop's, else the last held
        INC A
        LD HL,PZ_INSN
        CP (HL)
        JR C,PO_S1
        LD A,(PZ_INSLP)
        CP $FF
        JR NZ,PO_S1
        LD A,(IX+C_STEP)
PO_S1:  LD (IX+C_STEP),A
        LD (IX+C_FRESH),0
        RET
PO_SIL: LD (IY+0),0                     ; silent: period 0, volume 0 (16 with the envelope on), tone and noise off
        LD (IY+1),0
        LD A,(IX+C_ON)
        OR A
        JR Z,PO_SV0
        LD A,(IX+C_ENV)
        OR A
        LD A,16
        JR NZ,PO_SV1
PO_SV0: XOR A
PO_SV1: CALL PO_VSET
        LD A,C
        ADD A,A
        ADD A,A
        ADD A,A
        OR C
        LD B,A
        LD A,(PZ_MIX)
        OR B
        LD (PZ_MIX),A
        LD (IX+C_FRESH),0
        RET
; A into the track's volume register's place (R8 + track): IY's byte pair is R(2 track)
PO_VSET:
        LD B,A
        LD A,C                          ; (C 1 / 2 / 4: the track 0 / 1 / 2)
        SRL A
        CP 2
        JR C,PO_VS1
        LD A,2
PO_VS1: LD E,A
        LD D,0
        LD HL,PZ_REGS+8
        ADD HL,DE
        LD (HL),B
        RET

; the second chip's state and the one in use exchanged (PZ_NOISE .. PZ_MIX, PZ_REGS)
PZ_SWAP:
        LD HL,PZ_NOISE
        LD DE,PZ_C2
        LD B,5
        CALL PS_X
        LD HL,PZ_REGS
        LD DE,PZ_C2R
        LD B,14
PS_X:   LD A,(DE)
        LD C,(HL)
        LD (HL),A
        LD A,C
        LD (DE),A
        INC HL
        INC DE
        DJNZ PS_X
        RET

PZ_PERIODS:
        DW 3389, 3199, 3019, 2850, 2690, 2539, 2397, 2262
        DW 2135, 2015, 1902, 1795, 1695, 1599, 1510, 1425
        DW 1345, 1270, 1198, 1131, 1068, 1008, 951, 898
        DW 847, 800, 755, 712, 673, 635, 599, 566
        DW 534, 504, 476, 449, 424, 400, 377, 356
        DW 336, 317, 300, 283, 267, 252, 238, 224
        DW 212, 200, 189, 178, 168, 159, 150, 141
        DW 133, 126, 119, 112, 106, 100, 94, 89
        DW 84, 79, 75, 71, 67, 63, 59, 56
        DW 53, 50, 47, 45, 42, 40, 37, 35
        DW 33, 31, 30, 28, 26, 25, 24, 22
        DW 21, 20, 19, 18, 17, 16, 15, 14
PZ_VOLTAB:
        DB 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        DB 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1
        DB 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2
        DB 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3
        DB 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4
        DB 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5
        DB 0, 0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4, 5, 5, 6
        DB 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7
        DB 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 8
        DB 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 6, 6, 7, 7, 8, 9
        DB 0, 0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 7, 8, 8, 9, 10
        DB 0, 0, 1, 2, 2, 3, 4, 5, 5, 6, 7, 8, 8, 9, 10, 11
        DB 0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12
        DB 0, 0, 1, 2, 3, 4, 5, 6, 6, 7, 8, 9, 10, 11, 12, 13
        DB 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14
        DB 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15

PZ_BASE:  DW 0
PZ_ORDER: DW 0
PZ_PTAB:  DW 0
PZ_ITAB:  DW 0
PZ_SPEED: DB 0
PZ_OLEN:  DB 0
PZ_LOOP:  DB 0
PZ_POS:   DB 0
PZ_ROWS:  DB 0
PZ_ROW:   DB 0
PZ_DELAY: DB 0
PZ_NOISE: DB 0
PZ_R11:   DB 0
PZ_R12:   DB 0
PZ_R13:   DB 0
PZ_MIX:   DB 0
PZ_INSN:  DB 0
PZ_INSLP: DB 0
PZ_SV:    DB 0
PZ_SNP:   DB 0
PZ_SSEMI: DB 0
PZ_SFINE: DB 0
PZ_REGS:  DS 14
PZ_TRK:   DB 3
PZ_C2:    DS 5                          ; (the second chip's PZ_NOISE .. PZ_MIX, then its registers)
PZ_C2R:   DS 14
PZ_CH:    DS 6*CH_LEN
