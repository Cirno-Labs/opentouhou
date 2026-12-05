#pragma once

#include "core/base/result.h"
#include "shell/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names a scene.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_SCORE_BROWSE,
    SCENE_SCORE_ENTRY,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    SCENE_PAUSE,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_GAME_OVER,
    SCENE_BONUS,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RESUME_GAME, // the pause closes and the run goes on
    SCENE_EVENT_ABORT_GAME, // the player abandons the run
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_STAGE_CLEAR,
    SCENE_EVENT_NEXT_STAGE,
    SCENE_EVENT_RETRY,
    SCENE_EVENT_REPLAY_END,
    SCENE_EVENT_GAME_CLEAR,
    SCENE_EVENT_ENTER_SCORE,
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
    // The calc on which a demo fades out.
    int32_t demo_fade_frame;
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the element that runs first in every calc.
RESULT Scene_Register(void);

// Returns whether a scene has begun since Scene_Register.
bool Scene_IsStarted(void);
