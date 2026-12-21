#pragma once

#include "core/base/result.h"
#include "core/scene.h"
#include "stg/scene_strategy.h"

#include <stdint.h>

// Names th09's scenes and the events that move between them, and runs the
// scene driver on g_SceneFlow, which holds the scenes and their edges.

// Names a scene. The original runs the title, its selects, options, music
// room, replay menu and high score tables as states of one object; the
// port pushes the selects, the options, the tables, the replay menu and
// the music room over the title. The original's g_App.scene numbers also
// steps between matches (3 the next story stage, 10 a retry, 11 and 13 a
// restart); the port sends those as events.
enum SCENE : int32_t {
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_SCORES,
    // The replay menu, on SCENE_EVENT_OPEN_REPLAYS; th08's is in its title.
    SCENE_REPLAYS,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    // The continue menu, over the match; the original's runs in its ascii.
    SCENE_GAME_OVER,
    SCENE_PAUSE,
    SCENE_SCORE_ENTRY,
    SCENE_COUNT,
};

// Names what a scene tells the driver.
enum SCENE_EVENT : int32_t {
    SCENE_EVENT_OPEN_SELECT,
    // Reopens the characters of the match that just ended.
    SCENE_EVENT_RESELECT_MATCH,
    SCENE_EVENT_OPEN_OPTIONS,
    SCENE_EVENT_OPEN_SCORES,
    SCENE_EVENT_OPEN_REPLAYS,
    SCENE_EVENT_OPEN_MUSIC_ROOM,
    SCENE_EVENT_DONE, // the scene is finished
    SCENE_EVENT_SHUTDOWN, // the program ends
    SCENE_EVENT_RESET,
    SCENE_EVENT_START, // carries a SCENE_EVENT_START_ARGS
    // The match begins again and keeps its resources: the next story
    // stage, or a retry.
    SCENE_EVENT_NEXT_STAGE,
    SCENE_EVENT_RETRY,
    // The match begins again as a new game, loading its resources.
    SCENE_EVENT_RESTART,
    // P1 won the story's last match: the ending runs.
    SCENE_EVENT_GAME_CLEAR,
    // P1 lost the story: the continue menu opens over the match.
    SCENE_EVENT_OUT_OF_LIVES,
    SCENE_EVENT_PAUSE,
    SCENE_EVENT_MATCH_OVER, // opens the choices after a match
    SCENE_EVENT_SCORE_ENTRY, // opens the post-game name and save flow
};

// Names how a match is played.
typedef enum : int32_t {
    SCENE_EVENT_START_GAME,
    SCENE_EVENT_START_REPLAY,
    SCENE_EVENT_START_DEMO,
} SCENE_EVENT_START_KIND;

// Says how gameplay starts a match; the payload of SCENE_EVENT_START.
typedef struct {
    SCENE_EVENT_START_KIND kind;
    // The replay a replay or a demo plays.
    char replay_path[0x200];
} SCENE_EVENT_START_ARGS;

extern const SCENE_FLOW g_SceneFlow;

// Runs the init of every scene, starts the driver on g_SceneFlow and adds
// the element that runs first in every calc.
RESULT Scene_Register(void);
