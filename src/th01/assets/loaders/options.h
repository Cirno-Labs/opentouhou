#pragma once

// Loads the glyphs that the options and the music test draw.

#include "th01/display/draw.h"

#include "core/text/font_rom.h"

typedef struct {
    DRAW_TEXT_FONT font;
} OPTIONS_ASSETS;

// Caches the glyphs of both pages from rom into allocator.
RESULT OptionsAssets_Load(
    const FONT_ROM *rom, const ALLOCATOR *allocator, OPTIONS_ASSETS *out);
