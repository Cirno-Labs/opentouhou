#pragma once

#include "th095/scene.h"

#include <stdint.h>

// Runs the scene select, pushed over the title: the levels side by side,
// the scenes of each, the mission card, the portrait and the comment of
// the scene under the cursor, its record and its best shot.

// Raised as the stage of the picked scene starts to load, in the second
// calc after the pick; data points to the SELECT_PICK.
#define SELECT_EVENT_START_STAGE "select/start_stage"

// Names the scene that the select picked, both from 0.
typedef struct {
    int32_t level;
    int32_t scene;
} SELECT_PICK;

// Runs the select at calc priority 4 from the calc after the one that
// opens it, and draws its totals at draw priority 1 from that one. Left and
// right turn the levels, up and down move through the scenes of an open level,
// confirm picks a scene and cancel goes back to the title.
extern const SCENE_STRATEGY g_SceneSelect;
