#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, kept as one
// palette index per pixel, and the 16-times enlarged glyphs that th01 shows
// in it.

#include "th01/display/draw.h"

#define TRAM_COLUMNS 80
#define TRAM_ROWS 25

// Text attributes: a color in bits 5..7 (the digital color minus one), and
// flags. A cell shows only with TRAM_VISIBLE, which every color includes.
// clang-format off
#define TRAM_TRANSPARENT   0x00
#define TRAM_VISIBLE       0x01

#define TRAM_BLACK         0x01
#define TRAM_BLUE          0x21
#define TRAM_RED           0x41
#define TRAM_MAGENTA       0x61
#define TRAM_GREEN         0x81
#define TRAM_CYAN          0xa1
#define TRAM_YELLOW        0xc1
#define TRAM_WHITE         0xe1
// clang-format on

// Holds a 640x400 text layer over graphics: index 0 is transparent and
// 1 through 8 are the hardware colors in B, R, G bit order.
typedef struct {
    uint8_t *pixels;
    bool visible;
} TRAM;

extern const TRAM *const g_Tram;

// Supplies the overlay palette. Entry 0 has zero alpha; every other color,
// including black, has full alpha.
extern const GFX_COLOR g_TramPalette[9];

// Clears the layer and shows it.
void Text_InitRam(void);
void Text_SetVisible(bool visible);

// Clears the layer to transparency.
void Text_Clear(void);

// Sets the attributes of ordered visible cells.
void Text_FillAttributes(
    uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t attribute);

// Centers up to five glyphs at y=80 and fills rows 0..335 with background.
// An empty line only clears.
void Text_PutLine16(
    const DRAW_TEXT_GLYPH *const *glyphs, int32_t count, uint16_t foreground,
    uint16_t background);

// Fills the layer with black and shows graphics through a fullwidth glyph
// at (192,80).
void Text_PutKanji16Reverse(const DRAW_TEXT_GLYPH *glyph);
