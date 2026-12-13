#pragma once

#include "th09/scene.h"

#include <stdint.h>

// Runs a match: loads the sides' modules, counts the rank, the scores and
// the extends, plays a demo out, and begins anew as the next story stage,
// a retry or a restart.

// Holds what a match keeps from stage to stage.
typedef struct {
    int32_t demo_frames;
    char replay_path[0x200];
} GAMEPLAY;

extern const GAMEPLAY *const g_Gameplay;

// Runs the match at calc priority 2. Its begin loads the stage in
// sequence, with the random draws of the original's loading thread in
// their order: a new game unless it came from the next stage or a retry,
// the opponent, the interface, then per side the stage, the player, the
// bullets, the effects, the enemies, the spell card and the side's
// interface, then the shared effects and the extra attacks, and the rank.
// A module that fails to load removes the match's modules again and fails
// the begin.
extern const SCENE_STRATEGY g_SceneGameplay;

// Clears what a match keeps, once as the program starts.
void Gameplay_Reset(void);
