#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Rasterizes GDI text with embedded TrueType bitmaps when available; otherwise
// 4 by 4 hinted-outline samples give 17 levels, one higher for CFF. Synthetic
// bold smears glyphs right; synthetic italic slants outlines.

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
// Drawing forms the font's ligatures where the text holds a code point that
// the font lacks, as GDI does; measuring does not. Drawing keeps the ink
// that falls before the pen's start, as GDI does, and sets left to where
// out begins from the pen's start, 0 or less.
RESULT TextRaster_MeasureSimple(
    const FONT *font, const char *text, size_t size, int32_t *width,
    int32_t *height);
RESULT TextRaster_RenderSimple(
    const FONT *font, const char *text, size_t size, SDL_Surface **out,
    int32_t *left);
