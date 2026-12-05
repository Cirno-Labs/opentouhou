#pragma once

// The program: init, assets, the tick around the scenes, and the view a
// replay copies.

#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/saves.h"
#include "th02/scene.h"
#include "th02/scenes/options.h"
#include "th02/scenes/title.h"
#include "th02/session.h"

#include "shell/game.h"

// Raised before each reference VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Names the original's executable that runs: OP for the title and its
// menus, MAIN for a run, MAINE for the ending and its name entry
// (PROGRAM_ENDING).
typedef enum {
    PROGRAM_OPENING,
    PROGRAM_MAIN,
    PROGRAM_ENDING,
} PROGRAM_KIND;

typedef struct {
    SCENE scene;
    // Gameplay runs a stage, its bonus or its leave wipe.
    bool playing;
    int32_t frame;
    uint8_t stage;
    bool reduce_effects;
    PROGRAM_KIND program;
    int32_t logo_frame;
    TITLE_SAMPLE title;
    OPTIONS_SAMPLE options;
    int16_t boss_damage;
} PROGRAM_VIEW;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Program_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Program_EnableLiveClock(void);

// Enters the program that runs the scene beginning after from, as the
// title, the score browse, gameplay and the ending begin. Clears the
// VSync counters when the program changes, or after the launcher's logo,
// as each executable starts them anew.
void Program_Enter(SCENE from);

// Copies the state replays observe, the one place they read the program's
// own state from.
void Program_GetView(PROGRAM_VIEW *out);
