#pragma once

// Draws the 80x25 text overlay independently of graphics page and mode.
// Stores resolved half-cell masks; each write preserves neighboring cells.

#include "th03/assets/loaders/font_assets.h"

#define TEXT_COLUMNS 80
#define TEXT_ROWS 25

#define TEXT_VISIBLE 0x01
#define TEXT_BLINK 0x02
#define TEXT_REVERSE 0x04
#define TEXT_UNDERLINE 0x08
#define TEXT_VERTICAL_LINE 0x10
#define TEXT_BLACK 0x01
#define TEXT_BLUE 0x21
#define TEXT_RED 0x41
#define TEXT_MAGENTA 0x61
#define TEXT_GREEN 0x81
#define TEXT_CYAN 0xa1
#define TEXT_YELLOW 0xc1
#define TEXT_WHITE 0xe1

typedef struct {
    uint8_t rows[16];
    uint8_t attribute;
} TEXT_CELL;

typedef struct {
    TEXT_CELL cells[TEXT_ROWS][TEXT_COLUMNS];
    uint8_t blink_frame;
    bool visible;
} TEXT_DISPLAY;

extern const TEXT_DISPLAY *const g_Text;

void Text_InitRam(void);
void Text_ShutdownRam(void);

// Fills the visible layer with blank masks and attribute.
void Text_Clear(uint16_t attribute);
void Text_SetVisible(bool visible);

// Writes one or two half-cells from a resolved 8x16 or 16x16 glyph.
void Text_PutGlyph(
    uint16_t column, uint16_t row, const TEXT_GLYPH *glyph, uint16_t attribute);

// Changes only attributes in an inclusive cell rectangle.
void Text_FillAttributes(
    uint16_t left, uint16_t top, uint16_t right, uint16_t bottom,
    uint16_t attribute);

// Advances the 128-edge blink cycle: 32 hidden, then 96 visible edges.
void Text_AdvanceBlink(void);

// Reads transparent zero or digital colors 1..8, independent of the DAC.
// Underlines extend four pixels into the next cell.
void Text_Scanout(uint8_t *pixels, size_t stride);
