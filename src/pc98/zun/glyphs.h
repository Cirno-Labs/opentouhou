#pragma once

#include "core/base/allocator.h"
#include "core/text/font_rom.h"

// Turns UTF-8 text into the font ROM glyphs of ZUN's PC-98 games, one CP932
// character at a time, through each game's loader.

typedef struct {
    uint16_t rows[16];
    uint16_t selector; // the ANK byte or JIS word of the cell
    uint8_t advance;
} GLYPH;

typedef struct {
    const GLYPH *glyphs;
    int32_t count;
} GLYPH_TEXT;

// Loads a CP932 glyph; the trail byte counts only for a wide one. Fails
// when the font lacks the glyph.
typedef RESULT (*GLYPH_LOADER)(
    const FONT_ROM *rom, uint8_t lead, uint8_t trail, bool wide, GLYPH *out);

// Returns the byte length of the UTF-8 character at text, at most size.
size_t Glyphs_CharacterSize(const char *text, size_t size);

// Loads one UTF-8 character through load, one that CP932 lacks as its
// fallback cell (FontRom_Encode). A character that neither has, or a bad
// byte, loads a blank fullwidth space (0x2121, advance 16) with a warning.
void Glyphs_LoadCharacter(
    const FONT_ROM *rom, const char *character, size_t size, GLYPH_LOADER load,
    GLYPH *out);

// Loads a glyph for each UTF-8 character into allocator. Empty text needs
// no font.
RESULT Glyphs_LoadText(
    const FONT_ROM *rom, const char *text, GLYPH_LOADER load,
    const ALLOCATOR *allocator, GLYPH_TEXT *out);

// The width of a text column, in pixels.
#define GLYPHS_COLUMN_WIDTH 8

// Returns the width of text in columns, at most 255.
uint8_t Glyphs_Columns(const GLYPH_TEXT *text);

// Returns whether glyph continues a word, as a halfwidth glyph with ink
// does, and adds its advance to *width. Words wrap whole, and fullwidth
// text wraps at any glyph.
bool Glyphs_ExtendWord(int32_t *width, const GLYPH *glyph);

// Returns whether the pen wraps after glyph at x, before a word that is
// word pixels wide. It wraps at the end of a word when the word crosses
// right but fits in the row. A longer word breaks at right.
bool Glyphs_ShouldWrapAfter(
    const GLYPH *glyph, int32_t x, int32_t word, int32_t left, int32_t right);
