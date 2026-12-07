#pragma once

// Loads what the continue screen draws: its backgrounds, choices and digits.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE continuing;
    PI_IMAGE over;
    SPRITE_BANK choices;
    TEXT_GLYPH digits[4];
} GAME_OVER_ASSETS;

// Loads continue choices, full-screen backgrounds and readable credit digits.
RESULT GameOverAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAME_OVER_ASSETS *out);
