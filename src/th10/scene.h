#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th10's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The menus open over the title; gameplay replaces it.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_SELECT,
    SCENE_OPTIONS,
    SCENE_MUSIC_ROOM,
    SCENE_REPLAYS,
    SCENE_SCORES,
    SCENE_GAMEPLAY,
    SCENE_PAUSE, // over gameplay
    SCENE_ENDING, // replaces gameplay
    SCENE_GAME_OVER, // over gameplay
    SCENE_SCORE_ENTRY, // over the game over, or over the title after a clear
    SCENE_REPLAY_SAVE, // over the game over, or over the title
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_RESUME_GAME,
    SCENE_EVENT_ABORT_GAME, // back to the title
    // Plays the run again; carries a SCENE_EVENT_START_ARGS.
    SCENE_EVENT_RETRY,
    SCENE_EVENT_NEXT_STAGE, // the stage is cleared: gameplay plays the next
    SCENE_EVENT_GAME_CLEAR, // the last stage is cleared: the ending plays
    SCENE_EVENT_ENTER_SCORE, // the game over takes the run's name
    // A clear takes the run's name: the title comes up for the name entry,
    // and the title opens it.
    SCENE_EVENT_ENTER_NAME,
    SCENE_EVENT_OPEN_REPLAY_SAVE,
};

// Names how a run is played.
typedef enum : int32_t {
    SCENE_EVENT_START_GAME,
    SCENE_EVENT_START_REPLAY,
    SCENE_EVENT_START_DEMO,
} SCENE_EVENT_START_KIND;

// Says how gameplay starts a run; the payload of SCENE_EVENT_START.
// Numbers Extra after the six stages of the main game.
#define SCENE_STAGE_EXTRA 7

typedef struct {
    SCENE_EVENT_START_KIND kind;
    int32_t stage; // the first stage, from 1 to 6 or SCENE_STAGE_EXTRA
    // The replay a replay or a demo plays.
    char replay_path[0x200];
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the main element at calc priority 1, which shows the loading screen and,
// once that is done, applies the driver's switches: first it leaves a
// replay whose player is out of lives, or opens the game over for one.
RESULT Scene_Register(void);
