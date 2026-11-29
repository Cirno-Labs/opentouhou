#pragma once

// Reads text RAM back through Text_Scanout with a font and gaiji bank that
// draw each cell's code as dots. A cell reads as its code and attribute
// byte; right halves of wide characters read with the marker bit the game
// writes (0x80 for kanji, 0x8000 for gaiji). A cell without TRAM_VISIBLE
// reads as zero.

#include "th02/display/text.h"

#include "core/base/memory.h"

#include <string.h>

typedef struct {
    uint16_t code;
    uint16_t attribute;
} TEST_TRAM_CELL;

typedef struct {
    TEST_TRAM_CELL cells[TRAM_PLANE_CELLS];
} TEST_TRAM;

// Writes code and attribute into every cell, hidden tail included.
static inline void TestTram_Fill(const uint16_t code, const uint16_t attribute)
{
    const TEXT_CHARACTER character = { .code = code, .wide = false };
    for (uint16_t cell = 0; cell < TRAM_PLANE_CELLS; cell++) {
        Text_PutCharacter(
            (uint16_t)(cell % TRAM_COLUMNS), (uint16_t)(cell / TRAM_COLUMNS),
            &character, attribute);
    }
}

// Row 0 covers the cell and row 1 leaves it clear, which tells reverse and
// color apart; rows 2 to 5 hold the value a nibble each in dots 0 to 3,
// row 6 the wide and gaiji flags, and row 7 marks the right half.
static inline uint16_t TestTram_Row(
    const uint16_t value, const uint8_t flags, const uint8_t y,
    const uint16_t last)
{
    if (y == 0) {
        return 0xffff;
    }
    if (y >= 2 && y <= 5) {
        const uint16_t dots = ((value >> (4 * (5 - y))) & 15) << 4;
        return (uint16_t)(dots << 8 | dots);
    }
    if (y == 6) {
        return (uint16_t)(flags << 8 | flags);
    }
    if (y == 7) {
        return 0x0080;
    }
    return y == 15 ? last : 0;
}

static inline uint16_t TestTram_FontRow(
    const void *const context, const uint16_t code, const bool wide,
    const uint8_t y)
{
    return TestTram_Row(code, wide ? 0x80 : 0, y, *(const uint16_t *)context);
}

static inline void TestTram_Scan(
    const uint16_t first_cell, const bool blink_visible, const uint16_t last,
    uint8_t *const pixels)
{
    static GAIJI bank;
    for (uint16_t glyph = 0; glyph < 256; glyph++) {
        for (uint8_t y = 0; y < 16; y++) {
            bank.rows[glyph][y] = TestTram_Row(glyph, 0xc0, y, last);
        }
    }
    const FONTS_TRAM_LOADER font = { TestTram_FontRow, &last };
    Text_Scanout(&bank, &font, first_cell, blink_visible, pixels, 640);
}

// Decodes one cell from three scans: blink visible with row 15 clear, blink
// visible with row 15 covered, and blink hidden.
static inline TEST_TRAM_CELL TestTram_Decode(
    const uint8_t *const scans[3], const size_t index)
{
    const size_t origin =
        index / TRAM_COLUMNS * 16 * 640 + index % TRAM_COLUMNS * 8;
    const uint8_t *const clear = scans[0] + origin;
    const uint8_t *const covered = scans[1] + origin;
    const uint8_t *const hidden = scans[2] + origin;
    const bool reverse = clear[640] != 0;
    TEST_TRAM_CELL cell = {};
    if ((clear[0] != 0) == reverse) {
        return cell;
    }
    uint16_t value = 0;
    for (size_t y = 2; y <= 5; y++) {
        for (size_t dot = 0; dot < 4; dot++) {
            const bool bit = (clear[y * 640 + dot] != 0) != reverse;
            value = (uint16_t)(value << 1 | bit);
        }
    }
    const bool wide = (clear[6 * 640] != 0) != reverse;
    const bool gaiji = (clear[6 * 640 + 1] != 0) != reverse;
    const bool right = (clear[7 * 640] != 0) != reverse;
    const bool blink = (hidden[0] != 0) == (hidden[640] != 0);
    const bool vertical_line = clear[(reverse ? 0 : 640) + 4] != 0;
    const bool underline = (reverse ? covered : clear)[15 * 640 + 5] != 0;
    const uint8_t color = clear[reverse ? 640 : 0] - 1;
    if (gaiji) {
        cell.code = (uint16_t)((value & 127) << 8 | (0x56 + (value >> 7))
                               | (right ? 0x8000 : 0));
    } else if (wide) {
        cell.code = (uint16_t)(value | (right ? 0x80 : 0));
    } else {
        cell.code = value;
    }
    cell.attribute =
        (uint16_t)(color << 5 | TRAM_VISIBLE | (blink ? TRAM_BLINK : 0)
                   | (reverse ? TRAM_REVERSE : 0)
                   | (underline ? TRAM_UNDERLINE : 0)
                   | (vertical_line ? TRAM_VERTICAL_LINE : 0));
    return cell;
}

// Reads count cells from first.
static inline void TestTram_ReadCells(
    const uint16_t first, const size_t count, TEST_TRAM_CELL *const out)
{
    uint8_t *const pixels = Mem_Alloc(3 * 640 * 400);
    const uint8_t *const scans[3] = {
        pixels,
        pixels + 640 * 400,
        pixels + 2 * 640 * 400,
    };
    TestTram_Scan(first, true, 0, pixels);
    TestTram_Scan(first, true, 0xffff, pixels + 640 * 400);
    TestTram_Scan(first, false, 0, pixels + 2 * 640 * 400);
    for (size_t i = 0; i < count; i++) {
        out[i] = TestTram_Decode(scans, i);
    }
    Mem_Free(pixels);
}

static inline void TestTram_Read(TEST_TRAM *const tram)
{
    TestTram_ReadCells(0, 2000, tram->cells);
    TestTram_ReadCells(2000, 2000, tram->cells + 2000);
    TestTram_ReadCells(4000, TRAM_PLANE_CELLS - 4000, tram->cells + 4000);
}

// Reads one cell.
static inline TEST_TRAM_CELL TestTram_Cell(const size_t cell)
{
    const uint16_t first = cell < 2000 ? 0 : cell < 4000 ? 2000 : 4000;
    TEST_TRAM_CELL out[2000];
    TestTram_ReadCells(first, cell - first + 1, out);
    return out[cell - first];
}

static inline uint16_t TestTram_Code(const size_t cell)
{
    return TestTram_Cell(cell).code;
}

static inline uint16_t TestTram_Attribute(const size_t cell)
{
    return TestTram_Cell(cell).attribute;
}

// Reads text RAM and compares it with expected.
static inline bool TestTram_Equals(const TEST_TRAM *const expected)
{
    static TEST_TRAM tram;
    TestTram_Read(&tram);
    return memcmp(&tram, expected, sizeof(tram)) == 0;
}
