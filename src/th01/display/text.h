#pragma once

// Text RAM: the PC-98's 80x25 text layer over the graphics, kept as one
// palette index per pixel, and the 16-times enlarged glyphs that th01 shows
// in it.

#include "th01/display/draw.h"

#define TEXT_COLUMNS 80
#define TEXT_ROWS 25

// Text attributes: a color in bits 5..7 (the digital color minus one), and
// flags. A cell shows only with TEXT_VISIBLE, which every color includes.
// clang-format off
#define TEXT_TRANSPARENT   0x00
#define TEXT_VISIBLE       0x01

#define TEXT_BLACK         0x01
#define TEXT_BLUE          0x21
#define TEXT_RED           0x41
#define TEXT_MAGENTA       0x61
#define TEXT_GREEN         0x81
#define TEXT_CYAN          0xa1
#define TEXT_YELLOW        0xc1
#define TEXT_WHITE         0xe1
// clang-format on

// Holds a 640x400 text layer over graphics: index 0 is transparent and
// 1 through 8 are the hardware colors in B, R, G bit order. Unlike th02's,
// it holds pixels, as th01 draws 16-times enlarged glyphs into it.
typedef struct {
    uint8_t *pixels;
    bool visible;
} TEXT_DISPLAY;

extern const TEXT_DISPLAY *const g_Text;

// Clears the layer and shows it, or clears and hides it.
void Text_InitRam(void);
void Text_ShutdownRam(void);
void Text_SetVisible(bool visible);

// Fills the layer with the color of attribute, or with transparency when
// attribute lacks TEXT_VISIBLE.
void Text_Clear(uint16_t attribute);

// Sets the attributes of ordered visible cells.
void Text_FillAttributes(
    uint16_t left, uint16_t top, uint16_t right, uint16_t bottom,
    uint16_t attribute);

// Centers glyphs at y=80 and fills rows 0..335 with background; a line
// wider than the screen is clipped. An empty line only clears.
void Text_PutLine16(
    const TEXT_GLYPH *const *glyphs, int32_t count, uint16_t foreground,
    uint16_t background);

// Fills the layer with black and shows graphics through a fullwidth glyph
// at (192,80).
void Text_PutKanji16Reverse(const TEXT_GLYPH *glyph);

// Reads transparent zero or digital colors 1..8.
void Text_Scanout(uint8_t *pixels, size_t stride);
