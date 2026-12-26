#pragma once

// Loads what the ending draws: its sheets and the glyphs of its story and
// results.

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

#define ENDING_SHEET_COUNT 15

typedef struct {
    PI_IMAGE sheets[ENDING_SHEET_COUNT];
    FONTS_TEXT font;
} ENDING_ASSETS;

// Loads the ending sheets, score background and glyphs; discard the group on
// failure.
RESULT EndingAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
