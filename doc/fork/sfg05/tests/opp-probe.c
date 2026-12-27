/* SFG-01 and SFG-05 as shipped (mapper, wrapper, core), against Nuked-OPM where the YM2164 has a level that moves.
** Expected values are the documents' (64/1024/2048 clocks, 01h/09h) or Nuked-OPM's own output, not this core's formulae. */
#include "romMapperSfg05.c"
#include "SoundState.h"
#include "opm.h"

void probeRun(UInt32 span);

static SlotWrite cbWrite; static void* cbRef;
void slotRegister(int slot, int sslot, int startpage, int pages, SlotRead r, SlotRead p, SlotWrite w, SlotEject e, void* ref) { cbWrite = w; cbRef = ref; }
void slotUnregister(int slot, int sslot, int startpage) { }
void slotMapPage(int slot, int sslot, int page, UInt8* d, int re, int we) { }
static DeviceCallbacks dev;
int  deviceManagerRegister(int type, DeviceCallbacks* c, void* ref) { dev = *c; return 1; }
void deviceManagerUnregister(int handle) { }
static DebugCallbacks dbg;
int  debugDeviceRegister(DbgDeviceType type, const char* name, DebugCallbacks* c, void* ref) { dbg = *c; return 1; }
void debugDeviceUnregister(int handle) { }
static char bank[4096]; static UInt32 bankCount; static int bankAdded;
DbgRegisterBank* dbgDeviceAddRegisterBank(DbgDevice* d, const char* n, UInt32 c) { bank[0] = 0; bankCount = c; bankAdded = 0; return NULL; }
void dbgRegisterBankAddRegister(DbgRegisterBank* b, int i, const char* n, UInt8 w, UInt32 v) { if (i < 20) sprintf(bank + strlen(bank), "%s=%02x ", n, v); bankAdded++; }
char* langRomTypeSfg01(void) { return "SFG-01"; }
char* langDbgDevSfg05(void) { return "SFG-05"; }
char* langDbgRegs(void) { return ""; }
void* archSemaphoreCreate(int n) { return NULL; }
void archSemaphoreDestroy(void* s) { }
void archSemaphoreSignal(void* s) { }
void archSemaphoreWait(void* s, int t) { }
MidiIO* midiIoCreate(MidiIOCb cb, void* ref) { return NULL; }
void midiIoDestroy(MidiIO* m) { }
void midiIoTransmit(MidiIO* m, UInt8 v) { }
MidiIO* ykIoCreate() { return NULL; }
void ykIoDestroy(MidiIO* m) { }
int ykIoGetKeyState(MidiIO* m, int k) { return 0; }
void boardSetDataBus(UInt8 v, UInt8 d, int s) { }
void boardEndBoost(void) { }
static MixerUpdateCallback update; static MixerStateCallback stateCb; static void* chipRef;
Int32 mixerRegisterChannel(Mixer* m, Int32 t, Int32 st, MixerUpdateCallback u, MixerSetSampleRateCallback s, void* ref) { update = u; chipRef = ref; return 1; }
void mixerUnregisterChannel(Mixer* m, Int32 h) { }
void mixerSetStateCallback(Mixer* m, Int32 h, MixerStateCallback cb) { stateCb = cb; }
/* The chip's own rate, so that one mixer sample is one chip sample. */
UInt32 mixerGetSampleRate(Mixer* m) { return 3579545 / 64; }
MixerVoices* mixerAttachVoices(Mixer* m, Int32 h, Int32 n, const char* const* names, float s) { return NULL; }
void saveStateClose(SaveState* s) { }
SaveState* saveStateOpenForRead(const char* f) { return NULL; }
SaveState* saveStateOpenForWrite(const char* f) { return NULL; }

static UInt32 at[8]; static int hits;
void boardSetIntUnit(UInt32 irq, const void* unit) { if (irq == BOARD_INT_YM2151 && hits < 8) at[hits++] = boardSystemTime(); }
void boardClearIntUnit(UInt32 irq, const void* unit) { }

static int fails;
static void check(const char* what, int ok) { printf("  %-74s %s\n", what, ok ? "ok" : "FAIL"); fails += !ok; }
static void reg(UInt8 r, UInt8 v) { cbWrite(cbRef, 0x3ff0, r); cbWrite(cbRef, 0x3ff1, v); }

static int perCount(int timer, int n)
{
    int guard = 0;
    UInt8 go = timer ? 0x2A : 0x15;
    hits = 0;
    if (timer) reg(0x12, (UInt8)n); else { reg(0x10, (UInt8)(n >> 2)); reg(0x11, (UInt8)(n & 3)); }
    reg(0x14, go);
    while (hits < 4 && guard++ < 200000) { int b = hits; probeRun(6 * 32); if (hits != b) reg(0x14, go); }
    reg(0x14, 0x30);
    if (hits < 4 || at[3] - at[2] != at[2] - at[1]) return -1;
    return (int)((at[3] - at[2]) / 6 / ((timer ? 256 : 1024) - n));
}

static SoundChipState st;
static int level(int c, int k) { static const int seen[4] = { 0, 2, 1, 3 }; stateCb(chipRef, &st); return st.fm.ch[c].op[seen[k]].total / 3; }

/* Loudest over quietest 10 ms of a note with a deep, fast amplitude LFO; 1 while the LFO is held. */
static double swing(int testReg)
{
    double lo = 1e30, hi = 0; int w, i;
    dev.reset(cbRef);
    reg(0x20, 0xC7); reg(0x28, 0x4A); reg(0x38, 0x03);
    for (i = 0; i < 4; i++) { reg((UInt8)(0x40 + 8 * i), 1); reg((UInt8)(0x60 + 8 * i), i == 3 ? 0 : 127); reg((UInt8)(0x80 + 8 * i), 31); reg((UInt8)(0xA0 + 8 * i), i == 3 ? 0x80 : 0); reg((UInt8)(0xE0 + 8 * i), 0x0F); }
    reg(0x18, 0xC8); reg(0x19, 0x20); reg(0x1B, 2);
    if (testReg) reg((UInt8)testReg, 2);
    reg(0x08, 0x78);
    update(chipRef, 1000);
    for (w = 0; w < 60; w++) { Int32* b = update(chipRef, 559); double e = 0; for (i = 0; i < 559; i++) e += (double)b[2 * i] * b[2 * i]; if (e < lo) lo = e; if (e > hi) hi = e; }
    return hi == 0 ? -1 : lo == 0 ? 1e9 : hi / lo;
}

/* ---- Nuked-OPM as a YM2164, one register write or sample at a time ---- */
static opm_t nk;
static void nkClock(int n) { int32_t o[2]; uint8_t a, b, c; while (n--) OPM_Clock(&nk, o, &a, &b, &c); }
static void nkReg(UInt8 r, UInt8 v) { OPM_Write(&nk, 0, r); nkClock(32); OPM_Write(&nk, 1, v); nkClock(96); }

/* Number of samples a level takes to stop, and where; -1 if it was not moving. */
static int stepsHere(int c, int k, int* end)
{
    int n, last = level(c, k), moved = 0;
    for (n = 1; n <= 300000; n++) { int l; update(chipRef, 1); l = level(c, k); if (l != last) { moved = n; last = l; } else if (n - moved > 600) break; }
    *end = last; return moved;
}
static int stepsNuked(int c, int k, int* end)
{
    int n, s = c + 8 * k, last = nk.opp_tl[s], moved = 0;
    for (n = 1; n <= 300000; n++) { nkClock(32); if (nk.opp_tl[s] != last) { moved = n; last = nk.opp_tl[s]; } else if (n - moved > 600) break; }
    *end = last; return moved;
}

int main(void)
{
    static const int sizes[] = { SFG01_ROM_SIZE, SFG05_ROM_SIZE };
    static const struct { int c, k, wait, from, to; } R[] = {
        { 0, 0, 0x00, 0, 127 }, { 0, 3, 0x10, 0, 127 }, { 7, 0, 0x10, 0, 127 }, { 7, 3, 0x01, 127, 0 },
        { 3, 1, 0x20, 100, 20 }, { 4, 2, 0xFF, 10, 14 }, { 5, 2, 0x07, 64, 64 }, { 1, 1, 0x03, 0, 1 }, { 2, 2, 0x03, 1, 0 } };
    static char text[200];
    int s, i, e1, e2, n1, n2, k, c, ok;

    for (s = 0; s < 2; s++) {
        int opp = s == 1, b = opp ? 2048 : 1024;
        printf("%s\n", opp ? "SFG-05 (YM2164)" : "SFG-01 (YM2151)");
        if (!romMapperSfg05Create("probe", NULL, sizes[s], 1, 0, 0)) return 2;
        check("timer A: 64 clocks a count at 1023, 1000, 0", perCount(0, 1023) == 64 && perCount(0, 1000) == 64 && perCount(0, 0) == 64);
        sprintf(text, "timer B: %d clocks a count at 255, 254, 192, 0", b);
        check(text, perCount(1, 255) == b && perCount(1, 254) == b && perCount(1, 192) == b && perCount(1, 0) == b);
        { double f = swing(0), t1 = swing(1), t9 = swing(9);
          printf("  LFO swing: %.1f, with 01h=2 %.1f, with 09h=2 %.1f\n", f, t1, t9);
          check("the LFO moves the note", f > 10);
          check("01h holds the LFO only on the YM2151", opp ? t1 > 10 : t1 > 0 && t1 < 1.2);
          check("09h holds the LFO only on the YM2164", opp ? t9 > 0 && t9 < 1.2 : t9 > 10); }
        dev.reset(cbRef);
        for (i = 0; i < 8; i++) reg((UInt8)i, (UInt8)(0xA0 + i));
        dbg.getDebugInfo(cbRef, NULL);
        printf("  debugger: %s... %d of %d\n", bank, bankAdded, bankCount);
        check("the debugger fills its bank", bankAdded == (int)bankCount);

        if (!opp) {
            dev.reset(cbRef);
            for (i = 0; i < 8; i++) reg((UInt8)i, 0x10);
            reg(0x60, 0x00); reg(0x60, 0xFF);
            check("TL bit 7 is ignored: the level is there at once", level(0, 0) == 127 * 8);
        }
        else {
            dev.reset(cbRef);
            for (i = 0; i < 8; i++) reg((UInt8)i, 0x10);
            reg(0x60, 0x7F);
            check("bit 7 clear: the level is there at once", level(0, 0) == 127 * 8);
            for (i = 0; i < (int)(sizeof R / sizeof *R); i++) {
                UInt8 t = (UInt8)(0x60 + R[i].c + 8 * R[i].k);
                dev.reset(cbRef);
                OPM_Reset(&nk, opm_flags_ym2164);
                reg((UInt8)R[i].c, (UInt8)R[i].wait); reg(t, (UInt8)R[i].from); update(chipRef, 600);
                nkReg((UInt8)R[i].c, (UInt8)R[i].wait); nkReg(t, (UInt8)R[i].from); nkClock(32 * 600);
                reg(t, (UInt8)(R[i].to | 0x80)); OPM_Write(&nk, 0, t); nkClock(32); OPM_Write(&nk, 1, (UInt8)(R[i].to | 0x80));
                n1 = stepsHere(R[i].c, R[i].k, &e1); n2 = stepsNuked(R[i].c, R[i].k, &e2);
                /* The two start at different points of one wait. */
                sprintf(text, "ch %d op %d wait %02X TL %3d>%3d: %6d samples to %4d; Nuked %6d to %4d", R[i].c, R[i].k, R[i].wait, R[i].from, R[i].to, n1, e1, n2, e2);
                check(text, e1 == e2 && (n1 > 0) == (n2 > 0) && abs(n1 - n2) <= R[i].wait + 5);
            }
            dev.reset(cbRef);
            for (i = 0; i < 8; i++) reg((UInt8)i, (UInt8)i);
            for (i = 0; i < 32; i++) reg((UInt8)(0x60 + i), 0xFF);
            update(chipRef, 840);
            for (ok = 1, c = 0; c < 8; c++) for (k = 0; k < 4; k++) ok &= abs(level(c, k) - 840 / (c + 1)) <= 1;
            check("each channel moves its four operators at its own speed", ok);
            reg(0x03, 0x20); reg(0x7B, 0x05);
            check("clearing bit 7 on the way ends it at once", level(3, 3) == 40);
            update(chipRef, 500);
            check("... and it stays there", level(3, 3) == 40);
        }
        dev.destroy(cbRef);
    }
    printf("%d failed\n", fails);
    return fails != 0;
}
