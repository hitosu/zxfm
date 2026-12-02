; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
;
; ZX/FM's demo (programs/demo/build.py puts it on a tape): the 128K (any Spectrum with an AY at FFFD / BFFD), PT/FM/ZX's
; demo song played from the interrupt (IM 2, its table at BE00-BF00, the handler's jump at BFBF), the parts chosen by
; the song's position. Included by build.py's main.asm at 6000, with FONT (ZX/FM's 8 x 8 font, ' ' on), SONG, LOGO
; (20 bytes x 32 lines), SINE (256 bytes, 0-63) and the player after it.

DEMO:   DI
        LD SP,$BDFE
        LD HL,$BE00                     ; IM 2: 257 bytes of BF, the jump to ISR at BFBF
        LD DE,$BE01
        LD BC,256
        LD (HL),$BF
        LDIR
        LD A,$C3
        LD ($BFBF),A
        LD HL,ISR
        LD ($BFC0),HL
        LD A,$BE
        LD I,A
        IM 2
        XOR A
        OUT ($FE),A
        CALL CLS
        LD HL,SONG
        CALL PFZ_INIT
        LD A,$FF
        LD (PART),A
        CALL LT_INIT
        EI
MAIN:   HALT
        LD A,(PZ_POS)                   ; the part for this position of the song
        LD E,A
        LD D,0
        LD HL,PARTS
        ADD HL,DE
        LD A,(HL)
        LD HL,PART
        CP (HL)
        JR Z,M_RUN
        LD (HL),A                       ; a new part: its start (the usual screen shown first)
        LD A,$10
        LD BC,$7FFD
        OUT (C),A
        XOR A
        LD (PT),A
        LD (PT+1),A
        LD A,(HL)
        ADD A,A
        ADD A,A
        LD E,A
        LD HL,PART_TAB
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        INC HL
        PUSH HL
        CALL JP_DE
        POP HL
        JR M_GO
M_RUN:  LD A,(HL)                       ; its frame
        ADD A,A
        ADD A,A
        LD E,A
        LD HL,PART_TAB+2
        ADD HL,DE
M_GO:   LD E,(HL)
        INC HL
        LD D,(HL)
        CALL JP_DE
        LD A,(BARS)
        OR A
        CALL NZ,BOTTOM_BARS
        LD HL,(PT)
        INC HL
        LD (PT),HL
        JR MAIN
JP_DE:  PUSH DE
        RET

ISR:    PUSH AF
        PUSH BC
        PUSH DE
        PUSH HL
        PUSH IX
        LD A,(BARS)
        OR A
        CALL NZ,BORDER_BARS
        CALL PFZ_PLAY
        LD HL,(FRAMES)
        INC HL
        LD (FRAMES),HL
        POP IX
        POP HL
        POP DE
        POP BC
        POP AF
        EI
        RETI

; the parts: each a start and a frame routine
P_LOGO  EQU 0
P_PLASMA EQU 1
P_SCROLL EQU 2
P_FEAT  EQU 3
P_END   EQU 4
P_WAVE  EQU 5
P_3D    EQU 6
P_KEYS  EQU 7
PART_TAB:
        DW LOGO_START, LOGO_FRAME
        DW PLASMA_START, PLASMA_FRAME
        DW SCROLL_START, SCROLL_FRAME
        DW FEAT_START, FEAT_FRAME
        DW END_START, END_FRAME
        DW WAVE_START, WAVE_FRAME
        DW D3_START, D3_FRAME
        DW KEYS_START, KEYS_FRAME
PARTS:  DB P_LOGO, P_SCROLL, P_SCROLL, P_PLASMA, P_WAVE, P_WAVE, P_KEYS, P_KEYS       ; (by the song's position: the
        DB P_3D, P_3D, P_PLASMA, P_WAVE, P_3D, P_3D, P_FEAT, P_FEAT, P_SCROLL, P_PLASMA ; logo, what ZX/FM is, then
                                                                                ; the captions; intro, groove, lead, glitch,
        DB P_END                                                                ; breakdown, drop, lead, outro, end)

; the screen's line addresses (y 0-191, column 0) into LINETAB
LT_INIT:
        LD IX,LINETAB
        LD B,0
LT_L:   PUSH BC
        LD A,B
        RRCA
        RRCA
        RRCA
        AND $1F                         ; (character row)
        LD C,A
        LD A,B
        AND 7
        LD L,A                          ; (pixel line)
        LD B,C
        LD C,L
        CALL LINE_AT
        LD (IX+0),L
        LD (IX+1),H
        INC IX
        INC IX
        POP BC
        INC B
        LD A,B
        CP 192
        JR NZ,LT_L
        RET

; the top border's last 24 lines in moving colour bars (from the interrupt: line 40 on, 228 T a line)
BORDER_BARS:
        LD BC,340                       ; (to about line 40)
BB_W:   DEC BC
        LD A,B
        OR C
        JR NZ,BB_W
        LD A,(FRAMES)
BB_GO:  AND 31
        LD E,A
        LD D,0
        LD HL,BARTAB
        ADD HL,DE
        LD B,24
BB_L:   LD A,(HL)
        OUT ($FE),A
        INC HL
        LD C,12
BB_D:   DEC C
        JR NZ,BB_D
        NOP
        NOP
        DJNZ BB_L
        XOR A
        OUT ($FE),A
        RET
BARTAB: DB 0,1,5,7,5,1,0,0,2,6,7,6,2,0,0,4,5,7,5,4,0,0,3,7,3,0,0,0,1,0,0,0
        DB 0,1,5,7,5,1,0,0,2,6,7,6,2,0,0,4,5,7,5,4,0,0,3,7,3,0,0,0,1,0,0,0
        DB 0,1,5,7,5,1,0,0,2,6,7,6,2,0,0,4,5,7,5,4,0,0,3,7,3,0,0,0,1,0,0,0

; ---- the screen ----

CLS:    LD HL,$4000                     ; pixels 0, attributes black on black
        LD DE,$4001
        LD BC,6143
        LD (HL),0
        LDIR
        LD HL,$5800
        LD DE,$5801
        LD BC,767
        LD (HL),0
        LDIR
        RET

; HL the screen's byte of character row B (0-23), pixel line C (0-7), column 0
LINE_AT:
        LD A,B
        AND $18
        OR $40
        OR C
        LD H,A
        LD A,B
        AND 7
        RRCA
        RRCA
        RRCA
        LD L,A
        RET

; the attribute of row B, column C in HL
ATTR_AT:
        LD L,B
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD A,C
        OR L
        LD L,A
        LD A,H
        OR $58
        LD H,A
        RET

; a row's attributes (row B) all A
ATTR_ROW:
        PUSH AF
        LD C,0
        CALL ATTR_AT
        POP AF
        LD B,32
AR_L:   LD (HL),A
        INC HL
        DJNZ AR_L
        RET

; the text at HL (0 its end) at row B, column C
PRINT:  LD A,(HL)
        OR A
        RET Z
        INC HL
        PUSH HL
        PUSH BC
        CALL PCHAR
        POP BC
        POP HL
        INC C
        JR PRINT
; the character A at row B, column C
PCHAR:  SUB 32
        LD L,A
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD DE,FONT
        ADD HL,DE
        EX DE,HL                        ; (DE the glyph)
        PUSH BC
        LD A,C
        PUSH AF
        LD C,0
        CALL LINE_AT
        POP AF
        OR L
        LD L,A
        POP BC
        LD B,8
PC_L:   LD A,(DE)
        LD (HL),A
        INC DE
        INC H
        DJNZ PC_L
        RET

; the text at HL centred on row B
PRINTC: PUSH HL
        LD C,0
PCC_L:  LD A,(HL)
        OR A
        JR Z,PCC_E
        INC C
        INC HL
        JR PCC_L
PCC_E:  LD A,32
        SUB C
        SRL A
        LD C,A
        POP HL
        JP PRINT

; ---- the logo: 20 bytes x 32 lines at column 6, character rows 3-6 ----

LOGO_ROW EQU 3
LOGO_COL EQU 6
LOGO_START:
        CALL CLS
        LD B,LOGO_ROW                   ; its colours: bright red, yellow, green, cyan by rows
        LD A,$42
        CALL ATTR_ROW
        LD B,LOGO_ROW+1
        LD A,$46
        CALL ATTR_ROW
        LD B,LOGO_ROW+2
        LD A,$44
        CALL ATTR_ROW
        LD B,LOGO_ROW+3
        LD A,$45
        CALL ATTR_ROW
        RET
LOGO_FRAME:                             ; a line of it every 4 frames (32 lines in 128)
        LD A,(PT)
        AND 3
        RET NZ
        LD A,(PT)
        RRCA
        RRCA
        AND 63
        CP 32
        RET NC
LOGO_LINE:                              ; (A the line, 0-31)
        LD C,A
        LD L,A                          ; its bytes: LOGO + 20 x line
        LD H,0
        ADD HL,HL
        ADD HL,HL
        LD E,L
        LD D,H
        ADD HL,HL
        ADD HL,HL
        ADD HL,DE
        LD DE,LOGO
        ADD HL,DE
        PUSH HL
        LD A,C
        RRCA
        RRCA
        RRCA
        AND 3
        ADD A,LOGO_ROW
        LD B,A
        LD A,C
        AND 7
        LD C,A
        CALL LINE_AT
        LD A,L
        OR LOGO_COL
        LD L,A
        EX DE,HL
        POP HL
        LD BC,20
        LDIR
        RET
LOGO2_ALL:                              ; 'PT/FM/ZX' at the logo's size, the screen's width (the wave's title: PT/FM/ZX's part)
        XOR A
L2_L:   PUSH AF
        LD L,A                          ; (its bytes: LOGO2 + 32 x line)
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD DE,LOGO2
        ADD HL,DE
        PUSH HL
        LD C,A
        RRCA
        RRCA
        RRCA
        AND 3
        ADD A,LOGO_ROW
        LD B,A
        LD A,C
        AND 7
        LD C,A
        CALL LINE_AT
        EX DE,HL
        POP HL
        LD BC,32
        LDIR
        POP AF
        INC A
        CP 32
        JR NZ,L2_L
        RET
LOGO_ALL:
        XOR A
LA_L:   PUSH AF
        CALL LOGO_LINE
        POP AF
        INC A
        CP 32
        JR NZ,LA_L
        RET

; ---- the plasma: every attribute from three sine waves ----

PLASMA_START:
        CALL CLS
        LD HL,$4000                     ; the pixels a fine checker: ink and paper both seen
        LD B,0
PS_L:   LD A,H                          ; ($55 and $AA by turns, line by line; the caption's rows 11-12 left clear)
        AND $18
        CP $08
        JR NZ,PS_0
        LD A,L
        AND $E0
        CP $60
        JR Z,PS_C
        CP $80
        JR Z,PS_C
PS_0:   LD A,H
        AND 1
        LD A,$55
        JR Z,PS_1
        LD A,$AA
PS_1:   LD (HL),A
PS_N:   INC HL
        LD A,H
        CP $58
        JR NZ,PS_L
        LD A,11
        JP CAP_SHOW
PS_C:   LD (HL),0
        JR PS_N
PLASMA_FRAME:
        CALL CAP_TICK                   ; (the next caption every CAP_N frames)
        LD A,11
        CALL Z,CAP_SHOW
        LD A,(PT)                       ; the columns' term: SINE (8 x + t) + SINE (4 x - 3 t)
        LD C,A
        ADD A,A
        ADD A,C
        NEG
        LD C,A                          ; (C -3 t)
        LD A,(PT)
        LD B,A                          ; (B t)
        LD HL,COLT
        LD E,0                          ; (E x)
PF_C:   LD A,E
        ADD A,A
        ADD A,A
        ADD A,A
        ADD A,B
        PUSH HL
        LD L,A
        LD H,SINE / 256
        LD D,(HL)
        LD A,E
        ADD A,A
        ADD A,A
        ADD A,C
        LD L,A
        LD A,(HL)
        ADD A,D
        POP HL
        LD (HL),A
        INC HL
        INC E
        LD A,E
        CP 32
        JR NZ,PF_C
        LD DE,$5800
        LD B,0                          ; (B y)
PF_R:   LD A,B                          ; the row's term: SINE (8 y + 2 t), in IXL
        ADD A,A
        ADD A,A
        ADD A,A
        LD C,A
        LD A,(PT)
        ADD A,A
        ADD A,C
        LD L,A
        LD H,SINE / 256
        LD A,(HL)
        LD IXL,A
        LD A,B                          ; (the caption's rows: the plasma's colour as paper, ink to read on it)
        SUB 11
        CP 2
        LD A,PAL256 / 256
        JR NC,PF_P
        LD A,PALT / 256
PF_P:   PUSH BC
        LD HL,COLT                      ; (COLT, PAL256, PALT and SINE each on a page of their own)
        LD B,A
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        LD A,(HL)
        ADD A,IXL
        LD C,A
        LD A,(BC)
        LD (DE),A
        INC DE
        INC L
        POP BC
        INC B
        LD A,B
        CP 24
        JP NZ,PF_R
        RET

; ---- the logo and the scroller under it (character rows 18-19: the font at twice its height) ----

SCROLL_START:
        CALL CLS
        CALL LOGO_START
        CALL LOGO_ALL
        LD B,10
        LD HL,T_SUB
        CALL PRINTC
        LD B,10
        LD A,$47
        CALL ATTR_ROW
        CALL NEXT_SAME                  ; (the long text for a visit of two positions, the short one for one: each
        LD HL,STEXT                     ; across the screen within its time, after the song's loop too)
        JR Z,SS_T
        LD HL,STEXT_B
SS_T:   LD (SPTR),HL
        XOR A
        LD (SBIT),A
        RET
SCROLL_FRAME:
        LD A,(PT)                       ; the scroller's rows: their colour moving
        RRCA
        RRCA
        AND 7
        LD E,A
        LD D,0
        LD HL,SCOL
        ADD HL,DE
        LD A,(HL)
        LD B,18
        CALL ATTR_ROW
        LD A,(PT)
        RRCA
        RRCA
        INC A
        AND 7
        LD E,A
        LD D,0
        LD HL,SCOL
        ADD HL,DE
        LD A,(HL)
        LD B,19
        CALL ATTR_ROW
        CALL STEPS_DUE                  ; two pixels a frame, by the clock
SF_S:   PUSH BC
        CALL SC_STEP
        POP BC
        DJNZ SF_S
        RET
SC_STEP:
        LD HL,(SPTR)                    ; the glyph now (past the text's end: spaces)
        LD A,(HL)
        OR A
        JR NZ,SS_1
        LD A,32
SS_1:   SUB 32
        LD L,A
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD DE,FONT
        ADD HL,DE
        LD (SGLY),HL
        LD C,0                          ; (C the line, 0-15)
SS_L:   LD HL,(SGLY)                    ; the new pixel: the glyph's line C / 2, bit SBIT from the left
        LD A,C
        SRL A
        LD E,A
        LD D,0
        ADD HL,DE
        LD A,(SBIT)
        LD B,A
        LD A,(HL)
        INC B
SS_B:   DEC B
        JR Z,SS_B1
        ADD A,A
        JR SS_B
SS_B1:  RLA                             ; (into carry)
        PUSH AF
        LD A,C
        PUSH BC
        SRL A
        SRL A
        SRL A
        ADD A,18
        LD B,A
        LD A,C
        AND 7
        LD C,A
        CALL LINE_AT
        LD A,L
        OR 31
        LD L,A
        POP BC
        POP AF
        LD B,32
SS_R:   RL (HL)
        DEC HL
        DJNZ SS_R
        INC C
        LD A,C
        CP 16
        JR NZ,SS_L
        LD HL,SBIT
        INC (HL)
        LD A,(HL)
        CP 8
        RET NZ
        LD (HL),0
        LD HL,(SPTR)
        LD A,(HL)
        OR A
        RET Z
        INC HL
        LD (SPTR),HL
        RET
SCOL:   DB $42, $46, $44, $45, $41, $43, $47, $46

; ---- the features, a line at a time ----

FEAT_START:
        CALL CLS
        LD A,1
        LD (BARS),A
        CALL STARS_INIT
        LD HL,(FRAMES)                  ; (the visit's start: no page begun with less than 300 frames of it left)
        LD (FV_F0),HL
        LD A,(FRAMES)
        LD (FT_LAST),A
        LD HL,(FPAGE)                   ; (the page after the last one begun, the first at first)
        LD A,H
        OR L
        JR NZ,FS_0
        LD HL,FEATS
        JR FS_1
FS_0:   CALL NEXT_PAGE
FS_1:   CALL FEAT_PAGE
        LD A,1
        LD (FCNT),A
        RET
; HL the page after the one at HL (the first again after the last)
NEXT_PAGE:
        LD A,(HL)                       ; (past each line to the empty one)
        INC HL
        OR A
        JR NZ,NEXT_PAGE
        LD A,(HL)
        OR A
        JR NZ,NEXT_PAGE
        INC HL
        LD A,(HL)
        OR A
        RET NZ
        LD HL,FEATS
        RET
; a page: its title (HL) on row 1, its lines after it, 0 its end; the rows cleared
FEAT_PAGE:
        LD (FPAGE),HL
        PUSH HL
        LD B,1                          ; (rows 1-23 cleared: the last page's lines and the stars, row 23's too: left
FP_C:   PUSH BC                         ; there, STARS_INIT's XOR would leave them standing)
        CALL CLR_ROW
        POP BC
        INC B
        LD A,B
        CP 24
        JR C,FP_C
        CALL STARS_INIT
        LD B,1
        LD A,$47
        CALL ATTR_ROW
        POP HL
        LD B,1
        CALL PRINTC
        INC HL
        LD (FPTR),HL
        LD A,4
        LD (FROW),A
        XOR A
        LD (FWAIT),A
        RET
FEAT_FRAME:
        CALL STARS_FRAME
        LD A,(FRAMES)                   ; every 24 frames (by the clock) the next line, two rows down
        LD HL,FT_LAST
        LD B,(HL)
        LD (HL),A
        SUB B
        LD B,A
        LD HL,FCNT
        LD A,(HL)
        SUB B
        LD (HL),A
        JR Z,FF_GO
        JR NC,FF_CYC
FF_GO:  LD (HL),20
        LD HL,(FPTR)
        LD A,(HL)
        OR A
        JR NZ,FF_1
        LD A,(FWAIT)                    ; (the page's end: 4 more lines' time, then the next page)
        INC A
        LD (FWAIT),A
        CP 4
        JR C,FF_CYC
        PUSH HL                         ; (a new page only with 300 frames of the visit left: 640 in all)
        LD HL,(FRAMES)
        LD DE,(FV_F0)
        OR A
        SBC HL,DE
        LD DE,300                       ; (a page 240 frames: two in a visit of two positions, each shown whole)
        SBC HL,DE
        POP HL
        JR NC,FF_CYC
        INC HL
        LD A,(HL)
        OR A
        JR NZ,FF_0
        LD HL,FEATS
FF_0:   CALL FEAT_PAGE
        JR FF_CYC
FF_1:   LD A,(FROW)
        CP 22
        JR NC,FF_CYC
        LD B,A
        CALL PRINTC
        INC HL
        LD (FPTR),HL
        LD A,(FROW)
        ADD A,2
        LD (FROW),A
FF_CYC: LD A,(PT)                       ; (only when the colours move: every 8th frame; the frame's work kept short,
        AND 7                           ; done inside the paper, so BOTTOM_BARS can follow it)
        RET NZ
        LD B,4                          ; each row shown its colour by (row + t / 8)
FC_L:   LD A,(PT)
        RRCA
        RRCA
        RRCA
        ADD A,B
        AND 7
        LD E,A
        LD D,0
        LD HL,SCOL
        ADD HL,DE
        LD A,(HL)
        PUSH BC
        CALL ATTR_ROW
        POP BC
        INC B
        INC B
        LD A,B
        CP 22
        JR C,FC_L
        RET

; ---- the end ----

END_START:
        XOR A
        LD (BARS),A
        CALL CLS
        CALL LOGO_START
        CALL LOGO_ALL
        LD B,12
        LD HL,T_END1
        CALL PRINTC
        LD B,12
        LD A,$47
        CALL ATTR_ROW
        LD B,15
        LD HL,T_END2
        CALL PRINTC
        LD B,15
        LD A,$45
        CALL ATTR_ROW
        LD B,16                         ; (the line under it: its own ROM written so too)
        LD HL,T_END2B
        CALL PRINTC
        LD B,16
        LD A,$45
        CALL ATTR_ROW
        LD B,20
        LD HL,T_END3
        CALL PRINTC
        LD B,20
        LD A,$06
        CALL ATTR_ROW
        RET
END_FRAME:
        LD A,(PT)
        AND 7
        RET NZ
        LD A,(PT)
        RRCA
        RRCA
        RRCA
        AND 7
        OUT ($FE),A
        RET

; ---- the stars: 64 of them on the odd character rows from 3, three speeds, drawn by XOR ----

STARS_INIT:
        LD HL,STARS0                    ; (x, y, speed: from build.py; each made its screen byte, its pixel's mask and
        LD IX,STARS                     ; its speed, and drawn)
        LD B,64
SI_L:   PUSH BC
        LD A,(HL)
        INC HL
        LD C,(HL)
        INC HL
        PUSH HL
        CALL STAR_AT
        LD (IX+0),E
        LD (IX+1),D
        LD (IX+2),A
        LD C,A
        LD A,(DE)
        XOR C
        LD (DE),A
        POP HL
        LD A,(HL)
        INC HL
        LD (IX+3),A
        LD DE,4
        ADD IX,DE
        POP BC
        DJNZ SI_L
        LD B,3                          ; the stars' rows: white, cyan, blue ink by turns
SI_A:   LD A,B
        AND 6
        LD E,A
        LD D,0
        LD HL,SROWC
        ADD HL,DE
        LD A,(HL)
        PUSH BC
        CALL ATTR_ROW
        POP BC
        INC B
        INC B
        LD A,B
        CP 25
        JR C,SI_A
        RET
SROWC:  DB $47, 0, $05, 0, $01, 0, $45, 0
STARS_FRAME:                            ; (each: off, its mask turned left by its speed (the byte before past bit 7,
        LD IX,STARS                     ; round its line), on again)
        LD B,64
SF_L:   LD L,(IX+0)
        LD H,(IX+1)
        LD C,(IX+2)
        LD A,(HL)
        XOR C
        LD (HL),A
        LD D,(IX+3)
SF_M:   RLC C
        JR NC,SF_N
        LD A,L
        DEC A
        AND $1F
        LD E,A
        LD A,L
        AND $E0
        OR E
        LD L,A
SF_N:   DEC D
        JR NZ,SF_M
        LD A,(HL)
        XOR C
        LD (HL),A
        LD (IX+0),L
        LD (IX+2),C
        LD DE,4
        ADD IX,DE
        DJNZ SF_L
        RET
STAR_AT:                                ; (A x, C y: DE the screen byte, A the pixel's mask)
        LD L,C
        LD H,0
        ADD HL,HL
        LD DE,LINETAB
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD C,A
        RRCA
        RRCA
        RRCA
        AND 31
        OR E
        LD E,A
        LD A,C
        AND 7
        LD C,A
        LD B,0
        LD HL,PIXMASK
        ADD HL,BC
        LD A,(HL)
        RET
PIXMASK: DB $80, $40, $20, $10, $08, $04, $02, $01

; ---- the wave: a line of text scrolling through a buffer, each column drawn at its own height on a sine ----

WV_MID  EQU 128                         ; (the wave's middle line: 16 either way, the text 16 lines tall (each line twice),
                                        ; 2 cleared above and below: 20 lines drawn, in rows 12-21)
WAVE_START:
        XOR A
        LD (BARS),A
        CALL NEXT_SAME                  ; (a visit of one position: PT/FM/ZX's own screen behind the text)
        LD A,0
        JR Z,WS_0
        INC A
WS_0:   LD (WV_UI),A
        JR Z,WS_LG
        CALL UI_SHOW
        JR WS_B
WS_LG:  CALL CLS
        CALL LOGO_START
        CALL LOGO2_ALL                  ; (PT/FM/ZX's name: its music and its text under it)
        LD B,12
WS_A:   LD A,B                          ; (the rows' colours: a rainbow down the wave's band)
        SUB 12
        LD E,A
        LD D,0
        LD HL,WCOL
        ADD HL,DE
        LD A,(HL)
        PUSH BC
        CALL ATTR_ROW
        POP BC
        INC B
        LD A,B
        CP 22
        JR NZ,WS_A
WS_B:   LD HL,WBUF
        LD DE,WBUF+1
        LD BC,255
        LD (HL),0
        LDIR
        CALL NEXT_SAME                  ; (the long text for two positions, the short one for one)
        LD HL,STEXT2
        JR Z,WS_T
        LD HL,STEXT2_B
WS_T:   LD (SPTR),HL
        XOR A
        LD (SBIT),A
        RET
WCOL:   DB $42, $43, $46, $44, $45, $47, $43, $42, $46, $44
WAVE_FRAME:
        CALL STEPS_DUE                  ; (2 px for each frame since the last time: the text's pace kept by the clock)
WF_S:   PUSH BC
        CALL WV_STEP
        POP BC
        DJNZ WF_S
        LD A,(PT)                       ; the wave's height now: (SINE (t / 2) - 32) / 2 (-16..15: it slowly flattens and
        SRL A                           ; turns over), as WV_OFF: a sine's 0-63 to (s - 32) x height / 64, 8.8 steps
        LD L,A
        LD H,SINE / 256
        LD A,(HL)
        SUB 32
        LD E,A                          ; (DE the step: height x 4)
        RLA
        SBC A,A
        LD D,A
        EX DE,HL
        ADD HL,HL
        ADD HL,HL
        EX DE,HL
        LD A,E                          ; (HL the start: -height x 256 ... from the height again: -(step x 32))
        LD H,D
        LD L,A
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD A,L
        CPL
        LD L,A
        LD A,H
        CPL
        LD H,A
        INC HL
        LD IX,WV_OFF
        LD B,64
WO_L:   LD (IX+0),H
        INC IX
        ADD HL,DE
        DJNZ WO_L
        LD A,(WV_UI)
        OR A
        JP NZ,WFU
        LD C,0
WF_C:   LD A,C                          ; (y: the band's middle + WV_OFF (SINE (4 c + 2 t)): half a wave across the
        ADD A,A                         ; screen, neighbours a line or two apart, moving left with the text)
        ADD A,A
        LD B,A
        LD A,(PT)
        ADD A,A
        ADD A,B
        LD L,A
        LD H,SINE / 256
        LD E,(HL)
        LD D,0
        LD HL,WV_OFF
        ADD HL,DE
        LD A,(HL)
        ADD A,WV_MID-10
        LD L,A
        LD H,0
        ADD HL,HL
        LD DE,LINETAB
        ADD HL,DE
        LD A,(HL)
        ADD A,C
        INC HL
        LD H,(HL)
        LD L,A                          ; (HL the screen)
        LD E,C
        LD D,WBUF / 256                 ; (DE the buffer's column)
        XOR A                           ; (2 lines cleared, the 8 each twice, 2 cleared)
        LD (HL),A
        CALL WDOWN
        LD (HL),A
        CALL WDOWN
        LD B,8
WF_L:   LD A,(DE)
        LD (HL),A
        CALL WDOWN
        LD (HL),A
        CALL WDOWN
        LD A,E
        ADD A,32
        LD E,A
        DJNZ WF_L
        XOR A
        LD (HL),A
        CALL WDOWN
        LD (HL),A
        INC C
        LD A,C
        CP 32
        JR NZ,WF_C
        RET
WFU:    LD C,0                          ; (the same over PT/FM/ZX's screen: each byte the text OR its own, from bank 1)
WU_C:   LD A,C
        ADD A,A
        ADD A,A
        LD B,A
        LD A,(PT)
        ADD A,A
        ADD A,B
        LD L,A
        LD H,SINE / 256
        LD E,(HL)
        LD D,0
        LD HL,WV_OFF
        ADD HL,DE
        LD A,(HL)
        ADD A,WV_MID-10
        LD L,A
        LD H,0
        ADD HL,HL
        LD DE,LINETAB
        ADD HL,DE
        LD A,(HL)
        ADD A,C
        INC HL
        LD H,(HL)
        LD L,A
        LD E,C
        LD D,WBUF / 256
        CALL BG_PUT
        CALL WDOWN
        CALL BG_PUT
        CALL WDOWN
        LD B,8
WU_L:   LD A,(DE)
        CALL BG_OR
        CALL WDOWN
        LD A,(DE)
        CALL BG_OR
        CALL WDOWN
        LD A,E
        ADD A,32
        LD E,A
        DJNZ WU_L
        CALL BG_PUT
        CALL WDOWN
        CALL BG_PUT
        INC C
        LD A,C
        CP 32
        JR NZ,WU_C
        RET
BG_PUT: XOR A                           ; (the screen's byte at HL: A OR the picture's, bank 1's same place)
BG_OR:  SET 7,H
        OR (HL)
        RES 7,H
        LD (HL),A
        RET
UI_SHOW:                                ; PT/FM/ZX's screen unpacked into bank 1 (C000 on), its rows 12-21 dotted there (the
        LD A,$11                        ; text's band: a ghost of the tracker under the text), then all of it shown
        LD BC,$7FFD
        OUT (C),A
        LD HL,UI_LZ
        LD DE,$C000
        LD A,$DB
        LD (LZ_END),A
        CALL LZ_UNP
        LD B,12
US_R:   LD C,0
US_L:   PUSH BC
        CALL LINE_AT
        SET 7,H
        LD A,C
        RRCA
        LD A,$55
        JR NC,US_M
        CPL
US_M:   LD C,A
        LD B,32
US_B:   LD A,(HL)
        AND C
        LD (HL),A
        INC L
        DJNZ US_B
        POP BC
        INC C
        LD A,C
        CP 8
        JR NZ,US_L
        INC B
        LD A,B
        CP 22
        JR NZ,US_R
        LD HL,$C000
        LD DE,$4000
        LD BC,6912
        LDIR
        RET
LZ_UNP:                                 ; HL packed (build.py's lz()) to DE, up to DB00 (a screen at C000)
        LD A,(HL)
        INC HL
        BIT 7,A
        JR NZ,LZ_M
        INC A
        LD C,A
        LD B,0
        LDIR
        JR LZ_E
LZ_M:   AND $7F
        ADD A,3
        LD (LZ_N),A
        LD C,(HL)
        INC HL
        LD B,(HL)
        INC HL
        PUSH HL
        LD H,D
        LD L,E
        OR A
        SBC HL,BC
        LD A,(LZ_N)
        LD C,A
        LD B,0
        LDIR
        POP HL
LZ_E:   LD A,(LZ_END)
        CP D
        JR NZ,LZ_UNP
        RET
LZ_N:   DB 0
LZ_END: DB 0                            ; (the end's high byte: DB a screen at C000, 5B the screen itself)

; ---- the key maps: three screens (build.py's keys_page: KEY MAPS, the FM-1's keys and what a map gives them), at
; C000 in bank 0 (paged in at every part's start), each shown a third of the visit ----

KY_LEN  EQU 183
KEYS_START:
        XOR A
        LD (BARS),A
        LD (KY_PG),A
        LD HL,(FRAMES)
        LD (KY_F0),HL
        LD HL,KEYS0
KY_SHOW:
        LD DE,$4000
        LD A,$5B
        LD (LZ_END),A
        JP LZ_UNP
KEYS_FRAME:
        LD A,(KY_PG)
        CP 2
        RET NC
        INC A
        LD B,A                          ; (the next page's time: KY_LEN x its number)
        LD HL,0
        LD DE,KY_LEN
KF_M:   ADD HL,DE
        DJNZ KF_M
        EX DE,HL
        LD HL,(FRAMES)
        LD BC,(KY_F0)
        OR A
        SBC HL,BC
        OR A
        SBC HL,DE
        RET C
        LD HL,KY_PG
        INC (HL)
        LD A,(HL)
        ADD A,A
        LD E,A
        LD D,0
        LD HL,KY_TAB
        ADD HL,DE
        LD A,(HL)
        INC HL
        LD H,(HL)
        LD L,A
        JR KY_SHOW
KY_TAB: DW KEYS0, KEYS1, KEYS2
KY_PG:  DB 0
KY_F0:  DW 0
WDOWN:  PUSH AF                          ; (HL the screen's line under it; A kept)
        INC H
        LD A,H
        AND 7
        JR NZ,WD_1
        LD A,L
        ADD A,32
        LD L,A
        JR C,WD_1
        LD A,H
        SUB 8
        LD H,A
WD_1:   POP AF
        RET
WV_STEP:                                ; the buffer a pixel left, the text's next pixel column in at the right
        LD HL,(SPTR)                    ; (past the text's end: spaces)
        LD A,(HL)
        OR A
        JR NZ,WV_1
        LD A,32
WV_1:   SUB 32
        LD L,A
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD DE,FONT
        ADD HL,DE
        EX DE,HL                        ; (DE the glyph)
        LD HL,WBUF+31
        LD C,8
WV_L:   LD A,(SBIT)
        LD B,A
        LD A,(DE)
        INC B
WV_B:   DEC B
        JR Z,WV_B1
        ADD A,A
        JR WV_B
WV_B1:  RLA
        LD B,32
        PUSH HL
WV_R:   RL (HL)
        DEC HL
        DJNZ WV_R
        POP HL
        LD A,L
        ADD A,32
        LD L,A
        INC DE
        DEC C
        JR NZ,WV_L
        LD HL,SBIT
        INC (HL)
        LD A,(HL)
        CP 8
        RET NZ
        LD (HL),0
        LD HL,(SPTR)
        LD A,(HL)
        OR A
        RET Z
        INC HL
        LD (SPTR),HL
        RET

; ---- 3D: a solid turning, its corners for 128 steps worked out by build.py (obj3d.inc: OBJ_TAB, each object a
; byte its corners, a byte its edges, a word its steps' table, a word its edges), on the screen not shown: the edges
; it held two steps ago cleared, the new ones drawn, then shown ----

D3_START:
        XOR A
        LD (BARS),A
        CALL CLS
        LD B,0                          ; the rows' colours: a rainbow from the top
D3_A:   LD A,B
        AND 7
        LD E,A
        LD D,0
        LD HL,D3COL
        ADD HL,DE
        LD A,(HL)
        PUSH BC
        CALL ATTR_ROW
        POP BC
        INC B
        LD A,B
        CP 24
        JR NZ,D3_A
        LD B,21                         ; (the caption's rows: white)
        LD A,$47
        CALL ATTR_ROW
        LD B,22
        LD A,$45
        CALL ATTR_ROW
        LD A,21
        CALL CAP_SHOW
        LD A,$17                        ; the 128K's second screen (bank 7 at C000) the same, its colours and text
        LD BC,$7FFD
        OUT (C),A
        LD HL,$4000
        LD DE,$C000
        LD BC,6912
        LDIR
        LD A,(D3_OBJ)                   ; the next solid of the table each time the part comes
        INC A
        CP OBJ_N
        JR C,D3_S1
        XOR A
D3_S1:  LD (D3_OBJ),A
        ADD A,A
        ADD A,A
        ADD A,A
        LD E,A
        LD D,0
        LD HL,OBJ_TAB
        ADD HL,DE
        LD DE,D3_NV
        LD BC,6
        LDIR
        LD A,$FF
        LD (D3_PREVB),A
        LD (D3_PREVB+1),A
        LD (D3_PREV),A
        XOR A
        LD (D3_BUF),A
        RET
D3COL:  DB $42, $46, $44, $45, $41, $43, $47, $46
; each step drawn on the screen not shown (bank 7 at C000, or bank 5 at 4000), then shown
D3_FRAME:
        CALL CAP_TICK                   ; (the next caption on both screens)
        CALL Z,D3_CAP
        LD A,(FRAMES)                   ; (the step: frames / 2, 128 of them)
        SRL A
        AND 127
        LD HL,D3_PREV
        CP (HL)
        RET Z
        LD (D3_NEW),A
        LD (HL),A
        LD A,(D3_BUF)                   ; (the buffer: its step before, its place)
        LD E,A
        LD D,0
        LD HL,D3_PREVB
        ADD HL,DE
        LD A,(HL)
        LD (D3_OLD),A
        LD A,(D3_NEW)
        LD (HL),A
        LD A,E
        OR A
        LD A,$80
        JR NZ,D3_B1
        XOR A
D3_B1:  LD (SCR_OFF),A
        CALL D3_DRAW
        LD A,(D3_BUF)                   ; shown: bank 7 (bit 3) when it was the one drawn
        OR A
        LD A,$17
        JR Z,D3_B2
        LD A,$1F
D3_B2:  LD BC,$7FFD
        OUT (C),A
        LD A,(D3_BUF)
        XOR 1
        LD (D3_BUF),A
        RET
D3_CAP: LD A,21                         ; the caption into bank 5, then its two rows copied into bank 7
        CALL CAP_SHOW
        LD B,21
        CALL ROW_TO7
        LD B,22
ROW_TO7:
        LD C,0                          ; (row B's 8 lines: 4000 ... to C000 ...)
RT_L:   PUSH BC
        CALL LINE_AT
        LD E,L
        LD A,H
        ADD A,$80
        LD D,A
        LD BC,32
        LDIR
        POP BC
        INC C
        LD A,C
        CP 8
        JR NZ,RT_L
        RET
D3_DRAW:
        LD A,(D3_NEW)
        CALL D3_PTR
        LD (D3_PN),HL
        LD A,(D3_OLD)
        CALL D3_PTR
        LD (D3_PO),HL
        LD A,(D3_OLD)                   ; the old edges' pixels cleared, then the new ones' set
        CP $FF
        JR Z,D3_E1
        LD A,$A9                        ; (XOR C after OR C: cleared)
        LD IX,(D3_PO)
        CALL D3_ALL
D3_E1:  XOR A                           ; (NOP after OR C: set)
        LD IX,(D3_PN)
D3_ALL: LD (XS_OP+1),A
        LD (YS_OP+1),A
        LD HL,(D3_EDGES)
        LD A,(D3_NE)
        LD B,A
D3_E:   PUSH BC
        PUSH HL
        PUSH IX
        CALL D3_EDGE
        POP IX
        POP HL
        INC HL
        INC HL
        POP BC
        DJNZ D3_E
        RET
D3_PTR:                                 ; (HL step A's corners: the steps' table's word A; FF: none)
        AND 127
        ADD A,A
        LD E,A
        LD D,0
        LD HL,(D3_STEPS)
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        EX DE,HL
        RET
D3_EDGE:                                ; (HL the edge's two corners' numbers, IX the step's corners: x, y each)
        LD A,(HL)
        ADD A,A
        LD E,A
        LD D,0
        INC HL
        LD A,(HL)
        ADD A,A
        PUSH IX
        POP HL
        PUSH HL
        ADD HL,DE
        LD B,(HL)
        INC HL
        LD C,(HL)
        POP HL
        LD E,A
        LD D,0
        ADD HL,DE
        LD D,(HL)
        INC HL
        LD E,(HL)
        JP LINE

; a line from (B, C) to (D, E), x 0-255 and y 0-191, its pixels set or cleared (XS_OP, YS_OP)
LINE:   LD A,E
        CP C
        JR NC,LN_1
        PUSH BC                         ; (drawn downward: the ends swapped)
        PUSH DE
        POP BC
        POP DE
LN_1:   LD A,E
        SUB C
        LD (LN_DY),A
        LD A,D
        SUB B
        LD L,$09                        ; (right: RRC C, INC L)
        LD H,$2C
        JR NC,LN_2
        NEG
        LD L,$01                        ; (left: RLC C, DEC L)
        LD H,$2D
LN_2:   LD (LN_DX),A
        LD A,L
        LD (XS_1+1),A
        LD (YS_1+1),A
        LD A,H
        LD (XS_1+4),A
        LD (YS_1+4),A
        LD L,C                          ; the first pixel's place and bit
        LD H,0
        ADD HL,HL
        LD DE,LINETAB
        ADD HL,DE
        LD A,(HL)
        INC HL
        LD H,(HL)
        LD L,A
        LD A,(SCR_OFF)                  ; (the screen drawn on: 4000, or C000)
        ADD A,H
        LD H,A
        LD A,B
        RRCA
        RRCA
        RRCA
        AND 31
        OR L
        LD L,A
        LD A,B
        AND 7
        LD E,A
        LD D,0
        PUSH HL
        LD HL,PIXMASK
        ADD HL,DE
        LD C,(HL)
        POP HL
        LD A,(LN_DY)
        LD D,A
        LD A,(LN_DX)
        CP D
        JR C,LN_Y
        LD (XS_ADD+1),A                 ; x the longer way: err - dy, + dx when below 0
        LD B,A
        INC B
        SRL A
        LD E,A
        LD A,D
        LD (XS_SUB+1),A
XS_L:   LD A,(HL)
XS_OP:  OR C                            ; (set: OR C, NOP; clear: OR C, XOR C)
        NOP
        LD (HL),A
XS_1:   RRC C
        JR NC,XS_2
        INC L
XS_2:   LD A,E
XS_SUB: SUB 0
        LD E,A
        JR NC,XS_N
XS_ADD: ADD A,0
        LD E,A
        INC H
        LD A,H
        AND 7
        JR NZ,XS_N
        LD A,L
        ADD A,32
        LD L,A
        JR C,XS_N
        LD A,H
        SUB 8
        LD H,A
XS_N:   DJNZ XS_L
        RET
LN_Y:   LD A,D                          ; y the longer way
        LD (YS_ADD+1),A
        LD B,A
        INC B
        SRL A
        LD E,A
        LD A,(LN_DX)
        LD (YS_SUB+1),A
YS_L:   LD A,(HL)
YS_OP:  OR C
        NOP
        LD (HL),A
        INC H
        LD A,H
        AND 7
        JR NZ,YS_2
        LD A,L
        ADD A,32
        LD L,A
        JR C,YS_2
        LD A,H
        SUB 8
        LD H,A
YS_2:   LD A,E
YS_SUB: SUB 0
        LD E,A
        JR NC,YS_N
YS_ADD: ADD A,0
        LD E,A
YS_1:   RRC C
        JR NC,YS_N
        INC L
YS_N:   DJNZ YS_L
        RET

; ---- captions: two lines naming what ZX/FM does, the next every CAP_N frames (over the plasma and under the 3D) ----

CAP_N   EQU 96                          ; (the plasma's and the 3D's 7 positions, 2,240 frames: all 23 shown once)

CAP_TICK:                               ; (Z: time for the next caption, made the current one)
        LD HL,CAP_T
        DEC (HL)
        RET NZ
        LD (HL),CAP_N
        LD HL,(CAP_P)
CT_L:   LD A,(HL)                       ; (past its two lines)
        INC HL
        OR A
        JR NZ,CT_L
CT_L2:  LD A,(HL)
        INC HL
        OR A
        JR NZ,CT_L2
        LD A,(HL)
        OR A
        JR NZ,CT_1
        LD HL,CAPS
CT_1:   LD (CAP_P),HL
        XOR A
        RET
CAP_SHOW:                               ; (the current caption on rows A and A + 1, centred, the rows' pixels cleared first)
        PUSH AF
        LD B,A
        CALL CLR_ROW
        POP AF
        PUSH AF
        INC A
        LD B,A
        CALL CLR_ROW
        POP AF
        LD B,A
        PUSH BC
        LD HL,(CAP_P)
        CALL PRINTC
        INC HL
        POP BC
        INC B
        JP PRINTC
CLR_ROW:                                ; (row B's pixels 0)
        LD C,0
CR_L:   PUSH BC
        CALL LINE_AT
        LD B,32
CR_Z:   LD (HL),0
        INC HL
        DJNZ CR_Z
        POP BC
        INC C
        LD A,C
        CP 8
        JR NZ,CR_L
        RET
CAPS:   DB "THE 48K, THE 128K, THE +2,", 0, "THE +2A, THE +3, THE PENTAGON", 0
        DB "THE AY ON THE FM-1'S", 0, "SECOND CORE", 0
        DB "TURBOSOUND: TWO AYS,", 0, "SIX CHANNELS", 0
        DB "STEREO ABC, OR MONO", 0, "FOR THE SPEAKER", 0
        DB "THE BEEPER, AS IT SOUNDED", 0, "ON THE REAL THING", 0
        DB "TAPES: TAP AND TZX,", 0, "LOADED FAST OR IN REAL TIME", 0
        DB "REC: A SAVE GOES ONTO", 0, "A NEW TAPE IN THE LIBRARY", 0
        DB "SNAPSHOTS: Z80 AND SNA,", 0, "SAVED AND LOADED IN SLOTS", 0
        DB "TR-DOS DISKS: TRD AND SCL,", 0, "WITH A TR-DOS OF ITS OWN", 0
        DB "+3 DISKS", 0, "WITH A +3DOS OF ITS OWN", 0
        DB "ITS OWN ROM, WRITTEN", 0, "FROM SCRATCH: 48 AND 128 BASIC", 0
        DB "OR THE OWNER'S OWN ROMS,", 0, "TAKEN FROM THE LIBRARY", 0
        DB "EVERY KEY, BUTTON AND KNOB", 0, "MAPPABLE: TAPS, HOLDS, COMBOS", 0
        DB "A MAP FOR EACH PROGRAM,", 0, "IN USE WHEN ITS TAPE GOES IN", 0
        DB "MACROS, RECORDED", 0, "ON THE FM-1 ITSELF", 0
        DB "KEMPSTON, SINCLAIR AND", 0, "CURSOR JOYSTICKS", 0
        DB "KEMPSTON AND AMX MICE", 0, "ON THE KNOBS", 0
        DB "THE ZX PRINTER: ITS PAGES", 0, "KEPT AS FILES", 0
        DB "THE SCREEN FITTED, THE", 0, "BORDER ABOVE AND BELOW", 0
        DB "GLO: THE MENU, ALWAYS", 0, "ONE PRESS AWAY", 0
        DB "AN EMULATOR PAGE: THE SAME", 0, "CODE IN THE BROWSER", 0
        DB "AN INSTALL PAGE WITH", 0, "THE LIBRARY AND THE KEYS", 0
        DB "PT/FM/ZX: AN AY TRACKER", 0, "FOR THE 128K", 0
        DB "THIS DEMO: THE 128K'S", 0, "TWO SCREENS FOR ITS 3D", 0
        DB 0
CAP_P:  DW CAPS
CAP_T:  DB CAP_N                        ; (the first caption shown its whole time, not passed at once)

; B the scrollers' steps due: 2 a frame since the last call (1-4)
NEXT_SAME:                              ; Z: the song's next position shows this part too (a visit of two positions)
        LD A,(PZ_POS)
        INC A
        LD E,A
        LD D,0
        LD HL,PARTS
        ADD HL,DE
        LD A,(PART)
        CP (HL)
        RET
STEPS_DUE:
        LD A,(FRAMES)
        LD HL,ST_LAST
        LD B,(HL)
        LD (HL),A
        SUB B
        JR NZ,SD_1
        INC A
SD_1:   CP 4                            ; (3 px a frame, 3 frames caught up at most: each text across the screen
        JR C,SD_2                       ; within its part, the wave's drawing taking more than two frames at times)
        LD A,3
SD_2:   LD B,A
        ADD A,A
        ADD A,B
        LD B,A
        RET
ST_LAST: DB 0

; ---- the texts ----

T_SUB:  DB "A ZX SPECTRUM FOR THE FM-1", 0
T_3D:   DB "EVERY LINE DRAWN BY THE Z80", 0
FEATS:  DB "THE MACHINES", 0
        DB "THE 16K AND THE 48K", 0, "THE 128K AND THE +2", 0, "THE +2A AND THE +3", 0, "THE PENTAGON 128", 0
        DB "ITS OWN ROM, OR THE OWNER'S", 0, "48 AND 128 BASIC, ITS OWN", 0, "TR-DOS AND +3DOS, ITS OWN", 0
        DB "SWITCHED IN THE GLO MENU", 0, 0
        DB "THE SOUND", 0
        DB "THE AY ON THE SECOND CORE", 0, "TURBOSOUND: SIX CHANNELS", 0, "THE BEEPER", 0, "STEREO ABC OR MONO", 0
        DB "THE SPEAKER OR HEADPHONES", 0, "PT/FM/ZX: AN AY TRACKER", 0, "ITS SONGS SAVED ON TAPE", 0
        DB "THIS MUSIC: MADE WITH IT", 0, 0
        DB "THE FILES", 0
        DB "TAPES: TAP AND TZX", 0, "LOADED FAST OR REAL", 0, "REC: SAVES ONTO NEW TAPES", 0, "SNAPSHOTS IN SLOTS", 0
        DB "TRD AND SCL DISKS", 0, "+3 DISKS", 0, "THE PRINTER'S PAGES", 0, "ALL IN THE FM-1'S LIBRARY", 0, 0
        DB "THE CONTROLS", 0
        DB "EVERY KEY AND KNOB MAPPED", 0, "TAPS, HOLDS, COMBOS, LAYERS", 0, "A MAP FOR EACH PROGRAM", 0
        DB "MACROS RECORDED ON THE FM-1", 0, "KEMPSTON AND SINCLAIR STICKS", 0, "KEMPSTON AND AMX MICE", 0
        DB "THE KEYS' PICTURE ON SCREEN", 0, "GLO: THE MENU, ALWAYS", 0, 0
        DB 0
T_END1: DB "ZX/FM BY HITOSU", 0
T_END2: DB "WRITTEN FROM SCRATCH", 0
T_END2B: DB "ROM TOO", 0
T_END3: DB "THANKS FOR WATCHING", 0
STEXT:  DB "ZX/FM ... A ZX SPECTRUM FOR THE FM-1 ... THE 48K, 128K, +2, +2A, +3 AND THE PENTAGON ... WITH ITS OWN ROM ...", 0            ; (2-3: 12.8 s, 128 characters at most)
STEXT_B: DB "ALL IN THE FM-1'S LIBRARY", 0       ; (a single position: 48 at most)

STEXT2: DB "    PT/FM/ZX ... AN AY TRACKER FOR THE 128K ... SIX TRACKS ON TURBOSOUND, ARPEGGIOS, BUZZ BASS ... SONGS ON TAPE ...", 0
STEXT2_B: DB "    THIS MUSIC: MADE WITH IT ...", 0

; ---- the state ----

FRAMES: DW 0
PART:   DB 0
PT:     DW 0                            ; frames in the part
SPTR:   DW 0
SGLY:   DW 0
SBIT:   DB 0
FPTR:   DW 0                            ; (0: the first page)
FROW:   DB 0
FCNT:   DB 0
FWAIT:  DB 0
FPAGE:  DW 0                            ; (the page begun last: its title)
FV_F0:  DW 0
FT_LAST: DB 0
WV_OFF: DS 64
BARS:   DB 0
SC_N:   DB 1                            ; (the scroller's and the wave's visits: 0 the first, 1 the second)
WV_N:   DB 1
WV_UI:  DB 0
D3_OBJ: DB $FF
D3_NV:  DB 0                            ; (the object's: corners, edges, steps' table, edges)
D3_NE:  DB 0
D3_STEPS: DW 0
D3_EDGES: DW 0
D3_PREV: DB 0
D3_NEW: DB 0
D3_OLD: DB 0
D3_BUF: DB 0
D3_PREVB: DB 0, 0
SCR_OFF: DB 0
D3_PO:  DW 0
D3_PN:  DW 0
LN_DX:  DB 0
LN_DY:  DB 0
