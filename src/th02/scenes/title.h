#pragma once

// OP: the title, the main menu, and the start of a demo.

#include "th02/scene.h"

#include "pc98/zun/menu.h"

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

// Runs OP; begin(from) resumes the menu from the score browse or music room.
extern const SCENE_STRATEGY g_SceneTitle;

// Shows page 0 and starts OP's program again at the title.
void Title_Restart(void);

// The keys and rules of the title's menus, which the scene sets up.
extern const MENU_STRATEGY g_TitleMenu;
