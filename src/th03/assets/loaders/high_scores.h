#pragma once

// Loads what the high score list draws: its background, difficulties,
// alphabet and labels.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/gfx/types.h"
#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    SPRITE_BANK difficulties[4];
    BFNT alphabet[2];
    FONTS_TEXT characters[10];
    GFX_COLOR palette[16];
} HIGH_SCORES_ASSETS;

// Loads the high score list background, difficulty pictures and bitmap
// alphabet. Character labels are resolved from authored Unicode while loading.
RESULT HighScoresAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out);
