#pragma once

#include "th07/scene.h"

#include <stdint.h>

// Runs a stage: sets it up, counts the score and the calcs, opens the pause,
// the continue menu and the clear bonus over it, and goes on as the dialogue
// ends the stage. Begins again as the next stage, keeping the game.

// Holds what a run keeps from stage to stage.
typedef struct {
    int32_t demo_frames;
    int32_t demo_fade_frame; // the calc on which the demo fades out
    char replay_path[0x200];
    // Set on a calc that slow mode drops. The next calc adds its buttons
    // to those of the dropped calc.
    bool calc_dropped;
    uint32_t drop_frames; // counts the calcs of slow playback and slow mode
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Counts the stage's calcs and the demo's in its update, drops the calcs
// of slow playback and slow mode, and starts the stage again on a retry.
// Draws the loading screen as it begins, but for the next stage.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what a run keeps, once as the program starts: a soft reset keeps
// the calc count of slow playback.
void Gameplay_Reset(void);
