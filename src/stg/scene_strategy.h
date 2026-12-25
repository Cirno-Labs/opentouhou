#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

// Runs a game's open scenes on the chain as a stack. A scene that ends in its
// own update ends as the update returns.

// SCENE is a C23 forward-declared enum, which each game's scene.h
// completes.
enum SCENE : int32_t;
typedef enum SCENE SCENE;

// Runs one scene; update returns CHAIN_REMOVE to end the scene.
typedef struct SCENE_STRATEGY {
    // Runs once at SceneStrategy_InitAll. It is nullptr when there is
    // nothing to set up.
    RESULT (*init)(void);

    // from is the scene that ended or that is open below.
    RESULT (*begin)(SCENE from);

    // Returns CHAIN_REMOVE to end the scene.
    CHAIN_STATUS (*update)(void);

    // Runs before the scene flow applies a switch, so that a scene can leave
    // in the calc whose buttons it reads. Most scenes leave it nullptr.
    void (*begin_calc)(void);
    void (*draw)(void);

    // Tears the scene down, or is nullptr when there is nothing to tear
    // down. next is the scene that replaces it, or 0 when it closes.
    void (*end)(SCENE next);
    int16_t calc_priority;
    int16_t draw_priority;
} SCENE_STRATEGY;

// Runs the init of each strategy in order, skipping a nullptr one, and
// empties the stack.
RESULT SceneStrategy_InitAll(
    const SCENE_STRATEGY *const *strategies, int32_t count);

// Begins strategy over the open scenes, as its calc element is added.
RESULT SceneStrategy_Begin(const SCENE_STRATEGY *strategy, SCENE from);

// Runs the begin_calc of each open scene, bottom first.
void SceneStrategy_BeginCalc(void);

// Ends the top scene once its update returns.
void SceneStrategy_End(SCENE next);
