/* Save and load in the middle of a moving level, with a small store that keys tags by the real hash of SaveState.c.
** Links MameYM2151.c only; ym2151.c's part of the state did not change. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "MameYM2151.h"
#include "SoundState.h"
#include "SaveState.h"

struct SaveState { int n; };
static struct { UInt32 tag, len; UInt8 data[256]; char name[32]; } e[2048];
static int count, collisions, dropWait;
static SaveState one;
static UInt32 hash(const char* s) { UInt32 t = 0, m = 1; while (*s) { m *= 19219; t += m * *s++; } return t; }
SaveState* saveStateOpenForWrite(const char* f) { count = 0; return &one; }
SaveState* saveStateOpenForRead(const char* f) { return &one; }
void saveStateClose(SaveState* s) { }
void saveStateSetBuffer(SaveState* s, const char* n, void* b, UInt32 l)
{
    int i;
    if (dropWait && !strcmp(n, "tl_wait")) return;
    for (i = 0; i < count; i++) if (e[i].tag == hash(n) && strcmp(e[i].name, n)) { printf("tag collision %s %s\n", e[i].name, n); collisions++; }
    e[count].tag = hash(n); e[count].len = l; memcpy(e[count].data, b, l); strcpy(e[count++].name, n);
}
void saveStateGetBuffer(SaveState* s, const char* n, void* b, UInt32 l) { int i; for (i = 0; i < count; i++) if (e[i].tag == hash(n)) { memcpy(b, e[i].data, l < e[i].len ? l : e[i].len); return; } }
void saveStateSet(SaveState* s, const char* n, UInt32 v) { saveStateSetBuffer(s, n, &v, 4); }
UInt32 saveStateGet(SaveState* s, const char* n, UInt32 d) { saveStateGetBuffer(s, n, &d, 4); return d; }

DbgRegisterBank* dbgDeviceAddRegisterBank(DbgDevice* d, const char* n, UInt32 c) { return NULL; }
void dbgRegisterBankAddRegister(DbgRegisterBank* b, int i, const char* n, UInt8 w, UInt32 v) { }
char* langDbgRegs(void) { return ""; }
MixerVoices* mixerAttachVoices(Mixer* m, Int32 h, Int32 n, const char* const* names, float s) { return NULL; }
static void ts(void* r, int t, int c) { }
static void irq(void* r, int i) { }
static void wp(void* r, UInt32 p, UInt8 v) { }
static const YM2151Callbacks cb = { ts, ts, irq, irq, wp };

static MameYm2151* make(YM2151Variant v) { return YM2151Create(NULL, &cb, "core", v, 3579545, 3579545 / 64); }
static void run(MameYm2151* c, int n) { Int16 l, r; while (n--) YM2151UpdateOne(c, &l, &r, 1); }
static int same(MameYm2151* a, MameYm2151* b, int n)
{
    static SoundFmState x, y; int c, k, i;
    for (i = 0; i < n; i++) {
        YM2151ReadState(a, &x); YM2151ReadState(b, &y);
        for (c = 0; c < 8; c++) for (k = 0; k < 4; k++) if (x.ch[c].op[k].total != y.ch[c].op[k].total) return i;
        run(a, 1); run(b, 1);
    }
    return -1;
}

int main(void)
{
    MameYm2151 *a = make(VARIANT_YM2164), *b = make(VARIANT_YM2164); int i, at, bad = 0;
    for (i = 0; i < 8; i++) YM2151WriteReg(a, i, 0x15 + 13 * i);
    for (i = 0; i < 32; i++) YM2151WriteReg(a, 0x60 + i, 0x80 | (i * 4 + 3));
    run(a, 1234);
    for (i = 0; i < 8; i++) YM2151WriteReg(b, i, 0x55), run(b, 7);
    YM2151SaveState(a); YM2151LoadState(b);
    at = same(a, b, 20000); printf("state in the middle of the steps: %s (%d)\n", at < 0 ? "same for 20000 samples" : "DIFFERS", at); bad += at >= 0;
    /* What a state without the new tag does, and that this test sees the tag missing. */
    dropWait = 1; run(a, 11); YM2151SaveState(a); YM2151LoadState(b);
    at = same(a, b, 20000); printf("without tl_wait: %s\n", at < 0 ? "SAME, the test is blind" : "differs, as it should"); bad += at < 0;
    run(b, 200000); { static SoundFmState y; int c, ok = 1; YM2151ReadState(b, &y); for (c = 0; c < 8; c++) ok &= y.ch[c].op[0].total == 3 * 8 * (c * 4 + 3); printf("... and still arrives: %s\n", ok ? "yes" : "NO"); bad += !ok; }
    printf("tags %d, collisions %d\n", count, collisions);
    return bad || collisions;
}
