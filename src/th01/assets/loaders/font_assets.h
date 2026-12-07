#pragma once

// The font choice: the first PC-98 font ROM dump that the user supplies,
// else the built-in BDF pair; and the glyph caches that Draw_Text draws from.

#include "th01/display/draw.h"

#include "core/text/font_rom.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

// Opens the first of FONT.ROM, NEC.BMP, ANEX86.BMP, FREECG98.BMP and the
// BDF pair.
RESULT FontAssets_Load(TEXT_FONT *font);
void FontAssets_Free(TEXT_FONT *font);

// Copies and sorts bitmap glyphs, which need unique code points and the
// cell width of each: 8 pixels for ASCII and halfwidth kana, else 16.
RESULT FontAssets_LoadGlyphs(
    const DRAW_TEXT_GLYPH *glyphs, int32_t count, const ALLOCATOR *allocator,
    DRAW_TEXT_FONT *out);

// Caches the distinct code points of a UTF-8 string with their cells from
// font. A code point without a cell is cached blank, with a warning.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    DRAW_TEXT_FONT *out);
