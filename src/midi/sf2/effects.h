#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Renders the reverb and chorus sends of the SoundFont synth, with the GS
// reverb and chorus types.

// Is a GS reverb type, as SysEx 40 01 30 sets it.
typedef enum {
    MIDI_SF2_REVERB_ROOM_1,
    MIDI_SF2_REVERB_ROOM_2,
    MIDI_SF2_REVERB_ROOM_3,
    MIDI_SF2_REVERB_HALL_1,
    MIDI_SF2_REVERB_HALL_2,
    MIDI_SF2_REVERB_PLATE,
    MIDI_SF2_REVERB_DELAY,
    MIDI_SF2_REVERB_PANNING_DELAY,
    MIDI_SF2_REVERB_TYPE_COUNT,
} MIDI_SF2_REVERB_TYPE;

// Is a GS chorus type, as SysEx 40 01 38 sets it.
typedef enum {
    MIDI_SF2_CHORUS_1,
    MIDI_SF2_CHORUS_2,
    MIDI_SF2_CHORUS_3,
    MIDI_SF2_CHORUS_4,
    MIDI_SF2_CHORUS_FEEDBACK,
    MIDI_SF2_CHORUS_FLANGER,
    MIDI_SF2_CHORUS_SHORT_DELAY,
    MIDI_SF2_CHORUS_SHORT_DELAY_FEEDBACK,
    MIDI_SF2_CHORUS_TYPE_COUNT,
} MIDI_SF2_CHORUS_TYPE;

typedef struct MIDI_SF2_EFFECTS MIDI_SF2_EFFECTS;

// Creates the effects at Hall 2 and Chorus 3, the GS defaults. Fails on a
// sample rate of 0. MidiSf2Effects_Destroy releases them.
RESULT MidiSf2Effects_Create(
    uint32_t sample_rate, const ALLOCATOR *allocator, MIDI_SF2_EFFECTS **out);

void MidiSf2Effects_Destroy(MIDI_SF2_EFFECTS *effects);

// Sets the reverb type. It takes effect on the sound still in the reverb.
void MidiSf2Effects_SetReverbType(
    MIDI_SF2_EFFECTS *effects, MIDI_SF2_REVERB_TYPE type);

void MidiSf2Effects_SetChorusType(
    MIDI_SF2_EFFECTS *effects, MIDI_SF2_CHORUS_TYPE type);

// Silences the tails and goes back to the default types.
void MidiSf2Effects_Reset(MIDI_SF2_EFFECTS *effects);

// Adds frames of the effects, fed from the mono sends, into out as
// interleaved stereo.
void MidiSf2Effects_Process(
    MIDI_SF2_EFFECTS *effects, const float *reverb, const float *chorus,
    float *out, size_t frames);
