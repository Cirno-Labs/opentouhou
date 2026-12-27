#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th095's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The menus open over the title; a scene of the photo
// game replaces them, and its pause and result menus open over it.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_OPTIONS,
    SCENE_MUSIC_ROOM,
    SCENE_HELP,
    SCENE_SELECT,
    SCENE_GAMEPLAY,
    SCENE_PAUSE,
    SCENE_RESULT,
    SCENE_REPLAYS,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_HELP,
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_START_SCENE, // the select or the browser gives way to a scene
    SCENE_EVENT_PAUSE, // the menu button stops the scene
    SCENE_EVENT_SCENE_FAILED, // Aya's hit stops the scene
    SCENE_EVENT_SCENE_CLEARED, // the scene's last photo stops it
    SCENE_EVENT_RESUME_SCENE, // the stopped scene goes on
    SCENE_EVENT_RETRY_SCENE, // the session's scene starts again
    SCENE_EVENT_NEXT_SCENE, // the session's next scene starts
    SCENE_EVENT_QUIT_SCENE, // the scene gives way to the title
    SCENE_EVENT_QUIT_REPLAY, // the replay's scene gives way to the title
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
};

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the main element at calc priority 0, which applies the driver's
// switches.
RESULT Scene_Register(void);
