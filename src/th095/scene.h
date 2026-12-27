#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th095's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
};

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the main element at calc priority 0, which applies the driver's
// switches.
RESULT Scene_Register(void);
