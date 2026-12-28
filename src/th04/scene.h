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
    SCENE_DIALOGUE,
    SCENE_GAME_OVER,
    SCENE_MAIN_END_FADE,
    SCENE_ENDING,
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
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_OPEN_CUTSCENE,
    SCENE_EVENT_OPEN_STAFF_ROLL,
    SCENE_EVENT_OPEN_VERDICT,
    SCENE_EVENT_OPEN_CONGRATULATIONS,
    SCENE_EVENT_DONE, // the scene is finished; a demo ends
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_START, // a game or a demo; the session says which
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RESUME_GAME, // the pause closes and the run goes on
    SCENE_EVENT_ABORT_GAME, // the player abandons the run
    // A talk begins; it may carry a SCENE_EVENT_DIALOGUE_ARGS.
    SCENE_EVENT_DIALOGUE,
    SCENE_EVENT_BAD_ENDING, // the run turns to the bad ending
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_CONTINUE, // the player continues after a game over
    SCENE_EVENT_RUN_OVER, // the player declines to continue
    SCENE_EVENT_GAME_CLEAR,
    SCENE_EVENT_ENTER_SCORE,
};

// Says which talk the dialogue plays; the payload of SCENE_EVENT_DIALOGUE.
// Without one, it plays the stage's talk before or after its boss.
typedef struct {
    // Plays the bad ending's talk instead.
    bool bad_ending;
} SCENE_EVENT_DIALOGUE_ARGS;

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
