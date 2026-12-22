#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

// Runs the open scenes of a game on the chain, as a stack: each scene that
// updates is a calc element and a draw element. A scene that ends inside its
// own update ends as the update returns, so that the calc goes on past it.

// SCENE is a C23 forward-declared enum: each game's scene.h completes
// it with its own scene numbers.
enum SCENE : int32_t;
typedef enum SCENE SCENE;

// Runs one scene; update returns CHAIN_REMOVE to end the scene.
typedef struct SCENE_STRATEGY {
    // Runs once at SceneStrategy_InitAll; nullptr when there is nothing to
    // set up.
    RESULT (*init)(void);
    // from: the scene that ended or that is open below this one
    RESULT (*begin)(SCENE from);
    CHAIN_STATUS (*update)(void);
    // Runs at SceneStrategy_BeginCalc, before the game's scene flow applies
    // a switch, so that a scene can leave in the calc whose buttons it
    // reads; nullptr for most scenes.
    void (*begin_calc)(void);
    void (*draw)(void);
    // next: the scene that replaces this one, 0 when this one closes or
    // removes itself; nullptr when there is nothing to tear down
    void (*end)(SCENE next);
    int16_t calc_priority;
    int16_t draw_priority;
} SCENE_STRATEGY;

// Runs the init of each of the count strategies, in order, and empties the
// stack. An entry may be nullptr.
RESULT SceneStrategy_InitAll(
    const SCENE_STRATEGY *const *strategies, int32_t count);

// Begins strategy over the open scenes. A scene that updates begins as its
// calc element is added.
RESULT SceneStrategy_Begin(const SCENE_STRATEGY *strategy, SCENE from);

// Runs the begin_calc of each open scene, bottom first.
void SceneStrategy_BeginCalc(void);

// Ends the top scene. A scene that updates ends as its calc element is
// removed, which waits for its update to return.
void SceneStrategy_End(SCENE next);
