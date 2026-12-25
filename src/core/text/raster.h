#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Rasterizes glyphs as GDI's antialiased text does, with FreeType: 4 by 4
// samples of the hinted outline per pixel give 17 levels, one higher for
// CFF; synthetic bold smears them right, synthetic italic slants them.

typedef struct FONT FONT;
typedef struct SDL_Surface SDL_Surface;

RESULT TextRaster_Glyph(
    const FONT *font, uint32_t index, SDL_Surface **out, int32_t *offset_x,
    int32_t *offset_y);

// Returns whether the simple path below draws text in font's style: text
// without underline, italic or not, whose code points are all of the
// scripts it knows.
bool TextRaster_IsSimple(const FONT *font, const char *text, size_t size);

// Measure and draw text glyph by glyph on GDI's advances, without kerning.
// Drawing forms the font's ligatures in runs of Latin code points when
// the text holds a code point that the font lacks, which measuring leaves
// out, as GDI does. The drawing is wider than the measure where the last
// glyph's pixels reach past its advance, which GDI draws too.
RESULT TextRaster_MeasureSimple(
    const FONT *font, const char *text, size_t size, int32_t *width,
    int32_t *height);
RESULT TextRaster_RenderSimple(
    const FONT *font, const char *text, size_t size, SDL_Surface **out);
