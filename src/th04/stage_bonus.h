#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/session.h"

typedef struct {
    FONTS_TEXT stage;
    FONTS_TEXT power;
    FONTS_TEXT dream;
    FONTS_TEXT graze;
    FONTS_TEXT point;
    FONTS_TEXT total;
    FONTS_TEXT bomb_extend;
    FONTS_TEXT all_clear;
    FONTS_TEXT lives[2];
    FONTS_TEXT modifiers[11];
} STAGE_BONUS_ASSETS;

// Resolves compiled bonus labels. Leaves out empty on failure and releases
// partial allocations. Borrows no font data after loading.
RESULT StageBonus_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, STAGE_BONUS_ASSETS *out);
void StageBonus_Free(STAGE_BONUS_ASSETS *assets, const ALLOCATOR *allocator);

// Draws and awards the ordinary clear bonus synchronously. Borrows assets
// and Session for this call. Requires active Items, Shots, Bullets and Score.
// Uses Session's resident stage for points and stage for performance tests.
// Applies a zero multiplier when the boss's final phase was not defeated.
void StageBonus_AwardClear(
    const STAGE_BONUS_ASSETS *assets, SESSION *session, STAGE stage,
    bool boss_defeated);

// Draws and awards the final bonus, disabling further score extends before
// drawing. Retains WORD life arithmetic, including underflow at zero lives.
// Requires the same active owners as AwardClear.
void StageBonus_AwardAllClear(
    const STAGE_BONUS_ASSETS *assets, const SESSION *session,
    bool boss_defeated);
