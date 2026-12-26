#pragma once

// The HUD and its text-RAM pieces: the right column's counters, gaiji numbers
// and the playfield's wipes.

#include "th02/wait.h"

#include "core/base/types.h"

typedef struct {
    WAIT wait;
    uint8_t frame;
    uint8_t first;
    bool complete;
} HUD_WIPE;

// Draws the score. Odd values pick raw gaiji, and the continues cell is drawn
// separately.
void Hud_DrawScore(uint16_t y, int32_t value);

// Draws the lives; as in retail, negative counts blank the cells before
// and counts above five spill into the cells after.
void Hud_DrawLives(int8_t value);
void Hud_DrawBombs(int8_t value);

// Draws power 0..83 and returns its shot level. Power 0 shows a full segment
// and 80 or more shows MAX.
uint8_t Hud_DrawPower(uint8_t power);

// Draws the HUD around the score's counters for difficulty 0..4 and
// returns the shot level; Score_Put draws the counters.
uint8_t Hud_Put(
    uint16_t continues, uint8_t highest_continues, uint8_t difficulty,
    uint8_t power);

// Blanks the playfield's text cells, keeping the HUD column.
void Hud_WipePlayfield(void);

// Starts 21 wipe frames, two VSyncs each, closing the playfield when leave
// is set and opening it otherwise; clears only the first VSync counter.
void Hud_BeginWipe(HUD_WIPE *wipe, bool leave);

// Advances the wipe; returns true when it is done.
bool Hud_UpdateWipe(HUD_WIPE *wipe);
