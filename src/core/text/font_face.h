#pragma once

#include "core/base/types.h"

#include <SDL3_ttf/SDL_ttf.h>

// Lays out a FONT for the parts of core/text that draw with it: the SDL_ttf
// font that shapes its text, the FreeType face that rasterizes it as GDI
// does, and its metrics. font.c opens and sizes it.

typedef struct FONT FONT;

struct FONT {
    TTF_Font *font;
    // The em size for each pixel of cell height.
    float cell_scale;
    float ascent_scale;
    void *raster_face;
    bool native_bold;
    int32_t bold_advance_adjust;
    // The font that gives the code points font lacks, or nullptr.
    FONT *fallback;
};
