#pragma once

#include "core/text/font.h"

// Measures and draws a run of text with SDL_ttf, taking each glyph that the
// font lacks from its fallback. With gdi, draws the glyphs through
// TextRaster instead, down to the bottom of GDI's cell.

typedef struct SDL_Surface SDL_Surface;

RESULT TextGlyphs_Measure(
    const FONT *font, const char *text, size_t size, bool gdi, int32_t *width,
    int32_t *height);
RESULT TextGlyphs_Render(
    const FONT *font, const char *text, size_t size, bool gdi,
    SDL_Surface **out);
