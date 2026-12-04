#pragma once

#include "pc98/scene.h"

// Names a scene.
enum SCENE : int32_t {
    SCENE_OPENING,
    SCENE_TITLE,
    SCENE_SELECTION,
    SCENE_MUSIC_ROOM,
    SCENE_STAGE_INTRO,
    SCENE_BATTLE,
    SCENE_PAUSE,
    SCENE_WINNER,
    SCENE_DIALOGUE,
    SCENE_ENDING,
    SCENE_SCORES,
    SCENE_GAME_OVER,
    SCENE_BONUS,
    SCENE_COUNT,
};

// th03's scenes and the transitions between them.
extern const SCENE_FLOW g_SceneFlow;
