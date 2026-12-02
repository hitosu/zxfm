# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""tools/zxasm.py's tests: a table of instruction lines and their encodings (the Z80's documented ones, and the
undocumented IXH IXL IYH IYL, SLL, IN F,(C), OUT (C),0 and DDCB copies), the directives and expressions, error cases
that must fail, the command line (the header, --bin, --lst, exit 1 and nothing written). With ZXFM_REFS holding a
reference's opcode lists (fuse/z80/opcodes_*.dat), every opcode they name is assembled from its mnemonic too.
  python3 -I tests/zx/asm_test.py"""
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools", "zxasm.py")
_spec = importlib.util.spec_from_file_location("zxasm", TOOL)
zxasm = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(zxasm)

BASE = 0x8000                           # each case is assembled from here; its bytes are the image from here on

ENCODINGS = [
    # the unprefixed opcodes, in their order
    ("nop", "00"), ("ld bc,0x1234", "01 34 12"), ("ld (bc),a", "02"), ("inc bc", "03"), ("inc b", "04"),
    ("dec b", "05"), ("ld b,0x56", "06 56"), ("rlca", "07"), ("ex af,af'", "08"), ("add hl,bc", "09"),
    ("ld a,(bc)", "0A"), ("dec bc", "0B"), ("inc c", "0C"), ("dec c", "0D"), ("ld c,0x56", "0E 56"), ("rrca", "0F"),
    ("djnz $", "10 FE"), ("ld de,0x1234", "11 34 12"), ("ld (de),a", "12"), ("inc de", "13"), ("inc d", "14"),
    ("dec d", "15"), ("ld d,0x56", "16 56"), ("rla", "17"), ("jr $", "18 FE"), ("add hl,de", "19"),
    ("ld a,(de)", "1A"), ("dec de", "1B"), ("inc e", "1C"), ("dec e", "1D"), ("ld e,0x56", "1E 56"), ("rra", "1F"),
    ("jr nz,$+5", "20 03"), ("ld hl,0x1234", "21 34 12"), ("ld (0x1234),hl", "22 34 12"), ("inc hl", "23"),
    ("inc h", "24"), ("dec h", "25"), ("ld h,0x56", "26 56"), ("daa", "27"), ("jr z,$-3", "28 FB"),
    ("add hl,hl", "29"), ("ld hl,(0x1234)", "2A 34 12"), ("dec hl", "2B"), ("inc l", "2C"), ("dec l", "2D"),
    ("ld l,0x56", "2E 56"), ("cpl", "2F"), ("jr nc,$+0x81", "30 7F"), ("jr $+129", "18 7F"), ("ld sp,0x1234", "31 34 12"),
    ("ld (0x1234),a", "32 34 12"), ("inc sp", "33"), ("inc (hl)", "34"), ("dec (hl)", "35"),
    ("ld (hl),0x56", "36 56"), ("scf", "37"), ("jr c,$-126", "38 80"), ("add hl,sp", "39"),
    ("ld a,(0x1234)", "3A 34 12"), ("dec sp", "3B"), ("inc a", "3C"), ("dec a", "3D"), ("ld a,0x56", "3E 56"),
    ("ccf", "3F"),
    ("ld b,b", "40"), ("ld b,c", "41"), ("ld b,d", "42"), ("ld b,e", "43"), ("ld b,h", "44"), ("ld b,l", "45"),
    ("ld b,(hl)", "46"), ("ld b,a", "47"), ("ld c,b", "48"), ("ld c,c", "49"), ("ld c,d", "4A"), ("ld c,e", "4B"),
    ("ld c,h", "4C"), ("ld c,l", "4D"), ("ld c,(hl)", "4E"), ("ld c,a", "4F"), ("ld d,b", "50"), ("ld d,c", "51"),
    ("ld d,d", "52"), ("ld d,e", "53"), ("ld d,h", "54"), ("ld d,l", "55"), ("ld d,(hl)", "56"), ("ld d,a", "57"),
    ("ld e,b", "58"), ("ld e,c", "59"), ("ld e,d", "5A"), ("ld e,e", "5B"), ("ld e,h", "5C"), ("ld e,l", "5D"),
    ("ld e,(hl)", "5E"), ("ld e,a", "5F"), ("ld h,b", "60"), ("ld h,c", "61"), ("ld h,d", "62"), ("ld h,e", "63"),
    ("ld h,h", "64"), ("ld h,l", "65"), ("ld h,(hl)", "66"), ("ld h,a", "67"), ("ld l,b", "68"), ("ld l,c", "69"),
    ("ld l,d", "6A"), ("ld l,e", "6B"), ("ld l,h", "6C"), ("ld l,l", "6D"), ("ld l,(hl)", "6E"), ("ld l,a", "6F"),
    ("ld (hl),b", "70"), ("ld (hl),c", "71"), ("ld (hl),d", "72"), ("ld (hl),e", "73"), ("ld (hl),h", "74"),
    ("ld (hl),l", "75"), ("halt", "76"), ("ld (hl),a", "77"), ("ld a,b", "78"), ("ld a,c", "79"), ("ld a,d", "7A"),
    ("ld a,e", "7B"), ("ld a,h", "7C"), ("ld a,l", "7D"), ("ld a,(hl)", "7E"), ("ld a,a", "7F"),
    ("add a,b", "80"), ("add a,c", "81"), ("add a,d", "82"), ("add a,e", "83"), ("add a,h", "84"), ("add a,l", "85"),
    ("add a,(hl)", "86"), ("add a,a", "87"), ("adc a,b", "88"), ("adc a,l", "8D"), ("adc a,(hl)", "8E"),
    ("adc a,a", "8F"), ("sub b", "90"), ("sub c", "91"), ("sub a,e", "93"), ("sub (hl)", "96"), ("sub a", "97"),
    ("sbc a,b", "98"), ("sbc a,h", "9C"), ("sbc a,(hl)", "9E"), ("sbc a,a", "9F"), ("and b", "A0"), ("and d", "A2"),
    ("and (hl)", "A6"), ("and a", "A7"), ("xor c", "A9"), ("xor e", "AB"), ("xor (hl)", "AE"), ("xor a", "AF"),
    ("or b", "B0"), ("or l", "B5"), ("or (hl)", "B6"), ("or a", "B7"), ("cp b", "B8"), ("cp h", "BC"),
    ("cp (hl)", "BE"), ("cp a", "BF"),
    ("ret nz", "C0"), ("pop bc", "C1"), ("jp nz,0x1234", "C2 34 12"), ("jp 0x1234", "C3 34 12"),
    ("call nz,0x1234", "C4 34 12"), ("push bc", "C5"), ("add a,0x56", "C6 56"), ("rst 0", "C7"), ("ret z", "C8"),
    ("ret", "C9"), ("jp z,0x1234", "CA 34 12"), ("call z,0x1234", "CC 34 12"), ("call 0x1234", "CD 34 12"),
    ("adc a,0x56", "CE 56"), ("rst 8", "CF"), ("ret nc", "D0"), ("pop de", "D1"), ("jp nc,0x1234", "D2 34 12"),
    ("out (0xFE),a", "D3 FE"), ("call nc,0x1234", "D4 34 12"), ("push de", "D5"), ("sub 0x56", "D6 56"),
    ("rst 10h", "D7"), ("ret c", "D8"), ("exx", "D9"), ("jp c,0x1234", "DA 34 12"), ("in a,(0xFE)", "DB FE"),
    ("call c,0x1234", "DC 34 12"), ("sbc a,0x56", "DE 56"), ("rst 18h", "DF"), ("ret po", "E0"), ("pop hl", "E1"),
    ("jp po,0x1234", "E2 34 12"), ("ex (sp),hl", "E3"), ("call po,0x1234", "E4 34 12"), ("push hl", "E5"),
    ("and 0x56", "E6 56"), ("rst 20h", "E7"), ("ret pe", "E8"), ("jp (hl)", "E9"), ("jp pe,0x1234", "EA 34 12"),
    ("ex de,hl", "EB"), ("call pe,0x1234", "EC 34 12"), ("xor 0x56", "EE 56"), ("rst 28h", "EF"), ("ret p", "F0"),
    ("pop af", "F1"), ("jp p,0x1234", "F2 34 12"), ("di", "F3"), ("call p,0x1234", "F4 34 12"), ("push af", "F5"),
    ("or 0x56", "F6 56"), ("rst 30h", "F7"), ("ret m", "F8"), ("ld sp,hl", "F9"), ("jp m,0x1234", "FA 34 12"),
    ("ei", "FB"), ("call m,0x1234", "FC 34 12"), ("cp 0x56", "FE 56"), ("rst 38h", "FF"), ("rst 0x38", "FF"),
    ("rst 56", "FF"), ("cp -1", "FE FF"), ("and 255", "E6 FF"),
    # CB
    ("rlc b", "CB 00"), ("rlc c", "CB 01"), ("rlc (hl)", "CB 06"), ("rlc a", "CB 07"), ("rrc d", "CB 0A"),
    ("rrc (hl)", "CB 0E"), ("rrc a", "CB 0F"), ("rl b", "CB 10"), ("rl e", "CB 13"), ("rl (hl)", "CB 16"),
    ("rl a", "CB 17"), ("rr c", "CB 19"), ("rr h", "CB 1C"), ("rr (hl)", "CB 1E"), ("rr a", "CB 1F"),
    ("sla b", "CB 20"), ("sla l", "CB 25"), ("sla (hl)", "CB 26"), ("sla a", "CB 27"), ("sra c", "CB 29"),
    ("sra (hl)", "CB 2E"), ("sra a", "CB 2F"), ("sll b", "CB 30"), ("sll (hl)", "CB 36"), ("sl1 a", "CB 37"),
    ("srl d", "CB 3A"), ("srl (hl)", "CB 3E"), ("srl a", "CB 3F"),
    ("bit 0,b", "CB 40"), ("bit 0,(hl)", "CB 46"), ("bit 1,c", "CB 49"), ("bit 2,d", "CB 52"), ("bit 3,e", "CB 5B"),
    ("bit 4,h", "CB 64"), ("bit 5,l", "CB 6D"), ("bit 6,(hl)", "CB 76"), ("bit 7,a", "CB 7F"),
    ("res 0,b", "CB 80"), ("res 1,(hl)", "CB 8E"), ("res 3,a", "CB 9F"), ("res 6,e", "CB B3"),
    ("res 7,(hl)", "CB BE"), ("set 0,b", "CB C0"), ("set 2,(hl)", "CB D6"), ("set 4,d", "CB E2"),
    ("set 5,c", "CB E9"), ("set 7,a", "CB FF"), ("set 1+2,a", "CB DF"),
    # ED
    ("in b,(c)", "ED 40"), ("out (c),b", "ED 41"), ("sbc hl,bc", "ED 42"), ("ld (0x1234),bc", "ED 43 34 12"),
    ("neg", "ED 44"), ("retn", "ED 45"), ("im 0", "ED 46"), ("ld i,a", "ED 47"), ("in c,(c)", "ED 48"),
    ("out (c),c", "ED 49"), ("adc hl,bc", "ED 4A"), ("ld bc,(0x1234)", "ED 4B 34 12"), ("reti", "ED 4D"),
    ("ld r,a", "ED 4F"), ("in d,(c)", "ED 50"), ("out (c),d", "ED 51"), ("sbc hl,de", "ED 52"),
    ("ld (0x1234),de", "ED 53 34 12"), ("im 1", "ED 56"), ("ld a,i", "ED 57"), ("in e,(c)", "ED 58"),
    ("out (c),e", "ED 59"), ("adc hl,de", "ED 5A"), ("ld de,(0x1234)", "ED 5B 34 12"), ("im 2", "ED 5E"),
    ("ld a,r", "ED 5F"), ("in h,(c)", "ED 60"), ("out (c),h", "ED 61"), ("sbc hl,hl", "ED 62"), ("rrd", "ED 67"),
    ("in l,(c)", "ED 68"), ("out (c),l", "ED 69"), ("adc hl,hl", "ED 6A"), ("rld", "ED 6F"), ("in f,(c)", "ED 70"),
    ("in (c)", "ED 70"), ("out (c),0", "ED 71"), ("sbc hl,sp", "ED 72"), ("ld (0x1234),sp", "ED 73 34 12"),
    ("in a,(c)", "ED 78"), ("out (c),a", "ED 79"), ("adc hl,sp", "ED 7A"), ("ld sp,(0x1234)", "ED 7B 34 12"),
    ("ldi", "ED A0"), ("cpi", "ED A1"), ("ini", "ED A2"), ("outi", "ED A3"), ("ldd", "ED A8"), ("cpd", "ED A9"),
    ("ind", "ED AA"), ("outd", "ED AB"), ("ldir", "ED B0"), ("cpir", "ED B1"), ("inir", "ED B2"), ("otir", "ED B3"),
    ("lddr", "ED B8"), ("cpdr", "ED B9"), ("indr", "ED BA"), ("otdr", "ED BB"),
    # DD (IX)
    ("add ix,bc", "DD 09"), ("add ix,de", "DD 19"), ("ld ix,0x1234", "DD 21 34 12"),
    ("ld (0x1234),ix", "DD 22 34 12"), ("inc ix", "DD 23"), ("inc ixh", "DD 24"), ("dec ixh", "DD 25"),
    ("ld ixh,0x56", "DD 26 56"), ("add ix,ix", "DD 29"), ("ld ix,(0x1234)", "DD 2A 34 12"), ("dec ix", "DD 2B"),
    ("inc ixl", "DD 2C"), ("dec ixl", "DD 2D"), ("ld ixl,0x56", "DD 2E 56"), ("inc (ix+5)", "DD 34 05"),
    ("dec (ix-1)", "DD 35 FF"), ("ld (ix+5),0x56", "DD 36 05 56"), ("add ix,sp", "DD 39"),
    ("ld b,ixh", "DD 44"), ("ld b,ixl", "DD 45"), ("ld b,(ix+5)", "DD 46 05"), ("ld c,(ix+5)", "DD 4E 05"),
    ("ld d,(ix+5)", "DD 56 05"), ("ld e,(ix+5)", "DD 5E 05"), ("ld h,(ix+5)", "DD 66 05"),
    ("ld l,(ix+5)", "DD 6E 05"), ("ld a,(ix+5)", "DD 7E 05"), ("ld ixh,b", "DD 60"), ("ld ixh,ixh", "DD 64"),
    ("ld ixh,ixl", "DD 65"), ("ld ixh,a", "DD 67"), ("ld ixl,c", "DD 69"), ("ld ixl,ixh", "DD 6C"),
    ("ld ixl,a", "DD 6F"), ("ld (ix+5),b", "DD 70 05"), ("ld (ix+5),h", "DD 74 05"), ("ld (ix+5),l", "DD 75 05"),
    ("ld (ix+5),a", "DD 77 05"), ("ld a,ixh", "DD 7C"), ("ld a,ixl", "DD 7D"), ("add a,ixh", "DD 84"),
    ("add a,(ix+5)", "DD 86 05"), ("adc a,ixl", "DD 8D"), ("adc a,(ix+5)", "DD 8E 05"), ("sub ixh", "DD 94"),
    ("sub (ix+5)", "DD 96 05"), ("sbc a,ixl", "DD 9D"), ("sbc a,(ix+5)", "DD 9E 05"), ("and ixh", "DD A4"),
    ("and (ix+5)", "DD A6 05"), ("xor ixl", "DD AD"), ("xor (ix+5)", "DD AE 05"), ("or ixh", "DD B4"),
    ("or (ix+5)", "DD B6 05"), ("cp ixl", "DD BD"), ("cp (ix+5)", "DD BE 05"), ("pop ix", "DD E1"),
    ("ex (sp),ix", "DD E3"), ("push ix", "DD E5"), ("jp (ix)", "DD E9"), ("ld sp,ix", "DD F9"),
    # FD (IY)
    ("add iy,bc", "FD 09"), ("add iy,iy", "FD 29"), ("add iy,sp", "FD 39"), ("ld iy,0x1234", "FD 21 34 12"),
    ("ld (0x1234),iy", "FD 22 34 12"), ("ld iy,(0x1234)", "FD 2A 34 12"), ("inc iy", "FD 23"), ("dec iy", "FD 2B"),
    ("inc iyh", "FD 24"), ("dec iyl", "FD 2D"), ("ld iyl,0x56", "FD 2E 56"), ("inc (iy+5)", "FD 34 05"),
    ("ld (iy-128),0xFF", "FD 36 80 FF"), ("ld a,(iy+127)", "FD 7E 7F"), ("ld (iy+0),a", "FD 77 00"),
    ("ld a,(iy)", "FD 7E 00"), ("add a,(iy+5)", "FD 86 05"), ("cp (iy-5)", "FD BE FB"), ("ld iyh,iyl", "FD 65"),
    ("ld b,iyh", "FD 44"), ("ld iyl,e", "FD 6B"), ("pop iy", "FD E1"), ("push iy", "FD E5"),
    ("ex (sp),iy", "FD E3"), ("jp (iy)", "FD E9"), ("ld sp,iy", "FD F9"),
    # DD CB / FD CB
    ("rlc (ix+5)", "DD CB 05 06"), ("rrc (ix+5)", "DD CB 05 0E"), ("rl (ix+5)", "DD CB 05 16"),
    ("rr (ix+5)", "DD CB 05 1E"), ("sla (ix+5)", "DD CB 05 26"), ("sra (ix+5)", "DD CB 05 2E"),
    ("sll (ix+5)", "DD CB 05 36"), ("srl (ix+5)", "DD CB 05 3E"), ("bit 0,(ix+5)", "DD CB 05 46"),
    ("bit 7,(ix+5)", "DD CB 05 7E"), ("res 0,(ix+5)", "DD CB 05 86"), ("res 7,(ix-1)", "DD CB FF BE"),
    ("set 0,(ix+5)", "DD CB 05 C6"), ("set 7,(ix+5)", "DD CB 05 FE"), ("rlc (iy+5)", "FD CB 05 06"),
    ("bit 3,(iy+0x7F)", "FD CB 7F 5E"), ("set 1,(iy-128)", "FD CB 80 CE"), ("res 4,(iy)", "FD CB 00 A6"),
    ("rlc (ix+5),b", "DD CB 05 00"), ("srl (iy+5),a", "FD CB 05 3F"), ("set 0,(ix+5),c", "DD CB 05 C1"),
    ("res 7,(iy-2),a", "FD CB FE BF"),
    # spelling: case, spaces, comments, other forms
    ("LD A,B", "78"), ("Ld a , b", "78"), ("ld a,( IX + 5 )", "DD 7E 05"), ("ld a,(ix+2*3-1)", "DD 7E 05"),
    ("ld a,( ix - 3 )", "DD 7E FD"), ("ex af,af", "08"), ("jp hl", "E9"), ("jp ix", "DD E9"), ("ex hl,de", "EB"),
    ("ex hl,(sp)", "E3"), ("add b", "80"), ("cp a,0x10", "FE 10"), ("ld a,b ; it's a comment", "78"),
    ("ld a,';'", "3E 3B"), ("EX AF, AF' ; swap", "08"), ("ld a,(0x12)+1", "3E 13"), ("ld hl,(1+2)*3", "21 09 00"),
    ("ld a,(0x34)", "3A 34 00"), ("ld (ix),0", "DD 36 00 00"), ("jp $", "C3 00 80"), ("ld hl,$+3", "21 03 80"),
    # data
    ("db 1,2,3", "01 02 03"), ("db -1, 255, -128", "FF FF 80"), ("db 0x1F, 0X1f, $1F, 1Fh, 01FH", "1F 1F 1F 1F 1F"),
    ("db %101, 0b101, 101b, 5", "05 05 05 05"), ("db 'A', \"B\", 'A'+1", "41 42 42"),
    ("db \"AB\\\"C\\\\\", 0", "41 42 22 43 5C 00"), ("db \"\\n\\r\\t\\0\\x7F\\xff\"", "0A 0D 09 00 7F FF"),
    ("db 'it\\'s'", "69 74 27 73"), ("db \"a;b,c\"", "61 3B 62 2C 63"), ("defb 7", "07"), ("byte 8", "08"),
    ("defm \"hi\"", "68 69"), ("dc \"ABC\"", "41 42 C3"), ("dc \"A\",\"BC\",1", "C1 42 C3 01"),
    ("dw 0x1234, 1, -1", "34 12 01 00 FF FF"), ("defw 0xBEEF", "EF BE"), ("word 2", "02 00"), ("dw $", "00 80"),
    ("db $&0xFF, $>>8", "00 80"), ("ds 3", "00 00 00"), ("ds 2,0xE5", "E5 E5"), ("defs 1,-1", "FF"),
    # expressions
    ("db 7/2, -7/2, 7%3, -7%3, 1<<4, 0x80>>3", "03 FD 01 FF 10 10"),
    ("db 2+3*4, (2+3)*4, 10-2-3, ~0&0xFF, -(-5), 0x0F|0x30, 0x3C&0x0F, 0x55^0xFF", "0E 14 05 FF 05 3F 0C AA"),
    ("db 1==1, 1!=1, 2<3, 3<=2, 3>2, 2>=3, 1&&0, 1||0, !0, !7", "01 00 01 00 01 00 00 01 01 00"),
    ("db low(0x1234), high(0x1234), LOW(-1), HIGH($)", "34 12 FF 80"), ("db 1+2<<1, 6&3==3", "06 00"),
    ("db 0FFh-0Ah, 0BEh, 0b1h", "F5 BE B1"),
    # labels, scopes, forward references, directives
    ("start: nop\n jp start", "00 C3 00 80"), ("loop djnz loop", "10 FE"), (" jr fwd\n nop\nfwd: nop", "18 01 00 00"),
    (".l: jr .l", "18 FE"), ("a1:\n.x nop\nb1:\n.x nop\n jp a1.x\n jp b1.x\n jp .x", "00 00 C3 00 80 C3 01 80 C3 01 80"),
    ("n equ 5\n ld a,n", "3E 05"), ("n = 0x10 + k\nk: equ 2\n ld a,n", "3E 12"), (" ld a,later\nlater equ 7", "3E 07"),
    (" ld hl,there\n nop\nthere:", "21 04 80 00"), ("Top: nop\ntop: nop\n jp Top\n jp top", "00 00 C3 00 80 C3 01 80"),
    ("x: equ $\n dw x", "00 80"), (" org 0x8002\n jr 0x8000", "FF FF 18 FC"),
    (" align 4\n nop\n align 4\n db 1", "00 FF FF FF 01"), (" nop\n align 4,0\n db 1", "00 00 00 00 01"),
    (" nop\n align 2\n here: db low(here)", "00 FF 02"),
    (" if 1\n nop\n else\n halt\n endif", "00"), (" if 0\n nop\n else\n halt\n endif", "76"),
    (" if 0\n if 1\n nop\n endif\n else\n halt\n endif", "76"), (" if 2>1\n nop\n endif", "00"),
    ("x equ 1\n ifdef x\n nop\n endif\n ifndef y\n halt\n endif", "00 76"),
    (" if 0\n this is not assembled at all\n endif\n nop", "00"),
    (" assert 1\n nop", "00"), (" assert $ == 0x8000, \"at the start\"\n nop", "00"),
    (" nop\n end\n halt", "00"), ("\tld\ta,1\t; tabs", "3E 01"), (" ld a,1\r\n ld b,2\r\n", "3E 01 06 02"),
]

ERRORS = [
    (" foo a", "not an instruction"), (" ld a,(hl", "register"), (" ld b,(1+2)", "not a Z80 instruction"),
    (" ld (hl),(hl)", "not a Z80"), (" ld ixh,h", "not a Z80"), (" ld ixh,iyl", "not a Z80"),
    (" ld (ix+1),ixh", "not a Z80"), (" ld hl,(ix+1)", "not a Z80"), (" ld ixl,(hl)", "not a Z80"),
    (" add ix,hl", "not a Z80"), (" add iy,ix", "not a Z80"), (" adc ix,bc", "not a Z80"), (" sub hl,bc", "not a Z80"),
    (" jr po,$", "not a Z80"), (" jr $+200", "JR out of range"), (" jr $-127", "JR out of range"),
    (" jr $+130", "JR out of range"), (" djnz $+130", "DJNZ out of range"), (" ld a,(ix+128)", "(IX+d) out of range"),
    (" ld a,(iy-129)", "(IX+d) out of range"), (" set 1,(ix+200)", "(IX+d) out of range"),
    (" ld a,256", "does not fit a byte"), (" ld a,-129", "does not fit a byte"), (" ld bc,0x10000", "fit a word"),
    (" ld bc,-32769", "fit a word"), (" db 300", "fit a byte"), (" dw 70000", "fit a word"), (" rst 7", "RST"),
    (" rst 0x40", "RST"), (" im 3", "IM"), (" bit 8,a", "bit 8"), (" set -1,b", "bit -1"), (" out (c),1", "only 0"),
    (" ex de,bc", "not a Z80"), (" push ixh", "not a Z80"), (" pop sp", "not a Z80"), (" in b,(0xFE)", "not a Z80"),
    (" out (0xFE),b", "not a Z80"), (" rlc ixh", "not a Z80"), (" bit 0,(ix+1),b", "not a Z80"),
    (" rlc (hl),b", "not a Z80"), (" ld a,i,r", "not a Z80"), (" nop a", "no operands"), (" ret q", "not a Z80"),
    (" jp (bc)", "not a Z80"), (" jp z", "not a Z80"), (" call nz", "not a Z80"), (" ld (0x1234),i", "not a Z80"),
    (" ld a,undefined_label", "undefined label 'undefined_label'"), (" jp .nowhere", "undefined label '.nowhere'"),
    ("x: nop\nx: nop", "already defined"), ("x equ 1\nx equ 2", "already defined"), ("x equ 1\nx: nop", "already"),
    ("x equ y\ny equ x", "circle"), (" org 0x8000\n nop\n org 0x8000\n halt", "written twice"),
    (" ds later\nlater: nop", "not known here"), (" org later\nlater:", "not known here"),
    (" if later\n endif\nlater:", "not known here"), (" endif", "ENDIF without IF"), (" if 1\n nop", "IF without ENDIF"),
    (" else", "ELSE without IF"), (" if 1\n else\n else\n endif", "second ELSE"), (" assert 0", "ASSERT failed: 0"),
    (" assert 1 == 2, \"one is not two\"", "ASSERT failed: one is not two"), (" db \"abc", "not closed"),
    (" db \"\u00e9\"", "only printable ASCII"), (" db", "takes values"), (" dc \"\"", "empty string"),
    (" ld a,1 2", "after an expression"), (" ld a,1+", "missing"), (" ld a,1/0", "division by zero"),
    (" ld a,12ab", "bad number"), ("b: nop", "register's name"), (" incbin \"/nonexistent/file\"", "cannot read"),
    (" include \"nofile.asm\"", "no file"), (" org 0xFFFF\n dw 1", "past 0xFFFF"), (" org 0x10000", "outside"),
    (" ld a,(ix+)", "missing"), (" db 1,,2", "missing"), (" ld a,'ab'", "only one character"), (" ld a,\\x", "'\\'"),
    ("foo.bar: nop", "a label is a name"), (" ld a,b,", "missing"), (" ds -1", "outside"), (" align 0", "outside"),
    (" ld a,low(1", "')' is missing"), (" ld a,1<<99", "shift"), (" ld a,\"\\q\"", "unknown escape"),
]


def run(text):
    """The bytes from BASE on of a case assembled after ' org BASE' (a mnemonic at column 0 is an instruction)."""
    return zxasm.assemble("<case>", f" org 0x{BASE:04X}\n{text}\n").image()[BASE:]


def main():
    fails = []
    for text, want in ENCODINGS:
        try:
            got = run(text).hex(" ").upper()
        except zxasm.AsmFailed as e:
            got = "FAILED: " + " / ".join(e.errors)
        if got != want:
            fails.append(f"{text!r}: {got}, not {want}")
    errors_ok = 0
    for text, why in ERRORS:
        try:
            run(text)
            fails.append(f"{text!r}: assembled, should have failed ({why})")
        except zxasm.AsmFailed as e:
            msg = "\n".join(e.errors)
            if why not in msg:
                fails.append(f"{text!r}: failed, but not with {why!r}: {msg}")
            elif not re.search(r"^<case>:\d+: ", msg, re.M):
                fails.append(f"{text!r}: the error names no line: {msg}")
            else:
                errors_ok += 1
    fails += files_and_command_line()
    ref = reference(fails)
    for f in fails:
        print("FAILED", f)
    print(f"assembler: {len(ENCODINGS)} encodings ok" if not fails else f"assembler: {len(fails)} FAILED")
    print(f"assembler: {errors_ok} error cases caught")
    print(f"assembler: {ref}")
    return 1 if fails else 0


def files_and_command_line():
    """INCBIN, INCLUDE, the image's size and fill, the header's names; the command line: its files, exit 1."""
    fails = []
    with tempfile.TemporaryDirectory() as d:
        def put(name, data):
            with open(os.path.join(d, name), "wb" if isinstance(data, bytes) else "w") as f:
                f.write(data)
        put("data.bin", bytes(range(10)))
        put("part.asm", "part_start: db 0xAA\n.local: db 0xBB\n")
        os.mkdir(os.path.join(d, "sub"))
        put("sub/deep.asm", " incbin \"../data.bin\",8\n")
        put("main.asm", "\n".join([
            "; a test source",
            "        org 0x10",
            "first:  incbin \"data.bin\"",
            "        incbin \"data.bin\",2,3",
            "        include \"part.asm\"",
            "        include \"sub/deep.asm\"",
            "my_label: nop",
            ".hidden: nop",
            "CONST   equ 0x1234",
            "neg_one equ -1",
            "        org 0x40",
            "last:   db LOW(CONST)",
            ""]))
        try:
            asm = zxasm.assemble(os.path.join(d, "main.asm"))
            img = asm.image()
            want = bytes([0xFF] * 0x10) + bytes(range(10)) + bytes([2, 3, 4, 0xAA, 0xBB, 8, 9, 0, 0])
            if img[:len(want)] != want or len(img) != 0x41 or img[0x40] != 0x34 or set(img[len(want):0x40]) != {0xFF}:
                fails.append(f"files: the image {img.hex(' ')}")
            names = [(c, v) for _, c, v in asm.exports()]
            if names != [("FIRST", 0x10), ("PART_START", 0x1D), ("MY_LABEL", 0x21), ("CONST", 0x1234),
                         ("NEG_ONE", -1), ("LAST", 0x40)]:
                fails.append(f"files: the exported names {names}")
            img = asm.image(0x80, 0x00)
            if len(img) != 0x80 or img[0] != 0 or img[0x7F] != 0 or img[0x11] != 1:
                fails.append("files: --size / --fill")
        except zxasm.AsmFailed as e:
            fails.append("files: " + " / ".join(e.errors))
        for src, use, why in (("org 0x10\n nop", lambda a: a.image(4), "past the image's 4 bytes"),
                              ("abc: nop\nABC: nop", lambda a: a.exports(), "the same name"),
                              ("x equ 1", lambda a: a.image(), "nothing assembled")):
            try:
                use(zxasm.assemble("<case>", src + "\n"))
                fails.append(f"{src!r}: should have failed")
            except zxasm.AsmFailed as e:
                if why not in "\n".join(e.errors):
                    fails.append(f"{src!r}: not {why!r}: {e.errors}")
        # the command line
        put("cli.asm", "start: ld a,1\n jp start\nTHE_END:\nval equ 0x2345\n")
        out = os.path.join(d, "out.h")
        r = subprocess.run([sys.executable, "-I", TOOL, os.path.join(d, "cli.asm"), out, "--bin",
                            os.path.join(d, "out.bin"), "--lst", os.path.join(d, "out.lst"), "--name", "test_rom",
                            "--prefix", "T_", "--size", "16", "--fill", "0xEE"], capture_output=True, text=True)
        want_h = ("/* SPDX-License-Identifier: GPL-3.0-only\n * Copyright (C) 2026 Vasily Kazantsev */\n"
                  "/* generated by tools/zxasm.py from cli.asm: do not edit */\n"
                  "static const uint8_t test_rom[16] = {\n"
                  "    0x3E, 0x01, 0xC3, 0x00, 0x00, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE,\n"
                  "};\n#define T_START 0x0000u\n#define T_THE_END 0x0005u\n#define T_VAL 0x2345u\n")
        if r.returncode != 0:
            fails.append(f"command line: exit {r.returncode}: {r.stderr}")
        else:
            with open(out) as f:
                h = f.read()
            with open(os.path.join(d, "out.bin"), "rb") as f:
                b = f.read()
            with open(os.path.join(d, "out.lst")) as f:
                lst = f.read()
            if h != want_h:
                fails.append(f"command line: the header\n{h}")
            if b != bytes.fromhex("3E01C30000") + b"\xEE" * 11:
                fails.append(f"command line: --bin {b.hex()}")
            if "0000  3E 01        start: ld a,1" not in lst or "0002  C3 00 00" not in lst:
                fails.append(f"command line: --lst\n{lst}")
        put("bad.asm", " nop\n ld a,300\n jr nowhere\n")
        out2 = os.path.join(d, "bad.h")
        r = subprocess.run([sys.executable, "-I", TOOL, os.path.join(d, "bad.asm"), out2, "--bin",
                            os.path.join(d, "bad.bin")], capture_output=True, text=True)
        if r.returncode != 1 or os.path.exists(out2) or os.path.exists(os.path.join(d, "bad.bin")):
            fails.append(f"command line: a bad source: exit {r.returncode}, files {os.listdir(d)}")
        elif "bad.asm:2: 300 does not fit a byte\n    ld a,300" not in r.stderr or \
                "bad.asm:3: undefined label 'nowhere'" not in r.stderr or "2 errors, nothing written" not in r.stderr:
            fails.append(f"command line: a bad source's errors:\n{r.stderr}")
        r = subprocess.run([sys.executable, "-I", TOOL, os.path.join(d, "cli.asm"), out2, "-D", "X=3"],
                           capture_output=True, text=True)
        if r.returncode != 0 or "static const uint8_t bad[" not in open(out2).read() or "BAD_START" not in \
                open(out2).read():
            fails.append(f"command line: the default name and prefix: {r.stderr}")
        put("def.asm", " if X == 3 && Y\n nop\n endif\n")
        r = subprocess.run([sys.executable, "-I", TOOL, os.path.join(d, "def.asm"), out2, "-D", "X=3", "-D", "Y"],
                           capture_output=True, text=True)
        if r.returncode != 0 or "0x00," not in open(out2).read():
            fails.append(f"command line: -D: {r.stderr}")
    return fails


# ---- a reference's opcode lists: every opcode they name, assembled from its mnemonic ----

def reference(fails):
    refs = os.environ.get("ZXFM_REFS", "")
    d = os.path.join(refs, "fuse", "z80")
    names = ["opcodes_base.dat", "opcodes_cb.dat", "opcodes_ed.dat", "opcodes_ddfd.dat", "opcodes_ddfdcb.dat"]
    if not refs or not all(os.path.isfile(os.path.join(d, n)) for n in names):
        return "reference opcode lists: skipped (no $ZXFM_REFS/fuse/z80/opcodes_*.dat)"
    want = {}                           # a line of ours: the encodings it may have (a group shares a mnemonic)
    for n in names:
        for pfx, reg in ([(0xDD, "IX"), (0xFD, "IY")] if "ddfd" in n else [(None, None)]):
            group = []
            with open(os.path.join(d, n)) as f:
                for ln in f:
                    m = re.match(r"0x([0-9a-f]{2})(?:\s+(.*\S))?\s*$", ln)
                    if not m:
                        continue
                    group.append(int(m.group(1), 16))
                    if not m.group(2):
                        continue
                    text, ops = m.group(2), group
                    group = []
                    line = translate(text, reg)
                    if line is None:
                        continue
                    for op in ops:
                        b = expected(n, pfx, op, text)
                        want.setdefault(line, set()).add(b)
    ok = 0
    for line, encs in want.items():
        try:
            got = run(line)
        except zxasm.AsmFailed as e:
            fails.append(f"reference {line!r}: {' / '.join(e.errors)}")
            continue
        if got not in encs:
            fails.append(f"reference {line!r}: {got.hex(' ')}, not one of {[e.hex(' ') for e in encs]}")
        else:
            ok += 1
    return f"reference opcode lists: {ok} mnemonics ok ({sum(len(e) for e in want.values())} opcodes)"


def translate(text, reg):
    if text.startswith("shift") or text == "slttrap" or "/" in text:
        return None
    m = re.match(r"LD ([A-Z]),((?:RLC|RRC|RL|RR|SLA|SRA|SLL|SRL|SET|RES) .*)$", text)
    if m:
        text = f"{m.group(2)},{m.group(1)}"
    if reg:
        text = text.replace("REGISTERH", reg + "H").replace("REGISTERL", reg + "L").replace("REGISTER", reg)
    text = re.sub(r"\bnnnn\b", "0x1234", text)
    text = re.sub(r"\bnn\b", "0x56", text)
    text = re.sub(r"\bdd\b", "0x05", text)
    text = re.sub(r"\boffset\b", "$+0x14", text)
    text = re.sub(r"^RST ([0-9A-F]+)$", lambda m: f"RST 0x{m.group(1)}", text)
    return text


def expected(name, pfx, op, text):
    b = []
    if "ddfdcb" in name:
        return bytes([pfx, 0xCB, 0x05, op])
    if pfx:
        b.append(pfx)
    elif "_cb" in name:
        b.append(0xCB)
    elif "_ed" in name:
        b.append(0xED)
    b.append(op)
    if re.search(r"\bdd\b", text):
        b.append(0x05)
    if re.search(r"\bnn\b", text):
        b.append(0x56)
    if re.search(r"\bnnnn\b", text):
        b += [0x34, 0x12]
    if re.search(r"\boffset\b", text):
        b.append(0x12)
    return bytes(b)


if __name__ == "__main__":
    sys.exit(main())
