#pragma once

#include "th08/scene.h"

#include <stdint.h>

// Runs a stage: loads it and its modules as it begins, counts the score
// and the stage's calcs in its update, drops the calcs of slow mode, opens
// the pause, the continue menu and the stage end over it, and plays the
// music of the stage or of the practised card. Begins again as the next
// stage, keeping the game, and starts it again on a retry.

// Holds what a run keeps from stage to stage.
typedef struct {
    int32_t demo_frames;
    int32_t demo_fade_frame; // the calc on which the demo fades out
    char replay_path[0x200];
    // Set on a calc that slow mode drops. The next calc adds its buttons
    // to those of the dropped calc.
    bool calc_dropped;
    uint32_t drop_frames; // counts the calcs of slow mode
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the stage at calc priority 2. Its begin loads the stage in
// sequence, with the random draws of the original's loading thread in
// their order: a new game unless the stage before was cleared, then the
// stage, the bullets and items, the enemies, the effects, the interface
// and the spell card, then registers the recording outside replays. A
// replay or a demo whose stage fails to load goes back to the title. A module
// that fails to load removes the stage's modules again and fails the begin.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what a run keeps, once as the program starts.
void Gameplay_Reset(void);
