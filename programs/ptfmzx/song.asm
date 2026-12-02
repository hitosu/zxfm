; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
;
; PT/FM/ZX's song in memory, as the editor keeps it (unpacked), and its two ways to and from the binary form (.pfz)
; that the player plays and tapes keep:
;   SM_CLEAR            an empty song: speed 6, one position (pattern 0 of 64 rows), no instrument
;   SM_PACK             the song packed at PACK_BUF (as tools/ptfmzx.py compiles its text): HL its end
;   SM_UNPACK           HL a .pfz: the song from it (patterns past 15 and steps past 32 left out)
; The song: SM_NAME (16), SM_SPEED, SM_OLEN, SM_LOOP, SM_ORDER (128), SM_PROWS (16: a pattern's rows, 0 not there),
; SM_INS (31 x 130: steps 0 = not there, the loop step (FF none), 32 steps of 4 bytes), SM_PAT (16 x 64 rows x 3
; tracks x 5 bytes: note (0 none, 1-96 the note + 1, 97 OFF), instrument (0 none), volume (0 none, else + 1),
; command (0 none, else + 1), its byte), SM_TRK (3 or 6 tracks). With six tracks the song has 8 patterns: pattern n's
; tracks D-F are kept where pattern n + 8's A-C would be (SM_CELL with track 3-5), its rows in SM_PROWS's n.
; SM_BASE and PACK_BUF may be given before this file is included.

        IFNDEF SM_BASE
SM_BASE EQU $A800
        ENDIF
        IFNDEF PACK_BUF
PACK_BUF EQU $5B00
        ENDIF
SM_NAME  EQU SM_BASE
SM_SPEED EQU SM_BASE+16
SM_OLEN  EQU SM_BASE+17
SM_LOOP  EQU SM_BASE+18
SM_ORDER EQU SM_BASE+19
SM_PROWS EQU SM_ORDER+128
SM_INS   EQU SM_PROWS+16
INS_LEN  EQU 130
SM_PAT   EQU SM_INS+31*INS_LEN
PAT_LEN  EQU 960
SM_TRK   EQU SM_PAT+16*PAT_LEN
SM_END   EQU SM_TRK+1
SM_PATS  EQU 16
SM_STEPS EQU 32

SM_CLEAR:
        LD HL,SM_BASE
        LD DE,SM_BASE+1
        LD BC,SM_END-SM_BASE-1
        LD (HL),0
        LDIR
        LD HL,SM_NAME
        LD B,16
SC_N:   LD (HL),32
        INC HL
        DJNZ SC_N
        LD A,6
        LD (SM_SPEED),A
        LD A,1
        LD (SM_OLEN),A
        LD A,64
        LD (SM_PROWS),A
        LD A,3
        LD (SM_TRK),A
        RET

; A the patterns the song can have: 16, 8 with six tracks
SM_PLIM:
        LD A,(SM_TRK)
        CP 6
        LD A,SM_PATS
        RET C
        LD A,SM_PATS/2
        RET

; HL the cell of pattern A, row B, track C
SM_CELL:
        PUSH DE
        PUSH BC
        LD E,A                          ; (tracks D-F: pattern + 8's A-C)
        LD A,C
        SUB 3
        JR C,SC_0
        LD C,A
        LD A,E
        ADD A,SM_PATS/2
        LD E,A
SC_0:   LD A,E
        LD L,A                          ; A x 960 = A x 1024 - A x 64
        LD H,0
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        LD E,L
        LD D,H
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        OR A
        SBC HL,DE
        LD DE,SM_PAT
        ADD HL,DE
        LD A,B                          ; + (row x 3 + track) x 5
        ADD A,A
        ADD A,B
        ADD A,C
        LD E,A
        LD D,0
        EX DE,HL
        LD C,L
        LD B,H
        ADD HL,HL
        ADD HL,HL
        ADD HL,BC
        ADD HL,DE
        POP BC
        POP DE
        RET

; HL instrument A's record (1-31)
SM_INSREC:
        PUSH DE
        DEC A
        LD L,A
        LD H,0
        LD E,L
        LD D,H
        ADD HL,HL                       ; x 130 = x 128 + x 2
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        ADD HL,HL
        EX DE,HL
        ADD HL,HL
        ADD HL,DE
        LD DE,SM_INS
        ADD HL,DE
        POP DE
        RET

; ---- packing ----

PK_PUT: LD (IX+0),A                     ; (a byte out; IX the place)
        INC IX
        RET
PK_WORD:                                ; (DE out)
        LD (IX+0),E
        LD (IX+1),D
        INC IX
        INC IX
        RET
PK_OFF: PUSH IX                         ; (DE the offset of IX from PACK_BUF)
        POP DE
        PUSH HL
        LD HL,-PACK_BUF
        ADD HL,DE
        EX DE,HL
        POP HL
        RET

SM_PACK:
        LD IX,PACK_BUF
        LD A,"P"
        CALL PK_PUT
        LD A,"F"
        CALL PK_PUT
        LD A,"Z"
        CALL PK_PUT
        LD A,1
        CALL PK_PUT
        LD A,(SM_TRK)
        CALL PK_PUT
        LD A,(SM_SPEED)
        CALL PK_PUT
        LD A,(SM_OLEN)
        CALL PK_PUT
        LD A,(SM_LOOP)
        CALL PK_PUT
        LD DE,30                        ; the order's offset; the patterns' and instruments' tables after it
        CALL PK_WORD
        LD A,(SM_OLEN)
        ADD A,30
        LD E,A
        LD D,0
        CALL PK_WORD
        LD (PK_PTAB),DE
        LD HL,SM_PROWS+SM_PATS-1        ; the patterns' count: the last one there, + 1
        LD B,SM_PATS
SP_NP:  LD A,(HL)
        OR A
        JR NZ,SP_NP1
        DEC HL
        DJNZ SP_NP
SP_NP1: LD A,B
        LD (PK_NPAT),A
        ADD A,A
        LD L,A
        LD H,0
        ADD HL,DE
        EX DE,HL
        CALL PK_WORD
        LD (PK_ITAB),DE
        LD HL,SM_NAME
        LD B,16
SP_NM:  LD A,(HL)
        CALL PK_PUT
        INC HL
        DJNZ SP_NM
        LD HL,SM_ORDER
        LD A,(SM_OLEN)
        LD B,A
SP_OR:  LD A,(HL)
        CALL PK_PUT
        INC HL
        DJNZ SP_OR
        LD A,(PK_NPAT)                  ; the two tables zeroed: 2 x patterns + 64
        ADD A,A
        ADD A,64
        LD B,A
SP_TZ:  XOR A
        CALL PK_PUT
        DJNZ SP_TZ
        XOR A                           ; each pattern there
        LD (PK_P),A
SP_PL:  LD A,(PK_P)
        LD E,A
        LD D,0
        LD HL,SM_PROWS
        ADD HL,DE
        LD A,(HL)
        OR A
        JR Z,SP_PN
        LD (PK_ROWS),A
        CALL PK_OFF                     ; its offset into the table
        LD A,(PK_P)
        ADD A,A
        LD L,A
        LD H,0
        PUSH DE
        LD DE,(PK_PTAB)
        ADD HL,DE
        LD DE,PACK_BUF
        ADD HL,DE
        POP DE
        LD (HL),E
        INC HL
        LD (HL),D
        LD A,(PK_ROWS)
        CALL PK_PUT
        PUSH IX                         ; (the streams' offsets filled in as they start)
        POP HL
        LD (PK_SOFF),HL
        LD A,(SM_TRK)
        ADD A,A
        LD B,A
SP_SZ:  XOR A
        CALL PK_PUT
        DJNZ SP_SZ
        LD C,0
SP_TL:  CALL PK_OFF
        LD HL,(PK_SOFF)
        LD A,C
        ADD A,A
        ADD A,L
        LD L,A
        ADC A,H
        SUB L
        LD H,A
        LD (HL),E
        INC HL
        LD (HL),D
        PUSH BC
        CALL PK_STREAM
        POP BC
        INC C
        LD A,(SM_TRK)
        CP C
        JR NZ,SP_TL
SP_PN:  LD HL,PK_P
        INC (HL)
        LD A,(HL)
        CP SM_PATS
        JR NZ,SP_PL
        LD A,1                          ; each instrument there
SP_IL:  LD (PK_P),A
        CALL SM_INSREC
        LD A,(HL)
        OR A
        JR Z,SP_IN
        CALL PK_OFF
        PUSH HL
        LD A,(PK_P)
        ADD A,A
        LD L,A
        LD H,0
        PUSH DE
        LD DE,(PK_ITAB)
        ADD HL,DE
        LD DE,PACK_BUF
        ADD HL,DE
        POP DE
        LD (HL),E
        INC HL
        LD (HL),D
        POP HL
        LD A,(HL)                       ; steps, loop, 4 bytes a step
        ADD A,A
        ADD A,A
        ADD A,2
        LD B,A
SP_IC:  LD A,(HL)
        CALL PK_PUT
        INC HL
        DJNZ SP_IC
SP_IN:  LD A,(PK_P)
        INC A
        CP 32
        JR NZ,SP_IL
        PUSH IX
        POP HL
        RET

; track C of pattern PK_P (PK_ROWS rows) as its stream
PK_STREAM:
        LD B,0                          ; (B the row)
PS_RL:  LD A,(PK_P)
        CALL SM_CELL
        INC HL                          ; instrument, volume, command
        LD A,(HL)
        OR A
        JR Z,PS_1
        ADD A,$60
        CALL PK_PUT
PS_1:   INC HL
        LD A,(HL)
        OR A
        JR Z,PS_2
        ADD A,$7F
        CALL PK_PUT
PS_2:   INC HL
        LD A,(HL)
        OR A
        JR Z,PS_3
        ADD A,$8F
        CALL PK_PUT
        INC HL
        LD A,(HL)
        CALL PK_PUT
PS_3:   LD A,(PK_P)                     ; the note
        CALL SM_CELL
        LD A,(HL)
        OR A
        JR Z,PS_E
        DEC A
        CP 96
        JR C,PS_N
        LD A,$60
PS_N:   CALL PK_PUT
        INC B
        LD A,(PK_ROWS)
        CP B
        JR NZ,PS_RL
        RET
PS_E:   LD E,0                          ; no note: this row and the empty ones after it
PS_EL:  LD A,B
        ADD A,E
        INC A
        LD HL,PK_ROWS
        CP (HL)
        JR NC,PS_EE
        LD A,E
        CP 63
        JR NC,PS_EE
        PUSH BC
        LD A,B
        ADD A,E
        INC A
        LD B,A
        LD A,(PK_P)
        CALL SM_CELL
        POP BC
        LD A,(HL)                       ; (the cell empty: note, instrument, volume, command 0)
        INC HL
        OR (HL)
        INC HL
        OR (HL)
        INC HL
        OR (HL)
        JR NZ,PS_EE
        INC E
        JR PS_EL
PS_EE:  LD A,E
        ADD A,$A0
        CALL PK_PUT
        LD A,B
        ADD A,E
        INC A
        LD B,A
        LD A,(PK_ROWS)
        CP B
        JR NZ,PS_RL
        RET

; ---- unpacking ----

SM_UNPACK:
        LD (UP_SRC),HL
        PUSH HL
        CALL SM_CLEAR
        XOR A
        LD (SM_PROWS),A
        POP IX
        LD A,(IX+4)
        CP 6
        JR Z,UP_T6
        LD A,3
UP_T6:  LD (SM_TRK),A
        LD A,(IX+5)
        LD (SM_SPEED),A
        LD A,(IX+6)
        LD (SM_OLEN),A
        LD A,(IX+7)
        LD (SM_LOOP),A
        PUSH IX                         ; the name
        POP HL
        LD DE,14
        ADD HL,DE
        LD DE,SM_NAME
        LD BC,16
        LDIR
        LD L,(IX+8)                     ; the order
        LD H,(IX+9)
        CALL UP_ABS
        LD DE,SM_ORDER
        LD A,(SM_OLEN)
        LD C,A
        LD B,0
        LDIR
        XOR A                           ; the patterns (those under 16; 8 with six tracks)
        LD (PK_P),A
UP_PL:  LD IX,(UP_SRC)
        LD L,(IX+10)
        LD H,(IX+11)
        CALL UP_ABS
        LD A,(PK_P)
        ADD A,A
        LD E,A
        LD D,0
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD A,D
        OR E
        JP Z,UP_PN
        EX DE,HL
        CALL UP_ABS
        LD A,(PK_P)                     ; (beyond the table's end: the table is the order's ... no check needed:
        LD E,A                          ; the patterns' table holds a word for each pattern under the count)
        LD D,0
        PUSH HL
        LD HL,SM_PROWS
        ADD HL,DE
        POP DE
        LD A,(DE)
        LD (HL),A
        LD (PK_ROWS),A
        INC DE
        LD C,0
UP_TL:  PUSH DE
        PUSH BC
        EX DE,HL
        LD E,(HL)
        INC HL
        LD D,(HL)
        EX DE,HL
        CALL UP_ABS
        CALL UP_STREAM
        POP BC
        POP DE
        INC DE
        INC DE
        INC C
        LD A,(SM_TRK)
        CP C
        JR NZ,UP_TL
UP_PN:  LD HL,PK_P
        INC (HL)
        CALL SM_PLIM
        CP (HL)
        JR Z,UP_I
        JR C,UP_I
        LD IX,(UP_SRC)                  ; (only as many as the table holds: up to the instruments' table)
        LD E,(IX+10)
        LD D,(IX+11)
        LD L,(IX+12)
        LD H,(IX+13)
        OR A
        SBC HL,DE
        SRL H
        RR L
        LD A,(PK_P)
        CP L
        JP C,UP_PL
UP_I:   LD A,1                          ; the instruments
UP_IL:  LD (PK_P),A
        LD IX,(UP_SRC)
        LD L,(IX+12)
        LD H,(IX+13)
        CALL UP_ABS
        ADD A,A
        LD E,A
        LD D,0
        ADD HL,DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD A,D
        OR E
        JR Z,UP_IN
        EX DE,HL
        CALL UP_ABS
        PUSH HL
        LD A,(PK_P)
        CALL SM_INSREC
        EX DE,HL
        POP HL
        LD A,(HL)                       ; steps (32 at most), the loop, the steps
        CP SM_STEPS+1
        JR C,UP_I1
        LD A,SM_STEPS
UP_I1:  LD (DE),A
        INC HL
        INC DE
        ADD A,A
        ADD A,A
        INC A
        LD C,A
        LD B,0
        LDIR
UP_IN:  LD A,(PK_P)
        INC A
        CP 32
        JR NZ,UP_IL
        RET
UP_ABS: PUSH DE                         ; (HL an offset in the .pfz made its address)
        LD DE,(UP_SRC)
        ADD HL,DE
        POP DE
        RET

; HL track C's stream of pattern PK_P (PK_ROWS rows) into the cells
UP_STREAM:
        LD B,0
US_L:   LD A,B
        LD DE,PK_ROWS
        EX DE,HL
        CP (HL)
        EX DE,HL
        RET NC
        LD A,(HL)
        INC HL
        CP $60
        JR C,US_NOTE
        JR Z,US_OFF
        CP $80
        JR C,US_INS
        CP $90
        JR C,US_VOL
        CP $A0
        JR C,US_CMD
        SUB $9F                         ; (A0 + k: 1 + k rows on)
        ADD A,B
        LD B,A
        JR US_L
US_NOTE:
        INC A
        JR US_N
US_OFF: LD A,97
US_N:   PUSH HL
        PUSH AF
        LD A,(PK_P)
        CALL SM_CELL
        POP AF
        LD (HL),A
        POP HL
        INC B
        JR US_L
US_INS: SUB $60
        LD E,1
        JR US_SET
US_VOL: SUB $7F
        LD E,2
        JR US_SET
US_CMD: SUB $8F
        LD E,3
US_SET: PUSH HL                         ; (A into the row's cell's byte E)
        PUSH AF
        LD A,(PK_P)
        CALL SM_CELL
        LD D,0
        ADD HL,DE
        POP AF
        LD (HL),A
        LD A,E
        CP 3
        POP DE
        EX DE,HL
        JR NZ,US_L
        LD A,(HL)                       ; (the command's byte)
        INC HL
        INC DE
        LD (DE),A
        JR US_L

PK_PTAB: DW 0
PK_ITAB: DW 0
PK_SOFF: DW 0
PK_NPAT: DB 0
PK_P:    DB 0
PK_ROWS: DB 0
UP_SRC:  DW 0
