#pragma once

#include "pc98/pmd/data.h"
#include "pc98/pmd/part.h"
#include "pc98/pmd/types.h"

// Drives PMD's six FM music channels, one part each over the shared
// chip.

typedef struct {
    PMD_PART channels[6];
    PMD_CHIP *chip;
    PMD_CONTROL *control;
    uint8_t volume_down;
    uint8_t pans[6];
    uint8_t channel_count;
    PMD_BOARD board;
    bool effect_active;
} PMD_FM;

// Drives FM parts 0-5, the FM3 extend parts 11-13 and every other part
// outside SSG. Reset and stop leave the last FM voice to an active effect.
// Commands keep the writes made before an error.
extern const PMD_PART_KIND g_PmdFmPart;

// Restores the last FM voice, keyed off. work is the resident work area
// after the song.
RESULT PmdFm_Restore(
    PMD_FM *fm, const PMD_SONG *song, const uint8_t *work, size_t work_size);
