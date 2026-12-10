#pragma once

#include "th05/assets/loaders/font_assets.h"

// The texts of the clear bonus tallies: the labels, then the eleven
// multiplier lines.
typedef struct {
    FONTS_TEXT stage;
    FONTS_TEXT dream;
    FONTS_TEXT graze;
    FONTS_TEXT point_items;
    FONTS_TEXT no_miss;
    FONTS_TEXT no_bomb;
    FONTS_TEXT total;
    FONTS_TEXT all_clear;
    FONTS_TEXT lives;
    FONTS_TEXT point_total;
    FONTS_TEXT modifiers[11];
} STAGE_BONUS_ASSETS;

// Resolves the compiled bonus labels. Borrows no font data after loading.
// The allocator keeps all storage, including partial loads.
RESULT StageBonus_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, STAGE_BONUS_ASSETS *out);

// Starts MAIN with no misses and bombs counted for the No Miss and No Bomb
// bonuses.
void StageBonus_Begin(void);

// Draws the ordinary clear bonus and adds it to the score. Requires active
// Items, Bullets and Score. Voids the bonus when the boss's final phase was
// not defeated. No Bomb also requires No Miss, as in the original.
void StageBonus_AwardClear(
    const STAGE_BONUS_ASSETS *assets, uint8_t rank, bool boss_defeated);

// Draws the all-clear bonus after Stage 6 and Extra, disabling further
// extends first. Keeps the original's word arithmetic for the lives, which
// underflows at zero.
void StageBonus_AwardAllClear(
    const STAGE_BONUS_ASSETS *assets, uint8_t rank, bool boss_defeated);
