; Y8960 PCM and 1-bit sound test cartridge: the turboR PCM (A4h-A5h) and the
; 1-bit sound (bit 7 of AAh, and its bit set/reset through ABh) against one
; SSG channel, by level.
;
; Runs from the init entry of a Y8960 SCC cartridge (a plain 16kB image at
; 4000h; build it with make-pcmtest.py). Every step plays a square wave of
; about 1kHz for about half a second, with a gap of silence after it, so a
; recording tells the steps apart by order. analyze-pcmtest.py measures the
; fundamental of each and compares them with the levels the cartridge's RTL
; (v0.9.19, mixier.v) gives.
;
; The machine's own PPI takes the writes to AAh and ABh too, and sounds its
; key click with them; record with the machine's keyboard channel muted.
;
; The PCM and the 1-bit sound are toggled by a loop with interrupts off, so
; the two halves of each period take the same time. The SSG step runs the
; same loop on A4h with the PCM silent, only to take the same time.
;
; The last five steps play one block each and then mute the card through bit 1
; of A5h, with the block still playing and the 1-bit sound toggling: only the
; first half second of each is to be heard.

CHPUT   equ     000a2h

TUNSR   equ     07ff0h          ; tunnel to the SSGS, register
TUNSD   equ     07ff1h          ; tunnel to the SSGS, value
VOLSSG  equ     07ff7h          ; the mixer's SSG volume, in the window
VOLMST  equ     07ffeh          ; the mixer's master volume, in the window
PCMW    equ     07fe0h          ; PCM sample, in the window
PCMWC   equ     07fe1h          ; PCM control, in the window
RAMMODE equ     04ffbh          ; b0 RAM mode
RAMBK1  equ     04ffdh          ; BANK1 in RAM mode, 3Fh for the SCC
SCCPAGE equ     078h            ; page of the SCC's registers in BANK1
PCMD    equ     0a4h            ; PCM sample
PCMC    equ     0a5h            ; PCM control: b0 double buffer, b1 sound on
PPIC    equ     0aah            ; PPI port C, bit 7 the 1-bit sound
PPICTL  equ     0abh            ; PPI control: 0Fh sets bit 7, 0Eh clears it

HALVES  equ     1000            ; half periods per step: about 0.5 s
HALFLEN equ     124             ; inner loop: about 1797 T-states a half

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
; The card starts muted: a block that plays before A5h is written must not be
; heard, or there is one burst too many.
        call    ssgstart
        call    gap
        call    ssgstop
        call    gap
        ld      a, 07fh
        out     (PCMD), a
        ld      a, 00ah                 ; on, but with SEL the PCM is silent
        out     (PCMC), a
        call    gap

; --- A. SSG channel A: tone period 112, volume 15, its own volume and pan
;     at the reset values (unity, centre)
        ld      hl, msg_a
        call    print
        ld      hl, ssg_on
        call    ssgregs
        ld      c, PCMD                 ; silent: this only takes the time
        ld      h, 000h
        ld      l, 0ffh
        call    square
        ld      hl, ssg_off
        call    ssgregs
        call    pcmrest

; --- B. PCM, single buffer: 00h and FFh
        ld      hl, msg_b
        call    print
        ld      a, 002h
        out     (PCMC), a
        call    pcmsquare

; --- C. PCM, double buffer: 00h and FFh
        ld      hl, msg_c
        call    print
        ld      a, 003h
        out     (PCMC), a
        call    pcmsquare
        ld      a, 002h
        out     (PCMC), a

; --- D. 1-bit sound through ABh: 0Fh and 0Eh
        ld      hl, msg_d
        call    print
        ld      c, PPICTL
        ld      h, 00fh
        ld      l, 001h
        call    square
        ld      a, 00eh
        out     (PPICTL), a
        call    gap

; --- E. 1-bit sound through AAh: bit 7, the other bits as they are
        ld      hl, msg_e
        call    print
        in      a, (PPIC)
        and     07fh
        ld      h, a
        ld      l, 080h
        ld      c, PPIC
        push    hl
        call    square
        pop     hl
        ld      a, h
        out     (PPIC), a
        call    gap

; --- F. PCM, master 40h: half
        ld      hl, msg_f
        call    print
        ld      a, 040h
        ld      (VOLMST), a
        call    pcmsquare
        ld      a, 080h
        ld      (VOLMST), a

; --- G. PCM, the SSG's volume 40h: unchanged
        ld      hl, msg_g
        call    print
        ld      a, 040h
        ld      (VOLSSG), a
        call    pcmsquare
        ld      a, 080h
        ld      (VOLSSG), a

; --- H. PCM, as B, through the window
        ld      hl, msg_h
        call    print
        ld      a, 002h
        ld      (PCMWC), a
        call    winsquare
        ld      a, 07fh
        ld      (PCMW), a
        call    gap

; --- I. 1-bit sound, its high halves made of pulses of 14 T-states (3.9us),
;     28 or 42 apart: less than the 11.9us the card keeps a pulse high, so
;     they run into one
        ld      hl, msg_i
        call    print
        call    pulses
        call    gap

; --- J to N. the mute, with one block playing on under it
        ld      ix, mutetbl
mu_next:
        ld      l, (ix + 0)             ; the message
        ld      h, (ix + 1)
        ld      a, h
        or      l
        jr      z, mu_done
        call    print
        ld      l, (ix + 2)             ; starts the block
        ld      h, (ix + 3)
        call    callhl
        call    gap
        xor     a
        out     (PCMC), a
        ld      c, PPICTL
        ld      h, 00fh
        ld      l, 001h
        call    square
        ld      a, 00eh
        out     (PPICTL), a
        ld      l, (ix + 4)             ; stops it
        ld      h, (ix + 5)
        call    callhl
        call    gap
        ld      a, 002h
        out     (PCMC), a
        call    gap
        ld      de, 6
        add     ix, de
        jr      mu_next
mu_done:
        ld      hl, msg_done
        call    print
        ret

callhl: jp      (hl)

mutetbl:
        dw      msg_j, ssgstart, ssgstop
        dw      msg_k, opllstart, opllstop
        dw      msg_l, opl2start, opl2stop
        dw      msg_m, opmstart, opmstop
        dw      msg_n, sccstart, sccstop
        dw      0

; Each starts or stops a steady tone on one block. Destroy AF, BC, HL
ssgstart:
        ld      hl, ssg_on
        jp      ssgregs
ssgstop:
        ld      hl, ssg_off
        jp      ssgregs
opllstart:
        ld      hl, opll_on
        ld      c, 0f4h
        jr      winregs
opllstop:
        ld      hl, opll_off
        ld      c, 0f4h
        jr      winregs
opl2start:
        ld      hl, opl2_on
        ld      c, 0f2h
        jr      winregs
opl2stop:
        ld      hl, opl2_off
        ld      c, 0f2h
        jr      winregs
opmstart:
        ld      hl, opm_on
        ld      c, 0fbh
        jr      winregs
opmstop:
        ld      hl, opm_off
        ld      c, 0fbh
        jr      winregs

; Pairs of register and value up to FFh through the tunnel at 7F00h + C.
; Destroys AF, B, HL
winregs:
        ld      b, 07fh
wr_loop:
        ld      a, (hl)
        cp      0ffh
        ret     z
        ld      (bc), a
        inc     hl
        inc     c
        ld      a, (hl)
        ld      (bc), a
        inc     hl
        dec     c
        jr      wr_loop

sccstart:
        call    sccon
        ld      h, SCCPAGE
        ld      l, 0
        ld      b, 16
sc_high:
        ld      (hl), 07fh
        inc     l
        djnz    sc_high
        ld      b, 16
sc_low:
        ld      (hl), 080h
        inc     l
        djnz    sc_low
        ld      l, 080h                 ; period 112: 990 Hz
        ld      (hl), 070h
        inc     l
        ld      (hl), 0
        ld      l, 08ah                 ; volume
        ld      (hl), 00fh
        ld      l, 08fh                 ; key
        ld      (hl), 001h
        jr      sccoff
sccstop:
        call    sccon
        ld      hl, SCCPAGE * 256 + 08fh
        ld      (hl), 0
sccoff:
        ld      a, 001h
        ld      (RAMBK1), a
        xor     a
        ld      (RAMMODE), a
        ret
sccon:
        ld      a, 001h
        ld      (RAMMODE), a
        ld      a, 03fh
        ld      (RAMBK1), a
        ret

opll_on:
        db      030h, 010h, 010h, 080h, 020h, 019h, 0ffh
opll_off:
        db      020h, 009h, 0ffh
opl2_on:
        db      020h, 021h, 023h, 021h, 040h, 01fh, 043h, 000h
        db      060h, 0f0h, 063h, 0f0h, 080h, 00fh, 083h, 00fh
        db      0c0h, 000h, 0a0h, 080h, 0b0h, 031h, 0ffh
opl2_off:
        db      0b0h, 011h, 0ffh
opm_on:
        db      020h, 0c7h, 028h, 04ah, 030h, 000h, 038h, 000h
        db      040h, 001h, 048h, 001h, 050h, 001h, 058h, 001h
        db      060h, 07fh, 068h, 07fh, 070h, 07fh, 078h, 010h
        db      080h, 01fh, 088h, 01fh, 090h, 01fh, 098h, 01fh
        db      0a0h, 000h, 0a8h, 000h, 0b0h, 000h, 0b8h, 000h
        db      0c0h, 000h, 0c8h, 000h, 0d0h, 000h, 0d8h, 000h
        db      0e0h, 00fh, 0e8h, 00fh, 0f0h, 00fh, 0f8h, 00fh
        db      008h, 078h, 0ffh
opm_off:
        db      008h, 000h, 0ffh

; The PCM between 00h and FFh, then back to 7Fh. Destroys AF, BC, DE, HL
pcmsquare:
        ld      c, PCMD
        ld      h, 000h
        ld      l, 0ffh
        call    square
pcmrest:
        ld      a, 07fh
        out     (PCMD), a
        jr      gap

; HALVES half periods on port C: H, then H xor L, and so on.
; In:  C = the port, H = the first value, L = what toggles
; Destroys AF, B, DE, H
square:
        di
        ld      de, HALVES
sq_loop:
        out     (c), h
        ld      a, h
        xor     l
        ld      h, a
        ld      b, HALFLEN
sq_wait:
        djnz    sq_wait
        dec     de
        ld      a, d
        or      e
        jr      nz, sq_loop
        ei
        ret

; As square, between 00h and FFh on the window's PCM sample.
; Destroys AF, B, DE, H
winsquare:
        di
        ld      de, HALVES
        ld      h, 000h
ws_loop:
        ld      a, h
        ld      (PCMW), a
        cpl
        ld      h, a
        ld      b, HALFLEN
ws_wait:
        djnz    ws_wait
        dec     de
        ld      a, d
        or      e
        jr      nz, ws_loop
        ei
        ret

; HALVES half periods: a train of pulses through ABh, then as long a silence.
; Destroys AF, BC, DE, HL
pulses:
        di
        ld      de, HALVES / 2
        ld      hl, 00f0eh              ; H sets bit 7, L clears it
pu_loop:
        ld      c, PPICTL
        ld      b, 14                   ; 126 T-states each
pu_train:
        out     (c), h
        out     (c), l
        out     (c), h
        out     (c), l
        out     (c), h
        out     (c), l
        out     (c), h
        out     (c), l
        djnz    pu_train
        ld      b, HALFLEN
pu_wait:
        djnz    pu_wait
        dec     de
        ld      a, d
        or      e
        jr      nz, pu_loop
        ei
        ret

; SSGS registers through the tunnel, pairs of register and value up to FFh.
; In:  HL = the pairs. Destroys AF, HL
ssgregs:
        ld      a, (hl)
        cp      0ffh
        ret     z
        ld      (TUNSR), a
        inc     hl
        ld      a, (hl)
        ld      (TUNSD), a
        inc     hl
        jr      ssgregs

ssg_on:
        db      000h, 112, 001h, 000h, 007h, 0beh, 008h, 00fh, 0ffh
ssg_off:
        db      008h, 000h, 0ffh

; About 0.4 s of silence. Destroys AF, B, DE
gap:
        ld      de, 450
g_outer:
        ld      b, 0
g_inner:
        djnz    g_inner
        dec     de
        ld      a, d
        or      e
        jr      nz, g_outer
        ret

print:
        ld      a, (hl)
        or      a
        ret     z
        call    CHPUT
        inc     hl
        jr      print

msg_head:
        db      "Y8960 PCM AND 1-BIT SOUND TEST", 13, 10, 0
msg_a:
        db      "A SSG CH A: 1KHZ", 13, 10, 0
msg_b:
        db      "B PCM SINGLE BUFFER: +3.0DB", 13, 10, 0
msg_c:
        db      "C PCM DOUBLE BUFFER: AS B", 13, 10, 0
msg_d:
        db      "D 1-BIT ABH: +3.0DB", 13, 10, 0
msg_e:
        db      "E 1-BIT AAH: AS D", 13, 10, 0
msg_f:
        db      "F PCM MASTER 40H: B -6DB", 13, 10, 0
msg_g:
        db      "G PCM SSG VOLUME 40H: AS B", 13, 10, 0
msg_h:
        db      "H PCM 7FE0H: AS B", 13, 10, 0
msg_i:
        db      "I 1-BIT SHORT PULSES: AS D", 13, 10, 0
msg_j:
        db      "J SSG, THEN MUTE", 13, 10, 0
msg_k:
        db      "K OPLL, THEN MUTE", 13, 10, 0
msg_l:
        db      "L OPL2, THEN MUTE", 13, 10, 0
msg_m:
        db      "M OPM, THEN MUTE", 13, 10, 0
msg_n:
        db      "N SCC, THEN MUTE", 13, 10, 0
msg_done:
        db      "DONE", 13, 10, 0
