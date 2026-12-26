#pragma once

#include "core/text/font.h"

// Measures and draws a run of text with SDL_ttf, taking each glyph that the
// font lacks from its fallback. With gdi, draws the glyphs through
// TextRaster instead, down to the bottom of GDI's cell.

typedef struct SDL_Surface SDL_Surface;

RESULT TextGlyphs_Measure(
    const FONT *font, const char *text, size_t size, bool gdi, int32_t *width,
    int32_t *height);

// Sets left to where out begins from the pen's start: below 0 where
// TextRaster's simple path keeps ink before it, else 0.
RESULT TextGlyphs_Render(
    const FONT *font, const char *text, size_t size, bool gdi,
    SDL_Surface **out, int32_t *left);
