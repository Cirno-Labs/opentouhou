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

// Drives SSG parts 6 to 8. Their commands never fail, and SSG3 stays with
// an active effect.
extern const PMD_PART_KIND g_PmdSsgPart;
