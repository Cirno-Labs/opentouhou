#pragma once

// Loads what the score view draws: its header sprites, palette and text.

#include "th02/display/patterns.h"
#include "th02/display/text.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

#define HIGH_SCORES_DATE_FIRST 0x27
#define HIGH_SCORES_DATE_GLYPHS 19

typedef struct {
    PATTERN logo[2];
    GFX_COLOR palette[16];
    FONTS_TRAM_TEXT header;
    FONTS_TRAM_TEXT shot_types[3];
    // ANK 0x27 to 0x39: the date's digits and slashes, and the bytes
    // below '0' that negative digits pick.
    TEXT_GLYPH dates[HIGH_SCORES_DATE_GLYPHS];
} HIGH_SCORES_ASSETS;

// Loads the score view's header sprites, op_h.rgb palette, and text and
// date glyphs in font.
RESULT HighScoresAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out);
