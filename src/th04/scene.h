#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "pc98/scene_strategy.h"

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
    SCENE_DIALOGUE,
    SCENE_DIALOGUE_BAD,
    SCENE_GAME_OVER,
    SCENE_MAIN_END_FADE,
    SCENE_ENDING,
    SCENE_NAME_ENTRY_DELAY,
    SCENE_NAME_ENTRY,
    SCENE_CUTSCENE,
    SCENE_STAFF_ROLL,
    SCENE_VERDICT,
    SCENE_CONGRATULATIONS,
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
    SCENE_EVENT_OPEN_DIALOGUE,
    SCENE_EVENT_OPEN_DIALOGUE_BAD,
    SCENE_EVENT_OPEN_GAME_OVER,
    SCENE_EVENT_OPEN_MAIN_END_FADE,
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_OPEN_NAME_ENTRY_DELAY,
    SCENE_EVENT_OPEN_NAME_ENTRY,
    SCENE_EVENT_OPEN_CUTSCENE,
    SCENE_EVENT_OPEN_STAFF_ROLL,
    SCENE_EVENT_OPEN_VERDICT,
    SCENE_EVENT_OPEN_CONGRATULATIONS,
    SCENE_EVENT_DONE, // the pushed scene closes
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_START, // a game or a demo
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RETURN_OPENING,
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
