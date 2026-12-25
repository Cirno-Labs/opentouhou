#pragma once

#include "core/base/allocator.h"
#include "core/text/font_rom.h"

// Turns UTF-8 text into the font ROM glyphs that ZUN's PC-98 games draw it
// with, one CP932 character at a time. Each game maps a character to its
// cells through a loader of its own.

typedef struct {
    uint16_t rows[16];
    uint16_t selector; // the ANK byte or JIS word of the cell
    uint8_t advance;
} GLYPH;

typedef struct {
    const GLYPH *glyphs;
    int32_t count;
} GLYPH_TEXT;

// Loads the glyph of one CP932 character from rom: lead alone, or, when
// wide, lead and trail. Fails when the font has no cell for it.
typedef RESULT (*GLYPH_LOADER)(
    const FONT_ROM *rom, uint8_t lead, uint8_t trail, bool wide, GLYPH *out);

// Counts the bytes of the UTF-8 character at text, at most size: its first
// byte and the continuation bytes after it.
size_t Glyphs_CharacterSize(const char *text, size_t size);

// Loads the glyph of the UTF-8 character of size bytes at character through
// load. A character that CP932 or the font lacks, or bytes that are not one
// character, load as a blank fullwidth space, selector 0x2121 and advance
// 16, with a warning.
void Glyphs_LoadCharacter(
    const FONT_ROM *rom, const char *character, size_t size, GLYPH_LOADER load,
    GLYPH *out);

// Loads a glyph for each UTF-8 character of text into allocator, as
// Glyphs_LoadCharacter does. Empty text has no glyphs, even without a
// font.
RESULT Glyphs_LoadText(
    const FONT_ROM *rom, const char *text, GLYPH_LOADER load,
    const ALLOCATOR *allocator, GLYPH_TEXT *out);

// The width of a text column, in pixels.
#define GLYPHS_COLUMN_WIDTH 8

// Returns the width of text in columns, at most 255.
uint8_t Glyphs_Columns(const GLYPH_TEXT *text);

// Says whether glyph is part of a word: a halfwidth glyph with ink. If it
// is, adds its advance to *width. A blank glyph such as a space ends a word.
// Text boxes wrap words whole and fullwidth text glyph by glyph.
bool Glyphs_ExtendWord(int32_t *width, const GLYPH *glyph);

// Says whether the pen moves to the next row after glyph, at x, before a word
// word pixels wide. It does when glyph ends a word, x is short of right, and
// the word crosses right but fits between left and right. A longer word
// breaks where it reaches right.
bool Glyphs_ShouldWrapAfter(
    const GLYPH *glyph, int32_t x, int32_t word, int32_t left, int32_t right);
