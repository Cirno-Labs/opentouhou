#pragma once

#include <stdint.h>

// Describes the sound boards PMD drives: board 26 has three FM voices and
// SSG drums; board 86 and YMF288 have six FM voices and rhythm.

typedef enum { PMD_BOARD_26, PMD_BOARD_86, PMD_BOARD_YMF288 } PMD_BOARD;

// Holds the counts and part numbers that differ between boards.
typedef struct {
    const uint8_t *part_order;
    uint8_t part_count;
    uint8_t fm_voice_count;
    uint8_t fm_bank_count;
    uint8_t effect_part;
    uint8_t fm3_extend_part;
    uint8_t volume_down;
} PMD_BOARD_LAYOUT;

// Returns the layout of a board. part_order lists the parts in the order
// one tick steps them. effect_part is the first FM part that an effect
// masks, through part 5. fm3_extend_part is the first of the three parts
// that command C6 starts. volume_down is the FM volume reduction after a
// reset.
const PMD_BOARD_LAYOUT *PmdBoard_GetLayout(PMD_BOARD board);
