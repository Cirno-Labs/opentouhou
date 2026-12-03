#pragma once

// The program: its scene machine (opening, run, registration, game over,
// bonus, ending) and the view a replay copies.

#include "th02/screens/opening.h"

#include "shell/game.h"

// Raised before each reference VSync; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Raised after shot selection, before MAIN or MAINE starts; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef enum {
    PROGRAM_SCENE_OPENING,
    PROGRAM_SCENE_GAMEPLAY,
    PROGRAM_SCENE_ENDING,
    PROGRAM_SCENE_REGISTRATION,
    PROGRAM_SCENE_GAME_OVER,
    PROGRAM_SCENE_BONUS,
    PROGRAM_SCENE_STAGE_LEAVE,
    PROGRAM_SCENE_ENDING_REGISTRATION,
} PROGRAM_SCENE;

typedef struct {
    PROGRAM_SCENE scene;
    int32_t frame;
    uint8_t stage;
    bool reduce_effects;
    bool ending_program;
    OPENING_SAMPLE opening;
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

// Copies the state replays observe, the one place they read the program's
// own state from.
void Program_GetView(PROGRAM_VIEW *out);
