#pragma once

// Loads what the stage intro draws: backdrops, enemy pictures, numbers and
// texts.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE backgrounds[6];
    PI_IMAGE enemies[5];
    SPRITE_BANK numbers;
    FONTS_TEXT titles[9];
    FONTS_TEXT names[9];
} STAGE_INTRO_ASSETS;

// Loads all stage-intro pictures and resolves readable character text.
// Partial allocations remain owned by allocator on failure.
RESULT StageIntroAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    STAGE_INTRO_ASSETS *out);
