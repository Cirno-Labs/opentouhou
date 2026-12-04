#pragma once

#include "pc98/scene.h"

// Names a scene. SCENE_NEXT_STAGE and SCENE_CONTINUE are one-shot scenes
// that begin gameplay again as the next boss stage and with a new credit.
enum SCENE : int32_t {
    SCENE_LOGO = 1,
    SCENE_TITLE,
    SCENE_OPTIONS,
    SCENE_GAMEPLAY,
    SCENE_NEXT_STAGE,
    SCENE_CONTINUE,
    SCENE_PAUSE,
    SCENE_BONUS,
    SCENE_GAME_OVER,
    SCENE_SCORE_ENTRY,
    SCENE_ENDING,
    SCENE_ROUTE_SELECT,
    SCENE_COUNT,
};

// th01's scenes and the transitions between them.
extern const SCENE_FLOW g_SceneFlow;
