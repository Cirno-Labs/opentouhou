#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th10's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The menus open over the title; gameplay replaces it.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
};

// Names how a run is played.
typedef enum : int32_t {
    SCENE_EVENT_START_GAME,
    SCENE_EVENT_START_REPLAY,
    SCENE_EVENT_START_DEMO,
} SCENE_EVENT_START_KIND;

// Says how gameplay starts a run; the payload of SCENE_EVENT_START.
typedef struct {
    SCENE_EVENT_START_KIND kind;
    // The replay a replay or a demo plays.
    char replay_path[0x200];
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the main element at calc priority 1, which shows the loading screen and,
// once that is done, applies the driver's switches.
RESULT Scene_Register(void);
