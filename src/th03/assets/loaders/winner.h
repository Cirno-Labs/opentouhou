#pragma once

// Loads what the winner screen draws: its logos, palettes and messages.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

typedef struct {
    SPRITE_BANK logo;
    SPRITE_BANK final_logo;
    GFX_COLOR palette[2][16];
    FONTS_TEXT messages[9][11][3];
} WINNER_ASSETS;

// Loads winner logos, palettes and fixed-width message blocks. Decodes external
// CP932 text into native text masks. A line of the overlay of
// @<character>TX.TXT (core/text/text_overlay), keyed "<message>.<line>" from 0,
// replaces that message line. A character that the font lacks shows as a blank
// fullwidth cell, with a warning (pc98/zun/glyphs).
RESULT WinnerAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    WINNER_ASSETS *out);
