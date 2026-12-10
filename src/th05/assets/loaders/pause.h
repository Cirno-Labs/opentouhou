#pragma once

#include "th05/assets/loaders/font_assets.h"

// The pause menu's text: the four spaces that erase its rows.
typedef struct {
    FONTS_TEXT blank_row;
} PAUSE_ASSETS;

// Resolves the blank row. The allocator keeps all storage, including
// partial loads.
RESULT PauseAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *out);
