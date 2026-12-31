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
    // The second row of each title; empty in the original.
    FONTS_TEXT second_titles[9];
    FONTS_TEXT names[9];
    // Whether any title has a second row, which moves the screen to a
    // three-row layout.
    bool two_rows;
} STAGE_INTRO_ASSETS;

// Loads all stage-intro pictures and resolves readable character text.
RESULT StageIntroAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    STAGE_INTRO_ASSETS *out);
