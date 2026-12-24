#pragma once

// The font choice: the first PC-98 font ROM dump that the user supplies,
// else the built-in BDF pair; and the glyph caches that Draw_Text draws from.

#include "core/base/allocator.h"
#include "core/text/font_rom.h"

typedef struct {
    uint32_t code_point;
    uint16_t rows[16];
    uint8_t width;
} TEXT_GLYPH;

// Holds glyphs sorted by Unicode scalar value. Halfwidth glyphs occupy bits
// 15 through 8 of each row; fullwidth glyphs occupy the whole row.
typedef struct {
    const TEXT_GLYPH *glyphs;
    int32_t count;
} FONTS_TEXT;

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

// Decodes one UTF-8 scalar of up to size bytes, mapping C0/C1 controls to
// the halfwidth space. Returns its length, or 0 if it is invalid.
size_t FontAssets_DecodeChar(
    const char *text, size_t size, uint32_t *code_point);

// Returns the cell width of a code point: 8 pixels for ASCII and halfwidth
// kana, else 16.
uint8_t FontAssets_GetCellWidth(uint32_t code_point);

// Finds a cached Unicode scalar, or returns nullptr. C0/C1 controls map to
// the halfwidth space.
const TEXT_GLYPH *FontAssets_FindGlyph(
    const FONTS_TEXT *font, uint32_t code_point);

// Opens the first of FONT.ROM, NEC.BMP, ANEX86.BMP, FREECG98.BMP and the
// BDF pair.
RESULT FontAssets_Load(TEXT_FONT *font);
void FontAssets_Free(TEXT_FONT *font);

// Copies and sorts bitmap glyphs, which need unique code points and the
// cell width of each: 8 pixels for ASCII and halfwidth kana, else 16.
RESULT FontAssets_LoadGlyphs(
    const TEXT_GLYPH *glyphs, int32_t count, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Caches the distinct code points of a UTF-8 string with their cells from
// font. A code point without a cell is cached blank, with a warning.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Caches as FontAssets_LoadText does the code points of text and of every
// string in g_Strings, so that the game's text, translated or not, finds
// each of its glyphs in the full font.
RESULT FontAssets_LoadGameText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);
