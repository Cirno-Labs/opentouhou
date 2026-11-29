#pragma once

// Loads the first usable PC-98 ROM or Anex86 bitmap in the font registry,
// falling back to the bundled Shinonome BDF pair. Resolve UTF-8 text while
// loading; simulation and drawing use the resulting masks.

#include "core/text/font_rom.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

typedef struct {
    uint16_t rows[16];
    uint8_t advance;
} TEXT_GLYPH;

RESULT Fonts_Open(TEXT_FONT *font);
void Fonts_Close(TEXT_FONT *font);

// Resolves one UTF-8 character through TH03's graphics ANK/JIS selectors.
// Applies weight 0..3 with 16-bit truncation. Half-width cells advance 8
// pixels; full-width cells advance 16, even when weight extends their ink.
RESULT Fonts_LoadGlyph(
    const TEXT_FONT *font, const char *character, uint8_t weight,
    TEXT_GLYPH *out);

// Returns a text RAM row from an ANK byte or a JIS word with wide.
// Unsupported selectors are blank. Bit 15 is the leftmost pixel.
uint16_t Fonts_TramRow(
    const TEXT_FONT *font, uint16_t selector, bool wide, uint8_t row);
