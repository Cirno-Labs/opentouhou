#pragma once

// The font choice: the first PC-98 font ROM dump that the user supplies,
// else the built-in BDF pair, for both text RAM and graphics text; and
// CP932 text fields rendered into glyph masks for Draw_Text.

#include "th02/display/draw.h"
#include "th02/display/text.h"

#include "core/io/reader.h"
#include "core/text/font_rom.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

typedef struct {
    uint16_t selector;
    bool wide;
    const char *text;
    size_t size;
} FONTS_CHARACTER;

// Renders one character into sixteen mask rows, bit 15 leftmost.
typedef struct {
    RESULT (*load)(
        void *context, const FONTS_CHARACTER *character, uint16_t rows[16]);
    void *context;
} FONTS_GLYPH_LOADER;

typedef struct {
    TEXT_STRING cells;
    const DRAW_TEXT_GLYPH *glyphs;
    int32_t count;
} FONTS_TEXT;

// Opens the first of FONT.ROM, NEC.BMP, ANEX86.BMP, FREECG98.BMP and the
// BDF pair.
RESULT Fonts_Load(TEXT_FONT *font);

void Fonts_Free(TEXT_FONT *font);

// Returns the text RAM font, valid until Close; invalid cells are blank.
FONTS_TRAM_LOADER Fonts_GetTramLoader(const TEXT_FONT *font);

// Returns the graphics font, which fails on unsupported selectors instead
// of drawing a Unicode substitute.
FONTS_GLYPH_LOADER Fonts_GetGlyphLoader(TEXT_FONT *font);

// Renders UTF-8 text as CP932 with font.
RESULT Fonts_LoadText(
    const FONTS_GLYPH_LOADER *font, const char *text,
    const ALLOCATOR *allocator, FONTS_TEXT *out);

// Reads a CP932 text field, all of it even past zero, rendering each
// character with font.
RESULT Fonts_ReadGlyphs(
    READER *reader, size_t byte_size, const FONTS_GLYPH_LOADER *font,
    const ALLOCATOR *allocator, FONTS_TEXT *out);
