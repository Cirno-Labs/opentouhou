#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "midi/sf2/bank.h"

// Plays MIDI messages on 16 channels through a SoundFont bank, as a GS
// module would, and renders them with reverb and chorus.

typedef struct MIDI_SF2_SYNTH MIDI_SF2_SYNTH;

// Creates a synth that renders the bank at sample_rate. The bank must
// outlive it. Fails on a sample rate of 0 or a bank with no preset 0 in
// bank 0.
// MidiSf2Synth_Destroy releases it.
RESULT MidiSf2Synth_Create(
    const MIDI_SF2_BANK *bank, uint32_t sample_rate, const ALLOCATOR *allocator,
    MIDI_SF2_SYNTH **out);

// Plays one message: a channel message, or a SysEx message with its 0xF0.
// Ignores what it does not know.
void MidiSf2Synth_Send(
    MIDI_SF2_SYNTH *synth, const uint8_t *data, uint32_t size);

// Writes the next frames of interleaved stereo to out, which holds
// frames * 2 samples.
void MidiSf2Synth_Render(MIDI_SF2_SYNTH *synth, float *out, size_t frames);

// Releases every note and lifts the pedals on all 16 channels.
void MidiSf2Synth_Reset(MIDI_SF2_SYNTH *synth);

// Releases the synth. Accepts nullptr.
void MidiSf2Synth_Destroy(MIDI_SF2_SYNTH *synth);
