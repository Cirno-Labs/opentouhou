#pragma once

#include "core/text/font_rom.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/glyphs.h"

typedef struct {
    FONT_ROM *rom;
} TEXT_FONT;

typedef GLYPH TEXT_GLYPH;
typedef GLYPH_TEXT FONTS_TEXT;

// Loads the first usable registered PC-98 ROM, Anex86 bitmap or Shinonome
// BDF pair. Leaves font empty if none can be read.
RESULT FontAssets_Load(TEXT_FONT *font);

void FontAssets_Free(TEXT_FONT *font);

// Resolves one UTF-8 character through direct ANK or full-width JIS cells.
// Rows use bit 15 for the leftmost pixel; advance is 8 or 16. Keeps masks
// unstyled. selector is a native ANK byte or JIS word. Graphics ANK word
// effects and address aliases belong to display.
RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *font, const char *character, TEXT_GLYPH *out);

// Resolves UTF-8 text during loading. A character that CP932 or the font
// lacks loads as a blank fullwidth space, with a warning. Leaves out empty
// on failure.
RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out);

// Resolves a Unicode character through the text RAM font selectors.
RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *font, uint32_t code_point, TEXT_GLYPH *out);

// Resolves 256 one-bit 16 by 16 BFNT gaiji. Leaves out unchanged on failure.
RESULT FontAssets_LoadGaiji(const BFNT *bank, TEXT_GLYPH out[256]);
