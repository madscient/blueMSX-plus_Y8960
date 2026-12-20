/* The blueMSX services the Y8960 PCM, 1-bit sound, SSGS and mixer blocks reach
** for, stubbed so they can be linked into a probe on their own.
**
** The mixer stub keeps every callback registered, in order, which is how the
** probe pumps samples out of the chips: their sync functions are static. The
** save state stub keeps the values in memory, so that the probe can save a
** state and load it back. Built alongside pcm-probe.c; see that file for how
** to build it.
*/
#include <string.h>

#include "MsxTypes.h"
#include "AudioMixer.h"
#include "DeviceManager.h"
#include "DebugDeviceManager.h"
#include "Board.h"
#include "IoPort.h"

static UInt32 sysTime = 0;
UInt32* boardSysTime = &sysTime;

#define PROBE_CHANNELS 8
MixerUpdateCallback probeSync[PROBE_CHANNELS];
void*               probeRef[PROBE_CHANNELS];
int                 probeChannels = 0;

Int32 mixerRegisterChannel(Mixer* mixer, Int32 audioType, Int32 stereo,
                           MixerUpdateCallback callback,
                           MixerSetSampleRateCallback rateCallback, void* param)
{
    (void)mixer; (void)audioType; (void)stereo; (void)rateCallback;
    probeSync[probeChannels] = callback;
    probeRef[probeChannels]  = param;
    return ++probeChannels;
}

void mixerUnregisterChannel(Mixer* mixer, Int32 handle)
{
    (void)mixer;
    probeSync[handle - 1] = 0;
}

void   mixerSync(Mixer* mixer) { (void)mixer; }
UInt32 mixerGetSampleRate(Mixer* mixer) { (void)mixer; return 44100; }
Mixer* boardGetMixer() { return 0; }

/* The samples the probe has rendered, from which the DAC's place on the
** mixer's grid is counted. The probe keeps it up to date. */
UInt64 probeRendered = 0;

Int32 mixerSamplePhase(Mixer* mixer, UInt32 time, int phaseBits)
{
    Int64 s = ((Int64)time * 44100 - (Int64)probeRendered * 21477270) * ((Int64)1 << phaseBits);
    (void)mixer;
    return (Int32)(s >= 0 ? s / 21477270 : -((-s + 21477269) / 21477270));
}

void mixerSetStateCallback(Mixer* mixer, Int32 handle, MixerStateCallback callback)
{
    (void)mixer; (void)handle; (void)callback;
}

int  mixerGetBoardFrequency(void) { return 3579545; }
int  emulatorIsFastForwarding(void) { return 0; }
void boardEndBoost(void) {}

MixerVoices* mixerAttachVoices(Mixer* mixer, Int32 handle, Int32 count,
                               const char* const* names, float scale)
{
    (void)mixer; (void)handle; (void)count; (void)names; (void)scale;
    return 0;
}

int  deviceManagerRegister(int type, DeviceCallbacks* callbacks, void* ref)
{
    (void)type; (void)callbacks; (void)ref;
    return 1;
}
void deviceManagerUnregister(int handle) { (void)handle; }

int  debugDeviceRegister(DbgDeviceType type, const char* name, DebugCallbacks* callbacks, void* ref)
{
    (void)type; (void)name; (void)callbacks; (void)ref;
    return 1;
}
void debugDeviceUnregister(int handle) { (void)handle; }

DbgRegisterBank* dbgDeviceAddRegisterBank(DbgDevice* dbgDevice, const char* name, UInt32 count)
{
    (void)dbgDevice; (void)name; (void)count;
    return 0;
}
void dbgRegisterBankAddRegister(DbgRegisterBank* regBank, int index, const char* name,
                                UInt8 width, UInt32 value)
{
    (void)regBank; (void)index; (void)name; (void)width; (void)value;
}

char* langDbgRegs() { return "regs"; }

/* For the machine's own turboR PCM, which the probe reads and writes through
** the handlers it registers. Its timer only feeds its DAC, so it never fires. */
IoPortRead  probeIoRead[256];
IoPortWrite probeIoWrite[256];
void*       probeIoRef[256];

void ioPortRegister(int port, IoPortRead read, IoPortWrite write, void* ref)
{
    probeIoRead[port]  = read;
    probeIoWrite[port] = write;
    probeIoRef[port]   = ref;
}
void ioPortUnregister(int port, void* ref) { (void)port; (void)ref; }

BoardTimer* boardTimerCreate(BoardTimerCb callback, void* ref) { (void)callback; (void)ref; return 0; }
void boardTimerDestroy(BoardTimer* timer) { (void)timer; }
void boardTimerAdd(BoardTimer* timer, UInt32 timeout) { (void)timer; (void)timeout; }
void boardTimerRemove(BoardTimer* timer) { (void)timer; }
void mixerSetEnable(Mixer* mixer, int enable) { (void)mixer; (void)enable; }

char* langDbgDevPcm() { return "pcm"; }
DbgIoPorts* dbgDeviceAddIoPorts(DbgDevice* dbgDevice, const char* name, UInt32 count)
{
    (void)dbgDevice; (void)name; (void)count;
    return 0;
}
void dbgIoPortsAddPort(DbgIoPorts* ioPorts, int index, UInt16 port, DbgIoPortDirection direction, UInt8 value)
{
    (void)ioPorts; (void)index; (void)port; (void)direction; (void)value;
}

/* Save state: one table of section, tag and value. */
typedef struct SaveState SaveState;

#define STATE_ENTRIES 64
static struct {
    char   section[32];
    char   tag[32];
    UInt32 value;
} stateTable[STATE_ENTRIES];
static int  stateCount = 0;
static char stateSection[32];

void probeStateClear(void) { stateCount = 0; }

SaveState* saveStateOpenForRead(const char* fileName)
{
    strncpy(stateSection, fileName, sizeof(stateSection) - 1);
    return (SaveState*)stateSection;
}
SaveState* saveStateOpenForWrite(const char* fileName)
{
    return saveStateOpenForRead(fileName);
}
void saveStateClose(SaveState* state) { (void)state; }

UInt32 saveStateGet(SaveState* state, const char* tag, UInt32 defValue)
{
    int i;
    (void)state;
    for (i = 0; i < stateCount; i++) {
        if (!strcmp(stateTable[i].section, stateSection) && !strcmp(stateTable[i].tag, tag)) {
            return stateTable[i].value;
        }
    }
    return defValue;
}
void saveStateSet(SaveState* state, const char* tag, UInt32 value)
{
    int i;
    (void)state;
    for (i = 0; i < stateCount; i++) {
        if (!strcmp(stateTable[i].section, stateSection) && !strcmp(stateTable[i].tag, tag)) {
            stateTable[i].value = value;
            return;
        }
    }
    if (stateCount < STATE_ENTRIES) {
        strncpy(stateTable[stateCount].section, stateSection, sizeof(stateTable[0].section) - 1);
        strncpy(stateTable[stateCount].tag, tag, sizeof(stateTable[0].tag) - 1);
        stateTable[stateCount].value = value;
        stateCount++;
    }
}
void saveStateGetBuffer(SaveState* state, const char* tag, void* buffer, UInt32 length)
{
    (void)state; (void)tag; (void)buffer; (void)length;
}
void saveStateSetBuffer(SaveState* state, const char* tag, void* buffer, UInt32 length)
{
    (void)state; (void)tag; (void)buffer; (void)length;
}
