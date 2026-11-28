#pragma once

// The program: its scene machine (opening, run, registration, game over,
// bonus, ending), its replay hooks and the view a replay copies.

#include "th02/session.h"

#include "shell/game.h"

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
} PROGRAM_VIEW;

// Replay hooks: on_vsync runs before each reference VSync, and on_start
// sets the start values after shot selection, before MAIN or MAINE.
typedef struct {
    void (*on_vsync)(void *arg);
    void (*on_start)(void *arg, SESSION *session);
    // Runs on each boss damage reset; threshold is the smallest damage that
    // defeats the boss or advances its phase.
    void (*on_boss)(void *arg, int16_t *damage, int16_t threshold);
    void *arg;
} PROGRAM_HOOKS;

extern PROGRAM_HOOKS g_ProgramHooks;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Program_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Program_EnableLiveClock(void);

// Copies the state replays observe.
void Program_View(PROGRAM_VIEW *out);

// Starts the program at the launcher logo.
RESULT Program_Init(void);

// Runs one tick; returns false once the program stops.
bool Program_Tick(const void *input);

// Saves what is pending and releases everything.
void Program_Shutdown(void);
