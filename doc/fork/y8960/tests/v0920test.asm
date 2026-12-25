; Y8960 port test cartridge for the hardware's v0.9.20: the second pair of OPL2
; ports and the turboR PCM in the memory mapped window.
;
; Runs from the init entry of the slot that holds it. A plain 16kB image at
; 4000h; build it with make-v099test.py, giving it this file. Insert it as the
; whole Y8960 Cartridge (/romtype1 Y8960) in a machine with no MSX-AUDIO and no
; PCM of its own, since ports the cartridge leaves alone have to read FFh.
;
;   1 ENABLER 2  7FFFh keeps bits 7, 4, 2, 1 and 0: FFh reads 97h. 68h, which
;                the hardware's samples write to find the card, reads 00h
;   2 OPL2 PORT  bit 4 of 7FFFh moves the OPL2 from C0h-C1h to C2h-C3h, both
;                ways, reads and writes, and bit 0 shuts either. It is the
;                same chip on both, and the window's 7FF2h-7FF3h stay
;   3 PCM READ   7FE1h reads the control and, in bit 7, the comparator, whether
;                A4h-A5h or the window wrote them. A4h and A5h do not answer,
;                and 7FE2h and 7FE3h are not the PCM
;   4 PCM COUNT  the changes of 7FE0h over six frames, printed. 21.47727MHz
;                over 1368 comes to 1572 (0624h) at 60Hz; over 1364 it would
;                come to 1576. 0622h-0626h passes
;   5 PCM INPUT  halving finds the input at 7Fh, silence, with SEL and with SEL
;                and bit 2. With neither the comparator is against the sample
;                itself, which finds FFh, and with SEL and hold set at once,
;                against the sample that was out, 34h
;   6 RAM BANK   over a RAM bank in RAM mode 7FE0h-7FE1h are RAM, and what is
;                written there does not reach the PCM; over a ROM bank, and its
;                mirror from #32 up, they are the PCM; over the SCC (#63) a
;                write does not reach the PCM either
;   7 PCM PLAY   the turboR BIOS's way of playing, which waits for the count
;                to leave 0 and to reach the rate after each write. Samples in
;                six frames at the rates 2, 3 and 4, where the write has to set
;                the count to 0: about 786, 524 and 393. Without that every rate
;                is 393. A Z80 is too slow for the rate 1 here
;   8 PCM REC    the BIOS's way of recording, which adds the rate to the count
;                it waits for and writes A4h in between, with SEL on: the same
;                numbers, where the writes have to leave the count alone
;
; Steps 3 to 8 are what the RTL has from v0.9.23 on.
;
; An NG prints the step that failed first and the value it read.
; Interrupts are off throughout: CHPUT may turn them back on, so every test
; starts with DI.

CHPUT   equ     000a2h

ENA2    equ     07fffh          ; Y8960 I/O enabler 2
TUN_AD  equ     07ff2h          ; tunnel to the OPL2, register
TUN_DT  equ     07ff3h          ; tunnel to the OPL2, value
PCMW    equ     07fe0h          ; PCM sample / count, in the window
PCMWC   equ     07fe1h          ; PCM control / comparator, in the window
PCMD    equ     0a4h            ; the same two as ports
PCMC    equ     0a5h

RAMMODE equ     04ffbh          ; b0 RAM mode
RAMBK1  equ     04ffdh          ; BANK1 in RAM mode

OPL_ST  equ     0c0h            ; register select / status
OPL_DT  equ     0c1h
OP2_ST  equ     0c2h            ; the second pair
OP2_DT  equ     0c3h

VDP_ST  equ     099h

loopat  equ     0e000h          ; work in RAM

        org     04000h

        db      "AB"
        dw      init
        dw      0
        dw      0
        dw      0
        ds      6, 0

init:
        ld      hl, msg_head
        call    print

; --- 1. enabler 2 read back
        di
        ld      bc, 0
        ld      hl, ENA2
        ld      (hl), 0ffh
        ld      a, (hl)
        ld      de, 00197h
        call    expect
        ld      (hl), 068h
        ld      a, (hl)
        ld      de, 00200h
        call    expect
        ld      (hl), 06dh
        ld      a, (hl)
        ld      de, 00305h
        call    expect
        ld      (hl), 010h
        ld      a, (hl)
        ld      de, 00410h
        call    expect
        ld      (hl), 000h
        ld      hl, msg_t1
        call    report

; --- 2. the OPL2's ports
        di
        ld      bc, 0
        ld      a, 001h                 ; C0h-C1h
        ld      (ENA2), a
        in      a, (OPL_ST)
        and     007h
        ld      de, 00106h
        call    expect
        in      a, (OP2_ST)
        ld      de, 002ffh
        call    expect
        ld      a, 011h                 ; C2h-C3h
        ld      (ENA2), a
        in      a, (OPL_ST)
        ld      de, 003ffh
        call    expect
        in      a, (OP2_ST)
        and     007h
        ld      de, 00406h
        call    expect
        ld      a, 007h                 ; START through C2h-C3h: PCM_BSY
        out     (OP2_ST), a
        ld      a, 080h
        out     (OP2_DT), a
        in      a, (OP2_ST)
        and     001h
        ld      de, 00501h
        call    expect
        ld      a, 007h                 ; C0h-C1h are shut
        out     (OPL_ST), a
        xor     a
        out     (OPL_DT), a
        in      a, (OP2_ST)
        and     001h
        ld      de, 00601h
        call    expect
        ld      a, 00fh                 ; register 0Fh reads 00h, the data port too
        out     (OP2_ST), a
        in      a, (OP2_DT)
        ld      de, 00700h
        call    expect
        in      a, (OPL_DT)
        ld      de, 008ffh
        call    expect
        ld      a, 001h                 ; back: the same chip, still busy
        ld      (ENA2), a
        in      a, (OPL_ST)
        and     001h
        ld      de, 00901h
        call    expect
        ld      a, 007h                 ; C2h-C3h are shut
        out     (OP2_ST), a
        xor     a
        out     (OP2_DT), a
        in      a, (OPL_ST)
        and     001h
        ld      de, 00a01h
        call    expect
        ld      a, 010h                 ; bit 0 shuts both
        ld      (ENA2), a
        in      a, (OPL_ST)
        ld      de, 00bffh
        call    expect
        in      a, (OP2_ST)
        ld      de, 00cffh
        call    expect
        ld      a, 011h                 ; the tunnel does not move
        ld      (ENA2), a
        ld      a, 007h
        ld      (TUN_AD), a
        xor     a
        ld      (TUN_DT), a
        in      a, (OP2_ST)
        and     001h
        ld      de, 00d00h
        call    expect
        ld      a, 001h
        ld      (TUN_DT), a
        xor     a
        ld      (ENA2), a
        ld      hl, msg_t2
        call    report

; --- 3. the PCM's registers read back
; With SEL the comparator reads 1 up to 7Fh and 0 from 80h. Without it reads 1,
; until the hold keeps the sample that was out.
        di
        ld      bc, 0
        ld      a, 002h
        ld      (PCMWC), a
        ld      a, 07fh
        ld      (PCMW), a
        ld      a, (PCMWC)
        ld      de, 00182h
        call    expect
        ld      a, 080h
        ld      (PCMW), a
        ld      a, (PCMWC)
        ld      de, 00282h
        call    expect
        ld      a, 00ah                 ; SEL
        ld      (PCMWC), a
        ld      a, (PCMWC)
        ld      de, 00b0ah
        call    expect
        ld      a, 07fh
        ld      (PCMW), a
        ld      a, (PCMWC)
        ld      de, 00c8ah
        call    expect
        xor     a                       ; through the ports
        out     (PCMC), a
        ld      a, 040h
        out     (PCMD), a
        ld      a, (PCMWC)
        ld      de, 00380h
        call    expect
        ld      a, 010h                 ; hold, at 40h
        out     (PCMC), a
        ld      a, (PCMWC)
        ld      de, 00490h
        call    expect
        ld      a, 041h
        out     (PCMD), a
        ld      a, (PCMWC)
        ld      de, 00510h
        call    expect
        in      a, (PCMC)
        ld      de, 006ffh
        call    expect
        in      a, (PCMD)
        ld      de, 007ffh
        call    expect
        ld      a, 0ffh                 ; only bits 0-4 are kept
        ld      (PCMWC), a
        ld      a, (PCMWC)
        and     07fh
        ld      de, 0081fh
        call    expect
        ld      a, 05ah
        ld      (PCMW + 2), a
        ld      a, (PCMW + 2)
        ld      de, 00900h
        call    expect
        ld      a, (PCMW + 3)
        ld      de, 00a00h
        call    expect
        call    pcmoff
        ld      hl, msg_t3
        call    report

; --- 4. the PCM's clock
        di
        xor     a                       ; status register 0
        out     (VDP_ST), a
        ld      a, 08fh
        out     (VDP_ST), a
        in      a, (VDP_ST)             ; drop a frame flag already up
        call    vsync
        ld      hl, 0
        ld      d, 6
        ld      a, (PCMW)
        ld      e, a
t4_loop:
        ld      a, (PCMW)
        cp      e
        jr      z, t4_same
        ld      e, a
        inc     hl
t4_same:
        in      a, (VDP_ST)
        rlca
        jr      nc, t4_loop
        dec     d
        jr      nz, t4_loop
        push    hl
        ld      hl, msg_t4
        call    print
        pop     hl
        push    hl
        ld      de, 00622h
        or      a
        sbc     hl, de
        jr      c, t4_ng
        ld      de, 5
        or      a
        sbc     hl, de
        jr      nc, t4_ng
        ld      hl, msg_ok_
        jr      t4_print
t4_ng:
        ld      hl, msg_ng_
t4_print:
        call    print
        pop     hl
        push    hl
        ld      a, h
        call    hex8
        pop     hl
        ld      a, l
        call    hex8
        ld      hl, msg_crlf
        call    print

; --- 5. the PCM's input
        di
        ld      bc, 0
        ld      a, 008h                 ; SEL, single buffer
        call    halve
        ld      de, 0017fh
        call    expect
        ld      a, 00ch                 ; SEL and bit 2
        call    halve
        ld      de, 0027fh
        call    expect
        xor     a                       ; neither
        call    halve
        ld      de, 003ffh
        call    expect
        ld      a, 034h                 ; SEL and hold at once
        ld      (PCMW), a
        ld      a, 018h
        call    halve
        ld      de, 00434h
        call    expect
        call    pcmoff
        ld      hl, msg_t5
        call    report
        jr      t6

; Finds the highest sample the comparator reads 1 for, halving.
; In:  A = the control. Out: A = the sample. Destroys DE, H
halve:
        ld      (PCMWC), a
        ld      de, 08000h              ; D = the bit tried, E = found so far
t5_bit:
        ld      a, e
        or      d
        ld      (PCMW), a
        ld      h, a
        ld      a, (PCMWC)
        rlca
        jr      nc, t5_next             ; above the input
        ld      e, h
t5_next:
        srl     d
        jr      nc, t5_bit
        ld      a, e
        ret

; --- 6. under a RAM bank
t6:
        di
        ld      bc, 0
        xor     a                       ; the PCM: 20h, single buffer
        ld      (PCMWC), a
        ld      a, 020h
        ld      (PCMW), a
        ld      a, 001h
        ld      (RAMMODE), a
        ld      a, 010h                 ; BANK1 = #16, RAM
        ld      (RAMBK1), a
        ld      a, 0a5h
        ld      (PCMW), a
        ld      a, 05ah
        ld      (PCMWC), a
        ld      a, (PCMW)
        ld      de, 001a5h
        call    expect
        ld      a, (PCMWC)
        ld      de, 0025ah
        call    expect
        ld      a, 001h                 ; BANK1 = #1, ROM
        ld      (RAMBK1), a
        ld      a, (PCMWC)
        ld      de, 00380h
        call    expect
        ld      a, (PCMW)
        and     0fch
        ld      de, 00400h
        call    expect
        ld      a, 021h                 ; #33, the mirror of #1
        ld      (RAMBK1), a
        ld      a, (PCMWC)
        ld      de, 00580h
        call    expect
        ld      a, 010h                 ; what the RAM took is still there
        ld      (RAMBK1), a
        ld      a, (PCMW)
        ld      de, 006a5h
        call    expect
        ld      a, 03fh                 ; the SCC, whose E1h this writes
        ld      (RAMBK1), a
        ld      a, 01eh
        ld      (PCMWC), a
        xor     a
        ld      (PCMWC), a
        ld      a, 001h
        ld      (RAMBK1), a
        ld      a, (PCMWC)
        ld      de, 00780h
        call    expect
        xor     a
        ld      (RAMMODE), a
        call    pcmoff
        ld      hl, msg_t6
        call    report

; --- 7. playing as the turboR's BIOS does
        ld      hl, play
        ld      a, 003h
        call    rates
        ld      hl, msg_t7
        call    report

; --- 8. recording as it does
        ld      hl, record
        ld      a, 00ch
        call    rates
        ld      hl, msg_t8
        call    report

        ld      hl, msg_done
        call    print
        ei
        ret

; Counts the samples a loop gets through in six frames at each of the three
; rates, and checks them to within 8.
; In:  A = the control, HL = the loop. Out: BC for report. Destroys AF, DE, HL, IX
rates:
        di
        ld      (PCMWC), a
        ld      (loopat), hl
        ld      ix, ratetbl
        ld      bc, 0
        xor     a                       ; status register 0
        out     (VDP_ST), a
        ld      a, 08fh
        out     (VDP_ST), a
rates_next:
        push    bc
        ld      e, (ix + 0)             ; the rate, 4 as 0
        in      a, (VDP_ST)
        call    vsync
        ld      d, 6
        ld      l, 1
        exx
        ld      hl, 0
        exx
rates_loop:
        call    sample
        exx
        inc     hl
        exx
        in      a, (VDP_ST)
        rlca
        jr      nc, rates_loop
        dec     d
        jr      nz, rates_loop
        exx
        push    hl
        exx
        pop     hl
        ld      e, (ix + 1)
        ld      d, (ix + 2)
        or      a
        sbc     hl, de                  ; the count less the lowest
        pop     bc
        ld      a, h
        or      a
        jr      nz, rates_miss
        ld      a, l
        cp      17
        jr      c, rates_ok
rates_miss:
        ld      a, c
        or      a
        jr      nz, rates_ok
        ld      c, (ix + 3)
        ld      b, l
rates_ok:
        ld      de, 4
        add     ix, de
        ld      a, (ix + 3)
        or      a
        jr      nz, rates_next
        jp      pcmoff

; The rate, the lowest count that passes, the step.
ratetbl:
        db      2
        dw      786 - 8
        db      1
        db      3
        dw      524 - 8
        db      2
        db      0
        dw      393 - 8
        db      3
        db      0, 0, 0, 0

sample:
        push    hl
        ld      hl, (loopat)
        ex      (sp), hl
        ret

; PCMPLY's wait: write, then until the count leaves 0, then until it is the rate.
; In:  E = the rate. Destroys AF
play:
        ld      a, 07fh
        ld      (PCMW), a
play_0:
        ld      a, (PCMW)
        or      a
        jr      z, play_0
play_1:
        ld      a, (PCMW)
        cp      e
        jr      nz, play_1
        ret

; PCMREC's wait: until the count is L, then L goes on by the rate; at rate 4 it
; waits for 0 and then for 1. Two writes stand for its eight.
; In:  E = the rate, L = the count to wait for. Out: L. Destroys AF
record:
        ld      a, e
        or      a
        jr      nz, record_1
record_0:
        ld      a, (PCMW)
        or      a
        jr      nz, record_0
        ld      l, 1
record_1:
        ld      a, (PCMW)
        cp      l
        jr      nz, record_1
        add     a, e
        and     3
        ld      l, a
        ld      a, 080h
        ld      (PCMW), a
        ld      a, 040h
        ld      (PCMW), a
        ret

; The PCM back to silence, muted. Destroys A
pcmoff:
        ld      a, 07fh
        ld      (PCMW), a
        xor     a
        ld      (PCMWC), a
        ret

; A = what was read, E = what was expected, D = the step. The first step to
; miss is kept: C holds its number and B the value read. C = 0 is a pass.
; Destroys A and E.
expect:
        cp      e
        ret     z
        ld      e, a
        ld      a, c
        or      a
        ret     nz
        ld      c, d
        ld      b, e
        ret

; HL = the test's title, C = the step that failed or 0, B = its value.
report:
        call    print
        ld      a, c
        or      a
        jr      nz, report_ng
        ld      hl, msg_ok
        jp      print
report_ng:
        ld      hl, msg_ng_
        call    print
        ld      a, c
        call    hex8
        ld      a, ' '
        call    CHPUT
        ld      a, b
        call    hex8
        ld      hl, msg_crlf
        jp      print

; Waits for the next frame flag in VDP status register 0. Destroys A.
vsync:
        in      a, (VDP_ST)
        rlca
        jr      nc, vsync
        ret

print:
        ld      a, (hl)
        or      a
        ret     z
        call    CHPUT
        inc     hl
        jr      print

hex8:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    hex4
        pop     af
hex4:
        and     00fh
        add     a, 090h
        daa
        adc     a, 040h
        daa
        jp      CHPUT

msg_head:
        db      "Y8960 V0.9.20 PORT TEST", 13, 10, 0
msg_t1:
        db      "1 ENABLER 2: ", 0
msg_t2:
        db      "2 OPL2 PORT: ", 0
msg_t3:
        db      "3 PCM READ: ", 0
msg_t4:
        db      "4 PCM COUNT: ", 0
msg_t5:
        db      "5 PCM INPUT: ", 0
msg_t6:
        db      "6 RAM BANK: ", 0
msg_t7:
        db      "7 PCM PLAY: ", 0
msg_t8:
        db      "8 PCM REC: ", 0
msg_ok:
        db      "OK", 13, 10, 0
msg_ok_:
        db      "OK ", 0
msg_ng_:
        db      "NG ", 0
msg_crlf:
        db      13, 10, 0
msg_done:
        db      "DONE", 13, 10, 0
