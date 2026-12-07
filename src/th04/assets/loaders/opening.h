#pragma once

#include "th04/assets/loaders/logo.h"
#include "th04/assets/loaders/main_menu.h"
#include "th04/assets/loaders/setup.h"
#include "th04/assets/loaders/title.h"

typedef struct {
    SETUP_ASSETS setup;
    LOGO_ASSETS logo;
    TITLE_ASSETS title;
    MAIN_MENU_ASSETS menu;
    const TEXT_FONT *font;
    TEXT_GLYPH gaiji[256];
    BFNT score_numerals;
    BFNT score_labels;
} OPENING_ASSETS;

// Loads OP assets into the caller's arena. Loads setup and logo only when
// the session requires them; keep these conditions fixed until Begin.
// Borrows font until End. Leaves out empty on failure; release the arena
// to discard partial allocations.
RESULT OpeningAssets_Load(
    VFS *files, const TEXT_FONT *font, const SESSION *session,
    const ALLOCATOR *allocator, OPENING_ASSETS *out);
