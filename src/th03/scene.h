#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "pc98/scene_strategy.h"

// Names a scene.
enum SCENE : int32_t {
    SCENE_LOGO = 1,
    SCENE_OPENING,
    SCENE_TITLE,
    SCENE_SELECT,
    SCENE_MUSIC_ROOM,
    SCENE_STAGE_INTRO,
    SCENE_BATTLE,
    SCENE_PAUSE,
    SCENE_WINNER,
    SCENE_DIALOGUE,
    SCENE_ENDING,
    SCENE_HIGH_SCORES,
    SCENE_GAME_OVER,
    SCENE_BONUS_STORY,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_DIALOGUE,
    SCENE_EVENT_OPEN_BONUS_STORY,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_START, // a story, a match or a demo; the session says which
    SCENE_EVENT_INTRO_END,
    SCENE_EVENT_LOGO_END,
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RESUME_GAME, // the pause closes and the battle goes on
    SCENE_EVENT_ABORT_GAME, // the player abandons the battle
    SCENE_EVENT_BATTLE_END,
    SCENE_EVENT_NEXT_STAGE,
    SCENE_EVENT_GAME_CLEAR,
    SCENE_EVENT_ENTER_SCORE,
    SCENE_EVENT_CONTINUE_PROMPT,
    SCENE_EVENT_CONTINUE,
};

// Runs before each scene begins, with the scene it begins from.
typedef void (*SCENE_ENTER)(SCENE from);

// Runs the init of every scene, starts the driver on the scenes and their
// edges and begins first. enter runs before each scene begins.
RESULT Scene_Register(SCENE first, SCENE_ENTER enter);

// Updates the top scene, then applies the switch that it asked for;
// returns false when the program quits.
bool Scene_Update(void);

// Ends the open scenes, top first, each as if it closed.
void Scene_Shutdown(void);
