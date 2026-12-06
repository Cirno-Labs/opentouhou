#pragma once

// Reads text RAM straight from the text module: each cell's code and
// attribute word as the game stored them, hidden tail included.

#include "th02/display/text.h"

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
    const TEXT_GLYPH glyph = { .code = code, .wide = false };
    for (uint16_t cell = 0; cell < TRAM_PLANE_CELLS; cell++) {
        Text_PutGlyph(
            (uint16_t)(cell % TRAM_COLUMNS), (uint16_t)(cell / TRAM_COLUMNS),
            &glyph, attribute);
    }
}

static inline void TestTram_Read(TEST_TRAM *const tram)
{
    for (size_t cell = 0; cell < TRAM_PLANE_CELLS; cell++) {
        tram->cells[cell] = (TEST_TRAM_CELL) {
            g_Text->codes[cell],
            g_Text->attributes[cell],
        };
    }
}

static inline uint16_t TestTram_Code(const size_t cell)
{
    return g_Text->codes[cell];
}

static inline uint16_t TestTram_Attribute(const size_t cell)
{
    return g_Text->attributes[cell];
}

// Reads text RAM and compares it with expected.
static inline bool TestTram_Equals(const TEST_TRAM *const expected)
{
    static TEST_TRAM tram;
    TestTram_Read(&tram);
    return memcmp(&tram, expected, sizeof(tram)) == 0;
}
