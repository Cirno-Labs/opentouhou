#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Reads a SoundFont 2 bank and resolves each preset into regions that are
// ready to play. The SF2 2.04 specification defines the format.

// Numbers the generators of SF2 2.04 section 8.1.2. The unused numbers are
// left out.
typedef enum {
    MIDI_SF2_GEN_START_ADDRS_OFFSET = 0,
    MIDI_SF2_GEN_END_ADDRS_OFFSET = 1,
    MIDI_SF2_GEN_STARTLOOP_ADDRS_OFFSET = 2,
    MIDI_SF2_GEN_ENDLOOP_ADDRS_OFFSET = 3,
    MIDI_SF2_GEN_START_ADDRS_COARSE_OFFSET = 4,
    MIDI_SF2_GEN_MOD_LFO_TO_PITCH = 5,
    MIDI_SF2_GEN_VIB_LFO_TO_PITCH = 6,
    MIDI_SF2_GEN_MOD_ENV_TO_PITCH = 7,
    MIDI_SF2_GEN_INITIAL_FILTER_FC = 8,
    MIDI_SF2_GEN_INITIAL_FILTER_Q = 9,
    MIDI_SF2_GEN_MOD_LFO_TO_FILTER_FC = 10,
    MIDI_SF2_GEN_MOD_ENV_TO_FILTER_FC = 11,
    MIDI_SF2_GEN_END_ADDRS_COARSE_OFFSET = 12,
    MIDI_SF2_GEN_MOD_LFO_TO_VOLUME = 13,
    MIDI_SF2_GEN_CHORUS_EFFECTS_SEND = 15,
    MIDI_SF2_GEN_REVERB_EFFECTS_SEND = 16,
    MIDI_SF2_GEN_PAN = 17,
    MIDI_SF2_GEN_DELAY_MOD_LFO = 21,
    MIDI_SF2_GEN_FREQ_MOD_LFO = 22,
    MIDI_SF2_GEN_DELAY_VIB_LFO = 23,
    MIDI_SF2_GEN_FREQ_VIB_LFO = 24,
    MIDI_SF2_GEN_DELAY_MOD_ENV = 25,
    MIDI_SF2_GEN_ATTACK_MOD_ENV = 26,
    MIDI_SF2_GEN_HOLD_MOD_ENV = 27,
    MIDI_SF2_GEN_DECAY_MOD_ENV = 28,
    MIDI_SF2_GEN_SUSTAIN_MOD_ENV = 29,
    MIDI_SF2_GEN_RELEASE_MOD_ENV = 30,
    MIDI_SF2_GEN_KEYNUM_TO_MOD_ENV_HOLD = 31,
    MIDI_SF2_GEN_KEYNUM_TO_MOD_ENV_DECAY = 32,
    MIDI_SF2_GEN_DELAY_VOL_ENV = 33,
    MIDI_SF2_GEN_ATTACK_VOL_ENV = 34,
    MIDI_SF2_GEN_HOLD_VOL_ENV = 35,
    MIDI_SF2_GEN_DECAY_VOL_ENV = 36,
    MIDI_SF2_GEN_SUSTAIN_VOL_ENV = 37,
    MIDI_SF2_GEN_RELEASE_VOL_ENV = 38,
    MIDI_SF2_GEN_KEYNUM_TO_VOL_ENV_HOLD = 39,
    MIDI_SF2_GEN_KEYNUM_TO_VOL_ENV_DECAY = 40,
    MIDI_SF2_GEN_INSTRUMENT = 41,
    MIDI_SF2_GEN_KEY_RANGE = 43,
    MIDI_SF2_GEN_VEL_RANGE = 44,
    MIDI_SF2_GEN_STARTLOOP_ADDRS_COARSE_OFFSET = 45,
    MIDI_SF2_GEN_KEYNUM = 46,
    MIDI_SF2_GEN_VELOCITY = 47,
    MIDI_SF2_GEN_INITIAL_ATTENUATION = 48,
    MIDI_SF2_GEN_ENDLOOP_ADDRS_COARSE_OFFSET = 50,
    MIDI_SF2_GEN_COARSE_TUNE = 51,
    MIDI_SF2_GEN_FINE_TUNE = 52,
    MIDI_SF2_GEN_SAMPLE_ID = 53,
    MIDI_SF2_GEN_SAMPLE_MODES = 54,
    MIDI_SF2_GEN_SCALE_TUNING = 56,
    MIDI_SF2_GEN_EXCLUSIVE_CLASS = 57,
    MIDI_SF2_GEN_OVERRIDING_ROOT_KEY = 58,
    MIDI_SF2_GEN_COUNT = 61,
} MIDI_SF2_GENERATOR;

// Is a modulator as SF2 2.04 section 8.2 defines it: source and amount_source
// are packed controller descriptions.
typedef struct {
    uint16_t source;
    uint16_t destination;
    int16_t amount;
    uint16_t amount_source;
    uint16_t transform;
} MIDI_SF2_MODULATOR;

// Is a sample in the bank's sample data. The positions count samples from
// the start of the data, and end is one past the last sample.
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t loop_start;
    uint32_t loop_end;
    uint32_t sample_rate;
    uint8_t original_key;
    // Is the pitch correction in cents.
    int8_t correction;
} MIDI_SF2_SAMPLE;

// Is one sample that a preset plays over a range of keys and velocities,
// with the preset's and the instrument's settings combined.
typedef struct {
    uint8_t key_low;
    uint8_t key_high;
    uint8_t velocity_low;
    uint8_t velocity_high;
    // Holds the value of each generator: the instrument's, plus the
    // preset's for the generators that a preset may offset.
    int32_t generators[MIDI_SF2_GEN_COUNT];
    // Holds the modulators, the SF2 default ones first, with the bank's
    // applied over them.
    const MIDI_SF2_MODULATOR *modulators;
    uint32_t modulator_count;
    const MIDI_SF2_SAMPLE *sample;
} MIDI_SF2_REGION;

typedef struct MIDI_SF2_BANK MIDI_SF2_BANK;
typedef struct MIDI_SF2_PRESET MIDI_SF2_PRESET;

// Parses the size bytes of an SF2 file at data. The bank keeps no pointer
// into data. Fails on a malformed file or an index out of range.
// MidiSf2Bank_Free releases it.
RESULT MidiSf2Bank_Load(
    const uint8_t *data, size_t size, const ALLOCATOR *allocator,
    MIDI_SF2_BANK **out);

// Releases the bank. Accepts nullptr.
void MidiSf2Bank_Free(MIDI_SF2_BANK *bank);

// Returns the preset with a bank number and a program, or nullptr.
const MIDI_SF2_PRESET *MidiSf2Bank_FindPreset(
    const MIDI_SF2_BANK *bank, uint16_t bank_number, uint8_t program);

// Returns the regions of a preset and sets *count to their number.
const MIDI_SF2_REGION *MidiSf2Bank_GetRegions(
    const MIDI_SF2_PRESET *preset, size_t *count);

// Returns the 16-bit sample data of the bank and sets *count to the number
// of samples in it.
const int16_t *MidiSf2Bank_GetSampleData(
    const MIDI_SF2_BANK *bank, size_t *count);
