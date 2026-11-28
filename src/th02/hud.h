#pragma once

// The HUD and the text-RAM pieces around it: the counters in the column on
// the right, gaiji numbers, the panel they assemble into, and the
// playfield's wipes.

#include "th02/score.h"
#include "th02/wait.h"

#include "core/base/types.h"

typedef struct {
    WAIT wait;
    uint8_t frame;
    uint8_t first;
    bool complete;
} HUD_WIPE;

// Draws the score; as in retail, negative or oversized scores pick raw
// gaiji, and the continues cell stays separate.
void Hud_Score(uint16_t y, int32_t value);

// Draws continues capped at nine; negative values pick raw gaiji.
void Hud_Continues(uint16_t y, int16_t value);

// Draws the lives; as in retail, negative counts blank the cells before
// and counts above five spill into the cells after.
void Hud_Lives(int8_t value);
void Hud_Bombs(int8_t value);

// Draws power 0..83 and returns its shot level; zero shows a full first
// segment and 80..83 show MAX.
uint8_t Hud_Power(uint8_t power);

// Draws the whole HUD for rank 0..4 and returns the shot level.
uint8_t Hud_Put(
    const SCORE *score, uint16_t continues, uint8_t rank, uint8_t power);

// Blanks the playfield's text cells, keeping the HUD column.
void Hud_WipePlayfield(void);

// Starts 21 wipe frames, two VSyncs each, closing the playfield when leave
// is set and opening it otherwise; clears only the first VSync counter.
void Hud_BeginWipe(HUD_WIPE *wipe, bool leave);

// Advances the wipe; returns true when it is done.
bool Hud_UpdateWipe(HUD_WIPE *wipe);
