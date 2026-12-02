; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
; zxfm48.asm: ZX/FM's own 48K ROM (specs/rom.md), its Z80 half: the restarts, the interrupt, the loops the system
; waits in, BEEPER's timed loop, and at each entry point the Spectrum's software uses a hand-over, ED 0F n, that the
; firmware runs as routine n (fw/core/zx/zxos.h: the same numbers, checked there). Written from scratch: none of the
; original ROMs' bytes. The character set at 0x3D00 is ZX/FM's font, put in when the image goes into a machine
; (zxos_rom_make); the bytes never written are 0xFF. Built by tools/zxasm.py into fw/core/zx/zxfm48_rom.h:
;   python3 -I tools/zxasm.py fw/rom/zxfm48.asm fw/core/zx/zxfm48_rom.h --name zxfm48_rom --prefix ZXA_ --size 16384

T_INIT       EQU 1
T_ERROR      EQU 2
T_PRINT_A    EQU 3
T_GET_CHAR   EQU 4
T_NEXT_CHAR  EQU 5
T_FP_CALC    EQU 6
T_BC_SPACES  EQU 7
T_KEYBOARD   EQU 8
T_KEY_SCAN   EQU 9
T_PRINT_OUT  EQU 10
T_KEY_INPUT  EQU 11
T_REPORT_J   EQU 12
T_CLS        EQU 13
T_CL_ALL     EQU 14
T_CHAN_OPEN  EQU 15
T_EDITOR     EQU 16
T_STMT       EQU 17
T_STACK_BC   EQU 18
T_LD_BYTES   EQU 19
T_SA_BYTES   EQU 20
T_PIXEL_ADD  EQU 21
T_PLOT_SUB   EQU 22
T_WAIT_KEY   EQU 23
T_BEEP       EQU 24
T_STACK_A    EQU 25
T_FP_TO_BC   EQU 26
T_REPORT     EQU 27
T_BEEP_RUN   EQU 28
T_LD_RET     EQU 29
T_BURN       EQU 30
T_OUT_RET    EQU 31
T_TESTER     EQU 32
T_DOS        EQU 33                 ; (+3DOS's calls: ROM 2's jump table, its page only: zxos.h)
T_DOSW       EQU 34
T_BURN_RET   EQU 42                 ; (an entry's time past the frame's end, then its RET: zxos.h zo_then)
T_LD_RUN     EQU 43                 ; (LD-BYTES as the original's: a turn of its state machine, zxload.h)
T_TRDOUT     EQU 46                 ; (a TR-DOS stream's channel output: zxtrd.h)
T_LDJP       EQU 45                 ; (LOAD's header search jumped to at 0x075A: zxos.h)
T_EDCALL     EQU 44                 ; (the editor CALLed by a program: a line typed into E_LINE, back at ENTER: zxos.h)
T_ENTRY      EQU 41                 ; (an entry point of the original's served by its address: zxos.h zo_entry; its
                                    ; list ZO_HOOKS, called by the M1 hook (no bytes here) or by ED 0F T_ENTRY; 35-40
                                    ; are ZX/FM's TR-DOS's)

FRAMES       EQU 23672
MEMBOT       EQU 23698

        ORG $0000
START:  DI                      ; power-on and RST 0: the system set up again, then the editor
        LD SP,$5CB6
        DB $ED,$0F,T_INIT

        ORG $0008               ; RST 8: a report (its code in the byte after the RST)
ERROR_1: DB $ED,$0F,T_ERROR

        ORG $0010               ; RST 10: A printed on the current channel
PRINT_A: DB $ED,$0F,T_PRINT_A

        ORG $0018               ; RST 18: the character at CH_ADD
GET_CHAR: DB $ED,$0F,T_GET_CHAR

        ORG $0020               ; RST 20: CH_ADD on, the character there
NEXT_CHAR: DB $ED,$0F,T_NEXT_CHAR

        ORG $0028               ; RST 28: the calculator
FP_CALC: DB $ED,$0F,T_FP_CALC

        ORG $0030               ; RST 30: BC spaces made in the work space
BC_SPACES: DB $ED,$0F,T_BC_SPACES

        ORG $0038               ; the interrupt (IM 1): FRAMES counted, the keyboard read; EI and RET at 0x0051 and
MASK_INT: PUSH AF               ; 0x0052, where programs enter them as short routines of their own (the pushes in the
        PUSH HL                 ; original's order: the stack's bytes as it leaves them)
        PUSH BC
        PUSH DE
        LD HL,FRAMES
        INC (HL)
        JR NZ,KEY_INT
        INC HL
        INC (HL)
        JR NZ,KEY_INT
        INC HL
        INC (HL)
        NOP
        NOP
KEY_INT: DB $ED,$0F,T_KEYBOARD   ; (KEYBOARD as the original's: zxos.h; the interrupt's time as its)
        POP DE
        POP BC
        POP HL
        POP AF
        ASSERT $ == $0051
INT_EI: EI
INT_RET: RET
        DB $E1,$6E              ; 0x0053-0x0054 as the original's: a protection reads the word there as its key (seen,
                                ; 6EE1)

        ORG $0066               ; NMI: back where it was
NMI:    RETN
        ORG $006F               ; JP (HL), which programs CALL and JP to (measured on the original: on at HL, 4
JP_HL:  JP (HL)                 ; T-states)
        ORG $007C               ; a RET programs CALL (measured on the original: 10 T-states, nothing changed); 0074-007F's
RET_007C: RET                   ; other entries are zxos.h's hooks (zo_entry)






; the keyboard's main keys in KEY-SCAN's order (its codes 0-0x26: the keys' own legends, capitals; 0x0E SYMBOL SHIFT),
; at the address K-TEST reads them from and programs read them (measured on the original: K-TEST's A for each code)
        ORG $0205
KEY_TABLE: DB $42,$48,$59,$36,$35,$54,$47,$56,$4E,$4A,$55,$37,$34,$52,$46,$43,$4D,$4B,$49,$38,$33,$45,$44,$58,$0E,$4C,$4F,$39,$32,$57,$53,$5A,$20,$0D,$50,$30,$31,$51,$41
; the keys' other legends K-DECODE reads (measured on the original: its A for each key, mode and shift; HL there):
; E mode's letters (0x022C), E mode shifted (0x0246), CAPS SHIFT with a digit (0x0260), SYMBOL SHIFT with a letter
; (0x026A), E mode's SYMBOL SHIFT with a digit (0x0284)
KEY_E_UNSHIFT: DB $E3,$C4,$E0,$E4,$B4,$BC,$BD,$BB,$AF,$B0,$B1,$C0,$A7,$A6,$BE,$AD,$B2,$BA,$E5,$A5,$C2,$E1,$B3,$B9,$C1,$B8
KEY_E_SHIFT: DB $7E,$DC,$DA,$5C,$B7,$7B,$7D,$D8,$BF,$AE,$AA,$AB,$DD,$DE,$DF,$7F,$B5,$D6,$7C,$D5,$5D,$DB,$B6,$D9,$5B,$D7
KEY_CTL: DB $0C,$07,$06,$04,$05,$08,$0A,$0B,$09,$0F
KEY_SYM: DB $E2,$2A,$3F,$CD,$C8,$CC,$CB,$5E,$AC,$2D,$2B,$3D,$2E,$2C,$3B,$22,$C7,$3C,$C3,$3E,$C5,$2F,$C9,$60,$C6,$3A
KEY_E_DIGITS: DB $D0,$CE,$A8,$CA,$D3,$D4,$D1,$D2,$A9,$CF
        ASSERT KEY_E_UNSHIFT == $022C && KEY_E_SHIFT == $0246 && KEY_CTL == $0260 && KEY_SYM == $026A && KEY_E_DIGITS == $0284

; the documented entry points (their contracts: zxos.h)
        ORG $028E
KEY_SCAN: DB $ED,$0F,T_KEY_SCAN
        ORG $02BF
KEYBOARD: DB $ED,$0F,T_KEYBOARD
        RET
        ORG $039A               ; programs' JP (IX) here (measured on the original: A XOR 0F and its flags, then back;
                                ; 17 T-states)
        XOR $0F
        RET
        ORG $03B5
BEEPER: DB $ED,$0F,T_BEEP
        ORG $03D1               ; BEEPER's loop entered before 0x03D4 (zxos.h's hook): a NOP each, 4 T-states (measured
        NOP                     ; on the original: programs JP (HL) to 0x03D1)
        NOP
        NOP
        ORG $04C2
SA_BYTES: DB $ED,$0F,T_SA_BYTES
        ORG $0708               ; adventure systems' SAVE (IX a header, BC the data's start): ZX/FM's SA_708
SAVE_708: JP SA_708
        ORG $0802               ; a block loaded as LD-BYTES does it, a failure report R (measured on the original:
                                ; LD-BYTES' registers, R 2 more)
        CALL LD_BYTES
        RET C
        RST $08
        DB $1A                          ; (R Tape loading error)
        ORG $053F
LD_RET: PUSH AF                 ; LD-BYTES' and SA-BYTES' end: the border back (BREAK: report D), interrupts on
        DB $ED,$0F,T_LD_RET
        POP AF
        EI
        RET
        ORG $0555               ; programs CALL it (measured on the original: a RET alone, 10 T-states)
        RET
LD_BYTES: DB $ED,$0F,T_LD_BYTES
        ORG $0603               ; carry set, back (measured on the original: S Z P/V kept, 14 T-states)
SCF_RET: SCF
        RET
        ORG $09F4
PRINT_OUT: DB $ED,$0F,T_PRINT_OUT
        ORG $0A5F               ; PRINT's comma on the current channel (measured on the original: BC not used; after it
                                ; BC the print position, D 0, E kept)
        PUSH DE
        LD A,6
        RST $10
        POP DE
        LD D,0
        PUSH AF
        LD BC,($5C88)                   ; (S_POSN, or S_POSNL on the lower screen)
        BIT 0,(IY+2)
        JR Z,A5F_POS
        LD BC,($5C8A)
A5F_POS: POP AF
        RET
        ORG $0A8D               ; (0x0A8A's colour items return here, zxos.h)
        RET
        ORG $0C3B               ; A printed through RST 10, DE and HL kept (measured on the original: BC the print
                                ; position and AF as the printing leaves them; after 09 the column one on, though
                                ; the position kept is not)
        PUSH DE
        PUSH HL
        PUSH AF
        RST $10
        POP HL                          ; (H the character)
        PUSH AF
        LD BC,($5C88)                   ; (S_POSN, or S_POSNL on the lower screen)
        BIT 0,(IY+2)
        JR Z,C3B_POS
        LD BC,($5C8A)
C3B_POS: LD A,H
        CP 9
        JR NZ,C3B_END
        DEC C
C3B_END: POP AF
        POP HL
        POP DE
        RET
        ORG $0D6B
CLS:    DB $ED,$0F,T_CLS
        ORG $0DAF
CL_ALL: DB $ED,$0F,T_CL_ALL
        ORG $075A               ; LOAD's search for the header IX describes, as loaders jump there (back to their address on
LD_LOOK: DB $ED,$0F,T_LDJP       ; the stack with the block in)
        ORG $0F2C               ; the editor as programs CALL it (adventure systems' input): E_LINE's line edited in the
ED_CALL: DB $ED,$0F,T_EDCALL     ; lower screen, back to the caller at ENTER with the line in E_LINE (ENTER after it)
ED_CLP: HALT
        DB $ED,$0F,T_EDCALL
        JR ED_CLP
        ORG $0F40               ; a TR-DOS stream's channel output (OPEN #n,"name",W): the character to its file
TRD_OUT: DB $ED,$0F,T_TRDOUT
        ORG $0F81
ADD_CHAR: DB $ED,$0F,T_PRINT_OUT ; (the R channel's output)
        ORG $10A8
KEY_INPUT: DB $ED,$0F,T_KEY_INPUT
        ORG $10F8               ; Z set, A kept (measured on the original: F as CP A gives, 14 T-states)
        CP A
        RET
        ORG $1113               ; DE the K channel's input address (CHANS + 2), carry set (measured on the original: A
K_INPUT: LD HL,($5C4F)          ; kept, HL at the address's high byte; 62 T-states)
        INC HL
        INC HL
        LD (HL),E
        INC HL
        LD (HL),D
        SCF
        RET
        ORG $11A7               ; the hidden forms of numbers taken out of a line from HL to its ENTER (measured on
REMOVE_FP: LD A,(HL)            ; the original: through RECLAIM-2, 0x19E8; HL past the ENTER, A 0D, BC 6; 71 T-states
        CP $0E                  ; for a line of ENTER alone)
        LD BC,$0006
        CALL Z,$19E8
        LD A,(HL)
        INC HL
        CP $0D
        JR NZ,REMOVE_FP
        RET
        ORG $1303
MAIN_4: DB $ED,$0F,T_REPORT     ; ERR_SP's address at a start: the report, then the editor
        JP MAIN
        ORG $15AF               ; the channels' records a start copies to CHANS (K, S, R, P, then 80): programs copy them
                                ; back from here (seen in a title restoring channel P from 0x15BE)
CHANS_INIT: DW PRINT_OUT,KEY_INPUT
        DB 'K'
        DW PRINT_OUT,REPORT_J
        DB 'S'
        DW ADD_CHAR,REPORT_J
        DB 'R'
        DW PRINT_OUT,REPORT_J
        DB 'P',$80
        ORG $15C4
REPORT_J: DB $ED,$0F,T_REPORT_J
        ORG $15D4
WAIT_KEY: DB $ED,$0F,T_WAIT_KEY
        ORG $1601
CHAN_OPEN: DB $ED,$0F,T_CHAN_OPEN
        ORG $162C               ; programs CALL it, or return into it, to go to HL (measured on the original: JP (HL)
                                ; alone, 4 T-states)
        JP (HL)
        ORG $1661               ; BC bytes moved down from HL to DE (measured on the original: LDDR, then back)
MOVE_DOWN: LDDR
        RET
        ORG $192A               ; one digit of a number (measured on the original): how many times -BC goes into HL,
                                ; HL left with the rest; a digit '0' + that, E made '0'; a 0 prints E, or nothing when E
                                ; has bit 7 set (A E, F AND A's; 76 T-states); through RST 10
OUT_SP_NO: XOR A
SP_NO_1: ADD HL,BC
        INC A
        JR C,SP_NO_1
        SBC HL,BC
        DEC A
        JR Z,SP_NO_0
        LD E,$30
        ADD A,E
        RST $10
        RET
SP_NO_0: LD A,E
        AND A
        RET M
        RST $10
        RET
        ORG $1792               ; a RET programs CALL (measured on the original: 10 T-states, nothing changed)
RET_1792: RET
        ORG $18B6               ; past a number's hidden form in a line: A 0E, HL at it: HL on 6, A the byte there;
NUMBER: CP $0E                  ; else back (measured on the original: 18 / 65 T-states, flags CP's); 18BA: HL on 5,
        RET NZ                  ; A the byte there (47)
        INC HL
NUM_5:  INC HL
        INC HL
        INC HL
        INC HL
        INC HL
        LD A,(HL)
        RET
        ORG $1FF2               ; ')' back; else nothing more while checking syntax, ENTER printed (0x1FF8) when running
PRINT_CR: CP ')'                ; (measured on the original: 18 / 97 T-states, the stack's words)
        RET Z
        CALL UNSTACK_Z
        ORG $1E73               ; NEWPPC HL, NSPPC D (measured on the original: 45 T-states, flags kept)
SET_JUMP: LD ($5C42),HL
        LD (IY+$0A),D
        RET
        ORG $1EED               ; GO SUB (measured on the original: the caller's return taken into DE, SUBPPC + 1 and
GO_SUB: POP DE                  ; PPC under it on the stack, SP odd by the byte's INC SP; then GOSUB_END)
        LD H,(IY+$0D)
        INC H
        EX (SP),HL
        INC SP
        LD BC,($5C45)
        PUSH BC
        ORG $1EF9               ; GO SUB's end (measured on the original): HL pushed and ERR_SP at it, DE pushed (where
GOSUB_END: PUSH HL              ; TEST-ROOM's RET then goes), GO TO from the calculator stack, then room for 20 bytes
        LD ($5C3D),SP
        PUSH DE
        CALL $1E67
        LD BC,$0014
        ORG $1F05               ; room for BC bytes on the calculator stack with 80 to spare below SP (measured on
TEST_ROOM: LD HL,($5C65)        ; the original: DE STKEND + BC, HL that + 80 - SP, carry set; else report 4; 92
        ADD HL,BC               ; T-states)
        JR C,TR_OUT
        EX DE,HL
        LD HL,$0050
        ADD HL,DE
        JR C,TR_OUT
        SBC HL,SP
        RET C
TR_OUT: RST $08
        DB $03
        ORG $1F1A               ; the free room: TEST-ROOM for 0 bytes, BC and HL its HL (measured on the original: A kept,
FREE_MEM: LD BC,$0000           ; 137 T-states)
        CALL TEST_ROOM
        LD B,H
        LD C,L
        RET
        ORG $1F5A               ; CAPS SHIFT's half-row (port FEFE) into A through RRA: carry reset when CAPS SHIFT is
BRK_CAPS: LD A,$FE              ; down (measured on the original: whatever A, S Z P/V kept; 32 T-states); BREAK-KEY's
        IN A,($FE)              ; second half (0x1F54 is zxos.h's hook)
        RRA
        RET
        ORG $1FC3               ; back from the caller's caller while checking syntax (measured on the original: through
UNSTACK_Z: CALL $2530           ; 0x2530 into GET_PC below)
        ORG $1FC6               ; programs CALL it for their own address (measured on the original: HL the address
GET_PC: POP HL                  ; after the CALL, back there; zero set: a RET from the stack instead; 19 T-states)
        RET Z
        JP (HL)
        ORG $203C               ; PR-STRING: BC characters from DE printed through RST 10 (the current channel: a
PR_STRING: LD A,B               ; program's own too); after: BC FFFF, DE past them, A 0, zero set (measured on the
        OR C                    ; original)
        DEC BC
        RET Z
        LD A,(DE)
        INC DE
        RST $10
        JR PR_STRING
        ORG $21D6               ; the current channel's letter (measured on the original): HL its address, A it, zero
CHAN_K: LD HL,($5C51)           ; set for K (CP's flags); 64 T-states
        INC HL
        INC HL
        INC HL
        INC HL
        LD A,(HL)
        CP 'K'
        RET
        ORG $204E               ; a print position item at CH_ADD (measured on the original): ';' nothing, ',' the comma
PR_POSN: RST $18                ; control printed when running, a quote ENTER when running; then the next character,
        CP ';'                  ; zero set (CP A), and when it ends the statement or is ')' back from the caller's
        JR Z,PP_NEXT            ; caller; else back with CP's flags
        CP ','
        JR NZ,PP_APOS
        CALL $2530
        JR Z,PP_NEXT
        LD A,$06
        RST $10
        JR PP_NEXT
PP_APOS: CP $27
        RET NZ
        CALL $1FF5
PP_NEXT: RST $20
        CALL PR_END_Z
        JR NZ,PP_RET
        POP BC
PP_RET: CP A
        RET
        ORG $2070               ; a '#' stream at CH_ADD: else back with carry set (measured on the original: CP's flags
STR_ALTER: CP '#'               ; then SCF, 22 T-states); '#': 0x2074, zxos.h's hook (the stream opened)
        SCF
        RET NZ
        ORG $2045               ; ')' or a statement's end in A: zero set (measured on the original: its flags for
PR_END_Z: CP ')'                ; every A and F, 41 T-states past all three)
        RET Z
        ORG $2048               ; a statement's end in A: zero set for ENTER or ':' (measured on the original: its
STMT_END: CP $0D                ; flags for every A and F; 18 T-states for ENTER, 29 else)
        RET Z
        CP ':'
        RET
        ORG $22AA
PIXEL_ADD: DB $ED,$0F,T_PIXEL_ADD
        ORG $22E5
PLOT_SUB: DB $ED,$0F,T_PLOT_SUB
        ORG $2530               ; syntax checked or run (measured on the original: FLAGS bit 7's BIT, then back; 30
                                ; T-states)
        BIT 7,(IY+1)
        RET
        ORG $2BEC               ; HL E_LINE - 1 (measured on the original: flags kept, 32 T-states)
E_LINE_1: LD HL,($5C59)
        DEC HL
        RET
        ORG $2C88               ; carry set when A is a letter or a digit (measured on the original: its flags for every
ALPHANUM: CALL NUMERIC          ; A and F, its times): a digit back, else on into ALPHA
        CCF
        RET C
        ORG $2C8D               ; carry set when A is a letter, A-Z or a-z (measured on the original: its flags for
ALPHA:  CP 'A'                  ; every A and F; 22 T-states below A, 34 to Z, 50 to `, 61 above)
        CCF
        RET NC
        CP '['
        RET C
        CP 'a'
        CCF
        RET NC
        CP '{'
        RET
        ORG $2D1B               ; NUMERIC: carry reset when A is a digit (measured on the original: its flags, 18 / 33
NUMERIC: CP $30                 ; T-states)
        RET C
        CP $3A
        CCF
        RET
; IM 2 with I in the ROM (0x00-0x3B): the vector word at I * 256 + 0xFF (the bus's FF), as the original's sends the
; interrupt (measured, black box: where an IM 2 interrupt goes for each I; programs point I into the ROM to reach their
; handler in RAM: I 0x23 to C181, I 0x28 to 7E5C, ...). Only the I values programs use (measured over the TOSEC set's
; 43,949 items: 30 below 0x38); the others' bytes are the filler. 0x38-0x3B: FFFF as ZX/FM's code areas keep them; 0x3F
; the font's last byte (0x3C, as the original's) and the screen's first.
; (I 00 and I 01: the keyword table's bytes at 0x00FF and 0x01FF are their vectors, as on the original)
        ORG $0095
; the keywords' table: programs read it as data (the census: 789 titles; PO-MSG's DE 0x0095 too); a leader, then each
; keyword its last character's bit 7 set, RND (0xA5) to COPY (0xFF). The user, 2026-11-30: allowed in ZX/FM's ROM
KEYWORDS: DB '?' | $80
        DC "RND", "INKEY$", "PI", "FN", "POINT", "SCREEN$", "ATTR", "AT", "TAB", "VAL$", "CODE", "VAL", "LEN"
        DC "SIN", "COS", "TAN", "ASN", "ACS", "ATN", "LN", "EXP", "INT", "SQR", "SGN", "ABS", "PEEK", "IN", "USR"
        DC "STR$", "CHR$", "NOT", "BIN", "OR", "AND", "<=", ">=", "<>", "LINE", "THEN", "TO", "STEP", "DEF FN"
        DC "CAT", "FORMAT", "MOVE", "ERASE", "OPEN #", "CLOSE #", "MERGE", "VERIFY", "BEEP", "CIRCLE", "INK"
        DC "PAPER", "FLASH", "BRIGHT", "INVERSE", "OVER", "OUT", "LPRINT", "LLIST", "STOP", "READ", "DATA"
        DC "RESTORE", "NEW", "BORDER", "CONTINUE", "DIM", "REM", "FOR", "GO TO", "GO SUB", "INPUT", "LOAD", "LIST"
        DC "LET", "PAUSE", "NEXT", "POKE", "PRINT", "PLOT", "RUN", "SAVE", "RANDOMIZE", "IF", "CLS", "DRAW", "CLEAR"
        DC "RETURN", "COPY"
        ORG $02FF
        DB $FD,$56            ; (I 02)
        ORG $03FF
        DB $6C,$98            ; (I 03; the run before it ends with 0F: zxos_finish)
        ORG $06FF
        DB $DD,$71            ; (I 06)
        ORG $09FF
        DB $69,$FE            ; (I 09)
        ORG $0AFF
        DB $22,$80            ; (I 0A)
        ORG $0BFF
        DB $08,$E6            ; (I 0B)
        ORG $0FFF
        DB $18,$6D            ; (I 0F)
        ORG $10FF
        DB $10,$CB            ; (I 10)
        ORG $12FF
        DB $01,$CD            ; (I 12)
        ORG $14FF
        DB $69,$64            ; (I 14)
        ORG $15FE               ; a program's channel routine returns here from RST 10 (measured on the original: the word
CHAN_RET: DB $E1               ; 2758 under it into HL, then the other set back (its HL 2758, DE CURCHL + 1, BC as the
        DB $D9,$C9            ; (I 15)  routine left them), to the caller: POP HL, EXX, RET, the bytes the I 15 vector reads)
        ORG $16FF
        DB $70,$C9            ; (I 16)
        ORG $19FF
        DB $22,$5D            ; (I 19)
        ORG $1CFF
        DB $1B,$C3            ; (I 1C)
                                ; (I 1E: 0x1EFF's CD 67 are GOSUB_END's CALL $1E67)
        ORG $20FF
        DB $21,$CD            ; (I 20)
        ORG $21FF
        DB $CD,$82            ; (I 21)
        ORG $23FF
        DB $81,$C1            ; (I 23)
        ORG $25FF
        DB $76,$5C            ; (I 25)
        ORG $28FF
        DB $5C,$7E            ; (I 28)
        ORG $29FF
        DB $2A,$E3            ; (I 29)
        ORG $2BFF
        DB $65,$5C            ; (I 2B)
        ORG $2DFF
        DB $E5,$D9            ; (I 2D)
        ORG $2EFF
        DB $A1,$5C            ; (I 2E)
        ORG $30FF
        DB $30,$EB            ; (I 30)
        ORG $35FF
        DB $24,$DF            ; (I 35)
        ORG $36FF
        DB $03,$86            ; (I 36)
        ORG $37FF
        DB $0F,$A1            ; (I 37)
        ORG $38FF
        DB $FF,$FF            ; (I 38)
        ORG $39FF
        DB $FF,$FF            ; (I 39)
        ORG $3AFF
        DB $FF,$FF            ; (I 3A)
        ORG $3BFF
        DB $FF,$FF            ; (I 3B)
        ORG $1539
; the start's line, read as text from the ROM by programs that print it (measured: a demo prints 28 bytes from 0x1539,
; others print up to the byte with bit 7 set): ZX/FM's own with its version (fw/VERSION: tests/zx/run.sh checks), padded
; with spaces to the original's 28
START_LN: DB '@'                 ; ('@', not the copyright sign)
        DC " ZX/FM v1.0                "
        ORG $2D28
STACK_A: DB $ED,$0F,T_STACK_A
        ORG $2D2B
STACK_BC: DB $ED,$0F,T_STACK_BC
        ORG $2D7F               ; a small integer's sign and value from HL + 1 on (measured on the original): C the
INT_FETCH: INC HL               ; sign byte s, E (low XOR s) - s, D (high + s + that borrow) XOR s, A D with that XOR's
        LD C,(HL)               ; flags, HL on 3; 73 T-states
        INC HL
        LD A,(HL)
        XOR C
        SUB C
        LD E,A
        INC HL
        LD A,(HL)
        ADC A,C
        XOR C
        LD D,A
        RET
        ORG $2DA2
FP_TO_BC: DB $ED,$0F,T_FP_TO_BC

        ORG $33C3               ; a block copy programs enter with HL, DE, BC set (a loader's JP 33C3 with its next
MOVE_ON: LDIR                   ; address pushed): BC bytes from HL to DE, then RET; measured on the original
        RET

; ZX/FM's own code, kept off every address programs enter (the census: specs/rom.md "Entry points"): in the spare part
; 0x3801-0x3BFE, the bytes at 0x38FF-0x3900, 0x39FF-0x3A00, 0x3AFF-0x3B00, 0x3BFF-0x3C00 (and 0x3800) left 0xFF, the IM 2
; vectors programs read there with I 0x37-0x3B
        ORG $3801
BURN_RET: DB $ED,$0F,T_BURN_RET  ; an entry's time still to spend (interrupts as they come), then its RET
        JR BURN_RET
LD_RUN: DB $ED,$0F,T_LD_RUN     ; LD-BYTES (zxload.h): a turn each run of the sound, each timed to its next access
        JR LD_RUN
                                ; a +3DOS call waiting for room for its writes (zxdos.h): again till it is done
DOSW:   DB $ED,$0F,T_DOSW
; the system's own loops (zxos.h returns to them)
MAIN:   HALT                    ; the editor: a key at each interrupt, the line taken at ENTER
        DB $ED,$0F,T_EDITOR
        JR MAIN
WAIT_LP: HALT                   ; a statement waiting a frame (PAUSE, BEEP's length, the tape)
RUN_LP: DB $ED,$0F,T_STMT       ; a statement at a time
        JR RUN_LP
WK_LP:  HALT                    ; WAIT-KEY's frame
        JP WAIT_KEY
                                ; a statement's time spent (the original's, about), interrupts as they are, then RUN_LP
BURN:   DB $ED,$0F,T_BURN
        JR BURN
                                ; a program's own channel routine back from a character BASIC printed through it
OUT_RET: DB $ED,$0F,T_OUT_RET
; the 128's Tape Tester (zxos.h, the 128's menus): the EAR bit's changes counted in HL over 1,100 turns (about a
; frame), then handed over: the marker moved, a key back to the menu
TESTER: LD HL,$0000
        LD DE,1100
        LD C,0                  ; the level last read
TS_LP:  LD A,$FF                ; 7  (no keyboard row)
        IN A,($FE)              ; 11
        AND $40                 ; 7
        CP C                    ; 4
        JR Z,TS_SAME            ; 12 / 7
        LD C,A                  ; 4
        INC HL                  ; 6
TS_SAME: DEC DE                 ; 6
        LD A,D                  ; 4
        OR E                    ; 4
        JR NZ,TS_LP             ; 12  (67 T-states a turn, 72 with a change)
        DB $ED,$0F,T_TESTER
        JR TESTER
; BEEPER's time (zxos.h zo_beep): a turn an edge, each turn timed by zxos.h to come at its edge's T-state
BP_RUN: DB $ED,$0F,T_BEEP_RUN
        JR BP_RUN
        ASSERT $ <= $38FF
        ORG $3901
; PS_RUN: PAUSE's wait (zxos.h hands its entry 0x1F3D over here, its end 0x1F4F to PS_END), written for ZX/FM to the
; original's measured registers, flags and times: BC frames counted down at each interrupt (0: no count), ended by
; the count or a new key (FLAGS bit 5, KEYBOARD's), the key's flag reset at the end
PS_RUN: HALT
        DEC BC
        LD A,B
        OR C
        JR Z,PS_END
        LD A,B
        AND C
        INC A
        JR NZ,PS_KEY
        INC BC                          ; (PAUSE 0: no count)
PS_KEY: BIT 5,(IY+1)
        JR Z,PS_RUN
PS_END: RES 5,(IY+1)
        RET
; PM_RUN: PO-MSG (zxos.h hands its entry 0x0C0A over here), written for ZX/FM to the original's measured output: A the
; message's number in the table at DE (each message ends with its last byte's bit 7 set; a table's first entry is a
; leader, so message A is A + 1 entries in), its characters through RST 10; HL kept, D 0 and E L after it
PM_RUN: PUSH HL
        LD L,A
        INC L
PM_SKIP: LD A,(DE)
        INC DE
        RLA
        JR NC,PM_SKIP
        DEC L
        JR NZ,PM_SKIP
PM_OUT: LD A,(DE)
        AND $7F
        RST $10
        LD A,(DE)
        INC DE
        RLA
        JR NC,PM_OUT
        LD BC,($5C88)                   ; (BC the print position: S_POSN, or S_POSNL on the lower screen)
        BIT 0,(IY+2)
        JR Z,PM_POS
        LD BC,($5C8A)
PM_POS: DEC DE                          ; (A and F as measured: the last character c; '$' or from 'A' on: A 0, F 93;
        LD A,(DE)                       ; else A 2c, F as CP 82 leaves them)
        AND $7F
        CP '$'
        JR Z,PM_LET
        CP $41
        JR NC,PM_LET
        ADD A,A
        CP $82
        JR PM_END
PM_LET: LD A,$80
        CP $82
        LD A,0
PM_END: POP HL
        LD D,0
        LD E,L
        RET
        ASSERT $ <= $39FF               ; (the IM 2 vector bytes at 0x39FF / 0x3A00 kept 0xFF)
        ORG $3A01
; SA_708: 0x0708 (adventure systems' SAVE: IX a header, BC where the data start), written for ZX/FM to the original's
; measured behaviour: the header's type made 3 (CODE) and its start BC; "Start tape, then press any key." on the lower
; screen till a key (BREAK: report D); the header saved, a second's gap, then the header's length of bytes from its
; start; the end as SA-BYTES' (IX past the block, DE FFFF)
SA_708: LD (IX+0),3
        LD (IX+13),C
        LD (IX+14),B
        PUSH IX
        XOR A
        CALL CHAN_OPEN                  ; (stream 0: the lower screen)
        CALL $0D6E                      ; (CLS-LOWER)
        XOR A
        LD DE,$09A1                     ; (the tape's messages: the first)
        CALL $0C0A                      ; (PO-MSG)
        RES 5,(IY+1)
SA7_KEY: CALL $1F54                     ; (BREAK-KEY: carry reset with BREAK down)
        JR NC,SA7_BRK
        BIT 5,(IY+1)
        JR Z,SA7_KEY
        CALL $0D6E
        POP IX
        PUSH IX
        LD DE,17
        XOR A
        CALL SA_BYTES                   ; (the header)
        POP IX
        LD B,2                          ; (the gap: 2 x 65,536 turns of 26 T-states, about a second)
        LD DE,0
SA7_GAP: DEC DE
        LD A,D
        OR E
        JR NZ,SA7_GAP
        DJNZ SA7_GAP
        LD E,(IX+11)
        LD D,(IX+12)
        LD L,(IX+13)
        LD H,(IX+14)
        PUSH HL
        POP IX
        LD A,$FF
        JP SA_BYTES                     ; (the data, and back to the caller from there)
SA7_BRK: POP IX
        RST $08
        DB $0C                          ; (D BREAK - CONT repeats)
        ASSERT $ <= $3AFF               ; (the IM 2 vector bytes at 0x3AFF / 0x3B00 kept 0xFF)
        ORG $3B01
; SA_REAL: SA-BYTES at the tape's own speed (zxos.h hands over here when TAPE LOADS is REAL or REAL+SOUND): A the flag,
; IX where, DE how long. Written for ZX/FM: the pilot (8,063 half-waves of 2,168 T-states before a header, a flag
; below 0x80; 3,223 before data), the syncs (about 665, 735), then the flag, the bytes and their parity, each bit two
; half-waves of about 855 (0) or 1,710 (1) T-states (the second some 40 longer, a byte's last longer still), the
; highest first; MIC and the border turning at each, red and cyan the
; pilot, blue and yellow the data; SPACE stops it (carry reset) where the pilot ends and between the bytes, as the
; original's (measured: BREAK held a second inside a header's pilot does not stop it, at a pilot's end or in the data it
; does). The end through LD_RET (carry set: all of it; IX past the block, DE FFFF). REC takes the block from memory
; where it returns to (zxtape.h).
SA_REAL: DI
        LD HL,8064              ; (a header's pilot: 8,064 edges, the first setting the level)
        CP $80
        JR C,SR_HEAD
        LD HL,3224              ; (a data block's)
SR_HEAD: EX AF,AF'              ; (A' the flag)
        LD C,$0D                ; C: the port's value: cyan, MIC on (the first edge red, MIC off; measured)
SR_PIL: LD A,C                  ; 4   a half-wave of the pilot: 2,168 T-states
        XOR $0F                 ; 7
        LD C,A                  ; 4
        OUT ($FE),A             ; 11
        LD B,162                ; 7
SR_P1:  DJNZ SR_P1              ; 2,101
        NOP                     ; 4
        NOP                     ; 4
        DEC HL                  ; 6
        LD A,H                  ; 4
        OR L                    ; 4
        JR NZ,SR_PIL            ; 12
        LD A,$7F                ; (SPACE, where the pilot ends)
        IN A,($FE)
        RRA
        JR NC,SR_BRK
        LD A,C                  ; the first sync: about 665 T-states
        XOR $0F
        LD C,A
        OUT ($FE),A
        LD B,49
SR_S1:  DJNZ SR_S1
        LD A,C                  ; the second: about 735, to the flag's first bit
        XOR $0F
        LD C,A
        OUT ($FE),A
        XOR $03                 ; (blue and yellow from here, MIC as it goes)
        LD C,A
        LD B,45
SR_S2:  DJNZ SR_S2
        EX AF,AF'
        LD L,A                  ; the flag
        LD H,$00                ; H: the parity
        CALL SR_BYTE
SR_DATA: LD A,D
        OR E
        JR Z,SR_SUM             ; (all the bytes: the parity next)
        LD A,$7F
        IN A,($FE)
        RRA
        JR NC,SR_BRK
        LD L,(IX+0)
        CALL SR_BYTE
        INC IX
        DEC DE
        JR SR_DATA
SR_SUM: LD L,H
        CALL SR_BYTE
        INC IX                  ; (IX one past the block's end, DE FFFF: measured)
        LD DE,$FFFF
        LD A,$F1                ; (A 0, F 51: zero, half carry, carry; measured whatever the block)
        ADD A,$0F
        JP LD_RET
SR_BRK: AND A                   ; (SPACE: carry reset)
        JP LD_RET
; a byte, L, its bits the highest first (a marker bit in at the bottom: the eighth shift leaves L 0), XORed into H
SR_BYTE: LD A,H
        XOR L
        LD H,A
        SCF
        RL L
SR_BIT: LD A,61                 ; (a 0: 856 T-states a half-wave)
        JR NC,SR_B0
        LD A,127                ; (a 1: 1,714)
SR_B0:  PUSH AF
        CALL SR_HALF
        POP AF
        CALL SR_HALF
        SLA L
        JR NZ,SR_BIT
        RET
; a half-wave: MIC and the border turned, then A turns of 13 T-states
SR_HALF: LD B,A
        LD A,C
        XOR $0F
        LD C,A
        OUT ($FE),A
SR_H1:  DJNZ SR_H1
        RET
SR_CODE_END:
        ASSERT $ <= $3BFF
