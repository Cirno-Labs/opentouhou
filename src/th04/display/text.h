#pragma once

#include "th04/assets/loaders/font_assets.h"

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

// Holds the text layer. Unlike th02's and th03's, it keeps raw text RAM
// words, as th04 writes them with the original's segment arithmetic.
typedef struct {
    uint16_t codes[TEXT_ROWS][TEXT_COLUMNS];
    uint16_t attributes[TEXT_ROWS][TEXT_COLUMNS];
    uint8_t blink_frame;
    bool visible;
} TEXT_DISPLAY;

extern const TEXT_DISPLAY *const g_Text;

void Text_InitRam(void);
void Text_ShutdownRam(void);

// Borrows immutable ROM masks until replaced or shutdown. A missing font
// produces blank source masks.
void Text_SetFont(const TEXT_FONT *font);

// Borrows immutable gaiji masks until replaced or shutdown. A missing
// gaiji bank produces blank source masks.
void Text_SetGaiji(const TEXT_GLYPH gaiji[256]);

void Text_Clear(uint16_t attribute);
void Text_SetVisible(bool visible);

// Writes native selector words with original segment/WORD cursor arithmetic.
// Single glyphs interleave attribute/character stores; strings write all
// character words before the attribute span. Glyphs come from FontAssets_Load*.
// Unlike th02's, Text_PutGaijiText stops at a count rather than at a zero
// byte, as th04 writes leading runs of longer glyph rows.
void Text_PutGlyph(
    uint16_t column, uint16_t row, const TEXT_GLYPH *glyph, uint16_t attribute);
void Text_PutText(
    uint16_t column, uint16_t row, const FONTS_TEXT *text, uint16_t attribute);
void Text_PutGaiji(
    uint16_t column, uint16_t row, uint8_t glyph, uint16_t attribute);
void Text_PutGaijiText(
    uint16_t column, uint16_t row, const uint8_t *glyphs, size_t count,
    uint16_t attribute);

void Text_FillAttributes(
    uint16_t left, uint16_t top, uint16_t right, uint16_t bottom,
    uint16_t attribute);

// Advances the 128-edge blink cycle: 32 hidden, then 96 visible edges.
void Text_AdvanceBlink(void);

// Reads transparent zero or digital colors 1..8, independent of the DAC.
// Keeps half-cell pairing and attributes independent, without advancing state.
void Text_Scanout(uint8_t *pixels, size_t stride);
