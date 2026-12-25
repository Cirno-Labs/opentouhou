#pragma once

#include "pc98/pmd/chip.h"
#include "pc98/pmd/data.h"

// Writes PMD's FM and SSG voice parameters to the chip's registers from
// instrument data.

typedef struct {
    uint8_t channel;
    uint8_t algorithm_feedback;
    uint8_t carriers;
    uint8_t levels[4];
    uint8_t key_slots;
} PMD_FM_VOICE;

typedef struct {
    int16_t amount;
    uint8_t slots;
    bool enabled;
} PMD_FM_MODULATION;

// Sets up voice for FM channel 0 to 5. Bytes and levels are in register
// order, which is slots 1, 3, 2 and 4. A nullptr chip discards the writes
// but keeps the state.
void PmdRegisters_Init(PMD_FM_VOICE *voice, uint8_t channel);

// Silences and keys off every slot, keeping the cached instrument.
void PmdRegisters_Silence(PMD_FM_VOICE *voice, PMD_CHIP *chip);

// Silences the voice, writes the instrument's 25 parameter bytes and caches
// its four total levels. Carriers get their levels from WriteVolume.
void PmdRegisters_WriteProgram(
    PMD_FM_VOICE *voice, const uint8_t parameters[PMD_INSTRUMENT_SIZE],
    PMD_CHIP *chip);

// Returns a carrier-order slot's TL, or -1 when no level write is needed.
int16_t PmdRegisters_GetLevel(
    const PMD_FM_VOICE *voice, uint8_t volume,
    const PMD_FM_MODULATION modulation[2], uint8_t slot);

// Writes the carrier levels of the slots from the raw volume and up to two
// modulations.
void PmdRegisters_WriteVolume(
    const PMD_FM_VOICE *voice, uint8_t volume,
    const PMD_FM_MODULATION modulation[2], PMD_CHIP *chip);

// Key all four slots on or off, whatever their state.
void PmdRegisters_KeyOn(PMD_FM_VOICE *voice, PMD_CHIP *chip);
void PmdRegisters_KeyOff(PMD_FM_VOICE *voice, PMD_CHIP *chip);
