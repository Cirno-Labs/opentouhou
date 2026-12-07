#pragma once

// Loads what the Staff Roll draws: its pictures, palette and verdict labels.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

typedef struct {
    SPRITE_BANK pictures[12];
    GFX_COLOR palette[16];
    FONTS_TEXT names[9];
    FONTS_TEXT difficulties[4];
    TEXT_GLYPH digits[10];
    TEXT_GLYPH unit;
} ENDING_ASSETS;

// Loads Staff Roll pictures, its palette and resolved verdict labels.
RESULT EndingAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
