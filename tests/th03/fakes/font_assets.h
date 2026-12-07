#pragma once

// A fake th03/assets/loaders/font_assets.c with no font ROM. Each call logs its
// name with Fake_Called. FontAssets_LoadGlyph and FontAssets_LoadText keep a
// copy of what they load in fake_Fonts, in call order, and count every call. A
// loaded glyph has advance 16 and its character's first two bytes in rows[0]; a
// loaded text has no glyphs.

#include "th03/assets/loaders/font_assets.h"

#include <stddef.h>

#define FAKE_MAX_GLYPHS 64
#define FAKE_GLYPH_SIZE 8
#define FAKE_MAX_TEXTS 512
#define FAKE_TEXT_SIZE 256

typedef struct {
    char glyphs[FAKE_MAX_GLYPHS][FAKE_GLYPH_SIZE];
    size_t glyph_count;
    char texts[FAKE_MAX_TEXTS][FAKE_TEXT_SIZE];
    size_t text_count;
} FAKE_FONTS;

extern FAKE_FONTS fake_Fonts;
