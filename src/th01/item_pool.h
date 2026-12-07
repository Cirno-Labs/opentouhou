#pragma once

#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/sprite_assets.h"
#include "th01/display/draw.h"

// Clears all state for a new gameplay session.
void ItemPool_Init(void);

// Caches all popup glyphs from font in caller-owned asset storage before
// ticks.
RESULT ItemPool_LoadFont(
    const TEXT_FONT *font, const ALLOCATOR *allocator, DRAW_TEXT_FONT *out);

// Validates immutable sprites and every required glyph before updates.
RESULT ItemPool_ValidateAssets(const PTN *sprites, const DRAW_TEXT_FONT *font);

// Adds at the first free slot using current card coordinates, without RNG.
// A full pool ignores the request.
void ItemPool_Add(int16_t left, int16_t top, bool bomb);

// Clears the item flags, keeping the shared point value.
void ItemPool_Reset(void);

// Draws visible falling/bouncing sprites, bombs before points.
void ItemPool_Render(const PTN *sprites);

// Updates and draws all bomb items, then all point items; run it after the
// player update. Popups show the live point value, as in the original.
void ItemPool_UpdateAndRender(const PTN *sprites, const DRAW_TEXT_FONT *font);
