#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs/types.h"

// Plays MIDI messages on the synth that the [midi] section of config.ini
// selects, and renders its output.

// Names the synths that the [midi] section selects.
typedef enum {
    MIDI_SYNTH_SOUNDFONT,
    MIDI_SYNTH_SC88,
    MIDI_SYNTH_SC88PRO,
    MIDI_SYNTH_SYSTEM,
} MIDI_SYNTH_KIND;

typedef struct MIDI_SYNTH MIDI_SYNTH;

// Opens the configured synth, reading its files through files.
// MidiSynth_Destroy releases it.
RESULT MidiSynth_Create(
    VFS *files, const ALLOCATOR *allocator, MIDI_SYNTH **out);

// Plays one message: a channel message, or a SysEx message with its 0xF0.
void MidiSynth_Send(MIDI_SYNTH *synth, const uint8_t *data, uint32_t size);

// Writes the next frames of interleaved stereo at 48000 Hz to out, which
// holds frames * 2 samples. A synth that plays on a device writes silence.
void MidiSynth_Render(MIDI_SYNTH *synth, float *out, size_t frames);

// Turns off every note and the sustain pedal on all 16 channels at once.
void MidiSynth_Reset(MIDI_SYNTH *synth);

// Releases the synth. Accepts nullptr.
void MidiSynth_Destroy(MIDI_SYNTH *synth);
