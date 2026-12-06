#pragma once

// Loads what the shot type selection draws: its background, the three
// portraits and the texts.

#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/pictures.h"

#include "core/vfs.h"

typedef struct {
    PICTURE background;
    PICTURE_VIEW portraits[3];
    FONTS_TEXT descriptions[3][3];
    FONTS_TEXT choose;
    FONTS_TEXT extra_note[2];
    FONTS_TEXT cleared;
} SELECT_ASSETS;

// Loads tselect.pi, the three portraits and the texts.
RESULT SelectAssets_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    SELECT_ASSETS *out);
