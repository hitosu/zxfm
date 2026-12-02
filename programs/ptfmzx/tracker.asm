; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
;
; PT/FM/ZX, the editor (specs/ptfmzx.md): a song's patterns (three tracks), its order and its instruments on the
; Spectrum's screen in 32 columns of ZX/FM's 8 x 8 font, the keys of the Spectrum's keyboard, the song played by programs/ptfmzx/player.asm from the
; interrupt (IM 2, its table at FE00, the jump at FDFD), saved to and loaded from tape. Included by build.py's main.asm
; at 8000 with song.asm (SM_BASE A800, PACK_BUF 6000), the player, FONT8 (ZX/FM's font: 96 x 8 bytes from ' ') and
; DEMO_SONG (the .pfz the editor starts with).

V_PAT   EQU 0                           ; (the views)
V_INS   EQU 1
PACK_END EQU $7F00

TRACKER:
        DI
        LD SP,$FDF0
        LD A,$10                        ; the 128K: bank 0 at C000, 48 BASIC's ROM (its tape routines)
        LD BC,$7FFD
        OUT (C),A
        LD HL,$FE00                     ; IM 2
        LD DE,$FE01
        LD BC,256
        LD (HL),$FD
        LDIR
        LD A,$C3
        LD ($FDFD),A
        LD HL,T_ISR
        LD ($FDFE),HL
        LD A,$FE
        LD I,A
        IM 2
        XOR A
        OUT ($FE),A
        LD HL,DEMO_SONG
        CALL SM_UNPACK
        CALL T_HOME
        CALL T_CLS
        CALL DRAW_ALL
        EI
T_MAIN: HALT
        LD A,(PLAYING)                  ; the view follows the song as it plays
        OR A
        JR Z,TM_K
        LD A,(PZ_ROW)
        DEC A
        JP P,TM_1
        XOR A
TM_1:   LD B,A
        LD A,(PLAYING)
        CP 2
        LD A,(PZ_POS)
        JR NZ,TM_2
        LD A,(CUR_POS)
TM_2:   LD C,A
        LD A,(CUR_ROW)
        CP B
        JR NZ,TM_3
        LD A,(CUR_POS)
        CP C
        JR Z,TM_K
TM_3:   LD A,B
        LD (CUR_ROW),A
        LD A,C
        LD (CUR_POS),A
        CALL DRAW_ALL
TM_K:   LD A,(KQ_N)                     ; the keys the interrupt queued, each handled, then one redraw
        OR A
        JR Z,T_MAIN
TM_KL:  DI
        LD HL,KQ
        LD A,(HL)                       ; (the first: its key, its shifts)
        INC HL
        LD B,(HL)
        PUSH AF
        PUSH BC
        LD DE,KQ                        ; (the rest moved down)
        INC HL
        LD BC,6
        LDIR
        LD HL,KQ_N
        DEC (HL)
        EI
        POP BC
        LD A,B
        LD (H_SH),A
        POP AF
        CALL HANDLE
        LD A,(KQ_N)
        OR A
        JR NZ,TM_KL
        CALL DRAW_ALL
        JR T_MAIN

T_ISR:  PUSH AF
        PUSH BC
        PUSH DE
        PUSH HL
        PUSH IX
        LD A,(PLAYING)
        OR A
        CALL NZ,PFZ_PLAY
        LD A,(PLAYING)
        OR A
        CALL Z,PREVIEW
        CALL KEYS                       ; the keys every frame: an event queued (4 at most)
        OR A
        JR Z,TI_E
        LD C,A
        LD A,(KQ_N)
        CP 4
        JR NC,TI_E
        LD E,A
        INC A
        LD (KQ_N),A
        LD D,0
        LD HL,KQ
        ADD HL,DE
        ADD HL,DE
        LD (HL),C
        INC HL
        LD A,(K_SH)
        LD (HL),A
TI_E:   POP IX
        POP HL
        POP DE
        POP BC
        POP AF
        EI
        RETI

T_HOME: XOR A
        LD (CUR_POS),A
        LD (CUR_ROW),A
        LD (CUR_TRK),A
        LD (CUR_FLD),A
        LD (VIEW),A
        LD (PLAYING),A
        LD (INS_ROW),A
        LD (INS_FLD),A
        LD A,4
        LD (OCTAVE),A
        LD A,1
        LD (CUR_INS),A
        JP PAT_SURE

; a note entered while nothing plays: heard on its track's channel, its volume 15 down to 0 a frame at a time
PREVIEW:
        LD A,(PREV_N)
        OR A
        RET Z
        DEC A
        LD (PREV_N),A
        LD E,A                          ; (E the volume)
        LD A,(PREV_NOTE)
        CALL PZ_PER                     ; (DE the period: E kept apart first)
        PUSH DE
        LD BC,$FFFD                     ; (tracks D-F: the second chip picked first)
        LD A,(CUR_TRK)
        CP 3
        JR C,PV_0
        LD A,$FE
        OUT (C),A
PV_0:   CALL T_TRK3
        LD C,A
        ADD A,A
        LD B,A                          ; (B the period's register)
        LD A,(PREV_N)
        LD D,A
        POP HL
        PUSH BC
        LD BC,$FFFD
        CALL T_TRK3
        ADD A,A
        OUT (C),A
        LD B,$BF
        OUT (C),L
        LD B,$FF
        INC A
        OUT (C),A
        LD B,$BF
        OUT (C),H
        POP BC
        LD B,0                          ; the mixer: that channel's tone only
        LD HL,PREV_MIX
        ADD HL,BC
        LD A,(HL)
        LD BC,$FFFD
        LD E,7
        OUT (C),E
        LD B,$BF
        OUT (C),A
        LD B,$FF
        CALL T_TRK3
        ADD A,8
        OUT (C),A
        LD B,$BF
        OUT (C),D
        LD A,(CUR_TRK)
        CP 3
        RET C
        LD B,$FF                        ; (the first chip picked again)
        LD A,$FF
        OUT (C),A
        RET
PREV_MIX: DB $3E, $3D, $3B
; A the cursor's track within the three shown (0-2)
T_TRK3: LD A,(CUR_TRK)
        CP 3
        RET C
        SUB 3
        RET
; A the first track shown: 0 (A-C) or 3 (D-F, the cursor there)
T_HALF: LD A,(CUR_TRK)
        CP 3
        LD A,0
        RET C
        LD A,3
        RET

; ---- the text: ZX/FM's 8 x 8 font, each character its own colours (CATTR) ----

T_CLS:  LD A,1                          ; (the page drawn whole next time)
        LD (PG_FULL),A
        LD HL,$4000
        LD DE,$4001
        LD BC,6143
        LD (HL),0
        LDIR
        LD HL,$5800
        LD DE,$5801
        LD BC,767
        LD (HL),7
        LDIR
        RET

; the character A at row B, column C (0-31), in the colours CATTR; C one on
CHAR8:  PUSH AF
        PUSH HL
        PUSH DE
        PUSH BC
        SUB 32
        JR NC,C8_1
        XOR A
C8_1:   CP 96
        JR C,C8_2
        XOR A
C8_2:   LD L,A
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD DE,FONT8
        ADD HL,DE
        EX DE,HL                        ; (DE the glyph)
        LD A,B
        AND $18
        OR $40
        LD H,A
        LD A,B
        AND 7
        RRCA
        RRCA
        RRCA
        OR C
        LD L,A
        PUSH HL
        LD B,8
C8_L:   LD A,(DE)
        LD (HL),A
        INC DE
        INC H
        DJNZ C8_L
        POP HL
        LD A,H                          ; (its attribute: 5800 + the third of the screen x 256, the same low byte)
        RRCA
        RRCA
        RRCA
        AND 3
        OR $58
        LD H,A
        LD A,(CATTR)
        LD (HL),A
        POP BC
        POP DE
        POP HL
        POP AF
        INC C
        RET

; the text at HL (0 its end) at row B, column C
PRINT8: LD A,(HL)
        OR A
        RET Z
        CALL CHAR8
        INC HL
        JR PRINT8

; A spaces
SPACES: OR A
        RET Z
        PUSH AF
        LD A,32
        CALL CHAR8
        POP AF
        DEC A
        JR SPACES

HEX2:   PUSH AF
        RRCA
        RRCA
        RRCA
        RRCA
        CALL HEX1
        POP AF
HEX1:   AND 15
        ADD A,"0"
        CP "9"+1
        JR C,H1_1
        ADD A,7
H1_1:   JP CHAR8

; A as two decimal digits
DEC2:   LD D,"0"-1
D2_L:   INC D
        SUB 10
        JR NC,D2_L
        ADD A,10+"0"
        LD E,A
        LD A,D
        CALL CHAR8
        LD A,E
        JP CHAR8

; the cell's note (model: 0 none, 1-96, 97 OFF) as 3 characters
NOTE3:  OR A
        JR NZ,N3_1
        LD HL,S_NONE
        JP PRINT8
N3_1:   CP 97
        JR C,N3_2
        LD HL,S_OFF
        JP PRINT8
N3_2:   DEC A
        LD D,0                          ; (D the octave - 1)
N3_L:   CP 12
        JR C,N3_3
        SUB 12
        INC D
        JR N3_L
N3_3:   ADD A,A
        LD L,A
        LD H,0
        PUSH DE
        LD DE,S_NOTES
        ADD HL,DE
        POP DE
        LD A,(HL)
        CALL CHAR8
        INC HL
        LD A,(HL)
        CALL CHAR8
        LD A,D
        ADD A,"1"
        JP CHAR8

; A characters from row B, column C shown as the cursor's field (black on bright white)
HILITE: PUSH AF
        PUSH BC
        PUSH HL
        LD E,A
        LD L,B
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD A,L
        OR C
        LD L,A
        LD A,H
        OR $58
        LD H,A
HL_L:   LD (HL),$78
        INC HL
        DEC E
        JR NZ,HL_L
        POP HL
        POP BC
        POP AF
        RET

; ---- the song's state as the editor sees it ----

; A the pattern at the cursor's position
CUR_PAT:
        PUSH HL
        PUSH DE
        LD A,(CUR_POS)
        LD E,A
        LD D,0
        LD HL,SM_ORDER
        ADD HL,DE
        LD A,(HL)
        POP DE
        POP HL
        RET
; A the cursor's pattern's rows
CUR_ROWS:
        CALL CUR_PAT
        PUSH HL
        PUSH DE
        LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD A,(HL)
        POP DE
        POP HL
        RET
; the cursor's pattern there (64 rows if it was not), the cursor's row inside it
PAT_SURE:
        CALL CUR_PAT
        LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD A,(HL)
        OR A
        JR NZ,PS_OK
        LD A,64
        LD (HL),A
PS_OK:  LD B,A
        LD A,(CUR_ROW)
        CP B
        RET C
        LD A,B
        DEC A
        LD (CUR_ROW),A
        RET
; HL the cell under the cursor
CUR_CELL:
        PUSH BC
        LD A,(CUR_ROW)
        LD B,A
        LD A,(CUR_TRK)
        LD C,A
        CALL CUR_PAT
        CALL SM_CELL
        POP BC
        RET

; ---- the keys ----

KSCAN:  XOR A
        LD (K_SH),A
        LD (K_KEY),A
        LD HL,KROWS
        LD C,0
KS_R:   LD A,(HL)
        IN A,($FE)
        CPL
        AND $1F
        LD E,A
        LD B,5
KS_B:   SRL E
        JR NC,KS_N
        LD A,C
        OR A
        JR NZ,KS_1
        LD A,(K_SH)
        OR 1
        LD (K_SH),A
        JR KS_N
KS_1:   CP 36
        JR NZ,KS_2
        LD A,(K_SH)
        OR 2
        LD (K_SH),A
        JR KS_N
KS_2:   INC A
        LD (K_KEY),A
KS_N:   INC C
        DJNZ KS_B
        INC HL
        LD A,C
        CP 40
        JR NZ,KS_R
        RET
KROWS:  DB $FE, $FD, $FB, $F7, $EF, $DF, $BF, $7F

; A a key's event (its index + 1) or 0: a new press, then again after 16 frames held and every 3 after
KEYS:   CALL KSCAN
        LD A,(K_KEY)
        LD HL,K_LAST
        CP (HL)
        JR Z,KE_SAME
        LD (HL),A
        OR A
        RET Z
        LD A,16
        LD (K_REP),A
        LD A,(K_KEY)
        RET
KE_SAME:
        OR A
        RET Z
        LD HL,K_REP
        DEC (HL)
        JR NZ,KE_NO
        LD (HL),3
        LD A,(K_KEY)
        RET
KE_NO:  XOR A
        RET

; the key A (index + 1) with K_SH
HANDLE: DEC A
        LD (K_IDX),A
        LD A,(H_SH)
        BIT 1,A
        JP NZ,H_SYM
        BIT 0,A
        JP NZ,H_CAPS
        LD A,(K_IDX)
        CP 35
        JP Z,H_PLAY
        CP 30
        JP Z,H_LOOP
        LD A,(VIEW)
        OR A
        JP NZ,I_KEY
; a plain key in the pattern: a note, OFF or a hex digit
        LD A,(CUR_FLD)
        OR A
        JR NZ,HK_HEX
        LD A,(K_IDX)
        CP 15                           ; (1: OFF)
        JR NZ,HK_N
        CALL UNDO_SAVE
        CALL CUR_CELL
        LD (HL),97
        INC HL
        LD (HL),0
        JP STEP_DOWN
HK_N:   LD E,A
        LD D,0
        LD HL,PIANO
        ADD HL,DE
        LD A,(HL)
        CP $FF
        RET Z
        CALL UNDO_SAVE
        LD B,A
        LD A,(OCTAVE)
        DEC A
        LD C,A
        ADD A,A
        ADD A,C
        ADD A,A
        ADD A,A                         ; (x 12)
        ADD A,B
        CP 96
        JR C,HK_N1
        LD A,95
HK_N1:  INC A
        PUSH AF
        CALL CUR_CELL
        POP AF
        LD (HL),A
        DEC A
        LD (PREV_NOTE),A
        LD A,15
        LD (PREV_N),A
        INC HL
        LD A,(CUR_INS)
        LD (HL),A
        JP STEP_DOWN
HK_HEX: LD A,(K_IDX)
        LD E,A
        LD D,0
        LD HL,HEXKEY
        ADD HL,DE
        LD A,(HL)
        CP $FF
        RET Z
        CALL UNDO_SAVE
        LD B,A                          ; (B the digit)
        CALL CUR_CELL
        LD A,(CUR_FLD)
        CP 1
        JR NZ,HK_H2
        INC HL                          ; instrument, high digit (0 or 1)
        LD A,B
        CP 2
        JR C,HK_H1
        LD A,1
HK_H1:  RRCA
        RRCA
        RRCA
        RRCA
        LD B,A
        LD A,(HL)
        AND $0F
        OR B
        LD (HL),A
        JP STEP_DOWN
HK_H2:  CP 2
        JR NZ,HK_H3
        INC HL                          ; instrument, low digit
        LD A,(HL)
        AND $10
        OR B
        LD (HL),A
        JP STEP_DOWN
HK_H3:  CP 3
        JR NZ,HK_H4
        INC HL                          ; volume
        INC HL
        LD A,B
        INC A
        LD (HL),A
        JP STEP_DOWN
HK_H4:  INC HL
        INC HL
        INC HL
        CP 4
        JR NZ,HK_H5
        LD A,B                          ; command
        INC A
        LD (HL),A
        JP STEP_DOWN
HK_H5:  LD A,(HL)                       ; its byte: a command 0 (arpeggio) if none yet
        OR A
        JR NZ,HK_H6
        LD (HL),1
HK_H6:  INC HL
        LD A,(CUR_FLD)
        CP 5
        LD A,B
        JR NZ,HK_H7
        RLCA
        RLCA
        RLCA
        RLCA
        LD B,A
        LD A,(HL)
        AND $0F
        OR B
        LD (HL),A
        JP STEP_DOWN
HK_H7:  LD A,(HL)
        AND $F0
        OR B
        LD (HL),A
        JP STEP_DOWN

; CAPS SHIFT: 5 6 7 8 move, 0 DELETE
H_CAPS: LD A,(K_IDX)
        CP 19
        JP Z,CUR_LEFT
        CP 24
        JP Z,CUR_DOWN
        CP 23
        JP Z,CUR_UP
        CP 22
        JP Z,CUR_RIGHT
        CP 20
        RET NZ
        LD A,(VIEW)
        OR A
        RET NZ
        CALL UNDO_SAVE
        CALL CUR_CELL                   ; DELETE: the field under the cursor cleared
        LD A,(CUR_FLD)
        OR A
        JR NZ,HC_1
        LD (HL),0
        INC HL
        LD (HL),0
        JP STEP_DOWN
HC_1:   CP 3
        JR NC,HC_2
        INC HL
        LD (HL),0
        JP STEP_DOWN
HC_2:   JR NZ,HC_3
        INC HL
        INC HL
        LD (HL),0
        JP STEP_DOWN
HC_3:   INC HL
        INC HL
        INC HL
        LD (HL),0
        INC HL
        LD (HL),0
        JP STEP_DOWN

; an entry made: the cursor STEP rows on (0: it stays), round the pattern
STEP_DOWN:
        CALL CUR_ROWS
        LD B,A
        LD A,(STEP)
        LD C,A
        LD A,(CUR_ROW)
        ADD A,C
ST_W:   CP B
        JR C,ST_S
        SUB B
        JR ST_W
ST_S:   LD (CUR_ROW),A
        RET

CUR_DOWN:
        LD A,(VIEW)
        OR A
        JR NZ,ID_DOWN
        CALL CUR_ROWS
        LD B,A
        LD A,(CUR_ROW)
        INC A
        CP B
        JR C,CD_1
        XOR A
CD_1:   LD (CUR_ROW),A
        RET
CUR_UP: LD A,(VIEW)
        OR A
        JR NZ,ID_UP
        LD A,(CUR_ROW)
        OR A
        JR NZ,CU_1
        CALL CUR_ROWS
CU_1:   DEC A
        LD (CUR_ROW),A
        RET
CUR_RIGHT:
        LD A,(VIEW)
        OR A
        JR NZ,ID_RIGHT
        LD A,(CUR_FLD)
        INC A
        CP 7
        JR C,CR_1
        LD A,(SM_TRK)
        LD B,A
        LD A,(CUR_TRK)
        INC A
        CP B
        JR C,CR_0
        XOR A
CR_0:   LD (CUR_TRK),A
        CALL TRK_MOVED
        XOR A
CR_1:   LD (CUR_FLD),A
        RET
TRK_MOVED:                              ; (six tracks: the page drawn whole, its half may have changed)
        LD A,(SM_TRK)
        CP 6
        RET NZ
        JP PG_AGAIN
CUR_LEFT:
        LD A,(VIEW)
        OR A
        JR NZ,ID_LEFT
        LD A,(CUR_FLD)
        OR A
        JR NZ,CL_1
        LD A,(CUR_TRK)
        OR A
        JR NZ,CL_0
        LD A,(SM_TRK)
CL_0:   DEC A
        LD (CUR_TRK),A
        CALL TRK_MOVED
        LD A,7
CL_1:   DEC A
        LD (CUR_FLD),A
        RET
ID_DOWN:                                ; (the instrument's page: its steps and fields)
        LD A,(INS_ROW)
        INC A
        CP SM_STEPS
        RET NC
        LD (INS_ROW),A
        RET
ID_UP:  LD A,(INS_ROW)
        OR A
        RET Z
        DEC A
        LD (INS_ROW),A
        RET
ID_RIGHT:
        LD A,(INS_FLD)
        INC A
        CP 7
        RET NC
        LD (INS_FLD),A
        RET
ID_LEFT:
        LD A,(INS_FLD)
        OR A
        RET Z
        DEC A
        LD (INS_FLD),A
        RET

; SPACE: the song from the cursor's position, or stop; ENTER: the cursor's pattern again and again
H_PLAY: LD A,(PLAYING)
        OR A
        JP NZ,T_STOP
        CALL SM_PACK
        CALL PK_FITS
        RET NC
        DI
        LD HL,PACK_BUF
        CALL PFZ_INIT
        LD A,(CUR_POS)
        CALL PFZ_SETPOS
        LD A,1
        LD (PLAYING),A
        EI
        RET
H_LOOP: LD A,(PLAYING)
        OR A
        JP NZ,T_STOP
        LD HL,(SM_OLEN)                 ; (the order's length and loop kept, the song made the one pattern, packed)
        PUSH HL
        LD A,(SM_ORDER)
        PUSH AF
        CALL CUR_PAT
        LD (SM_ORDER),A
        LD A,1
        LD (SM_OLEN),A
        XOR A
        LD (SM_LOOP),A
        CALL SM_PACK
        POP AF
        LD (SM_ORDER),A
        POP HL
        LD (SM_OLEN),HL
        CALL PK_FITS
        RET NC
        DI
        LD HL,PACK_BUF
        CALL PFZ_INIT
        LD A,2
        LD (PLAYING),A
        EI
        RET
T_STOP: DI
        XOR A
        LD (PLAYING),A
        CALL PFZ_MUTE
        EI
        RET
PK_FITS:                                ; (HL the packed song's end: carry when it fits)
        LD DE,PACK_END
        OR A
        SBC HL,DE
        RET C
        LD HL,S_BIG
        LD (MSG),HL
        OR A
        RET

; SYMBOL SHIFT with a key
H_SYM:  LD A,(K_IDX)
        LD HL,SYMKEYS
HS_L:   LD B,(HL)
        INC HL
        LD E,(HL)
        INC HL
        LD D,(HL)
        INC HL
        LD C,A
        LD A,B
        CP $FF
        RET Z
        LD A,C
        CP B
        JR NZ,HS_L
        EX DE,HL
        JP (HL)
SYMKEYS:
        DB 1
        DW S_OCTDN                      ; Z X: the octave
        DB 2
        DW S_OCTUP
        DB 3
        DW S_INSDN                      ; C V: the instrument
        DB 4
        DW S_INSUP
        DB 11
        DW S_SPDDN                      ; W E: the speed
        DB 12
        DW S_SPDUP
        DB 26
        DW S_POSDN                      ; O P: the position
        DB 25
        DW S_POSUP
        DB 33
        DW S_MINUS                      ; J (-), K (+): the pattern here; on the instrument's page the field
        DB 32
        DW S_PLUS
        DB 38
        DW S_NEWPOS                     ; N: a position after this one (its pattern the next free)
        DB 37
        DW S_DELPOS                     ; M: this position out
        DB 14
        DW S_VIEW                       ; T: the instrument's page
        DB 6
        DW S_SAVE                       ; S: SAVE
        DB 31
        DW S_LOAD                       ; L: LOAD
        DB 27
        DW S_LOOPAT                     ; I: the order loops here; on the instrument's page its loop step here
        DB 7
        DW S_STEPDN                     ; D F: the step (the rows an entry moves the cursor on)
        DB 8
        DW S_STEPUP
        DB 9
        DW S_COPYT                      ; G: the track copied (the cursor's, the pattern's rows)
        DB 34
        DW S_COPYP                      ; H: the pattern copied
        DB 29
        DW S_CUTT                       ; Y: the track cut (copied, then cleared)
        DB 28
        DW S_PASTE                      ; U: pasted (a track into the cursor's, a pattern over this one)
        DB 10
        DW S_INSROW                     ; Q: a row inserted in the track at the cursor (the last one lost)
        DB 5
        DW S_DELROW                     ; A: the track's row at the cursor out (the rest up, the last blank)
        DB 13
        DW S_TRACKS                     ; R: 3 or 6 tracks (TurboSound)
        DB 39
        DW S_MARK                       ; B: the cursor's row marked (G and Y then copy and cut from it to the cursor)
        DB 15
        DW S_UNDO                       ; 1: the pattern's last change undone (again: done again)
        DB $FF
; B: the mark (again on its row: none); a track copied or cut with a mark takes the rows from it to the cursor, and its
; paste goes in at the cursor's row
S_MARK: LD A,(VIEW)
        OR A
        RET NZ
        LD A,(CUR_ROW)
        LD HL,MARK
        CP (HL)
        JR Z,SM_OFF
        LD (HL),A
        LD HL,S_MARKED
        LD (MSG),HL
        RET
SM_OFF: LD (HL),$FF
        LD HL,S_UNMARK
        LD (MSG),HL
        RET
; B the first row and C the rows a track's copy takes: the mark's to the cursor's (the mark then gone, CLIP_AT 1), else
; the pattern's all (CLIP_AT 0)
RANGE:  CALL CUR_ROWS
        LD C,A
        LD A,(MARK)
        CP $FF
        JR Z,RG_W
        CP C                            ; (a mark past this pattern's rows: its last)
        JR C,RG_0
        LD A,C
        DEC A
RG_0:   LD B,A
        LD A,(CUR_ROW)
        CP B
        JR NC,RG_1
        LD C,B
        LD B,A
        LD A,C
RG_1:   SUB B
        INC A
        LD C,A
        LD A,1
        LD (CLIP_AT),A
        LD A,$FF
        LD (MARK),A
        RET
RG_W:   LD B,0
        XOR A
        LD (CLIP_AT),A
        RET

; the cursor's pattern kept before an edit (its cells, its rows; with six tracks the half the cursor is in, A-C or
; D-F): SYM + 1 puts it back
UNDO_SAVE:
        PUSH AF
        PUSH BC
        PUSH DE
        PUSH HL
        CALL CUR_PAT
        LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD B,(HL)
        LD HL,UNDO_R
        LD (HL),B
        LD B,A
        CALL T_HALF                     ; (D-F: where pattern + 8's A-C would be)
        OR A
        LD A,B
        JR Z,US_0
        ADD A,SM_PATS/2
US_0:   LD (UNDO_P),A
        LD BC,0
        CALL SM_CELL
        LD DE,UNDO
        LD BC,PAT_LEN
        LDIR
        LD A,1
        LD (UNDO_K),A
        POP HL
        POP DE
        POP BC
        POP AF
        RET
; 1: the kept cells and the ones now exchanged, the rows too (so again undoes the undo)
S_UNDO: LD A,(VIEW)
        OR A
        RET NZ
        LD A,(UNDO_K)
        OR A
        RET Z
        LD A,(UNDO_P)
        LD BC,0
        CALL SM_CELL
        LD DE,UNDO
        LD BC,PAT_LEN
        CALL SWAPN
        LD A,(UNDO_P)
        AND SM_PATS-1
        LD E,A
        LD A,(SM_TRK)                   ; (the rows: the pattern's, D-F's being its own)
        CP 6
        LD A,E
        JR NZ,SU_0
        AND SM_PATS/2-1
SU_0:   LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD A,(UNDO_R)
        LD B,(HL)
        LD (HL),A
        LD A,B
        LD (UNDO_R),A
        LD HL,S_UNDONE
        LD (MSG),HL
        CALL PAT_SURE
        JP PG_AGAIN
SWAPN:  LD A,(DE)                       ; (BC bytes at HL and DE exchanged)
        PUSH AF
        LD A,(HL)
        LD (DE),A
        POP AF
        LD (HL),A
        INC HL
        INC DE
        DEC BC
        LD A,B
        OR C
        JR NZ,SWAPN
        RET

; R: 3 or 6 tracks. To six: none of the order's positions may name patterns 8-15 (their cells become D-F of 0-7);
; to three: D-F kept as patterns 8-15, each with its pattern's rows
S_TRACKS:
        LD A,(VIEW)
        OR A
        RET NZ
        CALL T_STOP
        XOR A                           ; (the undo's pattern of the other layout: gone)
        LD (UNDO_K),A
        LD A,(SM_TRK)
        CP 6
        JR Z,ST_3
        LD HL,SM_ORDER
        LD A,(SM_OLEN)
        LD B,A
ST_C:   LD A,(HL)
        CP SM_PATS/2
        JR NC,ST_NO
        INC HL
        DJNZ ST_C
        LD HL,SM_PROWS+SM_PATS/2
        LD B,SM_PATS/2
ST_Z:   LD (HL),0
        INC HL
        DJNZ ST_Z
        LD A,6
        LD (SM_TRK),A
        LD HL,S_TRK6
        JR ST_M
ST_NO:  LD HL,S_TRKNO
        LD (MSG),HL
        RET
ST_3:   LD HL,SM_PROWS
        LD DE,SM_PROWS+SM_PATS/2
        LD BC,SM_PATS/2
        LDIR
        LD A,3
        LD (SM_TRK),A
        LD A,(CUR_TRK)
        CP 3
        JR C,ST_3B
        XOR A
        LD (CUR_TRK),A
ST_3B:  LD HL,S_TRK3
ST_M:   LD (MSG),HL
        JP PG_AGAIN
S_STEPDN:
        LD A,(STEP)
        OR A
        RET Z
        DEC A
        JR S_STF
S_STEPUP:
        LD A,(STEP)
        CP 15
        RET NC
        INC A
S_STF:  LD (STEP),A
PG_AGAIN:
        LD A,1                          ; (the page drawn whole)
        LD (PG_FULL),A
        RET

; ---- the clipboard: a track's or a pattern's cells at CLIP ----

; HL the cell of the cursor's track at row B
TRK_CELL:
        PUSH BC
        LD A,(CUR_TRK)
        LD C,A
        CALL CUR_PAT
        CALL SM_CELL
        POP BC
        RET
; the 5 bytes at HL cleared
CLR5:   LD B,5
Z5_L:   LD (HL),0
        INC HL
        DJNZ Z5_L
        RET
S_COPYT:
        LD A,(VIEW)
        OR A
        RET NZ
        LD HL,S_TCOPY
        LD (MSG),HL
CPY_T:  CALL RANGE                      ; (B the first row, C the rows: the marked ones, else all)
        LD A,C
        LD (CLIP_R),A
        LD A,B
        LD (CLIP_S),A
        LD A,1
        LD (CLIP_K),A
        CALL TRK_CELL
        LD DE,CLIP
        LD A,(CLIP_R)
        LD B,A
CT_L:   PUSH BC
        LD BC,5
        LDIR
        LD BC,10
        ADD HL,BC
        POP BC
        DJNZ CT_L
        RET
S_CUTT: LD A,(VIEW)
        OR A
        RET NZ
        LD HL,S_TCUT
        LD (MSG),HL
        CALL UNDO_SAVE
        CALL CPY_T
        LD A,(CLIP_S)
        LD B,A
        CALL TRK_CELL
        LD A,(CLIP_R)
        LD C,A
CU_L:   CALL CLR5
        LD DE,10
        ADD HL,DE
        DEC C
        JR NZ,CU_L
        JR PG_AGAIN
S_COPYP:
        LD A,(VIEW)
        OR A
        RET NZ
        LD HL,S_PCOPY
        LD (MSG),HL
        CALL CUR_ROWS
        LD (CLIP_R),A
        LD A,2
        LD (CLIP_K),A
        LD A,(SM_TRK)
        LD (CLIP_T),A
        LD BC,0
        CALL CUR_PAT
        CALL SM_CELL
        LD DE,CLIP
        LD BC,PAT_LEN
        LDIR
        LD A,(CLIP_T)                   ; (six tracks: D-F after A-C)
        CP 6
        RET NZ
        LD BC,3
        CALL CUR_PAT
        CALL SM_CELL
        LD DE,CLIP+PAT_LEN
        LD BC,PAT_LEN
        LDIR
        RET
S_PASTE:
        LD A,(VIEW)
        OR A
        RET NZ
        LD A,(CLIP_K)
        OR A
        RET Z
        LD HL,S_PASTED
        LD (MSG),HL
        CALL UNDO_SAVE
        CP 2
        JR Z,SPA_P
        CALL CUR_ROWS                   ; a track: as many rows as both have (a range: from the cursor's row on)
        LD C,A
        LD B,0
        LD A,(CLIP_AT)
        OR A
        JR Z,SPA_0
        LD A,(CUR_ROW)
        LD B,A
        LD A,C
        SUB B
        LD C,A
SPA_0:  LD A,(CLIP_R)
        CP C
        JR C,SPA_1
        LD A,C
SPA_1:  LD C,A
        CALL TRK_CELL
        EX DE,HL
        LD HL,CLIP
SPA_L:  PUSH BC
        LD BC,5
        LDIR
        EX DE,HL
        LD BC,10
        ADD HL,BC
        EX DE,HL
        POP BC
        DEC C
        JR NZ,SPA_L
        JP PG_AGAIN
SPA_P:  LD BC,0                         ; a pattern: its cells and its rows
        CALL CUR_PAT
        CALL SM_CELL
        EX DE,HL
        LD HL,CLIP
        LD BC,PAT_LEN
        LDIR
        LD A,(CLIP_T)                   ; (D-F too when both have six tracks)
        LD B,A
        LD A,(SM_TRK)
        AND B
        CP 6
        JR NZ,SPA_P1
        LD BC,3
        CALL CUR_PAT
        CALL SM_CELL
        EX DE,HL
        LD HL,CLIP+PAT_LEN
        LD BC,PAT_LEN
        LDIR
        XOR A                           ; (both halves changed: the undo keeps one, so none)
        LD (UNDO_K),A
SPA_P1: CALL CUR_PAT
        LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD A,(CLIP_R)
        LD (HL),A
        CALL PAT_SURE
        JP PG_AGAIN
S_INSROW:
        LD A,(VIEW)
        OR A
        RET NZ
        CALL UNDO_SAVE
        CALL CUR_ROWS                   ; (from the last row up to the cursor's: each the one above)
        DEC A
        LD B,A
RI_L:   LD A,(CUR_ROW)
        CP B
        JR NC,RI_C
        PUSH BC
        CALL TRK_CELL
        LD D,H
        LD E,L
        LD BC,-15
        ADD HL,BC
        LD BC,5
        LDIR
        POP BC
        DEC B
        JR RI_L
RI_C:   CALL CUR_CELL
        CALL CLR5
        JP PG_AGAIN
S_DELROW:
        LD A,(VIEW)
        OR A
        RET NZ
        CALL UNDO_SAVE
        LD A,(CUR_ROW)                  ; (from the cursor's row down: each the one below)
        LD B,A
RD_L:   CALL CUR_ROWS
        DEC A
        CP B
        JR Z,RD_C
        JR C,RD_C
        PUSH BC
        CALL TRK_CELL
        LD D,H
        LD E,L
        LD BC,15
        ADD HL,BC
        LD BC,5
        LDIR
        POP BC
        INC B
        JR RD_L
RD_C:   CALL CUR_ROWS
        DEC A
        LD B,A
        CALL TRK_CELL
        CALL CLR5
        JP PG_AGAIN
S_OCTDN:
        LD A,(OCTAVE)
        DEC A
        RET Z
        LD (OCTAVE),A
        RET
S_OCTUP:
        LD A,(OCTAVE)
        INC A
        CP 8
        RET NC
        LD (OCTAVE),A
        RET
S_INSDN:
        LD A,(CUR_INS)
        DEC A
        RET Z
        LD (CUR_INS),A
        RET
S_INSUP:
        LD A,(CUR_INS)
        INC A
        CP 32
        RET NC
        LD (CUR_INS),A
        RET
S_SPDDN:
        LD A,(SM_SPEED)
        DEC A
        RET Z
        LD (SM_SPEED),A
        RET
S_SPDUP:
        LD A,(SM_SPEED)
        INC A
        CP 32
        RET NC
        LD (SM_SPEED),A
        RET
S_POSDN:
        LD A,(CUR_POS)
        OR A
        RET Z
        DEC A
        LD (CUR_POS),A
        JP PAT_SURE
S_POSUP:
        LD A,(SM_OLEN)
        LD B,A
        LD A,(CUR_POS)
        INC A
        CP B
        RET NC
        LD (CUR_POS),A
        JP PAT_SURE
S_MINUS:
        LD A,(VIEW)
        OR A
        LD C,-1
        JP NZ,I_ADD
        CALL ORD_HERE
        LD A,(HL)
        OR A
        RET Z
        DEC (HL)
        JP PAT_SURE
S_PLUS: LD A,(VIEW)
        OR A
        LD C,1
        JP NZ,I_ADD
        CALL SM_PLIM
        DEC A
        LD C,A
        CALL ORD_HERE
        LD A,(HL)
        CP C
        RET NC
        INC (HL)
        JP PAT_SURE
ORD_HERE:
        LD A,(CUR_POS)
        LD E,A
        LD D,0
        LD HL,SM_ORDER
        ADD HL,DE
        RET
S_NEWPOS:
        LD A,(SM_OLEN)
        CP 128
        RET NC
        LD HL,SM_ORDER+127              ; the positions after this one one on
        LD DE,SM_ORDER+127
        DEC HL
        LD A,(CUR_POS)
        LD B,A
        LD A,126
        SUB B
        JR Z,SN_1
        LD C,A
        LD B,0
        LDDR
SN_1:   LD HL,SM_OLEN
        INC (HL)
        LD A,(CUR_POS)
        INC A
        LD (CUR_POS),A
        CALL SM_PLIM
        LD C,A
        LD HL,SM_PROWS                  ; the first pattern not there yet, else the same
        LD B,0
SN_F:   LD A,(HL)
        OR A
        JR Z,SN_2
        INC HL
        INC B
        LD A,B
        CP C
        JR C,SN_F
        CALL ORD_HERE
        DEC HL
        LD A,(HL)
        INC HL
        LD (HL),A
        JP PAT_SURE
SN_2:   CALL ORD_HERE
        LD (HL),B
        JP PAT_SURE
S_DELPOS:
        LD A,(SM_OLEN)
        CP 2
        RET C
        CALL ORD_HERE
        LD E,L
        LD D,H
        INC HL
        LD A,(CUR_POS)
        LD B,A
        LD A,127
        SUB B
        LD C,A
        LD B,0
        JR Z,SD_1
        LDIR
SD_1:   LD HL,SM_OLEN
        DEC (HL)
        LD A,(SM_LOOP)
        CP (HL)
        JR C,SD_2
        LD A,(HL)
        DEC A
        LD (SM_LOOP),A
SD_2:   LD A,(CUR_POS)
        CP (HL)
        JR C,SD_3
        LD A,(HL)
        DEC A
        LD (CUR_POS),A
SD_3:   JP PAT_SURE
S_LOOPAT:
        LD A,(VIEW)
        OR A
        JR NZ,SL_INS
        LD A,(CUR_POS)
        LD (SM_LOOP),A
        RET
SL_INS: CALL INS_SURE                   ; (the instrument's loop step: here, or none if it was here)
        INC HL
        LD A,(INS_ROW)
        CP (HL)
        JR NZ,SL_1
        LD A,$FF
SL_1:   LD (HL),A
        RET
S_VIEW: LD A,(VIEW)
        XOR 1
        LD (VIEW),A
        JP T_CLS

; ---- the instrument's page ----

; HL the cursor's instrument's record, made there (one step of volume 15, tone) if it was not
INS_SURE:
        LD A,(CUR_INS)
        CALL SM_INSREC
        LD A,(HL)
        OR A
        RET NZ
        LD (HL),1
        INC HL
        LD (HL),$FF
        INC HL
        LD (HL),15
        DEC HL
        DEC HL
        RET
; HL the byte of field INS_FLD (0 volume, 1 tone, 2 noise, 3 buzz, 4 noise period, 5 semitones, 6 fine) of step INS_ROW
; (the steps made up to it: copies of the last); A its field
I_FIELD:
        PUSH BC
        CALL I_FIELD1
        POP BC
        RET
I_FIELD1:
        CALL INS_SURE
        LD A,(INS_ROW)
        CP (HL)
        JR C,IF_1
        PUSH HL                         ; (more steps: each a copy of the last)
        LD B,(HL)
        INC A
        LD (HL),A
        LD A,B
        DEC A
        ADD A,A
        ADD A,A
        ADD A,2
        LD E,A
        LD D,0
        ADD HL,DE
        LD E,L
        LD D,H
        INC DE
        INC DE
        INC DE
        INC DE
        LD A,(INS_ROW)
        SUB B
        INC A
        ADD A,A
        ADD A,A
        LD C,A
        LD B,0
        LDIR
        POP HL
IF_1:   LD A,(INS_ROW)
        ADD A,A
        ADD A,A
        ADD A,2
        LD E,A
        LD D,0
        ADD HL,DE
        LD A,(INS_FLD)
        CP 4
        RET C                           ; (0-3: the first byte)
        SUB 3
        LD E,A
        ADD HL,DE
        LD A,(INS_FLD)
        RET
; C (+1 / -1) onto the field
I_ADD:  CALL I_FIELD
        OR A
        JR NZ,IA_1
        LD A,(HL)                       ; volume 0-15
        AND $0F
        ADD A,C
        CP 16
        RET NC
        LD B,A
        LD A,(HL)
        AND $F0
        OR B
        LD (HL),A
        RET
IA_1:   CP 1
        JR NZ,IA_2
        LD A,(HL)                       ; tone: bit 4 the "off"
        XOR $10
        LD (HL),A
        RET
IA_2:   CP 2
        JR NZ,IA_2B
        LD A,(HL)                       ; noise: bit 5 the "on"
        XOR $20
        LD (HL),A
        RET
IA_2B:  CP 3
        JR NZ,IA_3
        LD A,(HL)                       ; the buzz: bit 6
        XOR $40
        LD (HL),A
        RET
IA_3:   CP 4
        JR NZ,IA_4
        LD A,(HL)                       ; the noise's period 0-31
        ADD A,C
        CP 32
        RET NC
        LD (HL),A
        RET
IA_4:   CP 5
        LD A,(HL)                       ; semitones -48..47, fine -128..127
        JR NZ,IA_5
        ADD A,C
        CP 48
        JR C,IA_OK
        CP -48
        RET C
IA_OK:  LD (HL),A
        RET
IA_5:   ADD A,C
        JP PO,IA_OK
        RET
; a plain key on the instrument's page: a hex digit into the field (volume, the noise's period), 0 / 1 for tone and
; noise
I_KEY:  LD A,(K_IDX)
        LD E,A
        LD D,0
        LD HL,HEXKEY
        ADD HL,DE
        LD A,(HL)
        CP $FF
        RET Z
        LD B,A
        CALL I_FIELD
        OR A
        JR NZ,IK_1
        LD A,(HL)
        AND $F0
        OR B
        LD (HL),A
        JP ID_DOWN
IK_1:   CP 4
        JR NC,IK_3
        CP 1
        JR Z,IK_T
        LD C,$20                        ; noise (bit 5) or the buzz (bit 6): on unless 0
        CP 2
        JR Z,IK_NB
        LD C,$40
IK_NB:  LD A,C
        CPL
        AND (HL)
        INC B
        DEC B
        JR Z,IK_W
        OR C
        JR IK_W
IK_T:   LD A,(HL)                       ; tone: off (bit 4) when 0
        OR $10
        INC B
        DEC B
        JR Z,IK_W
        AND $EF
IK_W:   LD (HL),A
        JP ID_DOWN
IK_3:   CP 4
        JR NZ,IK_4
        LD A,(HL)                       ; the noise's period: the digit in at the right
        ADD A,A
        ADD A,A
        ADD A,A
        ADD A,A
        OR B
        AND $1F
        LD (HL),A
        JP ID_DOWN
IK_4:   RET

; ---- tape ----

S_SAVE: CALL T_STOP
        CALL SM_PACK
        PUSH HL
        CALL PK_FITS
        POP HL
        RET NC
        LD DE,PACK_BUF
        OR A
        SBC HL,DE
        LD (HDR+11),HL
        LD A,3
        LD (HDR),A
        LD HL,SM_NAME
        LD DE,HDR+1
        LD BC,10
        LDIR
        LD HL,PACK_BUF
        LD (HDR+13),HL
        LD HL,32768
        LD (HDR+15),HL
        DI
        LD IX,HDR
        LD DE,17
        XOR A
        CALL $04C2
        LD B,50                         ; (a second between the two)
SV_W:   HALT
        DJNZ SV_W
        DI
        LD IX,PACK_BUF
        LD DE,(HDR+11)
        LD A,$FF
        CALL $04C2
        EI
        LD HL,S_SAVED
        LD (MSG),HL
        RET
S_LOAD: CALL T_STOP
        DI
SL_H:   LD IX,HDR
        LD DE,17
        XOR A
        SCF
        CALL $0556
        JR NC,SL_ERR
        LD A,(HDR)
        CP 3
        JR NZ,SL_H
        LD HL,(HDR+11)
        LD DE,PACK_END-PACK_BUF
        OR A
        SBC HL,DE
        JR NC,SL_ERR
        LD IX,PACK_BUF
        LD DE,(HDR+11)
        LD A,$FF
        SCF
        CALL $0556
        JR NC,SL_ERR
        LD HL,PACK_BUF                  ; (a song: "PFZ" first)
        LD A,(HL)
        CP "P"
        JR NZ,SL_ERR
        CALL SM_UNPACK
        CALL T_HOME
        XOR A                           ; (another song: no undo, no mark)
        LD (UNDO_K),A
        DEC A
        LD (MARK),A
        EI
        LD HL,S_LOADED
        LD (MSG),HL
        JP T_CLS
SL_ERR: EI
        LD HL,S_NOLOAD
        LD (MSG),HL
        RET

; ---- the screen ----

DRAW_ALL:
        LD B,0                          ; the top line: the title, the song's name, PLAY or STOP
        LD C,0
        LD A,$45
        LD (CATTR),A
        LD HL,S_TITLE
        CALL PRINT8
        LD A,$47
        LD (CATTR),A
        LD C,9
        LD HL,SM_NAME
        LD E,16
DA_N:   LD A,(HL)
        CALL CHAR8
        INC HL
        DEC E
        JR NZ,DA_N
        LD A,32
        CALL CHAR8
        LD A,(PLAYING)
        LD HL,S_STOP
        OR A
        LD A,$42
        JR Z,DA_P
        LD HL,S_PLAYS
        LD A,$44
DA_P:   LD (CATTR),A
        CALL PRINT8
        LD B,1                          ; the second: position, pattern, speed, octave, instrument
        LD C,0
        LD HL,S_POS
        CALL LABEL
        LD A,(CUR_POS)
        CALL HEX2
        LD A,"/"
        CALL CHAR8
        LD A,(SM_OLEN)
        CALL HEX2
        LD HL,S_PAT
        CALL LABEL
        CALL CUR_PAT
        CALL HEX2
        LD HL,S_SPD
        CALL LABEL
        LD A,(SM_SPEED)
        CALL DEC2
        LD HL,S_OCT
        CALL LABEL
        LD A,(OCTAVE)
        ADD A,"0"
        CALL CHAR8
        LD HL,S_INS
        CALL LABEL
        LD A,(CUR_INS)
        CALL HEX2
        LD A,32
        CALL CHAR8
        LD A,(VIEW)
        OR A
        JP NZ,DRAW_INS
        LD A,(CUR_ROW)                  ; the pattern's page: 16 rows from a multiple of 16 (flipped, not scrolled)
        AND $F0
        LD (PG_TOP),A
        LD HL,PG_LTOP                   ; (the whole page again when it, the pattern, the position or the view changed)
        CP (HL)
        JR NZ,DA_FULL
        CALL CUR_PAT
        LD HL,PG_LPAT
        CP (HL)
        JR NZ,DA_FULL
        LD A,(CUR_POS)
        LD HL,PG_LPOS
        CP (HL)
        JR NZ,DA_FULL
        LD A,(PG_FULL)
        OR A
        JR NZ,DA_FULL
        LD A,(PG_LROW)                  ; else: the row the highlight left, and the one it is on
        LD C,A
        CALL PG_ROW
        LD A,(CUR_ROW)
        LD C,A
        CALL PG_ROW
        JR DA_HI
DA_FULL:
        LD B,2                          ; the tracks' titles
        LD C,0
        LD A,$05
        LD (CATTR),A
        CALL T_HALF
        LD HL,S_HEADS
        OR A
        JR Z,DA_H0
        LD HL,S_HEADS6
DA_H0:  CALL PRINT8
        LD HL,S_STEPL                   ; (the step, beside track C's title)
        CALL LABEL
        LD A,(STEP)
        CALL HEX1
        LD B,3                          ; its 16 rows (past the pattern's end: blank), three blank lines under them
DA_R:   PUSH BC
        LD A,(PG_TOP)
        ADD A,B
        SUB 3
        LD C,A
        LD A,B
        CP 19
        JR C,DA_R1
        LD C,$FF
DA_R1:  CALL DRAW_ROW
        POP BC
        INC B
        LD A,B
        CP 22
        JR NZ,DA_R
DA_HI:  LD A,(PG_TOP)                   ; (what was drawn, kept)
        LD (PG_LTOP),A
        CALL CUR_PAT
        LD (PG_LPAT),A
        LD A,(CUR_POS)
        LD (PG_LPOS),A
        LD A,(CUR_ROW)
        LD (PG_LROW),A
        XOR A
        LD (PG_FULL),A
        LD A,(CUR_ROW)                  ; (the cursor's screen row: 3 + its place in the page)
        AND $0F
        ADD A,3
        LD (PG_SCR),A
        CALL T_TRK3                     ; the field under the cursor
        LD C,A
        ADD A,A
        ADD A,A
        ADD A,C
        ADD A,A
        ADD A,3                         ; (10 x track + 3: its note)
        LD C,A
        LD A,(CUR_FLD)
        LD E,A
        LD D,0
        LD HL,FLD_COL
        ADD HL,DE
        LD A,(HL)
        ADD A,C
        LD C,A
        LD HL,FLD_W
        ADD HL,DE
        LD A,(HL)
        LD HL,PG_SCR
        LD B,(HL)
        CALL HILITE
        JP DRAW_FOOT
; the pattern's row C drawn again where the page shows it (nothing when it is on another page)
PG_ROW: LD A,(PG_TOP)
        LD B,A
        LD A,C
        AND $F0
        CP B
        RET NZ
        LD A,C
        AND $0F
        ADD A,3
        LD B,A
        JP DRAW_ROW
FLD_COL: DB 0, 3, 4, 5, 6, 7, 8
FLD_W:   DB 3, 1, 1, 1, 1, 1, 1
; a label (cyan) then the value's colour (white)
LABEL:  LD A,$05
        LD (CATTR),A
        CALL PRINT8
        LD A,$47
        LD (CATTR),A
        RET

; screen row B: the pattern's row C (out of it: blank); each field its colour on the row's paper (blue: the cursor's
; row), bright on the beats
DRAW_ROW:
        LD A,(CUR_ROW)
        CP C
        LD D,$08
        JR Z,DR_P
        LD D,0
DR_P:   LD A,C
        AND 3
        JR NZ,DR_P1
        LD A,D
        OR $40
        LD D,A
DR_P1:  LD A,D
        LD (DR_PAPER),A
        PUSH BC
        CALL CUR_ROWS
        POP BC
        LD E,A
        LD A,C
        CP E
        JR C,DR_IN
        LD A,(DR_PAPER)
        LD (CATTR),A
        LD C,0
        LD A,32
        JP SPACES
DR_IN:  LD (DR_ROW),A
        LD C,0
        LD A,5
        CALL DR_INK
        LD A,(DR_ROW)
        CALL HEX2
        XOR A
DR_T:   LD (DR_TRK),A
        LD A,32
        CALL CHAR8
        PUSH BC
        CALL CUR_PAT
        LD E,A
        LD A,(DR_ROW)
        LD B,A
        CALL T_HALF
        LD C,A
        LD A,(DR_TRK)
        ADD A,C
        LD C,A
        LD A,E
        CALL SM_CELL
        POP BC
        LD A,(HL)                       ; the note: white (OFF red)
        CP 97
        LD A,7
        JR C,DR_0
        LD A,2
DR_0:   CALL DR_INK
        PUSH HL
        LD A,(HL)
        CALL NOTE3
        POP HL
        INC HL
        LD A,5                          ; the instrument: cyan
        CALL DR_INK
        LD A,(HL)
        OR A
        JR NZ,DR_1
        LD A,"."
        CALL CHAR8
        CALL CHAR8
        JR DR_2
DR_1:   CALL HEX2
DR_2:   INC HL
        LD A,4                          ; the volume: green
        CALL DR_INK
        LD A,(HL)
        OR A
        LD A,"."
        JR Z,DR_3
        LD A,(HL)
        DEC A
        CALL HEX1
        JR DR_4
DR_3:   CALL CHAR8
DR_4:   INC HL
        LD A,3                          ; the command: magenta, its byte yellow
        CALL DR_INK
        LD A,(HL)
        OR A
        JR NZ,DR_5
        LD A,"."
        CALL CHAR8
        LD A,6
        CALL DR_INK
        LD A,"."
        CALL CHAR8
        CALL CHAR8
        JR DR_6
DR_5:   DEC A
        CALL HEX1
        LD A,6
        CALL DR_INK
        INC HL
        LD A,(HL)
        CALL HEX2
DR_6:   LD A,(DR_TRK)
        INC A
        CP 3
        JP NZ,DR_T
        RET
DR_INK: PUSH HL                         ; (CATTR: the row's paper with ink A)
        LD HL,DR_PAPER
        OR (HL)
        LD (CATTR),A
        POP HL
        RET

; the instrument's page: its steps
DRAW_INS:
        LD B,2
        LD C,0
        LD A,$05
        LD (CATTR),A
        LD HL,S_IHEAD
        CALL PRINT8
        LD A,32
        SUB C
        CALL SPACES
        LD A,(CUR_INS)
        CALL SM_INSREC
        LD (DI_REC),HL
        LD B,3
DI_L:   LD A,B                          ; (step = row - 3 + the first shown)
        SUB 3
        LD C,A
        LD A,(INS_ROW)
        SUB 9
        JR NC,DI_0
        XOR A
DI_0:   ADD A,C
        LD (DR_ROW),A
        PUSH BC
        LD C,0
        LD E,0                          ; (the paper: blue on the cursor's step)
        LD A,(INS_ROW)
        LD D,A
        LD A,(DR_ROW)
        CP D
        JR NZ,DI_A
        LD E,$08
DI_A:   LD A,E
        LD (DR_PAPER),A
        LD A,(DR_ROW)
        CP SM_STEPS
        JP NC,DI_BL
        LD A,5
        CALL DR_INK
        LD A,(DR_ROW)
        CALL HEX2
        LD HL,(DI_REC)
        LD A,(DR_ROW)
        CP (HL)
        JP NC,DI_NONE
        INC HL                          ; (the loop step: "<")
        LD D,(HL)
        LD A,(DR_ROW)
        CP D
        LD A,32
        JR NZ,DI_1
        LD A,"<"
DI_1:   CALL CHAR8
        LD A,32
        CALL CHAR8
        INC HL
        LD A,(DR_ROW)
        ADD A,A
        ADD A,A
        LD E,A
        LD D,0
        ADD HL,DE
        LD A,4                          ; volume (green), tone, noise (white)
        CALL DR_INK
        LD A,(HL)
        CALL HEX1
        LD A,7
        CALL DR_INK
        LD A,32
        CALL CHAR8
        LD A,(HL)
        AND $10
        LD A,"T"
        JR Z,DI_2
        LD A,"-"
DI_2:   CALL CHAR8
        LD A,32
        CALL CHAR8
        LD A,(HL)
        AND $20
        LD A,"N"
        JR NZ,DI_3
        LD A,"-"
DI_3:   CALL CHAR8
        LD A,32
        CALL CHAR8
        LD A,(HL)
        AND $40
        LD A,"B"
        JR NZ,DI_3B
        LD A,"-"
DI_3B:  CALL CHAR8
        LD A,32
        CALL CHAR8
        INC HL
        LD A,5                          ; the noise's period (cyan)
        CALL DR_INK
        LD A,(HL)
        CALL HEX2
        LD A,32
        CALL CHAR8
        INC HL
        LD A,6                          ; semitones, fine (yellow, magenta; signed)
        CALL DR_INK
        LD A,(HL)
        CALL SDEC
        LD A,32
        CALL CHAR8
        INC HL
        LD A,3
        CALL DR_INK
        LD A,(HL)
        CALL SDEC3
        LD A,32
        SUB C
        CALL SPACES
        JR DI_N
DI_NONE:
        LD A,30
        CALL SPACES
        JR DI_N
DI_BL:  LD A,32
        CALL SPACES
DI_N:   POP BC
        INC B
        LD A,B
        CP 22
        JP NZ,DI_L
        LD A,(INS_ROW)                  ; the cursor's field
        SUB 9
        JR NC,DI_C1
        XOR A
DI_C1:  LD B,A
        LD A,(INS_ROW)
        SUB B
        ADD A,3
        LD B,A
        LD A,(INS_FLD)
        LD E,A
        LD D,0
        LD HL,IFLD_COL
        ADD HL,DE
        LD C,(HL)
        LD HL,IFLD_W
        ADD HL,DE
        LD A,(HL)
        CALL HILITE
        JP DRAW_FOOT
IFLD_COL: DB 4, 6, 8, 10, 12, 15, 19
IFLD_W:   DB 1, 1, 1, 1, 2, 3, 4

; A signed, as a sign and two digits
SDEC:   OR A
        JP P,SD_P
        NEG
        PUSH AF
        LD A,"-"
        JR SD_D
SD_P:   PUSH AF
        LD A,"+"
SD_D:   CALL CHAR8
        POP AF
        JP DEC2
; A signed, as a sign and three digits
SDEC3:  CP $80
        JR NZ,S3_1
        LD HL,S_M128
        JP PRINT8
S3_1:   OR A
        JP P,S3_P
        NEG
        PUSH AF
        LD A,"-"
        JR S3_D
S3_P:   PUSH AF
        LD A,"+"
S3_D:   CALL CHAR8
        POP AF
        LD D,"0"
S3_H:   CP 100
        JR C,S3_2
        SUB 100
        INC D
        JR S3_H
S3_2:   PUSH AF
        LD A,D
        CALL CHAR8
        POP AF
        JP DEC2

DRAW_FOOT:
        LD A,$06
        LD (CATTR),A
        LD HL,(MSG)                     ; a message, once
        LD A,H
        OR L
        JR Z,DF_1
        LD A,$46
        LD (CATTR),A
        LD B,22
        LD C,0
        CALL PRINT8
        LD A,32
        SUB C
        CALL SPACES
        LD HL,0
        LD (MSG),HL
        LD B,23
        LD C,0
        LD A,32
        JP SPACES
DF_1:   LD B,22
        LD C,0
        LD A,(VIEW)
        OR A
        LD HL,S_HELP1
        JR Z,DF_2
        LD HL,S_IHELP1
DF_2:   CALL PRINT8
        LD A,32
        SUB C
        CALL SPACES
        LD B,23
        LD C,0
        LD A,(VIEW)
        OR A
        LD HL,S_HELP2
        JR Z,DF_3
        LD HL,S_IHELP2
DF_3:   CALL PRINT8
        LD A,32
        SUB C
        JP SPACES

; ---- tables and texts ----

; the keys (by index: CAPS Z X C V, A S D F G, Q W E R T, 1 2 3 4 5, 0 9 8 7 6, P O I U Y, ENTER L K J H,
; SPACE SYM M N B): a note's semitone, a hex digit
PIANO:  DB $FF, 0, 2, 4, 5,   $FF, 1, 3, $FF, 6,   12, 14, 16, 17, 19,   $FF, 13, 15, $FF, 18
        DB 27, 25, $FF, 22, 20,   28, 26, 24, 23, 21,   $FF, $FF, $FF, 10, 8,   $FF, $FF, 11, 9, 7
HEXKEY: DB $FF, $FF, $FF, 12, $FF,   10, $FF, 13, 15, $FF,   $FF, $FF, 14, $FF, $FF,   1, 2, 3, 4, 5
        DB 0, 9, 8, 7, 6,   $FF, $FF, $FF, $FF, $FF,   $FF, $FF, $FF, $FF, $FF,   $FF, $FF, $FF, $FF, 11
S_NOTES: DB "C-C#D-D#E-F-F#G-G#A-A#B-"
S_NONE: DB "---", 0
S_OFF:  DB "OFF", 0
S_M128: DB "-128", 0
S_TITLE: DB "PT/FM/ZX ", 0
S_STOP: DB "STOP", 0
S_PLAYS: DB "PLAY", 0
S_POS:  DB "POS", 0
S_PAT:  DB " PAT", 0
S_SPD:  DB " SPD", 0
S_OCT:  DB " OCT", 0
S_INS:  DB " INS", 0
S_HEADS: DB "RW A         B         C ", 0
S_HEADS6: DB "RW D         E         F ", 0
S_TRK3: DB "3 TRACKS: D-F NOW PATTERNS 8-15", 0
S_TRK6: DB "6 TRACKS (TURBOSOUND)", 0
S_TRKNO: DB "PATTERNS 8-15 IN THE ORDER", 0
S_STEPL: DB "STEP ", 0
S_TCOPY: DB "TRACK COPIED", 0
S_TCUT: DB "TRACK CUT", 0
S_PCOPY: DB "PATTERN COPIED", 0
S_PASTED: DB "PASTED", 0
S_MARKED: DB "MARK: G Y COPY CUT FROM HERE", 0
S_UNMARK: DB "MARK CLEARED", 0
S_UNDONE: DB "UNDONE", 0
S_IHEAD: DB "ST  V T N B NP SEM FINE", 0
S_HELP1: DB "Z-M Q-P NOTES 1 OFF 0-F VALUES ", 0
S_HELP2: DB "SPACE PLAY ENTER LOOP SYM+T INS", 0
S_IHELP1: DB "0-F VALUES SYM+J K -/+ I LOOP  ", 0
S_IHELP2: DB "SYM+C V INSTRUMENT  SYM+T BACK ", 0
S_BIG:  DB "SONG TOO BIG TO PLAY OR SAVE", 0
S_SAVED: DB "SAVED", 0
S_LOADED: DB "LOADED", 0
S_NOLOAD: DB "NOT LOADED", 0

; ---- the state ----

VIEW:    DB 0
CUR_POS: DB 0
CUR_ROW: DB 0
CUR_TRK: DB 0
CUR_FLD: DB 0
CUR_INS: DB 1
OCTAVE:  DB 4
PLAYING: DB 0
INS_ROW: DB 0
INS_FLD: DB 0
K_SH:    DB 0
K_KEY:   DB 0
K_LAST:  DB 0
K_REP:   DB 0
K_IDX:   DB 0
KQ_N:    DB 0
H_SH:    DB 0
PREV_N:  DB 0
PREV_NOTE: DB 0
KQ:      DS 8
DR_ROW:  DB 0
DR_TRK:  DB 0
DI_REC:  DW 0
DR_PAPER: DB 0
PG_TOP:  DB 0                           ; (the page: its first row; what the screen shows: its page, pattern, position,
PG_LTOP: DB $FF                         ; the highlight's row; the whole page next time)
PG_LPAT: DB 0
PG_LPOS: DB 0
PG_LROW: DB 0
PG_SCR:  DB 0
PG_FULL: DB 1
CATTR:   DB 7
STEP:    DB 1                           ; the rows an entry moves the cursor on
CLIP_K:  DB 0                           ; the clipboard: 0 empty, 1 a track, 2 a pattern
CLIP_R:  DB 0
MARK:    DB $FF                         ; the marked row ($FF none)
CLIP_S:  DB 0                           ; the clip's first row; CLIP_AT 1: a range (pasted at the cursor's row)
CLIP_AT: DB 0
UNDO_K:  DB 0                           ; the undo: kept (1), its pattern, its rows (UNDO: after the code, build.py)
UNDO_P:  DB 0
UNDO_R:  DB 0
CLIP_T:  DB 3                           ; its song's tracks (a pattern's: 6, D-F after A-C)                           ; its rows
CLIP    EQU $F500                       ; (960 bytes: above the song, under the stack)
MSG:     DW 0
HDR:     DS 17
