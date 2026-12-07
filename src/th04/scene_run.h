#pragma once

// Holds what the scenes share across the program: the session, the clock
// and input latch, the first failure, and which processes are started.

#include "th04/display/palette.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/result.h"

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

// Keeps result as the first failure and returns whether it is OK; once a
// failure is kept, ignores result and returns false.
bool SceneRun_Check(RESULT result);

// Clears the shared input latch. Each original executable has fresh
// key_det/shiftkey BSS: pushed calls share the latch, and only a process
// replacement clears it before startup.
void SceneRun_ClearInput(void);

// Scrolls back and clears both VRAM pages, then shows page 0.
void SceneRun_ClearVideo(void);
