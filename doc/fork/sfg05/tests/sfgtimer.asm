; Counts timer B overflows of the SFG in slot 2 over 600 frames, polled with
; interrupts off, once for NB = 0 (256 counts). 600 frames are 35841600 clocks:
; 136 or 137 overflows at 1024 clocks a count, 68 at 2048.
; Also counts timer A at NA = 0 (1024 counts of 64): 546 or 547.
        org     4000h
        db      "AB"
        dw      init
        ds      12

OUTP     equ     0E000h
SAVE    equ     0E010h

init:   ld      sp,0F000h
        call    006Ch
        di
        in      a,(0A8h)
        ld      (SAVE),a
        and     0FCh
        or      2
        out     (0A8h),a
        ld      hl,80h
        ld      de,OUTP+8
        ld      bc,7
        ldir
        ld      a,(88h)
        ld      (OUTP+14),a

        ld      bc,1200h
        call    wreg
        ld      e,2Ah
        ld      d,2
        call    measure
        ld      (OUTP),hl
        ld      bc,1000h
        call    wreg
        ld      bc,1100h
        call    wreg
        ld      e,15h
        ld      d,1
        call    measure
        ld      (OUTP+2),hl
        ld      bc,1430h
        call    wreg

        ld      a,(SAVE)
        out     (0A8h),a
        ld      hl,OUTP+8
        ld      b,6
id:     ld      a,(hl)
        call    00A2h
        inc     hl
        djnz    id
        ld      a,(OUTP+14)
        call    space
        ld      a,(OUTP+14)
        call    hex
        call    crlf
        ld      a,'B'
        call    00A2h
        ld      hl,(OUTP)
        call    word
        ld      a,'A'
        call    00A2h
        ld      hl,(OUTP+2)
        call    word
        ld      a,'.'
        call    00A2h
stop:   jr      stop

; B = register, C = value
wreg:   ld      hl,3FF0h
        ld      (hl),b
        inc     hl
        ld      (hl),c
        ret

; E = value of 14h that runs the timer and clears its flag, D = its status bit
; out: HL = overflows in 600 frames
measure:
        in      a,(99h)
fsync:  in      a,(99h)
        rlca
        jr      nc,fsync
        ld      b,14h
        ld      c,e
        call    wreg
        ld      ix,0
        ld      bc,600
loop:   in      a,(99h)
        rlca
        jr      nc,nof
        dec     bc
        ld      a,b
        or      c
        jr      z,done
nof:    ld      a,(3FF0h)
        and     d
        jr      z,loop
        inc     ix
        ld      a,14h
        ld      (3FF0h),a
        ld      a,e
        ld      (3FF1h),a
        jr      loop
done:   push    ix
        pop     hl
        ret

word:   call    space
        ld      a,h
        call    hex
        ld      a,l
        call    hex
crlf:   ld      a,13
        call    00A2h
        ld      a,10
        jp      00A2h
space:  ld      a,' '
        jp      00A2h
hex:    push    af
        rrca
        rrca
        rrca
        rrca
        call    nib
        pop     af
nib:    and     15
        cp      10
        jr      c,dig
        add     a,7
dig:    add     a,'0'
        jp      00A2h
        ds      8000h-$,0FFh
