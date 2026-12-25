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
RESULT FontRom_Load(const char *name, const char *half, FONT_ROM **out);

void FontRom_Free(FONT_ROM *rom);

// Returns the 16 rows of an ANK byte, or of a JIS word with wide, or
// nullptr out of range. Rows run top to bottom with the leftmost pixel in
// bit 15; a half-width row uses bits 15 through 8. A cell the source lacks
// is blank.
const uint16_t *FontRom_Cell(const FONT_ROM *rom, uint16_t code, bool wide);

// Gives the cell of a Unicode code point as the original's CP932 bytes
// read it from the ROM, so '\' draws the ROM's yen sign. Returns whether
// the ROM has a cell for code_point. Allocates, so call it while loading.
bool FontRom_Glyph(
    const FONT_ROM *rom, uint32_t code_point, uint16_t rows[16],
    uint8_t *width);
