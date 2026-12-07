#pragma once

#include "th04/display/palette.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/result.h"
#include "pc98/scene_strategy.h"
#include "shell/scene.h"

enum SCENE : int32_t {
    SCENE_OPENING = 1,
    SCENE_SELECTION,
    SCENE_SCORES,
    SCENE_MUSIC,
    SCENE_GAMEPLAY,
    SCENE_PAUSE,
    SCENE_DIALOGUE,
    SCENE_DIALOGUE_BAD,
    SCENE_GAME_OVER,
    SCENE_MAIN_END_FADE,
    SCENE_MAINE,
    SCENE_REGISTRATION_DELAY,
    SCENE_REGISTRATION,
    SCENE_CUTSCENE,
    SCENE_STAFF_ROLL,
    SCENE_VERDICT,
    SCENE_CONGRATULATIONS,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECTION,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_MUSIC,
    SCENE_EVENT_OPEN_DIALOGUE,
    SCENE_EVENT_OPEN_DIALOGUE_BAD,
    SCENE_EVENT_OPEN_GAME_OVER,
    SCENE_EVENT_OPEN_MAIN_END_FADE,
    SCENE_EVENT_OPEN_MAINE,
    SCENE_EVENT_OPEN_REGISTRATION_DELAY,
    SCENE_EVENT_OPEN_REGISTRATION,
    SCENE_EVENT_OPEN_CUTSCENE,
    SCENE_EVENT_OPEN_STAFF_ROLL,
    SCENE_EVENT_OPEN_VERDICT,
    SCENE_EVENT_OPEN_CONGRATULATIONS,
    SCENE_EVENT_DONE, // the pushed scene closes
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_START, // a game or a demo
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RETURN_OPENING,
};

// Holds what the scenes share across the run: the session, the clock and
// input latch, the first failure, and which processes are started.
typedef struct {
    SESSION session;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
    const INPUT_SAMPLE *sample;
    RUN_STATISTICS statistics;
    PALETTE_FADE main_fade;
    WAIT registration_wait;
    RESULT result;
    bool opening_started;
    bool music_process_started;
    bool gameplay_started;
    bool dialogue_started;
    bool game_over_started;
    bool ending_started;
} SCENE_RUN;

extern SCENE_RUN g_SceneRun;

// Runs before each scene begins, with the scene it begins from; nullptr
// when there is nothing to run.
typedef void (*SCENE_ENTER)(SCENE from);

// Runs the init of every scene, starts the driver on the scenes and their
// edges and begins first. enter runs before each scene begins.
RESULT Scene_Register(SCENE first, SCENE_ENTER enter);

// Updates the top scene, then applies the switch that it asked for;
// returns false when the program quits.
bool Scene_Update(void);

// Returns the bottom scene, SCENE_NONE when none is open.
SCENE Scene_Get(void);

// Returns the top scene, SCENE_NONE when none is open.
SCENE Scene_GetTop(void);
