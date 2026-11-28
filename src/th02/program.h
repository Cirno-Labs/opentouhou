#pragma once

// The program: its scene machine (opening, run, registration, game over,
// bonus, ending), its replay hooks and the view a replay copies.

#include "th02/session.h"

#include "shell/game.h"

typedef enum {
    TH02_SCENE_OPENING,
    TH02_SCENE_GAMEPLAY,
    TH02_SCENE_ENDING,
    TH02_SCENE_REGISTRATION,
    TH02_SCENE_GAME_OVER,
    TH02_SCENE_BONUS,
    TH02_SCENE_STAGE_LEAVE,
    TH02_SCENE_ENDING_REGISTRATION,
} TH02_SCENE;

typedef struct {
    TH02_SCENE scene;
    int32_t frame;
    uint8_t stage;
    bool reduce_effects;
    bool ending_program;
} TH02_VIEW;

// Replay hooks: on_vsync runs before each reference VSync, and on_start
// sets the start values after shot selection, before MAIN or MAINE.
typedef struct {
    void (*on_vsync)(void *arg);
    void (*on_start)(void *arg, TH02_SESSION *session);
    // Runs on each boss damage reset; threshold is the smallest damage that
    // defeats the boss or advances its phase.
    void (*on_boss)(void *arg, int16_t *damage, int16_t threshold);
    void *arg;
} TH02_HOOKS;

extern TH02_HOOKS g_Th02Hooks;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Th02_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Th02_EnableLiveClock(void);

// Copies the state replays observe.
void Th02_View(TH02_VIEW *out);

// Starts the program at the launcher logo.
RESULT Program_Init(void);

// Runs one tick; returns false once the program stops.
bool Program_Tick(const void *input);

// Saves what is pending and releases everything.
void Program_Shutdown(void);
