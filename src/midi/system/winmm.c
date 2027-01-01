#include "midi/system_backend.h"

#include <windows.h>
#include <mmsystem.h>
#include <string.h>

// Sends through winmm, which has no timestamps: each message goes out at
// once from the audio render, which runs one block ahead of the output.

// Is the longest SysEx message sent; longer ones are dropped.
#define M_SYSEX_SIZE 1024

// Is how many milliseconds a SysEx message may take to go out.
#define M_SYSEX_WAIT 1000

// Is the longest port name in UTF-8, with its NUL.
#define M_NAME_SIZE 128

struct MIDI_SYSTEM_BACKEND {
    const ALLOCATOR *allocator;
    HMIDIOUT out;
    char sysex[M_SYSEX_SIZE];
};

// Finds the device that name picks: the one of that name, or the first one
// when name is empty.
static bool M_FindDevice(const char *const name, UINT *const out)
{
    const UINT count = midiOutGetNumDevs();
    if (name[0] == '\0') {
        *out = 0;
        return count > 0;
    }
    for (UINT i = 0; i < count; i++) {
        MIDIOUTCAPSW caps;
        if (midiOutGetDevCapsW(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            continue;
        }
        char utf8[M_NAME_SIZE];
        const int size = WideCharToMultiByte(
            CP_UTF8, 0, caps.szPname, -1, utf8, M_NAME_SIZE, nullptr, nullptr);
        if (size > 0 && strcmp(utf8, name) == 0) {
            *out = i;
            return true;
        }
    }
    return false;
}

RESULT MidiSystemBackend_Open(
    const char *const port, const ALLOCATOR *const allocator,
    MIDI_SYSTEM_BACKEND **const out)
{
    *out = nullptr;
    UINT device = 0;
    FAIL_IF(
        !M_FindDevice(port, &device), "No MIDI out port named \"%s\"", port);
    MIDI_SYSTEM_BACKEND *const backend =
        Allocator_AllocZ(allocator, sizeof(*backend));
    FAIL_IF(backend == nullptr, "Out of memory for winmm MIDI out");
    backend->allocator = allocator;
    const MMRESULT opened =
        midiOutOpen(&backend->out, device, 0, 0, CALLBACK_NULL);
    if (opened != MMSYSERR_NOERROR) {
        Allocator_Free(allocator, backend, sizeof(*backend));
        return FAIL("Cannot open MIDI out port %u", device);
    }
    *out = backend;
    return OK;
}

double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *const)
{
    return (double)GetTickCount64() / 1000.0;
}

static void M_SendSysEx(
    MIDI_SYSTEM_BACKEND *const backend, const uint8_t *const data,
    const uint32_t size)
{
    if (size > M_SYSEX_SIZE) {
        return;
    }
    memcpy(backend->sysex, data, size);
    MIDIHDR header = {
        .lpData = backend->sysex,
        .dwBufferLength = size,
    };
    if (midiOutPrepareHeader(backend->out, &header, sizeof(header))
        != MMSYSERR_NOERROR) {
        return;
    }
    if (midiOutLongMsg(backend->out, &header, sizeof(header))
        == MMSYSERR_NOERROR) {
        // Reads the flags afresh each time, as winmm sets them.
        const volatile DWORD *const flags = &header.dwFlags;
        for (int i = 0; i < M_SYSEX_WAIT && !(*flags & MHDR_DONE); i++) {
            Sleep(1);
        }
    }
    midiOutUnprepareHeader(backend->out, &header, sizeof(header));
}

void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *const backend, const uint8_t *const data,
    const uint32_t size, const double)
{
    if (data[0] == 0xf0) {
        M_SendSysEx(backend, data, size);
        return;
    }
    DWORD message = 0;
    for (uint32_t i = 0; i < size && i < 3; i++) {
        message |= (DWORD)data[i] << (8 * i);
    }
    midiOutShortMsg(backend->out, message);
}

void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *const backend)
{
    if (backend == nullptr) {
        return;
    }
    midiOutReset(backend->out);
    midiOutClose(backend->out);
    Allocator_Free(backend->allocator, backend, sizeof(*backend));
}
