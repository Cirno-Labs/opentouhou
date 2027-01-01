#include "midi/system_backend.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>
#include <string.h>

// Sends through CoreMIDI, which plays each packet at its timestamp in host
// time units.

// Is the size of the packet list, which holds the longest SysEx message.
#define M_PACKETS_SIZE 1024

// Is the longest port name in UTF-8, with its NUL.
#define M_NAME_SIZE 256

struct MIDI_SYSTEM_BACKEND {
    const ALLOCATOR *allocator;
    MIDIClientRef client;
    MIDIPortRef port;
    MIDIEndpointRef destination;
    // Converts host time units to nanoseconds, as numer / denom.
    mach_timebase_info_data_t timebase;
};

// Tells whether the display name of endpoint is name.
static bool M_IsNamed(const MIDIEndpointRef endpoint, const char *const name)
{
    CFStringRef display = nullptr;
    const OSStatus got = MIDIObjectGetStringProperty(
        endpoint, kMIDIPropertyDisplayName, &display);
    if (got != noErr || display == nullptr) {
        return false;
    }
    char utf8[M_NAME_SIZE];
    const bool converted =
        CFStringGetCString(display, utf8, M_NAME_SIZE, kCFStringEncodingUTF8);
    CFRelease(display);
    return converted && strcmp(utf8, name) == 0;
}

// Finds the destination that name picks: the one of that name, or the first
// one when name is empty.
static MIDIEndpointRef M_FindDestination(const char *const name)
{
    const ItemCount count = MIDIGetNumberOfDestinations();
    for (ItemCount i = 0; i < count; i++) {
        const MIDIEndpointRef endpoint = MIDIGetDestination(i);
        if (name[0] == '\0' || M_IsNamed(endpoint, name)) {
            return endpoint;
        }
    }
    return 0;
}

static RESULT M_OpenPort(
    MIDI_SYSTEM_BACKEND *const backend, const char *const port)
{
    backend->destination = M_FindDestination(port);
    FAIL_IF(
        backend->destination == 0, "No CoreMIDI destination named \"%s\"",
        port);
    const CFStringRef name = CFSTR("OpenTouhou");
    const OSStatus client =
        MIDIClientCreate(name, nullptr, nullptr, &backend->client);
    FAIL_IF(client != noErr, "Cannot create a CoreMIDI client");
    const CFStringRef port_name = CFSTR("MIDI out");
    const OSStatus created =
        MIDIOutputPortCreate(backend->client, port_name, &backend->port);
    FAIL_IF(created != noErr, "Cannot create a CoreMIDI port");
    return OK;
}

RESULT MidiSystemBackend_Open(
    const char *const port, const ALLOCATOR *const allocator,
    MIDI_SYSTEM_BACKEND **const out)
{
    *out = nullptr;
    MIDI_SYSTEM_BACKEND *const backend =
        Allocator_AllocZ(allocator, sizeof(*backend));
    FAIL_IF(backend == nullptr, "Out of memory for CoreMIDI out");
    backend->allocator = allocator;
    mach_timebase_info(&backend->timebase);
    const RESULT result = M_OpenPort(backend, port);
    if (!IS_OK(result)) {
        MidiSystemBackend_Close(backend);
        return result;
    }
    *out = backend;
    return OK;
}

double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *const backend)
{
    const double nanoseconds = (double)mach_absolute_time()
        * backend->timebase.numer / backend->timebase.denom;
    return nanoseconds / 1e9;
}

void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *const backend, const uint8_t *const data,
    const uint32_t size, const double at)
{
    const double ticks =
        at * 1e9 * backend->timebase.denom / backend->timebase.numer;
    const MIDITimeStamp stamp = ticks < 0.0 ? 0 : (MIDITimeStamp)ticks;
    alignas(MIDIPacketList) uint8_t buffer[M_PACKETS_SIZE];
    MIDIPacketList *const packets = (MIDIPacketList *)buffer;
    MIDIPacket *const packet = MIDIPacketListInit(packets);
    const MIDIPacket *const added =
        MIDIPacketListAdd(packets, sizeof(buffer), packet, stamp, size, data);
    if (added != nullptr) {
        MIDISend(backend->port, backend->destination, packets);
    }
}

void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *const backend)
{
    if (backend == nullptr) {
        return;
    }
    if (backend->port != 0) {
        MIDIPortDispose(backend->port);
    }
    if (backend->client != 0) {
        MIDIClientDispose(backend->client);
    }
    Allocator_Free(backend->allocator, backend, sizeof(*backend));
}
