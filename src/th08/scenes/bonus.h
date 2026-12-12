#pragma once

#include "th08/scene.h"

// Ends a stage once the interface ends it, over gameplay, which it holds at
// calc priority 1. The interface adds the stage clear bonus and draws the
// stage clear screen; this scene only leads on from them. It marks the
// stage cleared, then goes on to the next stage, the score entry after a
// practice or Extra, or the ending after stage 6A, 6B or 12 steps of the
// night. The next stage starts at once; a practice, and the end of the
// night before the final stages, wait for shoot or confirm first.
extern const SCENE_STRATEGY g_SceneBonus;
