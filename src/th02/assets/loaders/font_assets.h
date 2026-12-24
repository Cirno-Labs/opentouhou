#pragma once

// The font choice: the first PC-98 font ROM dump that the user supplies,
// else the built-in BDF pair, for text RAM and graphics text. CP932 text
// resolves into glyph masks on load, for Draw_Text and Text_PutText.

#include "core/io/reader.h"
#include "core/text/font_rom.h"
#include "pc98/zun/bfnt.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

typedef struct TEXT_GLYPH {
    uint16_t rows[16];
    uint8_t advance;
} TEXT_GLYPH;

// A text RAM glyph of a CP932 field: its cells as the hardware shows the
// codes that the original stores, the cells of its lead byte alone for a
// partial reveal, and the field offset past its bytes.
typedef struct {
    TEXT_GLYPH full;
    TEXT_GLYPH partial;
    uint16_t source_end;
} FONTS_TRAM_GLYPH;

// Text RAM glyphs, owned by their loading allocator.
typedef struct {
    const FONTS_TRAM_GLYPH *glyphs;
    int32_t count;
} FONTS_TRAM_TEXT;

typedef struct {
    FONTS_TRAM_TEXT tram;
    const TEXT_GLYPH *glyphs;
    int32_t count;
} FONTS_TEXT;

// Opens the first of FONT.ROM, NEC.BMP, ANEX86.BMP, FREECG98.BMP and the
// BDF pair.
RESULT FontAssets_Load(TEXT_FONT *font);

void FontAssets_Free(TEXT_FONT *font);

// Renders UTF-8 text as CP932 with font's graphics cells, failing on
// unsupported selectors instead of drawing a Unicode substitute.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Reads a CP932 text field, all of it even past zero, rendering each
// glyph with font as FontAssets_LoadText does.
RESULT FontAssets_ReadGlyphs(
    READER *reader, size_t byte_size, const TEXT_FONT *font,
    const ALLOCATOR *allocator, FONTS_TEXT *out);

// Reads a CP932 field of up to 65535 bytes, all of it even past zero, into
// text RAM glyphs up to its first zero. Keeps noncanonical selectors; text
// RAM shows JIS rows 0x29 to 0x2b by their left half in both cells.
RESULT FontAssets_ReadTramText(
    READER *reader, size_t byte_size, const TEXT_FONT *font,
    const ALLOCATOR *allocator, FONTS_TRAM_TEXT *out);

// Resolves one Unicode code point through text RAM's ANK/JIS selectors.
RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *font, uint32_t code_point, TEXT_GLYPH *out);

// Loads the text RAM glyph of the UTF-8 character of size bytes at
// character, as text RAM shows its CP932 bytes. A character that CP932 or
// the font lacks loads as a blank fullwidth space, with a warning, as
// Glyphs_LoadCharacter (pc98/zun/glyphs) loads it.
void FontAssets_LoadTramCharacter(
    const TEXT_FONT *font, const char *character, size_t size, TEXT_GLYPH *out);

// Resolves the 256 two-color 16x16 gaiji in a decoded BFNT bank.
// Keeps out unchanged if the bank does not have the required geometry.
RESULT FontAssets_LoadGaiji(const BFNT *bank, TEXT_GLYPH out[256]);
