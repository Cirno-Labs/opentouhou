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

// Sorted by code point; halfwidth glyphs use bits 15 through 8 of each row.
typedef struct {
    const TEXT_GLYPH *glyphs;
    int32_t count;
} FONTS_TEXT;

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

// Decodes one UTF-8 scalar, reading control characters as a space. Returns
// its length, or 0.
size_t FontAssets_DecodeChar(
    const char *text, size_t size, uint32_t *code_point);

// Returns the cell width of a code point: 8 pixels for ASCII and halfwidth
// kana and the fallback font's letters, and 16 for everything else.
uint8_t FontAssets_GetCellWidth(uint32_t code_point);

// Finds a cached glyph, reading control characters as a space. Returns
// nullptr when the glyph is not cached.
const TEXT_GLYPH *FontAssets_FindGlyph(
    const FONTS_TEXT *font, uint32_t code_point);

// Opens the first of FONT.ROM, NEC.BMP, ANEX86.BMP, FREECG98.BMP and the
// BDF pair.
RESULT FontAssets_Load(TEXT_FONT *font);
void FontAssets_Free(TEXT_FONT *font);

// Copies and sorts glyphs. Each needs a unique code point and the right width.
RESULT FontAssets_LoadGlyphs(
    const TEXT_GLYPH *glyphs, int32_t count, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Caches the glyphs of a UTF-8 string. A glyph that the font lacks is cached
// blank, with a warning.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Caches the glyphs of text and of every string in g_Strings.
RESULT FontAssets_LoadGameText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);
