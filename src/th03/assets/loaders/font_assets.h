#pragma once

// Loads the first usable PC-98 ROM or Anex86 bitmap in the font registry,
// falling back to the bundled Shinonome BDF pair. Resolve UTF-8 text while
// loading; simulation and drawing use the resulting masks.

#include "core/text/font_rom.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/glyphs.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

typedef GLYPH TEXT_GLYPH;
typedef GLYPH_TEXT FONTS_TEXT;

RESULT FontAssets_Load(TEXT_FONT *font);
void FontAssets_Free(TEXT_FONT *font);

// Resolves one UTF-8 code point through TH03's graphics ANK/JIS selectors.
// Keeps masks unstyled for display to draw with runtime effects.
// Half-width cells advance 8 pixels; full-width cells advance 16. A code
// point that CP932 or the font lacks resolves to a blank full-width cell,
// with a warning.
RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *font, const char *code_point, TEXT_GLYPH *out);

// Resolves authored UTF-8 text into graphics glyphs in allocator, as
// FontAssets_LoadGlyph does each character.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Returns a text RAM row from an ANK byte or a JIS word with wide.
// Unsupported selectors are blank. Bit 15 is the leftmost pixel.
uint16_t FontAssets_GetTramRow(
    const TEXT_FONT *font, uint16_t selector, bool wide, uint8_t row);

// Resolves one Unicode code point through text RAM's ANK/JIS selectors.
RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *font, uint32_t code_point, TEXT_GLYPH *out);

// Resolves the 256 two-color 16x16 gaiji in a decoded BFNT bank.
// Keeps out unchanged if the bank does not have the required geometry.
RESULT FontAssets_LoadGaiji(const BFNT *bank, TEXT_GLYPH out[256]);
