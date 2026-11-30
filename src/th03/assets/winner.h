#pragma once

// Loads winner logos, palettes and fixed-width message blocks.
// External CP932 is decoded and resolved into native text masks here.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK logo;
    SPRITE_BANK final_logo;
    GFX_COLOR palette[2][16];
    FONTS_TEXT messages[9][11][3];
} WINNER_ASSETS;

RESULT Winner_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    WINNER_ASSETS *out);
