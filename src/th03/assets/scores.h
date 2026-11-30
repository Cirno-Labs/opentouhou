#pragma once

// Loads the score-table background, rank pictures and bitmap alphabet.
// Character labels are resolved from authored Unicode while loading.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    SPRITE_BANK ranks[4];
    BFNT alphabet[2];
    FONTS_TEXT characters[10];
    GFX_COLOR palette[16];
} SCORES_ASSETS;

RESULT Scores_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SCORES_ASSETS *out);
