#pragma once

#include "stg/scene.h"

// Names a scene. SCENE_NEXT_STAGE, SCENE_RETRY and SCENE_TITLE_REPLAYS are
// one-shot scenes that begin gameplay again as the next stage or as a
// retry, and the title after a replay. SCENE_RESET has no strategy:
// requesting it resets the run.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_NEXT_STAGE,
    SCENE_RESET,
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

// Holds the scenes, transitions and hooks that Scene_Register takes.
extern const SCENE_FLOW g_SceneFlow;
