#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/sprite_assets.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK numerals;
    SPRITE_BANK labels;
    SPRITE_BANK cursors;
    FONTS_TEXT descriptions[26];
} MAIN_MENU_ASSETS;

// Loads the OP menu banks and compiled descriptions into the caller's OP
// arena. Leaves out empty on failure; the parent releases partial
// allocations.
RESULT MainMenuAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MAIN_MENU_ASSETS *out);
