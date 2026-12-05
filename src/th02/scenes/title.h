#pragma once

// OP: the title, the main menu, and the start of a demo.

#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/pictures.h"
#include "th02/display/text.h"
#include "th02/scene.h"

#include "core/vfs.h"

#define TITLE_FLASH_COUNT 3

typedef struct {
    GAIJI gaiji;
    // What the menus draw: their background, its palette and the gaiji.
    PICTURE menu_background;
    GFX_COLOR menu_palette[16];
    const GAIJI *glyphs;
    PICTURE background;
    PICTURE_VIEW flash[TITLE_FLASH_COUNT];
} TITLE_ASSETS;

// Names a main menu item that hands over to the program.
typedef enum {
    TITLE_MENU_NONE,
    TITLE_MENU_START,
    TITLE_MENU_EXTRA,
    TITLE_MENU_SCORES,
    TITLE_MENU_OPTIONS,
    TITLE_MENU_MUSIC,
    TITLE_MENU_DEMO,
} TITLE_MENU_ACTION;

// Loads the title; a failure leaves assets cleared and the allocator group
// to its owner.
RESULT Title_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out);

// Runs OP: begin(from) starts the title sequence, or resumes the menu
// from the score browse or the music room.
extern const SCENE_STRATEGY g_SceneTitle;

// Starts OP again after MAIN or MAINE: resets the display and the title's
// state, then begins the title, or the score browse that a demo returns
// to.
extern const SCENE_STRATEGY g_SceneOpening;
