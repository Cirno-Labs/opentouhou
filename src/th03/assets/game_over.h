#pragma once

// Loads continue choices, full-screen backgrounds and readable credit digits.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE continuing;
    PI_IMAGE over;
    SPRITE_BANK choices;
    TEXT_GLYPH digits[4];
} GAME_OVER_ASSETS;

RESULT GameOver_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAME_OVER_ASSETS *out);
