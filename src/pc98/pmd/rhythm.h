#pragma once

#include "pc98/pmd/part.h"

// Plays hardware percussion through the YM2608-compatible rhythm unit,
// with shared fades, levels and pan for both six-voice profiles.

typedef struct {
    PMD_CHIP *chip;
    PMD_CONTROL *control;
    uint8_t levels[6];
    uint8_t volume;
    uint8_t volume_down;
} PMD_RHYTHM;

// Routes hardware percussion. Init borrows chip and control;
// Reset selects centered voices and the default total level.
void PmdRhythm_Init(PMD_RHYTHM *rhythm, PMD_CHIP *chip, PMD_CONTROL *control);
void PmdRhythm_Reset(PMD_RHYTHM *rhythm);

// Applies E5/E6/E8..EB and C0 F8/F9 rhythm commands.
// Returns failure for invalid voice selectors or commands.
RESULT PmdRhythm_RunCommand(
    PMD_RHYTHM *rhythm, uint8_t opcode, const uint8_t *parameters);

// Triggers every selected K-part instrument, including closed-hi-hat dump.
// Applies the shared fade before SSG percussion arbitration.
void PmdRhythm_Play(PMD_RHYTHM *rhythm, uint16_t mask);
