#pragma once

// OP: the title, the main menu, and the start of a demo.

#include "th02/assets/fonts.h"
#include "th02/assets/pictures.h"
#include "th02/menu.h"
#include "th02/scene.h"

#include "core/vfs.h"

#define TITLE_FLASH_COUNT 3

typedef struct {
    GAIJI gaiji;
    MENU_ASSETS menu;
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

typedef struct {
    int8_t selection;
    uint16_t idle_frame;
    bool in_options;
    bool main_ready;
    bool main_input;
} TITLE_MENU_SAMPLE;

typedef struct {
    TITLE_MENU_SAMPLE menu;
    bool in_menu;
} TITLE_SAMPLE;

// Returns the state that Program_GetView reports.
TITLE_SAMPLE Title_GetSample(void);

// Clears the title's state.
void Title_Init(void);

// Returns the cursor and idle counter that the main menu shares with the
// options pushed over it.
MENU_NAV *Title_GetNav(void);

// Resets the display and the VSync counters as OP begins; the score browse
// calls it after a demo.
void Title_ResetDisplay(void);

// Loads the title into an allocator group that outlives every scene;
// failure leaves cleanup to the group.
RESULT Title_Load(VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *assets);

// Runs OP: begin(from) starts the title sequence, or resumes the menu
// from the score browse or the music room.
extern const SCENE_STRATEGY g_SceneTitle;
