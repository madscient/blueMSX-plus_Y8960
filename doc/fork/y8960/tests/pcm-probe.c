/* Probe for the Y8960 turboR PCM and 1-bit sound (Y8960Pcm.c), and for their
** level against the SSGS through the MSX-MIXER block (romMapperY8960Mixer.c).
**
** It links the blocks with stubbed blueMSX services, so it needs neither a
** machine nor a ROM and runs headless. Time is board time; one output sample
** at 44100Hz is about 487 board clocks, a PCM clock period 1364. Every channel
** is synced one sample at a time, as the mixer would do in small steps.
**
** What it checks comes from the cartridge's RTL (v0.9.19: tr_pcm.v,
** ppi_1bit_sound.v, mixier.v):
**  - A5h bit 0 = 0 is the double buffer: a sample goes out at the next tick
**    of a clock that ticks every 1364 board clocks from the reset, whatever
**    is written; bit 0 = 1 puts it out at once
**  - bit 1 = 0 mutes, bit 3 (SEL) gives silence
**  - the PCM is (127 - value) * 64 and the 1-bit sound a step of 2^14, in
**    units where one SSG channel at its maximum in the centre swings 723 * 16
**  - the 1-bit sound follows AAh bit 7 and the ABh bit set/reset of bit 7,
**    and a mode set clears it
**  - only the master applies to the two
** The timing checks compare a PCM step with a 1-bit sound step written at the
** same board time, which goes through the same step source, so whatever delay
** the BlipBuffer's kernel adds cancels out.
**
** Build and run, from a Visual Studio command prompt:
**
**   set SRC=..\..\..\..\blueMSX\Src
**   cl /nologo /W3 /O2 /D_CRT_SECURE_NO_WARNINGS ^
**      /I%SRC%\SoundChips /I%SRC%\Memory /I%SRC%\Common /I%SRC%\Utils ^
**      /I%SRC%\Debugger /I%SRC%\Language /I%SRC%\Board /I%SRC%\Media ^
**      pcm-probe.c pcm-host-stub.c %SRC%\SoundChips\Y8960Pcm.c ^
**      %SRC%\SoundChips\Y8960Ssgs.c %SRC%\SoundChips\BlipBuffer.cpp ^
**      %SRC%\Memory\romMapperY8960Mixer.c
**   pcm-probe.exe
**
** Exit status is non-zero if any check fails.
*/
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "MsxTypes.h"
#include "AudioMixer.h"
#include "Y8960Pcm.h"
#include "Y8960Ssgs.h"
#include "romMapperY8960.h"

extern MixerUpdateCallback probeSync[];
extern void*               probeRef[];
extern int                 probeChannels;
extern UInt32*             boardSysTime;
void probeStateClear(void);

#define RATE    44100
#define FREQ    21477270
/* The RTL's period, not the block's constant: the check has to catch a block
** whose constant is wrong. */
#define PERIOD  1364
#define MAXREC  60000

static int fails = 0;
static void check(const char *what, int ok)
{
    printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static Y8960SsgsChip* ssg;
static Y8960Pcm*      pcm;
static Y8960Keyclick* kc;
static int chSsg, chPcm, chKc;

static UInt64 now;          /* output samples rendered so far */
static UInt32 pcmReset;     /* board time of the PCM's last reset */
static double recSsg[MAXREC], recPcm[MAXREC], recKc[MAXREC];
static int    recLen;

static UInt32 boundary(UInt64 k) { return (UInt32)(k * FREQ / RATE); }

static void fireTicks(UInt32 upTo)
{
    UInt32 t;
    while (y8960PcmPendingTick(pcm, &t) && (Int32)(t - upTo) <= 0) {
        *boardSysTime = t;
        y8960PcmTick(pcm, t);
    }
}

static void renderOne(void)
{
    UInt32 t = boundary(now + 1);
    int c;

    fireTicks(t - 1);
    *boardSysTime = t;
    for (c = 0; c < probeChannels; c++) {
        Int32* buf;
        if (probeSync[c] == NULL) continue;
        buf = probeSync[c](probeRef[c], 1);
        if (recLen < MAXREC) {
            if (c == chSsg) recSsg[recLen] = buf[0];
            if (c == chPcm) recPcm[recLen] = buf[0];
            if (c == chKc)  recKc[recLen]  = buf[0];
        }
    }
    if (recLen < MAXREC) recLen++;
    now++;
}

/* Render until the next output sample would start after board time t. */
static void runTo(UInt32 t)
{
    while ((Int32)(boundary(now + 1) - t) <= 0) renderOne();
    fireTicks(t);
    *boardSysTime = t;
}

static void render(int n) { while (n-- > 0) renderOne(); }
static void startRecording(void) { recLen = 0; }
static UInt32 timeNow(void) { return boundary(now); }

static void pcmWrite(int port, UInt8 v, UInt32 t) { runTo(t); y8960PcmWrite(pcm, port, v, t); }
static void kcWrite(int port, UInt8 v, UInt32 t)  { runTo(t); y8960KeyclickWrite(kc, port, v, t); }

static void ssgWrite(UInt8 r, UInt8 v)
{
    y8960SsgsWriteAddress(ssg, r);
    y8960SsgsWriteData(ssg, v);
}

/* A fresh start for one check: everything reset, then left to settle so the
** BlipBuffers' tails have died away. */
static void settle(void)
{
    UInt32 t = timeNow();
    *boardSysTime = t;
    y8960PcmReset(pcm, t);
    y8960KeyclickReset(kc, t);
    pcmReset = t;
    render(8000);
}

/* The next PCM clock tick after board time t. */
static UInt32 nextTick(UInt32 t) { return pcmReset + ((t - pcmReset) / PERIOD + 1) * PERIOD; }

static double maxAbs(const double* r, int from, int to)
{
    double m = 0;
    int i;
    for (i = from; i < to; i++) if (fabs(r[i]) > m) m = fabs(r[i]);
    return m;
}

static double mean(const double* r, int from, int to)
{
    double s = 0;
    int i;
    for (i = from; i < to; i++) s += r[i];
    return s / (to - from);
}

/* The height of a step at recorded sample k, as the BlipBuffer leaves it:
** what is there 12 to 20 samples later against what was there before. */
static double stepAt(const double* r, int k)
{
    return mean(r, k + 12, k + 20) - mean(r, k - 10, k - 2);
}

/* Where a step first crosses half its height, in samples from `from`. */
static double crossing(const double* r, int from, int to)
{
    double base = mean(r, from - 10, from - 2);
    double h = mean(r, to - 8, to) - base;
    int i;
    for (i = from - 8; i < to; i++) {
        if (fabs(r[i] - base) > fabs(h) / 2) {
            double a = fabs(r[i - 1] - base), b = fabs(r[i] - base);
            return (i - 1) + (fabs(h) / 2 - a) / (b - a) - from;
        }
    }
    return 1e9;
}

/* The fundamental of a recording at f Hz, Hann-windowed. */
static double fundamental(const double* r, int from, int n, double f)
{
    double re = 0, im = 0, pi = 3.14159265358979323846;
    int i;
    for (i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2 * pi * i / (n - 1));
        double ph = 2 * pi * f * (from + i) / RATE;
        re += w * r[from + i] * cos(ph);
        im += w * r[from + i] * sin(ph);
    }
    return sqrt(re * re + im * im);
}

/* The SSG's tone period 112 gives 1789772.5 / 16 / 112 Hz, whose half period
** is exactly 10752 board clocks; the PCM and the 1-bit sound are toggled at
** that, so all three play the same frequency. */
#define TONE_HZ   (1789772.5 / 16 / 112)
#define HALF_TONE 10752

static void squares(int seconds10ths)
{
    UInt32 t = timeNow() + 1000;
    int k, n = (int)((double)seconds10ths / 10 * FREQ / HALF_TONE);
    for (k = 0; k < n; k++) {
        pcmWrite(0, (k & 1) ? 0xFF : 0x00, t);
        kcWrite(0, (k & 1) ? 0x00 : 0x80, t);
        t += HALF_TONE;
    }
    runTo(t);
}

static void levels(double* dbPcm, double* dbKc)
{
    int from = (int)(0.2 * RATE), n = (int)(0.5 * RATE);
    double s, p, k;

    settle();
    ssgWrite(0x00, 112);
    ssgWrite(0x01, 0);
    ssgWrite(0x07, 0xBE);       /* tone on channel A only */
    ssgWrite(0x08, 15);
    ssgWrite(0x20, 0x80);       /* channel A's own volume and pan: unity, centre */
    ssgWrite(0x28, 0x80);
    pcmWrite(1, 0x03, timeNow());
    startRecording();
    squares(8);
    ssgWrite(0x08, 0);

    s = fundamental(recSsg, from, n, TONE_HZ);
    p = fundamental(recPcm, from, n, TONE_HZ);
    k = fundamental(recKc,  from, n, TONE_HZ);
    *dbPcm = 20 * log10(p / s);
    *dbKc  = 20 * log10(k / s);
}

int main(void)
{
    double db1, db2, h1, h2, h3, c1, c2;
    UInt32 t, tick;
    int i, ok;

    romMapperY8960MixerCreate();
    ssg = y8960SsgsCreate(0, "probe");   chSsg = probeChannels - 1;
    pcm = y8960PcmCreate(0);             chPcm = probeChannels - 1;
    kc  = y8960KeyclickCreate(0);        chKc  = probeChannels - 1;
    pcmReset = 0;

    /* 1. silence until told otherwise */
    startRecording();
    render(2000);
    check("after the reset the PCM is silent", maxAbs(recPcm, 0, recLen) == 0);
    t = timeNow() + 300;
    pcmWrite(0, 0x00, t);
    pcmWrite(0, 0xFF, t + 5000);
    render(2000);
    check("muted (A5h = 00h), samples make no sound", maxAbs(recPcm, 0, recLen) == 0);

    /* 2. the single buffer puts a sample out at once, as large as it should be */
    settle();
    pcmWrite(1, 0x03, timeNow());
    t = timeNow() + 15000;
    startRecording();
    pcmWrite(0, 0x00, t);
    kcWrite(0, 0x80, t);
    render(40);
    {
        int at = recLen - 40;
        h1 = stepAt(recPcm, at);
        h2 = stepAt(recKc, at);
        c1 = crossing(recPcm, at, recLen);
        c2 = crossing(recKc, at, recLen);
    }
    printf("  single buffer: PCM step %.0f at %.2f, 1-bit step %.0f at %.2f\n", h1, c1, h2, c2);
    check("single buffer (A5h = 03h): the sample goes out at once", fabs(c1 - c2) < 0.25);
    check("PCM 00h against the 1-bit sound: 127 * 64 to 2^14", fabs(h1 / h2 - 8128.0 / 16384) < 0.01);
    /* From silence again, since the leak moves the level a step starts from. */
    settle();
    pcmWrite(1, 0x03, timeNow());
    startRecording();
    pcmWrite(0, 0xFF, timeNow() + 15000);
    render(40);
    h3 = stepAt(recPcm, recLen - 40);
    printf("  PCM FFh step %.0f\n", h3);
    check("PCM FFh against 00h: -128 * 64 to 127 * 64", fabs(h3 / h1 + 8192.0 / 8128) < 0.005);

    /* 3. the double buffer waits for the next tick */
    settle();
    pcmWrite(1, 0x02, timeNow());
    t = nextTick(timeNow() + 15000) + 300;
    tick = nextTick(t);
    startRecording();
    pcmWrite(0, 0x00, t);
    runTo(tick);
    kcWrite(0, 0x80, tick);
    render(40);
    {
        int at = recLen - 40;
        c1 = crossing(recPcm, at, recLen);
        c2 = crossing(recKc, at, recLen);
        h1 = stepAt(recPcm, at);
    }
    printf("  double buffer: written %u clocks before the tick; PCM at %.2f, the tick at %.2f\n",
           tick - t, c1, c2);
    check("double buffer (A5h = 02h): the sample goes out at the next tick",
          fabs(c1 - c2) < 0.25 && h1 > 1000);

    /* 4. the clock: every 1364 board clocks from the reset, whatever is written */
    settle();
    pcmWrite(1, 0x02, timeNow());
    ok = 1;
    srand(1);
    t = timeNow();
    for (i = 0; i < 400; i++) {
        UInt32 at = t += 50 + (UInt32)(rand() % 3000);
        UInt32 pending;
        if (i % 3 == 0) pcmWrite(1, (UInt8)((rand() & 1) ? 0x02 : 0x03), at);
        /* A value the second stage cannot hold yet, so that one always waits. */
        pcmWrite(0, (UInt8)(i + 1), at);
        if (!y8960PcmPendingTick(pcm, &pending) || (pending - pcmReset) % PERIOD != 0 ||
            (Int32)(pending - at) <= 0 || pending - at > PERIOD) {
            ok = 0;
        }
    }
    check("the clock ticks every 1364 clocks from the reset, writes or not", ok);

    /* 5. a pulse narrower than a period: gone between two ticks, one period
    **    wide across one */
    settle();
    pcmWrite(1, 0x02, timeNow());
    tick = nextTick(timeNow() + 5000);
    startRecording();
    pcmWrite(0, 0x00, tick + 100);
    pcmWrite(0, 0x7F, tick + 800);
    render(60);
    db1 = maxAbs(recPcm, 0, recLen);
    /* Across a tick, against a 1-bit sound pulse from that tick to the next:
    ** the same width gives the ratio of the two heights. The areas are taken
    ** over a short window, the BlipBuffer's leak leaving a long tail. */
    render(2000);
    tick = nextTick(timeNow() + 15000);
    startRecording();
    pcmWrite(0, 0x00, tick - 300);
    kcWrite(0, 0x80, tick);
    pcmWrite(0, 0x7F, tick + 400);
    kcWrite(0, 0x00, tick + PERIOD);
    render(60);
    {
        int at = (int)((UInt64)(tick - boundary(now - recLen)) * RATE / FREQ);
        double ap = 0, ak = 0;
        for (i = at - 8; i < at + 16; i++) { ap += recPcm[i]; ak += recKc[i]; }
        db2 = ap / ak;
    }
    printf("  half-period pulses: between ticks peak %.1f; across a tick %.3f of the 1-bit pulse (same width: %.3f)\n",
           db1, db2, 8128.0 / 16384);
    check("double buffer: a pulse between two ticks makes no sound", db1 < 1);
    check("double buffer: a pulse across a tick lasts one period, from the tick",
          fabs(db2 - 8128.0 / 16384) < 0.02);

    /* 6. SEL gives silence, not the RTL's direct level */
    settle();
    pcmWrite(1, 0x03, timeNow());
    pcmWrite(0, 0x7F, timeNow() + 100);
    startRecording();
    t = timeNow() + 200;
    for (i = 0; i < 40; i++) {
        pcmWrite(1, (UInt8)((i & 1) ? 0x0B : 0x03), t);
        t += HALF_TONE;
    }
    runTo(t);
    check("SEL (A5h bit 3) toggled with A4h = 7Fh stays silent", maxAbs(recPcm, 0, recLen) < 1);
    pcmWrite(1, 0x0B, timeNow());
    startRecording();
    pcmWrite(0, 0x00, timeNow() + 100);
    render(100);
    check("with SEL, samples make no sound", maxAbs(recPcm, 0, recLen) < 1);

    /* 7. the 1-bit sound's bits */
    settle();
    ok = 1;
    t = timeNow() + 100;
    kcWrite(0, 0x80, t);       ok &= y8960KeyclickIsOn(kc) == 1;
    kcWrite(0, 0x7F, t + 10);  ok &= y8960KeyclickIsOn(kc) == 0;
    check("AAh: bit 7 alone sets it", ok);
    ok = 1;
    kcWrite(1, 0x0F, t + 20);  ok &= y8960KeyclickIsOn(kc) == 1;
    kcWrite(1, 0x0E, t + 30);  ok &= y8960KeyclickIsOn(kc) == 0;
    check("ABh: 0Fh sets bit 7, 0Eh clears it", ok);
    ok = 1;
    kcWrite(1, 0x0F, t + 40);
    kcWrite(1, 0x03, t + 50);  ok &= y8960KeyclickIsOn(kc) == 1;
    kcWrite(1, 0x0C, t + 60);  ok &= y8960KeyclickIsOn(kc) == 1;
    check("ABh: setting or clearing another bit leaves it", ok);
    ok = 1;
    kcWrite(1, 0x80, t + 70);  ok &= y8960KeyclickIsOn(kc) == 0;
    kcWrite(1, 0x0F, t + 80);
    kcWrite(1, 0x8F, t + 90);  ok &= y8960KeyclickIsOn(kc) == 0;
    check("ABh: a mode set clears it, 8Fh included", ok);

    /* 8. levels against one SSG channel at its maximum in the centre */
    levels(&db1, &db2);
    printf("  fundamentals against the SSG: PCM %+.2f dB (RTL %+.2f), 1-bit %+.2f dB (RTL %+.2f)\n",
           db1, 20 * log10(16320.0 / 11568), db2, 20 * log10(16384.0 / 11568));
    check("PCM full scale stands to one SSG channel as 16320 to 11568",
          fabs(db1 - 20 * log10(16320.0 / 11568)) < 0.15);
    check("the 1-bit sound stands to one SSG channel as 16384 to 11568",
          fabs(db2 - 20 * log10(16384.0 / 11568)) < 0.15);
    y8960MixerWriteMaster(0x40);
    levels(&h1, &h2);
    y8960MixerWriteMaster(0x80);
    y8960MixerWrite(Y8960_VOL_SSGS, 0x40);
    levels(&h3, &c1);
    y8960MixerWrite(Y8960_VOL_SSGS, 0x80);
    /* The master halves the SSG too, so against it the two stay put; the SSG's
    ** own volume halves it alone. */
    printf("  master 40h: PCM %+.2f dB, 1-bit %+.2f dB; SSG volume 40h: PCM %+.2f dB, 1-bit %+.2f dB\n",
           h1 - db1, h2 - db2, h3 - db1, c1 - db2);
    check("the master applies to both as to the SSG", fabs(h1 - db1) < 0.05 && fabs(h2 - db2) < 0.05);
    check("the SSG's volume does not apply to them",
          fabs(h3 - db1 - 6.02) < 0.1 && fabs(c1 - db2 - 6.02) < 0.1);

    /* 9. a state saved with a sample waiting in the double buffer */
    settle();
    pcmWrite(1, 0x02, timeNow());
    tick = nextTick(timeNow() + 5000);
    pcmWrite(0, 0x00, tick - 500);
    kcWrite(0, 0x80, tick - 400);
    runTo(tick - 300);
    probeStateClear();
    y8960PcmSaveState(pcm, tick - 300);
    y8960KeyclickSaveState(kc);
    /* Scramble everything, then load at the same board time. */
    y8960PcmReset(pcm, tick - 300);
    pcmReset = tick - 300;
    y8960PcmWrite(pcm, 1, 0x03, tick - 300);
    y8960KeyclickReset(kc, tick - 300);
    y8960PcmLoadState(pcm, tick - 300);
    y8960KeyclickLoadState(kc, tick - 300);
    ok = y8960PcmPeek(pcm, 0) == 0x00 && y8960PcmPeek(pcm, 1) == 0x7F && y8960PcmPeek(pcm, 2) == 0x02;
    ok &= y8960PcmPendingTick(pcm, &t) && t == tick;
    check("a saved state keeps the waiting sample and the tick it waits for", ok);
    check("a saved state keeps the 1-bit sound", y8960KeyclickIsOn(kc) == 1);
    probeStateClear();
    y8960PcmLoadState(pcm, timeNow());
    y8960KeyclickLoadState(kc, timeNow());
    ok = y8960PcmPeek(pcm, 0) == 0x7F && y8960PcmPeek(pcm, 1) == 0x7F && y8960PcmPeek(pcm, 2) == 0x00;
    check("a state from before the PCM loads it as reset, the 1-bit sound off",
          ok && y8960KeyclickIsOn(kc) == 0);

    printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
