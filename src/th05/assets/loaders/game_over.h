#pragma once

#include "th05/assets/loaders/font_assets.h"

// The Game Over screen's text: the two spaces that erase the sliding G.
typedef struct {
    FONTS_TEXT erase;
} GAME_OVER_ASSETS;

// Resolves the erase text. The allocator keeps all storage, including
// partial loads.
RESULT GameOverAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, GAME_OVER_ASSETS *out);
