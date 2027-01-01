#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "midi/song.h"

// Reads the songs of MMD, an MPU-401 driver, into MIDI songs that send the
// same messages at the same ticks.

// Is the timebase of MMD songs.
#define MIDI_MMD_TICKS_PER_QUARTER 48

// Reads size bytes of an MMD song into a new finished song that sends what
// MMD sends, tick for tick. A song whose tracks loop gets the loop that
// brings every track back in step. On failure, *out is nullptr.
RESULT MidiMmd_Load(
    const uint8_t *data, size_t size, const ALLOCATOR *allocator,
    MIDI_SONG **out);
