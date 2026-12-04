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
    SCENE_QUIT,
    SCENE_RESET,
    SCENE_SCORE_BROWSE,
    SCENE_SCORE_ENTRY,
    SCENE_TITLE_REPLAYS,
    SCENE_MUSIC_ROOM,
    SCENE_ENDING,
    SCENE_RETRY,
    SCENE_COUNT,
} SCENE;

// Runs one scene: begin from the scene before it, update and draw at the
// two priorities and end with the scene requested next, when it has them.
// update returns CHAIN_REMOVE to end the scene. child is the scene that
// Scene_OpenChild opens over it.
typedef struct SCENE_STRATEGY {
    RESULT (*begin)(SCENE from);
    CHAIN_STATUS (*update)(void);
    void (*draw)(void);
    void (*end)(SCENE to);
    int16_t calc_priority;
    int16_t draw_priority;
    const struct SCENE_STRATEGY *child;
} SCENE_STRATEGY;

// Adds the element that runs first in every calc: it updates g_Buttons
// from the tick's input, then switches to the scene requested, starting
// with the title.
RESULT Scene_Register(void);

// Requests a scene, which the next calc switches to, or the same calc when
// a scene requests it as it begins.
void Scene_Request(SCENE scene);

// Opens the child of the running scene at once, unless it is open.
void Scene_OpenChild(void);

SCENE Scene_Get(void);
