#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th09's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The original runs the title, its selects, options, music
// room, replay menu and high score tables as states of one object; the
// port pushes the selects, the options, the tables, the replay menu and
// the music room over the title.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_SCORES,
    // The replay menu, on SCENE_EVENT_OPEN_REPLAYS; th08's is in its title.
    SCENE_REPLAYS,
    SCENE_MUSIC_ROOM,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
};

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the element that runs first in every calc.
RESULT Scene_Register(void);
