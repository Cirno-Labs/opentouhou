#pragma once

// A fake midi/synth.c: it records each message with the frame it
// arrived at, counts the resets, and renders silence.

#include "midi/synth.h"

#define FAKE_SYNTH_MESSAGES 4096

typedef struct {
    uint64_t frame;
    uint32_t size;
    uint8_t data[4];
} FAKE_SYNTH_MESSAGE;

typedef struct {
    FAKE_SYNTH_MESSAGE messages[FAKE_SYNTH_MESSAGES];
    int32_t message_count;
    int32_t resets;
    uint64_t rendered_frames;
} FAKE_SYNTH;

// Holds the state of the one synth that MidiSynth_Create returns. Opening
// clears it.
extern FAKE_SYNTH fake_Synth;

// Makes MidiSynth_Create fail while set.
extern bool fake_SynthFails;
