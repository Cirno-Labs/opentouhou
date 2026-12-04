#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stddef.h>
#include <stdint.h>

// Runs a stack of scenes: pushes and pops at once, switches the bottom at
// the next calc along a game's transitions, and quits when the last scene pops.

// SCENE is a C23 forward-declared enum: each game's scene.h completes
// it with its own scene numbers.
enum SCENE : int32_t;
typedef enum SCENE SCENE;
#define SCENE_NONE ((SCENE) - 1)

// Runs one scene; update returns CHAIN_REMOVE to end the bottom scene.
typedef struct SCENE_STRATEGY {
    // Runs once at Scene_Register; nullptr when there is nothing to set up.
    RESULT (*init)(void);
    // from: the scene that ended or was popped back to
    RESULT (*begin)(SCENE from);
    CHAIN_STATUS (*update)(void);
    void (*draw)(void);
    // next: SCENE_NONE when popped
    void (*end)(SCENE next);
    int16_t calc_priority;
    int16_t draw_priority;
} SCENE_STRATEGY;

// What a transition does.
typedef enum {
    // Replaces the bottom scene and keeps the replay being recorded.
    SCENE_KEEP_REPLAY,
    // Replaces the bottom scene and throws the replay being recorded away.
    SCENE_DISCARD_REPLAY,
    // Starts the scene at once over the top one, which keeps running.
    SCENE_PUSH
} SCENE_TRANSITION_KIND;

// Allows one switch or push; a switch to SCENE_NONE quits.
typedef struct {
    SCENE from;
    SCENE to;
    SCENE_TRANSITION_KIND kind;
} SCENE_TRANSITION;

// Describes a game's scenes to the driver.
typedef struct {
    // Indexed by SCENE; a scene with no strategy resets the run.
    const SCENE_STRATEGY *const *scenes;
    int32_t scene_count;
    const SCENE_TRANSITION *transitions;
    size_t transition_count;
    // The scene the first calc enters.
    SCENE first;
    // Runs first in every calc, before any switch. It can push a scene.
    void (*begin_calc)(void);
    // Runs after the scene switches of a calc, when the calc switched.
    void (*end_switch)(void);
    void (*discard_replay)(void);
    // Drops a request made as the second scene of a calc begins, so that
    // a calc switches at most twice.
    bool drops_begin_requests;
} SCENE_FLOW;

// Runs every scene's init in SCENE order, then adds the element that runs
// first in every calc for flow.
RESULT Scene_Register(const SCENE_FLOW *flow);

// Pushes scene over the top one at once, where a transition allows it.
void Scene_Push(SCENE scene);

// Pops the top scene at once; popping the last one quits.
void Scene_Pop(void);

// Switches the bottom scene at the next calc.
void Scene_Request(SCENE scene);

// Returns the bottom scene.
SCENE Scene_Get(void);
