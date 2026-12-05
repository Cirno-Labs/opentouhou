#pragma once

// What the main menu and the options menu share: cursor movement and the
// difficulty rank names.

#include "th02/assets/loaders/pictures.h"
#include "th02/display/text.h"

#include "core/base/types.h"

// Holds what the menus draw: the background, its palette and the gaiji.
typedef struct {
    PICTURE background;
    GFX_COLOR palette[16];
    const GAIJI *glyphs;
} MENU_ASSETS;

typedef struct {
    int8_t selection;
    bool in_option;
    bool extra_unlocked;
    // Counts the frames since the last key, which both menus advance.
    uint16_t idle_frame;
} MENU_NAV;

// Moves the cursor with signed-byte wrap; redraw the old and new choice.
void Menu_Move(MENU_NAV *nav, int8_t maximum, int8_t direction);

void Menu_Clear(TRAM_CONSOLE *console, uint8_t clear_attribute);

// Returns the gaiji text of a difficulty rank, 0 (Easy) to 3 (Lunatic).
const char *Menu_GetDifficultyName(int8_t difficulty);
