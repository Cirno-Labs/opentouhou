#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "pc98/scene_strategy.h"

// Names a scene.
enum SCENE : int32_t {
    SCENE_OPENING = 1,
    SCENE_SETUP,
    SCENE_LOGO,
    SCENE_TITLE,
    SCENE_SELECT,
    SCENE_HIGH_SCORES,
    SCENE_MUSIC_ROOM,
    SCENE_GAMEPLAY,
    SCENE_PAUSE,
    SCENE_GAME_OVER,
    SCENE_ENDING,
    SCENE_NAME_ENTRY,
    SCENE_CUTSCENE,
    SCENE_VERDICT,
    SCENE_ALL_CAST,
    SCENE_STAFF_ROLL,
    SCENE_DIALOGUE,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SETUP,
    SCENE_EVENT_OPEN_LOGO,
    SCENE_EVENT_OPEN_TITLE,
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_HIGH_SCORES,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_DONE, // the scene is finished; a demo ends
    SCENE_EVENT_START, // a run or a demo; the session says which
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_OUT_OF_LIVES, // the player lost the last life
    SCENE_EVENT_ABORT_GAME, // the run quits to OP
    SCENE_EVENT_PAUSE, // the player paused the run
    SCENE_EVENT_RESUME_GAME, // the pause menu closed
    SCENE_EVENT_CONTINUE, // the player took a continue
    SCENE_EVENT_RUN_OVER, // the run ends for MAINE: an ending or the score
    SCENE_EVENT_ENTER_SCORE, // MAINE opens the name entry
    SCENE_EVENT_OPEN_CUTSCENE, // MAINE plays an ending script
    SCENE_EVENT_OPEN_ALL_CAST, // the Extra ending's script is done
    SCENE_EVENT_OPEN_STAFF_ROLL, // a good or bad ending's script is done
    SCENE_EVENT_OPEN_VERDICT, // MAINE rates the run
    SCENE_EVENT_DIALOGUE, // the stage's boss arrives or leaves
};

// Runs before each scene begins, with the scene it begins from; nullptr
// when there is nothing to run.
typedef void (*SCENE_ENTER)(SCENE from);

// Runs the init of every scene, starts the driver on the scenes and their
// edges and begins first. enter runs before each scene begins.
RESULT Scene_Register(SCENE first, SCENE_ENTER enter);

// Updates the top scene, then applies the switch that it asked for;
// returns false when the program quits.
bool Scene_Update(void);

// Ends the open scenes, top first, each as if it closed.
void Scene_Shutdown(void);
