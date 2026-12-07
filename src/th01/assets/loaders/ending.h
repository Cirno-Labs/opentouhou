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
    DRAW_TEXT_FONT font;
} ENDING_ASSETS;

// Loads all ending sheets, the score background and glyphs from font.
// Discard the allocator group on failure.
RESULT EndingAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
