; SPDX-License-Identifier: GPL-3.0-only
; Copyright (C) 2026 Vasily Kazantsev
; asm_run.asm: tools/zxasm.py's run test (asm_host.c). Each routine works an instruction group and leaves what it
; computed in memory (r_...), where asm_host.c finds it by the header's #defines and checks it against the same work
; done in C. Runs from 0x0000 on a flat 64 KB (all of it RAM), an interrupt at each frame's start; DI and HALT at its
; end (done).

VEC_I   equ HIGH(im2_vec)               ; IM 2's page: a name defined further down
N_SORT  = sort_end - sort_in

        org 0x0000
        di
        jp start

        org 0x0008
        jp rst08

        org 0x0010
        jp rst10

        org 0x0038
        jp isr1

        org 0x0100
start:  ld sp,0
        call t_regs
        call t_sum
        call t_mul
        call t_div
        call t_crc
        call t_sort
        call t_block
        call t_rot
        call t_bit
        call t_alu
        call t_bcd
        call t_stack
        call t_cc
        call t_io
        call t_ixh
        call t_ind
        call t_ld16
        call t_misc
        call t_int
        di
done:   halt

; ---- 8-bit loads between the registers and (HL) ----
t_regs: ld b,0x11
        ld c,0x22
        ld d,0x33
        ld e,0x44
        ld h,0x55
        ld l,0x66
        ld a,0x77
        ld b,c
        ld c,d
        ld d,e
        ld e,h
        ld h,l
        ld l,a
        ld a,b
        ld (r_regs),bc
        ld (r_regs+2),de
        ld (r_regs+4),hl
        ld (r_regs+6),a
        ld hl,r_regs+7
        ld (hl),b
        inc hl
        ld (hl),c
        inc hl
        ld (hl),d
        inc hl
        ld (hl),e
        inc hl
        ld (hl),a
        inc hl
        ld (hl),h
        inc hl
        ld (hl),l
        ld hl,r_regs+7
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (r_regs+14),de
        ld hl,r_regs+9
        ld a,(hl)
        ld b,(hl)
        ld c,(hl)
        add a,b
        add a,c
        ld (r_regs+16),a
        ld l,(hl)
        ld (r_regs+17),hl
        ld hl,r_regs+10
        ld h,(hl)
        ld (r_regs+19),hl
        ret

; ---- a 16-bit sum: ADD HL,DE, INC DE, DJNZ ----
t_sum:  ld hl,0
        ld de,1000
        ld b,200
.l:     add hl,de
        inc de
        djnz .l
        ld (r_sum),hl
        ret

; ---- 8 x 8 bits by shifts and adds ----
t_mul:  ld ix,mul_in
        ld iy,r_mul
        ld c,8
.t:     ld h,(ix+0)
        ld e,(ix+1)
        push bc
        call mul8
        pop bc
        ld (iy+0),l
        ld (iy+1),h
        inc ix
        inc ix
        inc iy
        inc iy
        dec c
        jr nz,.t
        ret
mul8:   ld d,0                          ; HL = H * E
        ld l,d
        ld b,8
.l:     add hl,hl
        jr nc,.n
        add hl,de
.n:     djnz .l
        ret
mul_in: db 0,0, 1,1, 255,255, 17,15, 200,3, 13,250, 128,2, 99,101

; ---- 16 / 8 bits by shifts and subtractions ----
t_div:  ld ix,div_in
        ld iy,r_div
        ld b,6
.t:     push bc
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+2)
        call div16
        ld (iy+0),l
        ld (iy+1),h
        ld (iy+2),a
        ld de,3
        add ix,de
        add iy,de
        pop bc
        djnz .t
        ret
div16:  xor a                           ; HL = HL / C, A = the remainder
        ld b,16
.l:     add hl,hl
        rla
        jr c,.o
        cp c
        jr c,.n
.o:     sub c
        inc l
.n:     djnz .l
        ret
div_in: dw 1000
        db 7
        dw 65535
        db 255
        dw 12345
        db 1
        dw 0
        db 9
        dw 54321
        db 200
        dw 40000
        db 129

; ---- CRC-16 (0x1021, from 0xFFFF) of 64 bytes made by x = x * 5 + 0x17 ----
t_crc:  ld hl,r_crcbuf
        ld b,64
        ld a,0x31
.g:     ld (hl),a
        ld c,a
        add a,a
        add a,a
        add a,c
        add a,0x17
        inc hl
        djnz .g
        ld hl,r_crcbuf
        ld b,64
        ld de,0xFFFF
.byte:  ld a,(hl)
        xor d
        ld d,a
        push bc
        ld b,8
.bit:   sla e
        rl d
        jr nc,.nx
        ld a,d
        xor 0x10
        ld d,a
        ld a,e
        xor 0x21
        ld e,a
.nx:    djnz .bit
        pop bc
        inc hl
        djnz .byte
        ld (r_crc),de
        ret

; ---- a bubble sort: LDIR, CP (HL), JR C / Z ----
t_sort: ld hl,sort_in
        ld de,r_sort
        ld bc,N_SORT
        ldir
.pass:  ld hl,r_sort
        ld b,N_SORT-1
        ld c,0
.cmp:   ld a,(hl)
        inc hl
        cp (hl)
        jr c,.ok
        jr z,.ok
        ld d,(hl)
        ld (hl),a
        dec hl
        ld (hl),d
        inc hl
        inc c
.ok:    djnz .cmp
        ld a,c
        or a
        jr nz,.pass
        ret
sort_in: db 0x5A, 3, 0xFF, 0, 0x80, 0x7F, 17, 17, 200, 1, 99, 0x42, 0xC3, 8, 250, 64
sort_end:

; ---- the block instructions ----
t_block: ld hl,blk_in
        ld de,r_blk
        ld bc,10
        ldir
        ld hl,r_blk+7
        ld de,r_blk+9
        ld bc,8
        lddr                            ; up by 2 over itself: A B A B C D E F G H
        ld hl,blk_in
        ld bc,10
        ld a,'E'
        cpir
        ld (r_cpir),hl
        ld (r_cpir+2),bc
        push af
        pop de
        ld a,e
        and 0x44
        ld (r_cpir+4),a
        ld hl,blk_in+9
        ld bc,10
        ld a,'B'
        cpdr
        ld (r_cpir+5),hl
        ld (r_cpir+7),bc
        ld hl,blk_in
        ld bc,10
        ld a,'Z'
        cpir                            ; not found
        ld (r_cpir+9),hl
        push af
        pop de
        ld a,e
        and 0x44
        ld (r_cpir+11),a
        ld hl,blk_in+2
        ld de,r_ldi
        ld bc,3
        ldi
        ldi
        ld hl,blk_in+9
        ld de,r_ldi+3
        ldd
        ld (r_ldi+4),bc
        ld hl,blk_in
        ld bc,2
        ld a,'B'
        cpi
        cpi
        ld (r_ldi+6),bc
        ld hl,blk_in+1
        ld bc,2
        ld a,'A'
        cpd
        cpd
        ld (r_ldi+8),hl
        ret
blk_in: db "ABCDEFGHIJ"

; ---- rotates and shifts: each on a register, its carry into E; then on (HL), (IX+d), RLD, RRD ----
t_rot:  ld ix,rot_in
        ld iy,r_rot
        ld c,8
.v:     ld e,0
        ld b,(ix+0)
        rlc b
        rl e
        ld (iy+0),b
        ld b,(ix+0)
        rrc b
        rl e
        ld (iy+1),b
        ld d,(ix+0)
        scf
        rl d
        rl e
        ld (iy+2),d
        ld d,(ix+0)
        scf
        rr d
        rl e
        ld (iy+3),d
        ld h,(ix+0)
        sla h
        rl e
        ld (iy+4),h
        ld l,(ix+0)
        sra l
        rl e
        ld (iy+5),l
        ld a,(ix+0)
        sll a
        rl e
        ld (iy+6),a
        ld a,(ix+0)
        srl a
        rl e
        ld (iy+7),a
        ld (iy+8),e
        ld e,0
        ld a,(ix+0)
        rlca
        rl e
        ld (iy+9),a
        ld a,(ix+0)
        rrca
        rl e
        ld (iy+10),a
        ld a,(ix+0)
        or a
        rla
        rl e
        ld (iy+11),a
        ld a,(ix+0)
        scf
        rra
        rl e
        ld (iy+12),a
        ld (iy+13),e
        ld de,14
        add iy,de
        inc ix
        dec c
        jp nz,.v
        ld hl,r_rotm
        ld (hl),0x81
        rlc (hl)
        inc hl
        ld (hl),0x81
        rrc (hl)
        inc hl
        ld (hl),0x40
        or a
        rl (hl)
        inc hl
        ld (hl),0x02
        scf
        rr (hl)
        ld ix,r_rotm+4
        ld (ix+0),0x81
        sla (ix+0)
        ld (ix+1),0x81
        sra (ix+1)
        ld (ix+2),0x81
        sll (ix+2)
        ld (ix+3),0x81
        srl (ix+3)
        ld (ix+4),0x0F
        rlc (ix+4),b                    ; the result into B too
        ld (ix+5),b
        ld iy,r_rotm+16
        ld (iy-6),0x34
        ld hl,r_rotm+10
        ld a,0x12
        rld
        ld (iy-5),a
        ld (iy-4),0x34
        inc hl
        inc hl
        ld a,0x12
        rrd
        ld (iy-3),a
        ret
rot_in: db 0x00, 0x01, 0x80, 0x81, 0x5A, 0xA5, 0xFF, 0x7E

; ---- BIT, SET, RES on registers, (HL), (IX+d), (IY+d) ----
t_bit:  xor a
        ld b,0xFF
        set 0,a
        set 7,a
        set 3,a
        res 0,b
        res 7,b
        res 4,b
        ld (r_bit),a
        ld a,b
        ld (r_bit+1),a
        ld c,0x5A                       ; C's bits read by BIT and rebuilt in E
        ld e,0
        bit 0,c
        jr z,$+4
        set 0,e
        bit 1,c
        jr z,$+4
        set 1,e
        bit 2,c
        jr z,$+4
        set 2,e
        bit 3,c
        jr z,$+4
        set 3,e
        bit 4,c
        jr z,$+4
        set 4,e
        bit 5,c
        jr z,$+4
        set 5,e
        bit 6,c
        jr z,$+4
        set 6,e
        bit 7,c
        jr z,$+4
        set 7,e
        ld a,e
        ld (r_bit+2),a
        ld hl,bit_in                    ; (HL) into D
        ld d,0
        bit 0,(hl)
        jr z,$+4
        set 0,d
        bit 1,(hl)
        jr z,$+4
        set 1,d
        bit 2,(hl)
        jr z,$+4
        set 2,d
        bit 3,(hl)
        jr z,$+4
        set 3,d
        bit 4,(hl)
        jr z,$+4
        set 4,d
        bit 5,(hl)
        jr z,$+4
        set 5,d
        bit 6,(hl)
        jr z,$+4
        set 6,d
        bit 7,(hl)
        jr z,$+4
        set 7,d
        ld a,d
        ld (r_bit+3),a
        ld ix,bit_in-2                  ; (IX+2) into (IY-4)
        ld iy,r_bit+8
        ld (iy-4),0
        bit 0,(ix+2)
        jr z,$+6
        set 0,(iy-4)
        bit 1,(ix+2)
        jr z,$+6
        set 1,(iy-4)
        bit 2,(ix+2)
        jr z,$+6
        set 2,(iy-4)
        bit 3,(ix+2)
        jr z,$+6
        set 3,(iy-4)
        bit 4,(ix+2)
        jr z,$+6
        set 4,(iy-4)
        bit 5,(ix+2)
        jr z,$+6
        set 5,(iy-4)
        bit 6,(ix+2)
        jr z,$+6
        set 6,(iy-4)
        bit 7,(ix+2)
        jr z,$+6
        set 7,(iy-4)
        ld (iy-3),0xFF
        res 1,(iy-3)
        res 6,(iy-3)
        ld hl,r_bit+6
        ld (hl),0
        set 2,(hl)
        set 5,(hl)
        res 2,(hl)
        ld (iy-1),0x0F
        set 7,(iy-1),a                  ; the result into A too
        res 0,(iy-1),c                  ; and into C
        ld (iy+0),a
        ld (iy+1),c
        ret
bit_in: db 0xC3

; ---- the 8-bit ALU on 8 cases (A, the operand, the carry in): each op's A and F ----
t_alu:  ld ix,alu_in
        ld iy,r_alu
        ld a,8
        ld (v_alu_n),a
.c:     ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld b,(ix+1)
        add a,b
        push af
        pop hl
        ld (iy+0),h
        ld (iy+1),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld c,(ix+1)
        adc a,c
        push af
        pop hl
        ld (iy+2),h
        ld (iy+3),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld d,(ix+1)
        sub d
        push af
        pop hl
        ld (iy+4),h
        ld (iy+5),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld e,(ix+1)
        sbc a,e
        push af
        pop hl
        ld (iy+6),h
        ld (iy+7),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld h,(ix+1)
        and h
        push af
        pop hl
        ld (iy+8),h
        ld (iy+9),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        ld l,(ix+1)
        xor l
        push af
        pop hl
        ld (iy+10),h
        ld (iy+11),l
        ld a,(ix+2)
        rra
        ld a,(ix+0)
        or (ix+1)
        push af
        pop hl
        ld (iy+12),h
        ld (iy+13),l
        push ix
        pop hl
        inc hl
        ld a,(ix+0)
        cp (hl)
        push af
        pop hl
        ld (iy+14),h
        ld (iy+15),l
        ld de,16
        add iy,de
        inc ix
        inc ix
        inc ix
        ld hl,v_alu_n
        dec (hl)
        jp nz,.c
        ld ix,alu16_in                  ; ADC HL / SBC HL: each case's HL and F
        ld iy,r_alu16
        ld b,4
.w:     ld a,(ix+4)
        rra
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        adc hl,de
        push af
        ld (iy+0),l
        ld (iy+1),h
        pop de
        ld (iy+2),e
        ld a,(ix+4)
        rra
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        sbc hl,de
        push af
        ld (iy+3),l
        ld (iy+4),h
        pop de
        ld (iy+5),e
        ld de,5
        add ix,de
        inc de
        add iy,de
        djnz .w
        ld hl,0x1234                    ; ADD HL / IX / IY
        ld bc,0x1111
        add hl,bc
        ld (r_add16),hl
        ld ix,0x8000
        ld de,0x9000
        add ix,de
        ld (r_add16+2),ix
        ld iy,0x0180
        add iy,iy
        ld (r_add16+4),iy
        ld hl,0
        add hl,sp
        ld (r_add16+6),hl
        ld iy,0x0101
        ld bc,0x0202
        add iy,bc
        ld (r_add16+8),iy
        ret
alu_in: db 0x00,0x00,0, 0x7F,0x01,0, 0x80,0x80,1, 0xFF,0x01,1, 0x0F,0x01,0, 0x10,0x01,1, 0x5A,0xA5,0, 0x3C,0xC3,1
alu16_in:
        dw 0x7FFF, 0x0001
        db 0
        dw 0xFFFF, 0x0001
        db 0
        dw 0x1234, 0x4321
        db 1
        dw 0x8000, 0x8000
        db 1

; ---- BCD: ADC and SBC with DAA over 8 digits ----
t_bcd:  ld hl,bcd_y
        ld de,bcd_x
        ld ix,r_bcd
        ld b,4
        or a
.a:     ld a,(de)
        adc a,(hl)
        daa
        ld (ix+0),a
        inc hl
        inc de
        inc ix
        djnz .a
        ld a,0
        rla
        ld (ix+0),a
        ld hl,bcd_y
        ld de,bcd_x
        ld ix,r_bcd+5
        ld b,4
        or a
.s:     ld a,(de)
        sbc a,(hl)
        daa
        ld (ix+0),a
        inc hl
        inc de
        inc ix
        djnz .s
        ld a,0
        rla
        ld (ix+0),a
        ret
bcd_x:  db 0x78, 0x56, 0x34, 0x12       ; 12345678
bcd_y:  db 0x32, 0x54, 0x76, 0x98       ; 98765432

; ---- PUSH, POP, EX, EXX, LD SP ----
t_stack: ld bc,0x1122
        ld de,0x3344
        ld hl,0x5566
        ld ix,0x7788
        ld iy,0x99AA
        push bc
        push de
        push hl
        push ix
        push iy
        pop bc
        pop de
        pop ix
        pop iy
        pop hl
        ld (r_stack),bc
        ld (r_stack+2),de
        ld (r_stack+4),hl
        ld (r_stack+6),ix
        ld (r_stack+8),iy
        ld hl,0xBEEF
        push hl
        ld hl,0xCAFE
        ex (sp),hl
        ld (r_stack+10),hl
        ld ix,0x1234
        ex (sp),ix
        ld (r_stack+12),ix
        ld iy,0x5678
        ex (sp),iy
        ld (r_stack+14),iy
        pop af
        ld (r_stack+16),a
        ld de,0x0102
        ld hl,0x0304
        ex de,hl
        ld (r_stack+17),de
        ld (r_stack+19),hl
        ld bc,0x1111
        ld de,0x2222
        ld hl,0x3333
        exx
        ld bc,0x4444
        ld de,0x5555
        ld hl,0x6666
        exx
        ld (r_stack+21),bc
        ld (r_stack+23),hl
        exx
        ld (r_stack+25),de
        exx
        ld a,0x77
        ex af,af'
        ld a,0x88
        ex af,af'
        ld (r_stack+27),a
        ex af,af'
        ld (r_stack+28),a
        ld (r_sp),sp                    ; SP onto stacks of its own and back
        ld bc,0xA1B2
        ld hl,r_stk+4
        ld sp,hl
        push bc
        ld (r_sp+2),sp
        ld ix,r_stk+8
        ld sp,ix
        push bc
        ld (r_sp+4),sp
        ld iy,r_stk+12
        ld sp,iy
        push bc
        ld (r_sp+6),sp
        ld sp,(r_sp)
        ret

; ---- the conditions: JP, JR, CALL, RET in two states of the flags; DJNZ; JP (HL) (IX) (IY); RST ----
t_cc:   ld hl,r_cc
        ld iy,r_cc+2
        xor a                           ; Z, P/V (even), NC, P
        call .all
        ld hl,r_cc+18
        ld iy,r_cc+20
        ld a,0x80
        or a
        scf                             ; NZ, P/V (odd), C, M
        call .all
        ld b,0
        ld de,0
.d:     inc de
        djnz .d
        ld (r_djnz),de
        ld hl,.j1
        jp (hl)
        halt
.j1:    ld ix,.j2
        jp (ix)
        halt
.j2:    ld iy,.j3
        jp (iy)
        halt
.j3:    ld a,0x3A
        ld (r_jpi),a
        xor a
        ld (r_rst),a
        rst 8
        rst 0x08
        rst 10h
        ret
.all:   jp nz,$+5                       ; a bit of (HL) for each JP taken
        jr $+4
        set 0,(hl)
        jp z,$+5
        jr $+4
        set 1,(hl)
        jp nc,$+5
        jr $+4
        set 2,(hl)
        jp c,$+5
        jr $+4
        set 3,(hl)
        jp po,$+5
        jr $+4
        set 4,(hl)
        jp pe,$+5
        jr $+4
        set 5,(hl)
        jp p,$+5
        jr $+4
        set 6,(hl)
        jp m,$+5
        jr $+4
        set 7,(hl)
        inc hl                          ; and for each JR
        jr nz,$+4
        jr $+4
        set 0,(hl)
        jr z,$+4
        jr $+4
        set 1,(hl)
        jr nc,$+4
        jr $+4
        set 2,(hl)
        jr c,$+4
        jr $+4
        set 3,(hl)
        call nz,.mark                   ; a byte for each CALL taken
        inc iy
        call z,.mark
        inc iy
        call nc,.mark
        inc iy
        call c,.mark
        inc iy
        call po,.mark
        inc iy
        call pe,.mark
        inc iy
        call p,.mark
        inc iy
        call m,.mark
        inc iy
        call .rnz                       ; and for each RET not taken
        inc iy
        call .rz
        inc iy
        call .rnc
        inc iy
        call .rc
        inc iy
        call .rpo
        inc iy
        call .rpe
        inc iy
        call .rp
        inc iy
        call .rm
        ret
.mark:  ld (iy+0),0xC1
        ret
.rnz:   ret nz
        ld (iy+0),0xE1
        ret
.rz:    ret z
        ld (iy+0),0xE1
        ret
.rnc:   ret nc
        ld (iy+0),0xE1
        ret
.rc:    ret c
        ld (iy+0),0xE1
        ret
.rpo:   ret po
        ld (iy+0),0xE1
        ret
.rpe:   ret pe
        ld (iy+0),0xE1
        ret
.rp:    ret p
        ld (iy+0),0xE1
        ret
.rm:    ret m
        ld (iy+0),0xE1
        ret
rst08:  push af
        ld a,(r_rst)
        inc a
        ld (r_rst),a
        pop af
        ret
rst10:  push af
        ld a,(r_rst)
        add a,0x10
        ld (r_rst),a
        pop af
        ret

; ---- the ports (asm_host.c logs each access) ----
t_io:   ld a,0x12
        out (0xFE),a
        ld bc,0x34FD
        ld d,0x56
        out (c),d
        out (c),0
        in a,(0x1F)
        ld (r_io),a
        in e,(c)
        ld a,e
        ld (r_io+1),a
        in f,(c)
        ld hl,io_out
        ld bc,0x03FE
        otir
        ld hl,r_io+2
        ld bc,0x0280
        inir
        ld hl,r_io+5
        ld bc,0x0A81
        ind
        ld hl,io_out+3
        ld bc,0x0BFF
        outd
        ld hl,io_out+4
        ld bc,0x01EF
        outi
        ld hl,r_io+7
        ld bc,0x02C0
        indr
        ld hl,io_out+2
        ld bc,0x02DD
        otdr
        ld hl,r_io+4
        ld bc,0x0133
        ini
        ret
io_out: db 0xA1, 0xB2, 0xC3, 0xD4, 0xE5

; ---- IXH IXL IYH IYL ----
t_ixh:  ld ix,0x1234
        ld a,ixh
        ld b,ixl
        ld ixh,0x56
        ld ixl,b
        inc ixh
        dec ixl
        ld (r_ixh),ix
        ld iy,0xA0B0
        ld iyl,iyh
        add a,iyl
        ld (r_ixh+2),a
        ld (r_ixh+3),iy
        ld c,a
        ld ixh,c
        ld ixl,0x01
        ld (r_ixh+5),ix
        xor ixl
        ld (r_ixh+7),a
        ret

; ---- (IX+d) and (IY+d) with offsets either side ----
t_ind:  ld ix,r_ind+8
        ld (ix-8),0x11
        ld (ix+7),0x22
        ld (ix-1),0x33
        inc (ix-8)
        dec (ix+7)
        ld a,(ix-1)
        add a,(ix-8)
        ld (ix+0),a
        ld iy,r_ind
        ld b,(iy+0)
        ld (iy+1),b
        ld h,(iy+15)
        ld (iy+2),h
        ld l,0x99
        ld (iy+3),l
        ld a,0x40
        sub (iy+1)
        sbc a,(ix-8)
        and (iy+8)
        xor (iy-0)
        or (ix-5)
        ld (iy+4),a
        ret

; ---- 16-bit loads, (BC) (DE), I and R ----
t_ld16: ld bc,0x1357
        ld (r_ld16),bc
        ld de,(r_ld16)
        ld hl,0x2468
        ld (r_ld16+2),hl
        ld (r_ld16+4),de
        ld hl,(r_ld16+2)
        ld bc,(r_ld16+2)
        ld (r_ld16+6),bc
        ld ix,(r_ld16)
        ld (r_ld16+8),ix
        ld iy,(r_ld16+6)
        ld (r_ld16+10),iy
        ld a,0xAB
        ld (r_ld16+12),a
        ld hl,r_ld16+13
        ld (hl),0xCD
        ld bc,r_ld16+14
        ld a,0xEF
        ld (bc),a
        ld de,r_ld16+15
        ld a,(bc)
        inc a
        ld (de),a
        ld a,(r_ld16+12)
        dec a
        ld (r_ld16+16),a
        ld (v_sp),sp                    ; SP from memory and back (no stack use between)
        ld sp,(r_ld16)
        ld (r_ld16+17),sp
        ld sp,(v_sp)
        ld a,0x5C
        ld i,a
        xor a
        ld a,i
        ld (r_ir),a
        ld a,0x80
        ld r,a
        ld a,r
        and 0x80
        ld (r_ir+1),a
        ret

; ---- NEG, CPL, SCF, CCF, DAA ----
t_misc: ld a,1
        neg
        ld (r_misc),a
        ld a,0x80
        neg
        ld (r_misc+1),a
        push af
        pop hl
        ld a,l
        and 0xD7
        ld (r_misc+2),a
        ld a,0x5A
        cpl
        ld (r_misc+3),a
        scf
        ld a,0
        adc a,0
        ld (r_misc+4),a
        scf
        ccf
        ld a,0
        adc a,0
        ld (r_misc+5),a
        ld a,0x15
        add a,0x27
        daa
        ld (r_misc+6),a
        ld a,0x42
        sub 0x15
        daa
        ld (r_misc+7),a
        ret

; ---- interrupts: IM 1, IM 2 (the vector at I * 256 + 0xFF), IM 0 (RST 38 on the bus) ----
t_int:  xor a
        ld (r_int),a
        ld (r_int+1),a
        im 1
        ei
        halt
        di
        ld a,VEC_I
        ld i,a
        im 2
        ei
        halt
        di
        im 0
        ei
        halt
        di
        ret
isr1:   push af
        ld a,(r_int)
        inc a
        ld (r_int),a
        pop af
        ei
        ret
isr2:   push af
        ld a,(r_int+1)
        add a,2
        ld (r_int+1),a
        pop af
        ei
        reti

; ---- the directives' data, checked as bytes ----
d_db:   db 1, -1, 'A', "BC", 0x7F
d_dw:   dw 0x1234, -2, d_db
d_dc:   dc "HI"
d_ds:   ds 3, 0xE7
d_inc:  incbin "asm_run.asm", 2, 24
        align 256
d_aligned:
        db 0xA1
d_span  equ d_aligned - d_db
        assert d_aligned % 256 == 0, "ALIGN 256"

; ---- the results ----
results:
r_regs:  ds 21
r_sum:   ds 2
r_mul:   ds 16
r_div:   ds 18
r_crc:   ds 2
r_crcbuf: ds 64
r_sort:  ds N_SORT
r_blk:   ds 10
r_cpir:  ds 12
r_ldi:   ds 10
r_rot:   ds 8 * 14
r_rotm:  ds 16
r_bit:   ds 10
r_alu:   ds 8 * 16
r_alu16: ds 4 * 6
r_add16: ds 10
r_bcd:   ds 10
r_stack: ds 29
r_sp:    ds 8
r_stk:   ds 12
r_cc:    ds 2 * 18
r_djnz:  ds 2
r_jpi:   ds 1
r_rst:   ds 1
r_io:    ds 8
r_ixh:   ds 8
r_ind:   ds 16
r_ld16:  ds 19
r_ir:    ds 2
r_misc:  ds 8
r_int:   ds 2
v_alu_n: ds 1
v_sp:    ds 2
results_end:

        org $ | 0xFF                    ; IM 2's vector: at a page's 0xFF, the byte on the bus
im2_vec: dw isr2
        assert LOW(im2_vec) == 0xFF
