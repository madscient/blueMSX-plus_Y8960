/* Hash of a long run of random notes through the core: the YM2151 must not change, and a YM2164 whose software leaves
** bit 7 of TL and the test register alone must sound the same. OLD builds against the core before the change. */
#include <stdio.h>
#include <stdlib.h>
#include "MameYM2151.h"
#include "SaveState.h"
SaveState* saveStateOpenForWrite(const char* f) { return NULL; }
SaveState* saveStateOpenForRead(const char* f) { return NULL; }
void saveStateClose(SaveState* s) { }
void saveStateSetBuffer(SaveState* s, const char* n, void* b, UInt32 l) { }
void saveStateGetBuffer(SaveState* s, const char* n, void* b, UInt32 l) { }
void saveStateSet(SaveState* s, const char* n, UInt32 v) { }
UInt32 saveStateGet(SaveState* s, const char* n, UInt32 d) { return d; }
DbgRegisterBank* dbgDeviceAddRegisterBank(DbgDevice* d, const char* n, UInt32 c) { return NULL; }
void dbgRegisterBankAddRegister(DbgRegisterBank* b, int i, const char* n, UInt8 w, UInt32 v) { }
char* langDbgRegs(void) { return ""; }
MixerVoices* mixerAttachVoices(Mixer* m, Int32 h, Int32 n, const char* const* names, float s) { return NULL; }
static void ts(void* r, int t, int c) { }
static void irq(void* r, int i) { }
static void wp(void* r, UInt32 p, UInt8 v) { }
static const YM2151Callbacks cb = { ts, ts, irq, irq, wp };
static UInt32 seed;
static UInt32 rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 8; }

static void play(const char* name, MameYm2151* c, int tlMask, int test)
{
    unsigned long long h = 1469598103934665603ULL; int n, i, loud = 0; Int16 l, r;
    seed = 2164;
    for (n = 0; n < 40000; n++) {
        int a = rnd() % 0xf8 + 8, v = rnd() & 0xff;
        if (a == 0x09 || a == 0x14) continue;
        if (a >= 0x60 && a < 0x80) v &= rnd() % 3 ? 0x1f | (tlMask & 0x80) : tlMask;
        if (test && n % 50 == 0) { a = 1; v = n % 100 ? 0 : 2; }
        if (n % 3 == 0) { a = 8; v = rnd() & 0x7f; }
        YM2151WriteReg(c, a, v);
        for (i = 0; i < 12; i++) { YM2151UpdateOne(c, &l, &r, 1); h = (h ^ (UInt16)l) * 1099511628211ULL; h = (h ^ (UInt16)r) * 1099511628211ULL; loud += l > 300 || l < -300; }
    }
    printf("%-34s %016llx  loud samples %d of %d\n", name, h, loud, 12 * n);
}
#ifdef OLD
#define MAKE(v) YM2151Create(NULL, &cb, "core", 3579545, 3579545 / 64)
#else
#define MAKE(v) YM2151Create(NULL, &cb, "core", v, 3579545, 3579545 / 64)
#endif
int main(void)
{
    play("YM2151, all TL bits, 01h used", MAKE(VARIANT_YM2151), 0xff, 1);
    play("YM2151, TL bit 7 clear", MAKE(VARIANT_YM2151), 0x7f, 0);
    play("YM2164, TL bit 7 clear", MAKE(VARIANT_YM2164), 0x7f, 0);
    play("YM2164, all TL bits, 01h used", MAKE(VARIANT_YM2164), 0xff, 1);
    return 0;
}
