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
; same loop on A4h with the PCM muted, only to take the same time.

CHPUT   equ     000a2h

TUNSR   equ     07ff0h          ; tunnel to the SSGS, register
TUNSD   equ     07ff1h          ; tunnel to the SSGS, value
VOLSSG  equ     07ff7h          ; the mixer's SSG volume, in the window
VOLMST  equ     07ffeh          ; the mixer's master volume, in the window
PCMW    equ     07fe0h          ; PCM sample, in the window
PCMWC   equ     07fe1h          ; PCM control, in the window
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
        ld      a, 07fh
        out     (PCMD), a
        xor     a
        out     (PCMC), a               ; muted
        call    gap

; --- A. SSG channel A: tone period 112, volume 15, its own volume and pan
;     at the reset values (unity, centre)
        ld      hl, msg_a
        call    print
        ld      hl, ssg_on
        call    ssgregs
        ld      c, PCMD                 ; muted: this only takes the time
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

        xor     a
        out     (PCMC), a

; --- I. 1-bit sound, its high halves made of pulses of 14 T-states (3.9us),
;     28 or 42 apart: less than the 11.9us the card keeps a pulse high, so
;     they run into one
        ld      hl, msg_i
        call    print
        call    pulses
        call    gap
        ld      hl, msg_done
        call    print
        ret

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
msg_done:
        db      "DONE", 13, 10, 0
