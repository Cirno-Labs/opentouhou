#pragma once

// Graphics text: glyphs cached by code point and drawn on the drawing page.

#include "th01/display/video.h"

typedef struct {
    uint32_t code_point;
    uint16_t rows[16];
    uint8_t width;
} DRAW_TEXT_GLYPH;

// Holds glyphs sorted by Unicode scalar value. Halfwidth glyphs occupy bits
// 15 through 8 of each row; fullwidth glyphs occupy the whole row.
typedef struct {
    const DRAW_TEXT_GLYPH *glyphs;
    int32_t count;
} DRAW_TEXT_FONT;

typedef enum {
    DRAW_TEXT_NORMAL,
    DRAW_TEXT_HEAVY,
    DRAW_TEXT_BOLD,
    DRAW_TEXT_BLACK,
} DRAW_TEXT_WEIGHT;

typedef struct {
    DRAW_TEXT_WEIGHT weight;
    int32_t spacing;
    bool clear_background;
    bool underline;
    bool reverse;
} DRAW_TEXT_STYLE;

// Decodes one UTF-8 scalar of up to size bytes, mapping C0/C1 controls to
// the halfwidth space. Returns its length, or 0 if it is invalid.
size_t Draw_DecodeChar(const char *text, size_t size, uint32_t *code_point);

// Returns the cell width of a code point: 8 pixels for ASCII and halfwidth
// kana, else 16.
uint8_t Draw_GetCellWidth(uint32_t code_point);

// Finds a cached Unicode scalar, or returns nullptr. C0/C1 controls map to
// the halfwidth space.
const DRAW_TEXT_GLYPH *Draw_FindGlyph(
    const DRAW_TEXT_FONT *font, uint32_t code_point);

// Draws UTF-8 text with spacing 0..7 between cells on the drawing page.
// clear_background fills the extent with index 0; underline draws index 7.
// Stops before a cell past the right edge, as the original does.
void Draw_Text(
    const DRAW_TEXT_FONT *font, const char *text, int32_t left, int32_t top,
    uint8_t color, const DRAW_TEXT_STYLE *style);
