#pragma once

// OP: the launcher logo, the title, the main menu with its options, the
// score view, the music room, the shot select, and the start of a game or
// a demo.

#include "th02/assets/fonts.h"
#include "th02/assets/pictures.h"
#include "th02/menu.h"
#include "th02/scene.h"
#include "th02/screens/music_room.h"
#include "th02/screens/options.h"
#include "th02/screens/scores.h"
#include "th02/screens/shot_select.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

#define TITLE_FLASH_COUNT 3

typedef struct {
    BFNT logo;
    GAIJI gaiji;
    MENU_ASSETS menu;
    PICTURE background;
    PICTURE_VIEW flash[TITLE_FLASH_COUNT];
    OPTIONS_TEXT reduction[3];
    SCORES_VIEW_ASSETS scores;
    MUSIC_ROOM_ASSETS music;
    SHOT_SELECT_ASSETS shots;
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
    bool options_ready;
    bool options_input;
} TITLE_MENU_SAMPLE;

typedef struct {
    TITLE_MENU_SAMPLE menu;
    int32_t logo_frame;
    bool logo;
    bool in_menu;
} TITLE_SAMPLE;

// Returns the state that Program_GetView reports.
TITLE_SAMPLE Title_GetSample(void);

// Clears the title's state.
void Title_Init(void);

// Begins OP again without the logo, at the title sequence; the score
// browse calls it after a demo.
void Title_BeginProgram(void);

// Loads the title into an allocator group that outlives every scene;
// failure leaves cleanup to the group.
RESULT Title_Load(
    VFS *files, TEXT_FONT *font, const ALLOCATOR *allocator,
    TITLE_ASSETS *assets);

// Runs OP: begin(SCENE_NONE) shows the launcher logo, a later begin
// reenters without it, after a demo through the score view.
extern const SCENE_STRATEGY g_SceneTitle;
