#pragma once

// Loads the labels that the options menu draws.

#include "th02/assets/loaders/fonts.h"

typedef struct {
    // The effects label, then its two values.
    FONTS_TEXT reduction[3];
} OPTIONS_ASSETS;

// Loads the three reduce-effects labels.
RESULT OptionsAssets_Load(
    const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    OPTIONS_ASSETS *out);
