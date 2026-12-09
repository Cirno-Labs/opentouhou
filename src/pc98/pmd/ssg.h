#pragma once

#include "pc98/pmd/part.h"

// Drives PMD's three SSG noise-capable music channels, one part each,
// sharing the chip's noise generator between them.

typedef struct {
    PMD_PART channels[3];
    PMD_CONTROL *control;
    PMD_CHIP *chip;
    uint8_t noise;
    uint8_t volume_down;
    uint8_t effect_id;
    bool effect_active;
} PMD_SSG;

// Drives SSG parts 6-8, sharing driver control and the chip register
// shadow with FM and percussion. Init ignores the board. Reset and stop
// retain DAC levels and leave SSG3 to an active effect. Noise writes wait
// until effect_id bit 7 is set, as after termination. Commands never fail.
extern const PMD_PART_KIND g_PmdSsgPart;
