#pragma once

// Loads what the title draws: its pictures, palettes and gaiji.

#include "th02/assets/loaders/pictures.h"
#include "th02/display/text.h"

#include "core/vfs.h"

#define TITLE_FLASH_COUNT 3

typedef struct {
    TEXT_GLYPH gaiji[256];
    // What the menus draw: their background, its palette and the gaiji.
    PICTURE menu_background;
    GFX_COLOR menu_palette[16];
    const TEXT_GLYPH *glyphs;
    PICTURE background;
    PICTURE_VIEW flash[TITLE_FLASH_COUNT];
} TITLE_ASSETS;

// Loads the title; a failure leaves assets cleared and the allocator group
// to its owner.
RESULT TitleAssets_Load(
    VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out);
