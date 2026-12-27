#pragma once

// Graphics text: glyphs cached by code point and drawn on the drawing page.

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/video.h"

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

// Returns the width Draw_Text gives text in style, with spacing; 0 for "".
int32_t Draw_MeasureText(
    const FONTS_TEXT *font, const char *text, const DRAW_TEXT_STYLE *style);

// Draws UTF-8 text with spacing 0..7 between cells on the drawing page.
// clear_background fills the extent with index 0; underline draws index
// 7. Stops before a cell past the right edge. Unlike th02's, it takes
// UTF-8 text and its font rather than resolved glyphs. fix_bold draws the
// dots that a weight adds left of a glyph, where the original loses them.
void Draw_Text(
    const FONTS_TEXT *font, const char *text, int32_t left, int32_t top,
    uint8_t color, const DRAW_TEXT_STYLE *style, bool fix_bold);
