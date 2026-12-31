#pragma once

#include "th11/scene_strategy.h"

#include "core/scene.h"

// Names th11's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The menus open over the title; gameplay replaces it.

enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_SELECT,
    SCENE_OPTIONS,
    SCENE_MUSIC_ROOM,
    SCENE_REPLAYS,
    SCENE_SCORES,
    SCENE_GAMEPLAY,
    SCENE_SCORE_ENTRY,
    SCENE_REPLAY_SAVE,
    SCENE_ENDING,
    SCENE_PAUSE,
    SCENE_GAME_OVER,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
    SCENE_EVENT_ENTER_NAME,
    SCENE_EVENT_OPEN_REPLAY_SAVE,
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_OPEN_PAUSE,
    SCENE_EVENT_OPEN_GAME_OVER,
    SCENE_EVENT_RESUME_GAME,
    SCENE_EVENT_RETRY,
    SCENE_EVENT_NEXT_STAGE,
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
    // Holds the first stage, from 1 to 6 or 7 for Extra. A replay or a demo
    // holds the replay's stage slot instead.
    int32_t stage;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    bool practice;
    // Holds the digit key held as practice starts, or 0.
    int32_t practice_shortcut;
    // The replay a replay or a demo plays.
    char replay_path[0x200];
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the main element at calc priority 1, which waits for the loading screen
// and then applies the driver's switches.
RESULT Scene_Register(void);
