#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

// Names a scene. SCENE_NEXT_STAGE, SCENE_RETRY and SCENE_TITLE_REPLAYS are
// one-shot scenes that begin gameplay again as the next stage or as a
// retry, and the title after a replay.
typedef enum {
    // Names the program before its first scene.
    SCENE_NONE = -1,
    SCENE_TITLE = 1,
    SCENE_GAMEPLAY,
    SCENE_NEXT_STAGE,
    SCENE_RESET,
    SCENE_SCORE_BROWSE,
    SCENE_SCORE_ENTRY,
    SCENE_TITLE_REPLAYS,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    SCENE_RETRY,
    SCENE_PAUSE,
    SCENE_OPTIONS,
    SCENE_SELECT,
    SCENE_COUNT,
} SCENE;

// Runs one scene: update and draw at the two priorities, when it has
// them. update returns CHAIN_REMOVE to end the bottom scene before a switch.
typedef struct SCENE_STRATEGY {
    // from: the scene that ended or was popped back to; SCENE_NONE at start
    RESULT (*begin)(SCENE from);
    CHAIN_STATUS (*update)(void);
    void (*draw)(void);
    // next: SCENE_NONE when popped
    void (*end)(SCENE next);
    int16_t calc_priority;
    int16_t draw_priority;
} SCENE_STRATEGY;

// Adds the element that runs first in every calc: it updates g_Buttons
// from the tick's input, then switches to the scene requested, starting
// with the title.
RESULT Scene_Register(void);

// Pushes scene over the top one at once.
void Scene_Push(SCENE scene);

// Pops the top scene at once; popping the last one quits.
void Scene_Pop(void);

// Replaces the stack's bottom at the next calc (edges' keep/discard).
void Scene_Request(SCENE scene);

// Returns the bottom scene.
SCENE Scene_Get(void);
