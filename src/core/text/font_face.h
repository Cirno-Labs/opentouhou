#pragma once

#include "core/text/font.h"

#include <SDL3_ttf/SDL_ttf.h>

// Lays out a FONT for the parts of core/text that draw with it: the SDL_ttf
// font that shapes its text, the FreeType face that rasterizes it as GDI
// does, and its metrics. font.c opens and sizes it.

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

// Opens face face_index of the font in data at the cell height
// pixel_height. The font reads data, which must outlive it. Leaves out
// empty on failure.
RESULT Font_Open(
    const void *data, size_t size, int32_t face_index, float pixel_height,
    FONT **out);
