#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/base/utils.h"

#include <stddef.h>
#include <stdint.h>

// Runs a game as a stack of scenes. A scene says what happened; the
// game's edges say where that leads. An event with no edge is ignored.
// The tick in which a scene begins blends no view with the tick before.

// Completed by each game's scene.h. Scenes count from 1.
enum SCENE : int32_t;
typedef enum SCENE SCENE;
#define SCENE_NONE ((SCENE)0)
// Targets of a switch that end the game or start it again.
#define SCENE_QUIT ((SCENE) - 1)
#define SCENE_RESET ((SCENE) - 2)
enum SCENE_EVENT : int32_t;
typedef enum SCENE_EVENT SCENE_EVENT;

// Bounds the stack: the bottom scene and two pushed over it.
#define SCENE_STACK_DEPTH 3

// Says where one event leads from one scene. Set on and exactly one of
// switch_to, push and pop.
typedef struct {
    SCENE_EVENT on;

    // Replaces every open scene, at the next Scene_Apply.
    SCENE switch_to;

    // Opens a scene over this one, inside Scene_Notify.
    SCENE push;

    // Closes this scene, inside Scene_Notify.
    bool pop;
} SCENE_EDGE;

// Holds the edges of one scene.
typedef struct {
    const SCENE_EDGE *edges;
    size_t count;
} SCENE_EDGES;

// Builds a SCENE_EDGES from its rows, e.g. in a game's edge table:
//     [SCENE_PAUSE] = SCENE_EDGES_OF(
//         { .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
#define SCENE_EDGES_OF(...)                                                    \
    { .edges = (const SCENE_EDGE[]) { __VA_ARGS__ },                           \
      .count = ARRAY_SIZE(((const SCENE_EDGE[]) { __VA_ARGS__ })) }

// Describes a game to the driver.
typedef struct {
    // Indexed by SCENE.
    const SCENE_EDGES *edges;
    int32_t scene_count;

    // The scene that the first Scene_Apply begins.
    SCENE first;

    // Begins scene over the stack. A game points it at its family's
    // scene_strategy.
    RESULT (*begin_scene)(SCENE scene, SCENE from);

    // Ends the top scene.
    void (*end_scene)(SCENE next);
} SCENE_FLOW;

// Tells the tick what Scene_Apply did.
typedef enum {
    SCENE_APPLY_NOTHING,
    SCENE_APPLY_SWITCHED,
    SCENE_APPLY_QUIT,
    SCENE_APPLY_RESET,
} SCENE_APPLY_RESULT;

// Shows the open scenes.
typedef struct {
    // The open scenes, bottom first.
    SCENE scenes[SCENE_STACK_DEPTH];
    int32_t depth;

    // The event that begins or ends a scene; valid in its begin and end.
    SCENE_EVENT event;

    // The payload of that event, or nullptr. It is valid in the begin of
    // the scene that the event opens.
    const void *payload;
    size_t payload_size;
} SCENE_STACK;

extern const SCENE_STACK *const g_SceneStack;

// Empties the stack and asks for flow's first scene. The payloads are
// copied into memory from allocator.
void Scene_Init(const SCENE_FLOW *flow, const ALLOCATOR *allocator);

// Tells the driver that event happened. A push or a pop is looked up in
// the top scene's edges and applies at once. A switch is looked up in the
// bottom scene's edges and waits for Scene_Apply; the last one wins.
void Scene_Notify(SCENE_EVENT event);

// Scene_Notify with size bytes of payload for the scene that event opens.
// The driver copies the payload, keeps it only when the edge opens a
// scene, and frees it as that scene's begin returns.
void Scene_NotifyWith(SCENE_EVENT event, const void *payload, size_t size);

// Applies the switch that waits, then up to two more that the scenes
// ask for as they begin. Quits when a scene fails to begin or when the
// last scene has popped.
SCENE_APPLY_RESULT Scene_Apply(void);

// Returns whether a switch waits for Scene_Apply.
bool Scene_IsSwitching(void);

// Returns whether scene is on the stack.
bool Scene_IsOpen(SCENE scene);

// Returns whether a scene has begun since Scene_Init.
bool Scene_IsStarted(void);
