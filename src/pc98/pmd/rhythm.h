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

// Init borrows chip and control. Reset centers the voices at the default
// level.
void PmdRhythm_Init(PMD_RHYTHM *rhythm, PMD_CHIP *chip, PMD_CONTROL *control);
void PmdRhythm_Reset(PMD_RHYTHM *rhythm);

// Applies the commands E5, E6, E8 to EB, and C0 F8 and C0 F9. Fails on an
// invalid command.
RESULT PmdRhythm_RunCommand(
    PMD_RHYTHM *rhythm, uint8_t opcode, const uint8_t *parameters);

// Triggers every selected K-part instrument, including closed-hi-hat dump.
void PmdRhythm_Play(PMD_RHYTHM *rhythm, uint16_t mask);
