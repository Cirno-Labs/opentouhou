#pragma once

// The program: init, assets, the tick around the scenes, and the view a
// replay copies.

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/saves.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/scene.h"
#include "th02/scenes/ending.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/options.h"
#include "th02/scenes/scores.h"
#include "th02/scenes/select.h"
#include "th02/scenes/title.h"
#include "th02/session.h"
#include "th02/stage.h"

#include "core/base/arena.h"
#include "shell/game.h"

// Raised before each reference VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Raised after shot selection, before MAIN or MAINE starts; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef struct {
    ARENA arena;
    BFNT logo;
    TITLE_ASSETS title;
    OPTIONS_ASSETS options;
    MUSIC_ROOM_ASSETS music_room;
    SELECT_ASSETS select;
    SCORES_ASSETS scores;
    GAMEPLAY_ASSETS gameplay;
    MUSIC_ASSETS music;
    ENDING_ASSETS ending;
    PATTERN_BANK stage_patterns[STAGE_COUNT];
    STAGE_ASSETS stages[STAGE_COUNT];
    BOMB_ASSETS bombs[3];
    uint8_t bomb_tail[BOMB_TAIL_SIZE];
    uint8_t bomb_slack[BOMB_TAIL_SLACK];
    DEMO_RECORD demos[3];
} PROGRAM_ASSETS;

typedef struct {
    TRAM_DISPLAY text;
    TRAM_CONSOLE console;
    GAIJI gaiji;
    GAIJI saved_gaiji;
    bool font_saved;
    TEXT_FONT font;
} PROGRAM_DISPLAY;

typedef struct {
    SESSION session;
    HIGH_SCORES scores;
    // A menu action whose assets are not loaded, which fails the tick.
    TITLE_MENU_ACTION request;
    bool save_scores;
    bool save_settings;
    // The continue prompt is up.
    bool game_over;
    // MAINE runs: the ending and its name entry.
    bool ending_program;
} PROGRAM_RUN;

// Holds what the scenes share.
typedef struct {
    PROGRAM_ASSETS assets;
    PROGRAM_DISPLAY display;
    PROGRAM_RUN run;
} PROGRAM_SHARED;

typedef struct {
    SCENE scene;
    // Gameplay runs a stage, its bonus or its leave wipe.
    bool playing;
    int32_t frame;
    uint8_t stage;
    bool reduce_effects;
    bool ending_program;
    int32_t logo_frame;
    TITLE_SAMPLE title;
    OPTIONS_SAMPLE options;
    int16_t boss_damage;
} PROGRAM_VIEW;

extern PROGRAM_SHARED g_Program;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Program_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Program_EnableLiveClock(void);

// Copies the state replays observe, the one place they read the program's
// own state from.
void Program_GetView(PROGRAM_VIEW *out);
