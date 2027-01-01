#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Sends MIDI messages to a system MIDI out port, each timed by the audio
// that has been rendered before it, so that the music keeps in step with
// the audio clock and needs no timer.

typedef struct MIDI_SYSTEM MIDI_SYSTEM;

// Opens the out port named port, or the first one when port is empty.
// MidiSystem_Close releases it.
RESULT MidiSystem_Open(
    const char *port, const ALLOCATOR *allocator, MIDI_SYSTEM **out);

// Sends one message, a channel message or a SysEx message with its 0xF0, to
// play after the frames that MidiSystem_Advance has counted so far.
void MidiSystem_Send(MIDI_SYSTEM *system, const uint8_t *data, uint32_t size);

// Counts frames of audio at 48000 Hz as rendered.
void MidiSystem_Advance(MIDI_SYSTEM *system, size_t frames);

// Releases the port. Accepts nullptr.
void MidiSystem_Close(MIDI_SYSTEM *system);
