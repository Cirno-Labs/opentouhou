#include "midi/system.h"

#include "midi/system_backend.h"

// Is the rate of the frames that MidiSystem_Advance counts.
#define M_SAMPLE_RATE 48000.0

// Is how far ahead of the backend's clock a message goes out when the
// clocks are lined up again: one mix block of the audio output.
#define M_LEAD (1024 / M_SAMPLE_RATE)

// Is the furthest ahead of the backend's clock that a message may be
// stamped before the clocks are lined up again.
#define M_MAX_AHEAD 0.5

struct MIDI_SYSTEM {
    const ALLOCATOR *allocator;
    MIDI_SYSTEM_BACKEND *backend;
    // Counts the frames rendered since the port opened.
    uint64_t frames;
    // Is the backend's time at frame 0.
    double anchor;
    // Tells whether anchor has been set by a first message.
    bool anchored;
};

RESULT MidiSystem_Open(
    const char *const port, const ALLOCATOR *const allocator,
    MIDI_SYSTEM **const out)
{
    *out = nullptr;
    MIDI_SYSTEM_BACKEND *backend = nullptr;
    MUST(MidiSystemBackend_Open(port, allocator, &backend));
    MIDI_SYSTEM *const system = Allocator_AllocZ(allocator, sizeof(*system));
    if (system == nullptr) {
        MidiSystemBackend_Close(backend);
        return FAIL("Out of memory for system MIDI out");
    }
    system->allocator = allocator;
    system->backend = backend;
    *out = system;
    return OK;
}

// Stamps each message with the backend's time of the audio rendered before
// it. The two clocks drift apart, and rendering stops while the music does,
// so a stamp that falls behind the backend's clock, or too far ahead of it,
// lines them up again one mix block ahead.
void MidiSystem_Send(
    MIDI_SYSTEM *const system, const uint8_t *const data, const uint32_t size)
{
    const double now = MidiSystemBackend_GetTime(system->backend);
    const double rendered = (double)system->frames / M_SAMPLE_RATE;
    double at = system->anchor + rendered;
    if (!system->anchored || at < now || at > now + M_MAX_AHEAD) {
        at = now + M_LEAD;
        system->anchor = at - rendered;
        system->anchored = true;
    }
    MidiSystemBackend_Send(system->backend, data, size, at);
}

void MidiSystem_Advance(MIDI_SYSTEM *const system, const size_t frames)
{
    system->frames += frames;
}

void MidiSystem_Close(MIDI_SYSTEM *const system)
{
    if (system == nullptr) {
        return;
    }
    MidiSystemBackend_Close(system->backend);
    Allocator_Free(system->allocator, system, sizeof(*system));
}
