#pragma once

#include "shell/scene.h"

#include <stddef.h>

// Drives a game's scene flow from a test, by the rows of its table.

// Starts the scene driver again on a copy of flow whose first scene is
// first, so that the next Scene_Apply begins it. Call it before that apply.
static inline void SceneTest_StartAt(
    const SCENE_FLOW *const flow, const SCENE first)
{
    static SCENE_FLOW copy;
    copy = *flow;
    copy.first = first;
    Scene_Init(&copy, &g_HeapAllocator);
}

// Notifies the event of the first row of scene's edges that matches.
static inline void SceneTest_NotifyRow(
    const SCENE_FLOW *const flow, const SCENE scene, const SCENE switch_to,
    const SCENE push, const bool pop)
{
    const SCENE_EDGES *const block = &flow->edges[scene];
    for (size_t i = 0; i < block->count; i++) {
        const SCENE_EDGE *const edge = &block->edges[i];
        if (edge->switch_to == switch_to && edge->push == push
            && edge->pop == pop) {
            Scene_Notify(edge->on);
            return;
        }
    }
}

// Asks for a switch to scene: with no open scene by starting there, or
// else by the bottom scene's row to scene.
static inline void SceneTest_SwitchTo(
    const SCENE_FLOW *const flow, const SCENE scene)
{
    if (g_SceneStack->depth == 0) {
        SceneTest_StartAt(flow, scene);
        return;
    }
    SceneTest_NotifyRow(
        flow, g_SceneStack->scenes[0], scene, SCENE_NONE, false);
}

// Pushes scene by the top scene's row to it.
static inline void SceneTest_Push(
    const SCENE_FLOW *const flow, const SCENE scene)
{
    if (g_SceneStack->depth > 0) {
        SceneTest_NotifyRow(
            flow, g_SceneStack->scenes[g_SceneStack->depth - 1], SCENE_NONE,
            scene, false);
    }
}

// Pops the top scene by its row that pops.
static inline void SceneTest_Pop(const SCENE_FLOW *const flow)
{
    if (g_SceneStack->depth > 0) {
        SceneTest_NotifyRow(
            flow, g_SceneStack->scenes[g_SceneStack->depth - 1], SCENE_NONE,
            SCENE_NONE, true);
    }
}

// Returns the top scene, SCENE_NONE when no scene is open.
static inline SCENE SceneTest_Top(void)
{
    return g_SceneStack->depth == 0
        ? SCENE_NONE
        : g_SceneStack->scenes[g_SceneStack->depth - 1];
}

// Returns the bottom scene. The driver keeps it after the last scene pops,
// and shows SCENE_NONE before a scene has begun.
static inline SCENE SceneTest_Bottom(void)
{
    return g_SceneStack->scenes[0];
}
