#pragma once

#include "core/base/types.h"
#include "midi/sf2/bank.h"

// Builds small SF2 files in memory for the tests, from zones given as
// generator and modulator lists.

// Is one generator of a zone; amount holds a range with its low key in the
// low byte.
typedef struct {
    uint16_t kind;
    uint16_t amount;
} TEST_SF2_GENERATOR;

typedef struct {
    const TEST_SF2_GENERATOR *generators;
    size_t generator_count;
    const MIDI_SF2_MODULATOR *modulators;
    size_t modulator_count;
} TEST_SF2_ZONE;

typedef struct {
    uint16_t bank;
    uint16_t program;
    const TEST_SF2_ZONE *zones;
    size_t zone_count;
} TEST_SF2_PRESET;

typedef struct {
    const TEST_SF2_ZONE *zones;
    size_t zone_count;
} TEST_SF2_INSTRUMENT;

typedef struct {
    const TEST_SF2_PRESET *presets;
    size_t preset_count;
    const TEST_SF2_INSTRUMENT *instruments;
    size_t instrument_count;
    const MIDI_SF2_SAMPLE *samples;
    size_t sample_count;
    const int16_t *data;
    size_t data_count;
} TEST_SF2;

// Returns the bytes of the SF2 file and sets *size to their number.
// TestSf2_Free releases them.
uint8_t *TestSf2_Build(const TEST_SF2 *sf2, size_t *size);

void TestSf2_Free(uint8_t *data, size_t size);

// Loads the bank that sf2 describes, or fails the test.
MIDI_SF2_BANK *TestSf2_Load(const TEST_SF2 *sf2);
