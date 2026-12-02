#pragma once

#include "th01/hooks.h"

#include "shell/game.h"

// Describes the TH01 native game to shell/game.
extern const GAME_DESC g_GameDesc;

typedef enum {
    MAIN_SCENE_LOGO,
    MAIN_SCENE_OPENING,
    MAIN_SCENE_GAMEPLAY,
    MAIN_SCENE_SCORE,
    MAIN_SCENE_ENDING,
    MAIN_SCENE_SWITCH,
    MAIN_SCENE_ENDING_SCORE,
} MAIN_SCENE;

extern const MAIN_SCENE *const g_MainScene;
