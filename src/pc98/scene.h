#pragma once

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs a stack of scenes for the PC-98 games: pushes and pops at once,
// switches the bottom after the tick's updates, and quits when the last
// scene pops.

// Completed by each game's scene.h with its scene numbers.
enum SCENE : int32_t;
typedef enum SCENE SCENE;
#define SCENE_NONE ((SCENE) - 1)

// Runs one scene.
typedef struct SCENE_STRATEGY {
    // Runs once at Scene_Init; nullptr when the scene has nothing to set up.
    RESULT (*init)(void);
    RESULT (*begin)(SCENE from); // from: SCENE_NONE at start
    void (*update)(void); // draws as it updates
    void (*end)(SCENE next); // next: SCENE_NONE when popped
} SCENE_STRATEGY;

// No replay keep/discard on PC-98.
typedef enum { SCENE_SWITCH, SCENE_PUSH } SCENE_TRANSITION_KIND;

// Allows one switch or push; a switch to SCENE_NONE quits.
typedef struct {
    SCENE from;
    SCENE to;
    SCENE_TRANSITION_KIND kind;
} SCENE_TRANSITION;

// Describes a game's scenes to the driver.
typedef struct {
    const SCENE_STRATEGY *const *scenes;
    int32_t scene_count;
    const SCENE_TRANSITION *transitions;
    size_t transition_count;
    SCENE first;
    // Updates only the top scene, so a pushed scene holds the ones under it.
    bool top_only;
} SCENE_FLOW;

// Runs every scene's init in SCENE order, then begins flow's first scene.
RESULT Scene_Init(const SCENE_FLOW *flow);

// Updates the stack top first, and after a pop the scene it uncovers, then
// takes the request; returns false when the program quits.
bool Scene_Update(void);

// Pushes scene over the top one at once, where a transition allows it.
void Scene_Push(SCENE scene);

// Pops the top scene at once; popping the last one quits.
void Scene_Pop(void);

// Replaces the stack's bottom once the tick's updates return.
void Scene_Request(SCENE scene);

// Returns the bottom scene.
SCENE Scene_Get(void);

// Returns the top scene.
SCENE Scene_GetTop(void);
