#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs the open scenes of a PC-98 game, as a stack: once a tick, each open
// scene updates, top first, and draws as it updates.

// SCENE is a C23 forward-declared enum: each game's scene.h completes
// it with its own scene numbers.
enum SCENE : int32_t;
typedef enum SCENE SCENE;

// Runs one scene.
typedef struct SCENE_STRATEGY {
    // Runs once at SceneStrategy_InitAll; nullptr when there is nothing to
    // set up.
    RESULT (*init)(void);
    // from: the scene that ended or that is open below this one, 0 at start
    RESULT (*begin)(SCENE from);
    void (*update)(void); // draws as it updates
    // next: the scene that replaces this one, 0 when this one closes;
    // nullptr when the scene has nothing to end
    void (*end)(SCENE next);
} SCENE_STRATEGY;

// Runs the init of each of the count strategies, in order, and empties the
// stack. An entry may be nullptr.
RESULT SceneStrategy_InitAll(
    const SCENE_STRATEGY *const *strategies, int32_t count);

// Begins strategy over the open scenes.
RESULT SceneStrategy_Begin(const SCENE_STRATEGY *strategy, SCENE from);

// Ends the top scene.
void SceneStrategy_End(SCENE next);

// Ends the open scenes, top first, each as if it closed.
void SceneStrategy_EndAll(void);

// Updates the open scenes top first, and after a pop the scene it
// uncovers. top_only updates only the top scene, so that a pushed scene
// holds the ones under it.
void SceneStrategy_Update(bool top_only);
