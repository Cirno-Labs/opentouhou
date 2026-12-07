#pragma once

#include "core/base/result.h"
#include "pc98/scene_strategy.h"
#include "shell/scene.h"

// Names a scene.
enum SCENE : int32_t {
    SCENE_LOGO = 1,
    SCENE_TITLE,
    SCENE_OPTIONS,
    SCENE_GAMEPLAY,
    SCENE_PAUSE,
    SCENE_BONUS,
    SCENE_GAME_OVER,
    SCENE_NAME_ENTRY,
    SCENE_ENDING,
    SCENE_ROUTE_SELECT,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_ROUTE_SELECT,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_RUN_OVER, // the name entry after the ending ends the run
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_START,
    SCENE_EVENT_LOGO_END,
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RESUME_GAME, // the pause closes and the run goes on
    SCENE_EVENT_ABORT_GAME, // the player abandons the run
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_STAGE_CLEAR,
    SCENE_EVENT_NEXT_STAGE,
    SCENE_EVENT_CONTINUE,
    SCENE_EVENT_GAME_CLEAR,
    SCENE_EVENT_ENTER_SCORE,
};

// Runs before each scene begins, with the scene it begins from; nullptr
// when there is nothing to run.
typedef void (*SCENE_ENTER)(SCENE from);

// Runs the init of every scene, starts the driver on the scenes and their
// edges and begins first. enter runs before each scene begins.
RESULT Scene_Register(SCENE first, SCENE_ENTER enter);

// Updates the open scenes, then applies the switch that they asked for;
// returns false when the program quits.
bool Scene_Update(void);

// Ends the open scenes, top first, each as if it closed.
void Scene_Shutdown(void);
