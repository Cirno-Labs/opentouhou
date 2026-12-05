#pragma once

#include "core/base/result.h"
#include "shell/scene.h"
#include "stg/scene_strategy.h"

// Names a scene. SCENE_NEXT_STAGE, SCENE_RETRY and SCENE_TITLE_REPLAYS are
// one-shot scenes that begin gameplay again as the next stage or as a
// retry, and the title after a replay.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_NEXT_STAGE,
    SCENE_SCORE_BROWSE,
    SCENE_SCORE_ENTRY,
    SCENE_TITLE_REPLAYS,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    SCENE_RETRY,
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
    SCENE_EVENT_START, // a game, a replay or a demo; the session says which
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

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the element that runs first in every calc.
RESULT Scene_Register(void);

// Returns whether a scene has begun since Scene_Register.
bool Scene_IsStarted(void);
