#pragma once

// Loads Staff Roll pictures, its palette and resolved verdict labels.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK pictures[12];
    GFX_COLOR palette[16];
    FONTS_TEXT names[9];
    FONTS_TEXT ranks[4];
    TEXT_GLYPH digits[10];
    TEXT_GLYPH unit;
} ENDING_ASSETS;

RESULT Ending_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
