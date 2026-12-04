#pragma once

// OP: the title sequence and its main menu.

#include "th01/input.h"
#include "th01/scene.h"
#include "th01/text.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE title;
    PI_IMAGE revealed;
    PI_IMAGE window;
    GAME_TEXT_FONT font;
} TITLE_ASSETS;

// The menu state that OP keeps from its start and shares with the options
// pushed over its main menu.
typedef struct {
    MENU_INPUT input;
    uint32_t random;
    uint32_t frame_rand;
    uint32_t track_starts;
    int32_t count1;
    int32_t track;
    int32_t selection;
    // The previous options page's item count, which entering a page senses.
    int32_t option_item_count;
    int32_t music_mode;
    bool entering;
    // The main menu takes input, under any options pushed over it.
    bool in_main;
    // Per page: the options, then the music test.
    bool left_locked[2];
    bool right_locked[2];
    bool confirm_locked;
} TITLE_MENU;

extern const TITLE_MENU *const g_TitleMenu;

// Opens the canonical UTF-8 archive name, with a literal CP932 fallback
// for POSIX data folders, and mounts it above loose files.
RESULT Title_MountArchive(VFS *vfs);

// Decodes the images and caches the menu glyphs from rom into allocator.
// Discard the whole allocation group on failure.
RESULT Title_LoadAssets(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    TITLE_ASSETS *out);

// Returns the menu state for the options pushed over the title.
TITLE_MENU *Title_GetMenu(void);

// Runs OP from its fade-in to the main menu, which starts a run, pushes the
// options or quits.
extern const SCENE_STRATEGY g_SceneTitle;
