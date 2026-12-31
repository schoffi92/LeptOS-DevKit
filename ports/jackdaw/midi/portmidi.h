/* portmidi.h - as much of PortMidi's interface as Jackdaw uses. LeptOS has no
 * MIDI devices, so there are none here (../leptos.c); Jackdaw's own keyboard
 * for notes ("MIDI QWERTY") does not need them. */
#ifndef PORTMIDI_H
#define PORTMIDI_H
#include <stdint.h>

typedef enum { pmNoError = 0, pmNoData = 0, pmGotData = 1, pmHostError = -10000, pmInvalidDeviceId } PmError;
typedef void PmStream;
typedef int PmDeviceID;
typedef int32_t PmTimestamp;
typedef uint32_t PmMessage;
typedef PmTimestamp (*PmTimeProcPtr)(void *);
typedef struct { PmMessage message; PmTimestamp timestamp; } PmEvent;
typedef struct {
    int structVersion;
    const char *interf;
    char *name;
    int input, output, opened, is_virtual;
} PmDeviceInfo;

#define Pm_Message(status, data1, data2) \
    ((((uint32_t)(data2) << 16) & 0xFF0000) | (((data1) << 8) & 0xFF00) | ((status) & 0xFF))
#define Pm_MessageStatus(msg) ((msg) & 0xFF)
#define Pm_MessageData1(msg) (((msg) >> 8) & 0xFF)
#define Pm_MessageData2(msg) (((msg) >> 16) & 0xFF)

PmError Pm_Initialize(void);
PmError Pm_Terminate(void);
int Pm_CountDevices(void);
const PmDeviceInfo *Pm_GetDeviceInfo(PmDeviceID id);
const char *Pm_GetErrorText(PmError error);
PmError Pm_OpenInput(PmStream **stream, PmDeviceID device, void *driver, int32_t size, PmTimeProcPtr time, void *info);
PmError Pm_OpenOutput(PmStream **stream, PmDeviceID device, void *driver, int32_t size, PmTimeProcPtr time, void *info, int32_t latency);
PmError Pm_Close(PmStream *stream);
int Pm_Read(PmStream *stream, PmEvent *events, int32_t length);
PmError Pm_Write(PmStream *stream, PmEvent *events, int32_t length);
#endif
