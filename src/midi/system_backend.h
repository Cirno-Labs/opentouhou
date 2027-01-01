#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Drives one platform's MIDI out API. Each platform's system_*.c implements
// these entry points for midi/system.c.

typedef struct MIDI_SYSTEM_BACKEND MIDI_SYSTEM_BACKEND;

// Opens the out port named port, or the first one when port is empty.
// MidiSystemBackend_Close releases it.
RESULT MidiSystemBackend_Open(
    const char *port, const ALLOCATOR *allocator, MIDI_SYSTEM_BACKEND **out);

// Returns the time of the backend's clock, in seconds.
double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *backend);

// Sends one message, a channel message or a SysEx message with its 0xF0, to
// play at the time at of the backend's clock. A backend without timestamps
// sends it at once.
void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *backend, const uint8_t *data, uint32_t size,
    double at);

// Releases the port. Accepts nullptr.
void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *backend);
