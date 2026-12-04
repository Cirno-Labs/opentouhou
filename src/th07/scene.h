#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

// Names a scene, or a request that enters one. SCENE_NEXT_STAGE begins
// gameplay again with the next stage, SCENE_RETRY begins it again from
// stage 1, or from the stage being played in a practice and in Extra and
// Phantasm, and SCENE_TITLE_REPLAYS begins the title after a replay.
typedef enum {
    SCENE_NONE = -1,
    SCENE_BOOT = 0,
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

// Runs one scene: begin as it starts, update and draw at the two
// priorities when it has them, and end with the scene requested next.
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

// Requests a scene, which the next calc switches to.
void Scene_Request(SCENE scene);

// Opens the child of the running scene at once, unless it is open.
void Scene_OpenChild(void);

SCENE Scene_Get(void);
