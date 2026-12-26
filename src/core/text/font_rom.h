#pragma once

#include "core/base/result.h"
#include "core/base/types.h"
#include "core/io/reader.h"

// Holds the PC-98's font ROM, from which the games draw their text: 8x16
// cells by JIS X 0201 code, and 16x16 cells by JIS X 0208 code.

typedef struct FONT_ROM FONT_ROM;

// Reads FONT.ROM as T98Tools dumps it.
RESULT FontRom_ReadT98(READER *reader, FONT_ROM **out);

// Reads a font in Anex86's format, as NEC.BMP, ANEX86.BMP and FREECG98.BMP
// hold it.
RESULT FontRom_ReadAnex86(READER *reader, FONT_ROM **out);

// Reads 16-pixel BDF fonts: full gives the 16x16 cells, and half, which
// may be nullptr, the 8x16 cells.
RESULT FontRom_ReadBdf(READER *full, READER *half, FONT_ROM **out);

// Opens the font ROM file called name in the font registry, in any of the
// formats above, with the 8x16 cells of the BDF half when it is not
// nullptr. Reports failure when the file is missing or does not read.
// Adds the cells of etl16-latin.bdf as FontRom_ReadFallback does, when the
// registry has it.
RESULT FontRom_Load(const char *name, const char *half, FONT_ROM **out);

// Adds the 8x16 cells of a Unicode BDF for letters that CP932 lacks
// (U+00A0 to U+017F, U+018F, U+0218 to U+021B, U+0259 and the euro sign)
// to JIS rows 0x2C, 0x2E and 0x2F, which CP932 leaves empty, in the left
// half of each cell.
RESULT FontRom_ReadFallback(FONT_ROM *rom, READER *bdf);

void FontRom_Free(FONT_ROM *rom);

// Returns whether the JIS word jis is a fallback cell, 8 pixels wide.
bool FontRom_IsFallback(uint16_t jis);

// Tells whether code_point is a letter that CP932 lacks and the fallback
// cells draw, 8 pixels wide.
bool FontRom_IsFallbackLetter(uint32_t code_point);

// Converts UTF-8 to CP932 as Cp932_Encode does, but writes a code point
// that CP932 lacks and the fallback covers as the CP932 bytes of its cell.
RESULT FontRom_Encode(const char *utf8, size_t size, char **bytes);

// Converts CP932 to UTF-8 as Cp932_Decode does, and a fallback cell's
// CP932 bytes to its code point: the reverse of FontRom_Encode.
RESULT FontRom_Decode(const char *bytes, size_t size, char **utf8);

// Returns the 16 rows of an ANK byte, or of a JIS word with wide, or
// nullptr out of range. Rows run top to bottom with the leftmost pixel in
// bit 15; a half-width row uses bits 15 through 8. A cell the source lacks
// is blank.
const uint16_t *FontRom_Cell(const FONT_ROM *rom, uint16_t code, bool wide);

// Gives the cell of a Unicode code point as the original's CP932 bytes
// read it from the ROM, so '\' draws the ROM's yen sign, or the fallback
// cell, 8 pixels wide, once a fallback font is added. Returns whether the
// ROM has a cell for code_point. Allocates, so call it while loading.
bool FontRom_Glyph(
    const FONT_ROM *rom, uint32_t code_point, uint16_t rows[16],
    uint8_t *width);
