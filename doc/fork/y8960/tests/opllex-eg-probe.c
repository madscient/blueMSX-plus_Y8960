/* Probe for the Y8960 OPLLEX core's decay at the sustain level (Y8960OpllCore.c).
**
** The cartridge's RTL (IKAOPLL) adds no decay step while a slot sits at its SL,
** so a slot with SL = 0 holds at the attack peak whatever DR is. emu2413 before
** v1.7.1 stepped once by DR on the first cycle in DECAY, leaving a fast DR 1-2
** steps below the peak. The check plays the user voice only, so it needs no ROM
** voices, and moves the key-on across 16 output samples, since where the EG
** counter stands at key-on decides whether that step is 1 or 2.
**
** Build and run, from a Visual Studio command prompt:
**
**   set SRC=..\..\..\..\blueMSX\Src
**   cl /nologo /W3 /O2 /TC /D_CRT_SECURE_NO_WARNINGS /I%SRC%\SoundChips /I%SRC%\Common ^
**      opllex-eg-probe.c %SRC%\SoundChips\Y8960OpllCore.c
**   opllex-eg-probe.exe
**
** Exit status is non-zero if any check fails.
*/
#include <stdio.h>
#include "Y8960OpllCore.h"

#define RATE    49716
#define SAMPLES 4972    /* 100 ms */

static int fails = 0;
static void check(const char *what, int ok)
{
    printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/* The user voice on ch0, block 4, F-Num 290, and the EG level of one slot
** (0 the modulator, 1 the carrier) 100 ms after the key-on. The slot under test
** sounds as a sustained tone (EGT = 1) with the given AR, DR and SL; the other
** keeps AR = DR = 15, SL = 0. */
static unsigned egAfterNote(int slot, int ar, int dr, int sl, int delay, int keyOff)
{
    Y8960OPLL *o = Y8960OPLL_new(3579545, RATE);
    uint8_t arDr = (uint8_t)((ar << 4) | dr);
    uint8_t slRr = (uint8_t)((sl << 4) | 0x0F);
    unsigned eg;
    int i;

    Y8960OPLL_reset(o);
    Y8960OPLL_writeReg(o, 0x00, 0x21);                     /* EGT = 1, ML = 1 */
    Y8960OPLL_writeReg(o, 0x01, 0x21);
    Y8960OPLL_writeReg(o, 0x02, slot == 0 ? 0x10 : 0x3F);  /* modulator TL */
    Y8960OPLL_writeReg(o, 0x03, 0x00);
    Y8960OPLL_writeReg(o, 0x04, slot == 0 ? arDr : 0xFF);
    Y8960OPLL_writeReg(o, 0x05, slot == 1 ? arDr : 0xFF);
    Y8960OPLL_writeReg(o, 0x06, slot == 0 ? slRr : 0x0F);
    Y8960OPLL_writeReg(o, 0x07, slot == 1 ? slRr : 0x0F);
    Y8960OPLL_writeReg(o, 0x30, 0x00);                     /* user voice, volume 0 */
    Y8960OPLL_writeReg(o, 0x10, 0x22);
    for (i = 0; i < delay; i++) Y8960OPLL_calc(o);
    Y8960OPLL_writeReg(o, 0x20, 0x19);                     /* key on, block 4 */
    for (i = 0; i < SAMPLES; i++) Y8960OPLL_calc(o);
    if (keyOff) {
        Y8960OPLL_writeReg(o, 0x20, 0x09);                 /* key off */
        for (i = 0; i < SAMPLES; i++) Y8960OPLL_calc(o);
    }
    eg = o->slot[slot].eg_out;
    Y8960OPLL_delete(o);
    return eg;
}

static unsigned egAfter(int slot, int ar, int dr, int sl, int delay)
{
    return egAfterNote(slot, ar, dr, sl, delay, 0);
}

/* The highest EG level any DR and key-on time leave a slot at, with SL = 0. */
static unsigned worstAtSl0(int slot, int ar)
{
    unsigned worst = 0;
    int dr, delay;

    for (dr = 0; dr < 16; dr++) {
        for (delay = 0; delay < 16; delay++) {
            unsigned eg = egAfter(slot, ar, dr, 0, delay);
            if (eg > worst) {
                worst = eg;
                printf("  slot %d AR %2d: DR %2d, key-on after %2d samples, eg_out %u\n",
                       slot, ar, dr, delay, eg);
            }
        }
    }
    return worst;
}

int main(void)
{
    unsigned a, b, c, d;

    a = egAfter(1, 15, 15, 0, 0);
    b = egAfter(1, 15, 15, 0, 0);
    check("the same note twice gives the same level", a == b);

    check("SL = 0 keeps the carrier at its peak (AR 15, any DR)",   worstAtSl0(1, 15) == 0);
    check("SL = 0 keeps the carrier at its peak (AR 10, any DR)",   worstAtSl0(1, 10) == 0);
    check("SL = 0 keeps the modulator at its peak (AR 15, any DR)", worstAtSl0(0, 15) == 0);

    /* The control: with SL = 3 a fast DR still decays to 3 * 8, a stopped one
    ** stays at the peak. */
    c = egAfter(1, 15, 15, 3, 0);
    d = egAfter(1, 15, 0, 3, 0);
    printf("  carrier SL 3: DR 15 eg_out %u, DR 0 eg_out %u\n", c, d);
    check("SL = 3 still decays to its level with DR 15", c == 3 * 8);
    check("SL = 3 stays at the peak with DR 0", d == 0);

    /* Holding at SL is for DECAY only: after the key-off, RR = 15 takes the
    ** slot down from wherever it sustained. */
    c = egAfterNote(1, 15, 15, 0, 0, 1);
    d = egAfterNote(1, 15, 15, 3, 0, 1);
    printf("  carrier 100 ms after key-off: SL 0 eg_out %u, SL 3 eg_out %u\n", c, d);
    check("the key-off releases a slot sustained at SL = 0", c > 3 * 8);
    check("the key-off releases a slot sustained at SL = 3", d > 3 * 8);

    printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
