#pragma once

#include "pc98/scene.h"

// Names a scene.
enum SCENE : int32_t {
    SCENE_LOGO = 1,
    SCENE_OPENING,
    SCENE_TITLE,
    SCENE_GAMEPLAY,
    SCENE_SCORE_BROWSE,
    SCENE_MUSIC_ROOM,
    SCENE_SCORE_ENTRY,
    SCENE_ENDING,
    SCENE_PAUSE,
    SCENE_BONUS,
    SCENE_GAME_OVER,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_COUNT,
};

// th02's scenes and the transitions between them.
extern const SCENE_FLOW g_SceneFlow;
