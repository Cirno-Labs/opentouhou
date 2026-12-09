#pragma once

// Loads the glyphs that the options and the music test draw.

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"

typedef struct {
    FONTS_TEXT font;
} OPTIONS_ASSETS;

// Caches the glyphs of both pages from font into allocator.
RESULT OptionsAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, OPTIONS_ASSETS *out);
