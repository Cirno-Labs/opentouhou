#pragma once

// Reads text RAM straight from the text module. Text RAM holds masks, so
// tests write through a font and a gaiji bank whose masks spell the code
// word that the original stores in each cell: row 0 holds its low byte and
// row 1 its high byte.

#include "th02/assets/loaders/font_assets.h"
#include "th02/display/text.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/text/font_rom.h"

#include <string.h>

#define TEST_TRAM_CELLS (TEXT_ROWS * TEXT_COLUMNS)
#define TEST_TRAM_FONT_ROM_SIZE 288768

typedef struct {
    uint16_t code;
    uint16_t attribute;
} TEST_TRAM_CELL;

typedef struct {
    TEST_TRAM_CELL cells[TEST_TRAM_CELLS];
} TEST_TRAM;

// Returns the cells that spell code, and code | 0x80 to its right if wide.
static inline TEXT_GLYPH TestTram_Glyph(const uint16_t code, const bool wide)
{
    TEXT_GLYPH glyph = { .advance = wide ? 16 : 8 };
    const uint16_t right = code | 0x80;
    glyph.rows[0] = (uint16_t)((code & 255) << 8 | (wide ? right & 255 : 0));
    glyph.rows[1] = (uint16_t)((code >> 8) << 8 | (wide ? right >> 8 : 0));
    return glyph;
}

// Opens a FONT.ROM whose cells spell the code words that select them: an
// ANK byte as itself, and a JIS cell as its column in the high byte and its
// row minus 0x20 in the low one, the right half with 0x80 added.
static inline TEXT_FONT TestTram_OpenFont(void)
{
    uint8_t *const bytes = Mem_AllocZ(TEST_TRAM_FONT_ROM_SIZE);
    for (size_t code = 0; code < 256; code++) {
        bytes[0x800 + code * 16] = (uint8_t)code;
    }
    for (size_t row = 0x21; row <= 0x7c; row++) {
        for (size_t column = 0x20; column < 0x80; column++) {
            const size_t offset =
                0x1800 + ((row - 0x21) * 96 + column - 0x20) * 32;
            bytes[offset] = (uint8_t)(row - 0x20);
            bytes[offset + 1] = (uint8_t)column;
            bytes[offset + 16] = (uint8_t)((row - 0x20) | 0x80);
            bytes[offset + 17] = (uint8_t)column;
        }
    }
    READER reader;
    Reader_OpenBuffer(&reader, bytes, TEST_TRAM_FONT_ROM_SIZE, nullptr);
    TEXT_FONT font = {};
    Result_Ignore(FontRom_ReadT98(&reader, &font.rom));
    Reader_Close(&reader);
    Mem_Free(bytes);
    return font;
}

// Sets a gaiji bank whose glyphs spell their code words, the right half
// with 0x8000 added.
static inline void TestTram_SetGaiji(void)
{
    static TEXT_GLYPH bank[256];
    for (size_t glyph = 0; glyph < 256; glyph++) {
        const uint8_t low = (uint8_t)(0x56 + (glyph >> 7));
        const uint8_t high = (uint8_t)(glyph & 127);
        bank[glyph].rows[0] = (uint16_t)(low << 8 | low);
        bank[glyph].rows[1] = (uint16_t)(high << 8 | high | 0x80);
    }
    Text_SetGaiji(bank);
}

// Clears text RAM and sets the spelling gaiji bank.
static inline void TestTram_Init(void)
{
    Text_InitRam();
    TestTram_SetGaiji();
}

// Sets the spelling gaiji bank and writes code and attribute into every
// cell.
static inline void TestTram_Fill(const uint16_t code, const uint16_t attribute)
{
    TestTram_SetGaiji();
    const TEXT_GLYPH glyph = TestTram_Glyph(code, false);
    for (uint16_t cell = 0; cell < TEST_TRAM_CELLS; cell++) {
        Text_PutGlyph(
            (uint16_t)(cell % TEXT_COLUMNS), (uint16_t)(cell / TEXT_COLUMNS),
            &glyph, attribute);
    }
}

static inline uint16_t TestTram_Code(const size_t cell)
{
    const TEXT_CELL *const text =
        &g_Text->cells[cell / TEXT_COLUMNS][cell % TEXT_COLUMNS];
    return (uint16_t)(text->rows[0] | text->rows[1] << 8);
}

static inline uint16_t TestTram_Attribute(const size_t cell)
{
    return g_Text->cells[cell / TEXT_COLUMNS][cell % TEXT_COLUMNS].attribute;
}

static inline void TestTram_Read(TEST_TRAM *const tram)
{
    for (size_t cell = 0; cell < TEST_TRAM_CELLS; cell++) {
        tram->cells[cell] = (TEST_TRAM_CELL) {
            TestTram_Code(cell),
            TestTram_Attribute(cell),
        };
    }
}

// Reads text RAM and compares it with expected.
static inline bool TestTram_Equals(const TEST_TRAM *const expected)
{
    static TEST_TRAM tram;
    TestTram_Read(&tram);
    return memcmp(&tram, expected, sizeof(tram)) == 0;
}
