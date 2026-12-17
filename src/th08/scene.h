#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th08's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene: the port's own list, th07's. The original's g_App.scene
// numbers also steps between scenes (3 the next stage, 10 a retry); the
// port sends those as events, and nothing relies on the numbers.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_SCORE_BROWSE,
    SCENE_SCORE_ENTRY,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    SCENE_PAUSE,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_GAME_OVER,
    SCENE_BONUS,
    SCENE_SPELL_SELECT,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    SCENE_EVENT_OPEN_SPELL_SELECT,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_OPEN_ENDING,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_RESUME_GAME, // the pause closes and the run goes on
    SCENE_EVENT_ABORT_GAME, // the player abandons the run
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_STAGE_CLEAR,
    SCENE_EVENT_NEXT_STAGE,
    SCENE_EVENT_RETRY,
    SCENE_EVENT_REPLAY_END,
    SCENE_EVENT_GAME_CLEAR,
    SCENE_EVENT_ENTER_SCORE,
};

// Names how a run is played.
typedef enum : int32_t {
    SCENE_EVENT_START_GAME,
    SCENE_EVENT_START_REPLAY,
    SCENE_EVENT_START_DEMO,
} SCENE_EVENT_START_KIND;

// Says how gameplay starts a run; the payload of SCENE_EVENT_START.
typedef struct {
    SCENE_EVENT_START_KIND kind;
    // The replay a replay or a demo plays.
    char replay_path[0x200];
    // The calc on which a demo fades out.
    int32_t demo_fade_frame;
    // The replay menu's playback choice, 0 for normal speed.
    int32_t replay_choice;
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the element that runs first in every calc.
RESULT Scene_Register(void);

// Sets the calcs that the original's load took before the next calc, as
// the original counted them in a lockstep run. A switch in that calc runs
// them: the reads of the buttons and the steps of the demo icon and the
// interface's frame counter. Without a count, a switch to the title reads
// the buttons as often as the cases' machine did and steps nothing.
void Scene_SetLoadCalcs(int32_t calcs);

// Sends event at the start of the next calc if the OK button is down in
// it: the original loads the next stage on a thread after a stage clear,
// with the buttons cleared, and a press in the calcs of that load ends
// the stage at once.
void Scene_NotifyOnOk(SCENE_EVENT event);
