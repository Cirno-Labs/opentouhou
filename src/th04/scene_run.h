#pragma once

// Holds what the scenes share across the program: which processes are
// started.

#include "th04/display/palette.h"
#include "th04/session.h"
#include "th04/wait.h"

typedef struct {
    RUN_STATISTICS statistics;
    PALETTE_FADE main_fade;
    WAIT registration_wait;
    bool opening_started;
    bool music_process_started;
    bool gameplay_started;
    bool dialogue_started;
    bool game_over_started;
    bool ending_started;
} SCENE_RUN;

extern SCENE_RUN g_SceneRun;

// Scrolls back and clears both VRAM pages, then shows page 0.
void SceneRun_ClearVideo(void);
