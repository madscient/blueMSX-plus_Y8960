/* Probe for the Y8960 turboR PCM and 1-bit sound (Y8960Pcm.c), and for their
** level against the SSGS through the MSX-MIXER block (romMapperY8960Mixer.c).
**
** It links the blocks with stubbed blueMSX services, so it needs neither a
** machine nor a ROM and runs headless. Time is board time; one output sample
** at 44100Hz is about 487 board clocks, a PCM clock period 1368. Every channel
** is synced one sample at a time, as the mixer would do in small steps.
**
** What is expected comes from the RTL of v0.9.23 (tr_pcm.v, mixier.v,
** ppi_1bit_sound.v):
**  - A5h bit 0 = 1 is the double buffer: a sample goes out at the next tick
**    of a clock that ticks every 1368 board clocks from the reset, whatever
**    is written; bit 0 = 0 puts it out at once. Setting bit 0 puts out the
**    sample of the last tick
**  - bit 1 = 0 mutes the whole card, as after a reset; bit 3 (SEL) gives
**    silence
**  - the PCM is (127 - value) * 64 and the 1-bit sound a step of 2^14, in
**    units where one SSG channel at its maximum in the centre swings 723 * 16
**  - the 1-bit sound follows AAh bit 7 and the ABh bit set/reset of bit 7,
**    and a mode set clears it
**  - only the master applies to the two
**  - read, A4h gives the count of the ticks and A5h the comparator over the
**    control. A write to A4h sets the count to 0 unless SEL is on, as the
**    turboR's BIOS needs to play (PCMPLY) and to record (PCMREC). The
**    comparator's reference is silence with SEL, and what is out without; bit
**    4 (SMPL) holds it. Both are set against tr_pcm.v stepped clock by clock,
**    and against blueMSX+'s own turboR PCM (romMapperTurboRPcm.c) where the
**    two mean the same
**  - a high pulse of the 1-bit sound lasts at least 512 clocks of 42.95MHz,
**    set against a model of ppi_1bit_sound.v by the area under the sound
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
**      /I%SRC%\Emulator /I%SRC%\VideoChips /I%SRC%\VideoRender ^
**      pcm-probe.c pcm-host-stub.c %SRC%\SoundChips\Y8960Pcm.c ^
**      %SRC%\SoundChips\DAC.c %SRC%\SoundChips\TimeStretch.c ^
**      %SRC%\SoundChips\Y8960Ssgs.c %SRC%\SoundChips\BlipBuffer.cpp ^
**      %SRC%\Memory\romMapperY8960Mixer.c %SRC%\Memory\romMapperTurboRPcm.c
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
#include "romMapperTurboRPcm.h"
#include "IoPort.h"

extern MixerUpdateCallback probeSync[];
extern void*               probeRef[];
extern int                 probeChannels;
extern UInt32*             boardSysTime;
extern UInt64              probeRendered;
void probeStateClear(void);
extern IoPortRead  probeIoRead[256];
extern IoPortWrite probeIoWrite[256];
extern void*       probeIoRef[256];

#define RATE    44100
#define FREQ    21477270
/* 228 clocks of 3.58MHz, not the block's constant: the check has to catch a
** block whose constant is wrong. */
#define PERIOD  (228 * 6)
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
    probeRendered = now;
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
    pcmWrite(1, 0x02, timeNow());
    startRecording();
    squares(8);
    ssgWrite(0x08, 0);

    s = fundamental(recSsg, from, n, TONE_HZ);
    p = fundamental(recPcm, from, n, TONE_HZ);
    k = fundamental(recKc,  from, n, TONE_HZ);
    *dbPcm = 20 * log10(p / s);
    *dbKc  = 20 * log10(k / s);
}

/* tr_pcm.v as it stands in v0.9.23, one call for one 42.95MHz clock. Every
** register is worked out from the values before the clock. `hold` and `wave`
** are signed levels, silence 0; the input is tied to 0. */
typedef struct {
    int low, counter, da0, da1, control, hold, wave;
} RtlPcm;

static int rtlPcmOut(const RtlPcm* r)    { return (r->control & 0x01) ? r->da1 : r->da0; }
static int rtlPcmFilter(const RtlPcm* r) { return (r->control & 0x08) ? 0 : r->wave; }

static void rtlPcmReset(RtlPcm* r)
{
    memset(r, 0, sizeof(*r));
    r->da0 = r->da1 = 127;
}

static void rtlPcmClock(RtlPcm* r, int enable, int write, int address, UInt8 wdata)
{
    RtlPcm n = *r;
    int    tick = enable && r->low == PERIOD - 1;

    if (enable) n.low = tick ? 0 : r->low + 1;
    if (tick)   n.da1 = r->da0;
    if (write && !address) n.da0 = wdata;
    if (write && !address && !(r->control & 0x08)) n.counter = 0;
    else if (tick)                                 n.counter = (r->counter + 1) & 3;
    if (write && address) n.control = wdata & 0x1f;
    if (enable && !(r->control & 0x10)) n.hold = rtlPcmFilter(r);
    if (enable) n.wave = 127 - rtlPcmOut(r);
    *r = n;
}

/* One board clock is two of the RTL's, the PCM's enable on the second. */
static void rtlPcmBoardClock(RtlPcm* r, int write, int address, UInt8 wdata)
{
    rtlPcmClock(r, 0, write, address, wdata);
    rtlPcmClock(r, 1, 0, 0, 0);
}

static UInt8 rtlPcmRead(const RtlPcm* r, int address)
{
    if (!address) return (UInt8)r->counter;
    return (UInt8)((rtlPcmOut(r) > 127 - r->hold ? 0x00 : 0x80) | r->control);
}

/* Random writes and reads of both registers, against the RTL and against the
** machine's own turboR PCM. That one always sets the sample last written
** against silence for its comparator and always sets its count back, so the
** first is compared with bit 0 clear and SEL holding silence, and the second
** as long as SEL has been off since the last write to A4h. Nothing falls within
** 8 clocks of a tick or 60 of the access before it, which is closer than two
** accesses of an MSX come. */
static void readsAgainstModel(void)
{
    RtlPcm m;
    UInt32 base = timeNow(), clock = 0;
    int    i, badCount = 0, badControl = 0, badPeek = 0, ones = 0, zeros = 0, counts[4] = { 0 };
    int    own = 0, badOwn = 0, ownCount = 1, ownComp = 0, badOut = 0;

    *boardSysTime = base;
    y8960PcmReset(pcm, base);
    rtlPcmReset(&m);
    romMapperTurboRPcmCreate();
    srand(3);
    for (i = 0; i < 40000; i++) {
        UInt32 at = clock + 60 + (UInt32)(rand() % (i & 64 ? 4000 : 300));
        int    port = rand() & 1;
        UInt32 t;

        if (at % PERIOD < 8)           at += 8;
        if (at % PERIOD > PERIOD - 8)  at += 16;
        while (clock < at) { rtlPcmBoardClock(&m, 0, 0, 0); clock++; }
        while (y8960PcmPendingTick(pcm, &t) && (Int32)(t - (base + at)) <= 0) y8960PcmTick(pcm, t);
        *boardSysTime = base + at;
        badOut += y8960PcmPeek(pcm, 1) != rtlPcmOut(&m);

        if (rand() % 3 == 0) {
            UInt8 v = (UInt8)rand();
            if (!port) ownCount = !(m.control & 0x08);
            y8960PcmWrite(pcm, port, v, base + at);
            probeIoWrite[0xA4 + port](probeIoRef[0xA4 + port], (UInt16)(0xA4 + port), v);
            rtlPcmBoardClock(&m, 1, port, v);
            clock++;
        }
        else {
            UInt8 want = rtlPcmRead(&m, port);
            UInt8 peek = y8960PcmPeekPort(pcm, port, base + at);
            UInt8 got  = y8960PcmRead(pcm, port, base + at);
            UInt8 theirs = probeIoRead[0xA4 + port](probeIoRef[0xA4 + port], (UInt16)(0xA4 + port));
            if (got != peek) badPeek++;
            if (port) {
                badControl += got != want;
                if (want & 0x80) ones++; else zeros++;
            }
            else {
                badCount += got != want;
                counts[want]++;
            }
            if (port ? !(m.control & 0x01) && (m.control & 0x08) && m.hold == 0 : ownCount) {
                own++;
                ownComp += port;
                badOwn += got != theirs;
            }
        }
    }
    printf("  reads against the RTL: comparator 1 %d times, 0 %d times; counts %d %d %d %d; %d against the turboR's own, %d of them the comparator\n",
           ones, zeros, counts[0], counts[1], counts[2], counts[3], own, ownComp);
    check("A4h read gives the count of the ticks", badCount == 0);
    check("A5h read gives the control and the comparator", badControl == 0 && ones > 1000 && zeros > 1000);
    check("the sample that is out is the RTL's", badOut == 0);
    check("a peek gives what the read then gives", badPeek == 0);
    check("the reads are those of the machine's own turboR PCM", own > 5000 && ownComp > 1000 && badOwn == 0);
}

/* ppi_1bit_sound.v as it stands in v0.9.21, one call for one 42.95MHz clock. */
typedef struct { int sound, soundD, highCount; } Rtl1bit;

static int rtl1bitClock(Rtl1bit* r, int set, int clear)
{
    Rtl1bit n = *r;
    n.soundD = r->sound;
    if (r->sound && !r->soundD)  n.highCount = 511;
    else if (r->highCount != 0)  n.highCount = r->highCount - 1;
    if (set)   n.sound = 1;
    if (clear) n.sound = 0;
    *r = n;
    return r->sound || r->highCount != 0;
}

/* Toggles the 1-bit sound at the board times in `at`, starting with a rise,
** and returns how many board clocks the sound was high: by its area, in
** units of a long pulse's, and by the model. The centre of the area is set
** against the model's too, in board clocks. */
static double kcUnit = 1;
static void pulseTrain(const UInt32* at, int n, double* got, double* want, double* shift)
{
    UInt32  start;
    UInt32  c, end = at[n - 1] + 600;
    Rtl1bit rtl = { 0, 0, 0 };
    double  area = 0, moment = 0, wantMoment = 0;
    int     i, next = 0, high = 0, first, last;

    settle();
    start = timeNow() + 15000;
    startRecording();
    for (i = 0; i < n; i++) kcWrite(1, (UInt8)((i & 1) ? 0x0E : 0x0F), start + at[i]);
    render(40);

    for (c = 0; c < 2 * end; c++) {
        int hit = next < n && c == 2 * at[next];
        if (rtl1bitClock(&rtl, hit && !(next & 1), hit && (next & 1))) { high++; wantMoment += c / 2.0; }
        if (hit) next++;
    }
    *want = high / 2.0;

    /* Only as far as the step's kernel reaches: the BlipBuffer's leak leaves a
    ** tail, small but far from the pulse, that would move the centre. */
    first = (int)((UInt64)(start - boundary(now - recLen)) * RATE / FREQ) - 10;
    last  = first + 10 + (int)((UInt64)end * RATE / FREQ) + 18;
    for (i = first; i < last && i < recLen; i++) {
        area   += recKc[i];
        moment += recKc[i] * ((double)boundary(now - recLen + i) - start);
    }
    *got   = area / kcUnit;
    *shift = moment / area - wantMoment / high;
}

static void pulseWidths(void)
{
    static const UInt32 widths[] = { 12, 43, 72, 168, 255, 256, 257, 400, 1364 };
    UInt32 at[40];
    double got, want, shift, shift0;
    int    i, k, okShort = 1, okLong = 1, okTrain = 1, okPlace = 1;

    /* The unit: a pulse far longer than the hold. */
    at[0] = 0; at[1] = 2000;
    pulseTrain(at, 2, &got, &want, &shift0);
    kcUnit = got / 2000;

    for (i = 0; i < (int)(sizeof(widths) / sizeof(widths[0])); i++) {
        at[1] = widths[i];
        pulseTrain(at, 2, &got, &want, &shift);
        printf("  1-bit pulse of %4u clocks: sounds %6.1f, the RTL %6.1f; off by %+.0f\n",
               widths[i], got, want, shift - shift0);
        if (fabs(got - want) > 0.03 * want) { if (widths[i] < 256) okShort = 0; else okLong = 0; }
        if (fabs(shift - shift0) > 40) okPlace = 0;
    }
    check("a short 1-bit pulse is kept high for 512 clocks of 42.95MHz", okShort);
    check("a longer 1-bit pulse keeps its width", okLong);
    check("a 1-bit pulse sounds where it was written", okPlace);

    srand(5);
    for (k = 0; k < 200; k++) {
        int n = 2 * (1 + rand() % 16);
        UInt32 t = 0;
        for (i = 0; i < n; i++) { at[i] = t; t += 12 + (UInt32)(rand() % (k & 1 ? 700 : 150)); }
        pulseTrain(at, n, &got, &want, &shift);
        if (fabs(got - want) > 0.03 * want + 4) okTrain = 0;
        if (k < 2) printf("  %d random toggles: high for %.0f clocks, the RTL %.0f\n", n, got, want);
    }
    check("pulses that run into each other's hold sound as the RTL's", okTrain);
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
    pcmWrite(1, 0x02, timeNow());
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
    check("single buffer (A5h = 02h): the sample goes out at once", fabs(c1 - c2) < 0.25);
    check("PCM 00h against the 1-bit sound: 127 * 64 to 2^14", fabs(h1 / h2 - 8128.0 / 16384) < 0.01);
    /* From silence again, since the leak moves the level a step starts from. */
    settle();
    pcmWrite(1, 0x02, timeNow());
    startRecording();
    pcmWrite(0, 0xFF, timeNow() + 15000);
    render(40);
    h3 = stepAt(recPcm, recLen - 40);
    printf("  PCM FFh step %.0f\n", h3);
    check("PCM FFh against 00h: -128 * 64 to 127 * 64", fabs(h3 / h1 + 8192.0 / 8128) < 0.005);

    /* 3. the double buffer waits for the next tick */
    settle();
    pcmWrite(1, 0x03, timeNow());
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
    check("double buffer (A5h = 03h): the sample goes out at the next tick",
          fabs(c1 - c2) < 0.25 && h1 > 1000);

    /* 4. the clock: every 1368 board clocks from the reset, whatever is written */
    settle();
    pcmWrite(1, 0x03, timeNow());
    ok = 1;
    srand(1);
    t = timeNow();
    for (i = 0; i < 400; i++) {
        UInt32 at = t += 50 + (UInt32)(rand() % 3000);
        UInt32 pending;
        if (i % 3 == 0) pcmWrite(1, (UInt8)(0x01 | (rand() & 0x1e)), at);
        /* A value the second stage cannot hold yet, so that one always waits. */
        pcmWrite(0, (UInt8)(i + 1), at);
        if (!y8960PcmPendingTick(pcm, &pending) || (pending - pcmReset) % PERIOD != 0 ||
            (Int32)(pending - at) <= 0 || pending - at > PERIOD) {
            ok = 0;
        }
    }
    check("the clock ticks every 1368 clocks from the reset, writes or not", ok);

    /* 5. a pulse narrower than a period: gone between two ticks, one period
    **    wide across one */
    settle();
    pcmWrite(1, 0x03, timeNow());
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
    pcmWrite(1, 0x02, timeNow());
    pcmWrite(0, 0x7F, timeNow() + 100);
    startRecording();
    t = timeNow() + 200;
    for (i = 0; i < 40; i++) {
        pcmWrite(1, (UInt8)((i & 1) ? 0x0A : 0x02), t);
        t += HALF_TONE;
    }
    runTo(t);
    check("SEL (A5h bit 3) toggled with A4h = 7Fh stays silent", maxAbs(recPcm, 0, recLen) < 1);
    pcmWrite(1, 0x0A, timeNow());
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

    /* 9. the registers read back, and the 1-bit sound's shortest pulse */
    readsAgainstModel();
    settle();
    ok = 1;
    for (i = 0; i < 9; i++) {
        tick = pcmReset + (UInt32)(((timeNow() - pcmReset) / PERIOD + 2 + i) * PERIOD);
        ok &= y8960PcmPeekPort(pcm, 0, tick - 1) == (((tick - pcmReset) / PERIOD - 1) & 3);
        ok &= y8960PcmPeekPort(pcm, 0, tick)     == (((tick - pcmReset) / PERIOD) & 3);
    }
    check("the count steps on the tick, every 1368 clocks from the reset", ok);

    /* A read that passes a tick whose timer has not run yet. The mapper then
    ** asks what to wait for, and drops the timer when there is nothing. */
    settle();
    pcmWrite(1, 0x03, timeNow());
    tick = nextTick(timeNow() + 15000);
    startRecording();
    pcmWrite(0, 0x00, tick - 300);
    *boardSysTime = tick + 20;
    y8960PcmRead(pcm, 0, tick + 20);
    ok = !y8960PcmPendingTick(pcm, &t);
    ok &= y8960PcmPeekPort(pcm, 0, tick + 20) == 1;     /* the write was count 0 */
    render(60);
    check("a read just past a tick lets the waiting sample out",
          ok && stepAt(recPcm, recLen - 60) > 1000);

    /* Back to the single buffer, what waits goes out at once; into the double
    ** buffer, the sample of the last tick comes out until the next. */
    settle();
    pcmWrite(1, 0x03, timeNow());
    tick = nextTick(timeNow() + 5000);
    pcmWrite(0, 0x20, tick - 900);
    ok = y8960PcmPeek(pcm, 1) == 0x7F;
    pcmWrite(1, 0x02, tick - 800);
    ok &= y8960PcmPeek(pcm, 1) == 0x20 && !y8960PcmPendingTick(pcm, &t);
    pcmWrite(0, 0x30, tick - 700);
    pcmWrite(1, 0x03, tick - 600);
    ok &= y8960PcmPeek(pcm, 1) == 0x7F && y8960PcmPendingTick(pcm, &t) && t == tick;
    runTo(tick + 10);
    ok &= y8960PcmPeek(pcm, 1) == 0x30 && !y8960PcmPendingTick(pcm, &t);
    check("turning the double buffer off lets the sample out, turning it on the last tick's", ok);

    pulseWidths();

    /* 10. a state saved with a sample waiting in the double buffer, and with
    **     SEL on, under which a write leaves the count alone */
    settle();
    pcmWrite(1, 0x0B, timeNow());
    tick = nextTick(timeNow() + 5000);
    while ((((tick - pcmReset) / PERIOD) & 3) != 3) tick += PERIOD;
    pcmWrite(0, 0x00, tick - 500);
    kcWrite(0, 0x80, tick - 400);
    runTo(tick - 300);
    probeStateClear();
    y8960PcmSaveState(pcm, tick - 300);
    y8960KeyclickSaveState(kc);
    h1 = y8960PcmPeekPort(pcm, 0, tick - 300);
    /* Scramble everything, then load at the same board time. */
    y8960PcmReset(pcm, tick - 300);
    pcmReset = tick - 300;
    y8960PcmWrite(pcm, 1, 0x02, tick - 300);
    y8960KeyclickReset(kc, tick - 300);
    y8960PcmLoadState(pcm, tick - 300);
    y8960KeyclickLoadState(kc, tick - 300);
    ok = y8960PcmPeek(pcm, 0) == 0x00 && y8960PcmPeek(pcm, 1) == 0x7F && y8960PcmPeek(pcm, 2) == 0x0B;
    ok &= y8960PcmPendingTick(pcm, &t) && t == tick;
    check("a saved state keeps the waiting sample and the tick it waits for", ok);
    check("a saved state keeps the count of the ticks",
          h1 == 2 && y8960PcmPeekPort(pcm, 0, tick - 300) == 2 &&
          y8960PcmPeekPort(pcm, 0, tick) == 3);
    check("a saved state keeps the 1-bit sound", y8960KeyclickIsOn(kc) == 1);
    settle();
    t = timeNow();
    y8960PcmWrite(pcm, 0, 0x34, t);
    y8960PcmWrite(pcm, 1, 0x10, t + 100);
    probeStateClear();
    y8960PcmSaveState(pcm, t + 200);
    y8960PcmReset(pcm, t + 200);
    y8960PcmLoadState(pcm, t + 200);
    ok = y8960PcmPeekPort(pcm, 1, t + 200) == 0x90;
    y8960PcmWrite(pcm, 0, 0x35, t + 300);
    ok &= y8960PcmPeekPort(pcm, 1, t + 300) == 0x10;
    check("a saved state keeps the comparator's held reference", ok);
    probeStateClear();
    y8960PcmLoadState(pcm, timeNow());
    y8960KeyclickLoadState(kc, timeNow());
    ok = y8960PcmPeek(pcm, 0) == 0x7F && y8960PcmPeek(pcm, 1) == 0x7F && y8960PcmPeek(pcm, 2) == 0x00;
    check("a state from before the PCM loads it as reset, the 1-bit sound off",
          ok && y8960KeyclickIsOn(kc) == 0);

    /* 12. the mute over the whole card, by the gains the blocks ask for */
    settle();
    ok = y8960PcmMutesCard(pcm);
    check("the card is muted from the reset on", ok);
    t = timeNow();
    pcmWrite(0, 0x7F, t + 100);
    ok = y8960PcmMutesCard(pcm);
    for (i = 0; i < 64; i++) {
        pcmWrite(1, (UInt8)i, t + 200 + 100 * i);
        ok &= y8960PcmMutesCard(pcm) == !(i & 0x02);
    }
    check("writing A5h mutes the card by bit 1 alone, and A4h does not", ok);
    ok = 1;
    for (i = 0; i < Y8960_VOL_COUNT; i++) ok &= y8960MixerGain((Y8960Volume)i) > 0;
    ok &= y8960MixerMixUnitGain() > 0;
    y8960MixerSetMute(1);
    for (i = 0; i < Y8960_VOL_COUNT; i++) ok &= y8960MixerGain((Y8960Volume)i) == 0;
    ok &= y8960MixerMixUnitGain() == 0;
    y8960MixerSetMute(0);
    for (i = 0; i < Y8960_VOL_COUNT; i++) ok &= y8960MixerGain((Y8960Volume)i) > 0;
    ok &= y8960MixerMixUnitGain() > 0;
    check("the mute takes every block's gain, the PCM's and the 1-bit sound's to 0", ok);
    ok = 1;
    for (i = 0; i < 2; i++) {
        pcmWrite(1, (UInt8)(i << 1), timeNow() + 100);
        probeStateClear();
        y8960PcmSaveState(pcm, timeNow());
        y8960PcmWrite(pcm, 1, (UInt8)(i ? 0x00 : 0x02), timeNow());
        y8960PcmLoadState(pcm, timeNow());
        ok &= y8960PcmMutesCard(pcm) == !i;
    }
    y8960PcmReset(pcm, timeNow());
    ok &= y8960PcmMutesCard(pcm);
    check("a state keeps the mute, and a reset sets it", ok);
    probeStateClear();
    y8960PcmLoadState(pcm, timeNow());
    check("a state from before the mute goes on sounding", !y8960PcmMutesCard(pcm));

    /* 11. the comparator in every setting of A5h, single buffer, all samples:
    **     A4h is ref when bit 4 is set, or stays clear, and value when it is
    **     read */
    settle();
    t = timeNow();
    ok = 1;
    for (i = 0; i < 16 * 256; i++) {
        UInt8 control = (UInt8)((i >> 8) << 1);
        UInt8 value   = (UInt8)i;
        UInt8 ref     = (UInt8)(i * 37 + (i >> 8));
        int   above   = (control & 0x08) ? value > 0x7F : (control & 0x10) && value > ref;
        t += 100;
        y8960PcmWrite(pcm, 1, (UInt8)(control & ~0x10), t);
        y8960PcmWrite(pcm, 0, ref, t + 10);
        y8960PcmWrite(pcm, 1, control, t + 20);
        y8960PcmWrite(pcm, 0, value, t + 30);
        ok &= y8960PcmPeekPort(pcm, 1, t + 60) == (control | (above ? 0x00 : 0x80));
    }
    check("the comparator is against silence with SEL, the sample out without, or held", ok);

    printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
