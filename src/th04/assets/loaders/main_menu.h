#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    SPRITE_BANK numerals;
    SPRITE_BANK labels;
    SPRITE_BANK cursors;
    SPRITE_BANK picture;
    FONTS_TEXT descriptions[26];
} MAIN_MENU_ASSETS;

// Loads the OP menu banks and compiled descriptions into the caller's OP
// arena. Includes SL for the music room. Leaves out empty on failure;
// the parent releases partial allocations.
RESULT MainMenuAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    MAIN_MENU_ASSETS *out);
