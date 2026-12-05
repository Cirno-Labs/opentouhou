#include "shell/scene.h"

#include "core/base/assert.h"
#include "core/base/log.h"

#include <string.h>

// Bounds the switches of one Scene_Apply: the one that waits and two that
// scenes ask for as they begin.
#define M_HOPS 3

// Marks the event of a scene that no event began: the first one.
#define M_NO_EVENT ((SCENE_EVENT) - 1)

static const SCENE_FLOW *m_Flow;
static SCENE_STACK m_Stack;
const SCENE_STACK *const g_SceneStack = &m_Stack;
// The switch that waits for Scene_Apply, SCENE_NONE when none does.
static SCENE m_Switch;
static SCENE_EVENT m_SwitchEvent;
// Set once the first scene has begun, so that an empty stack quits.
static bool m_Begun;

// Returns the edge that event takes from scene, nullptr when scene has
// none. switches picks the rows that switch over those that push or pop.
static const SCENE_EDGE *M_Find(
    const SCENE scene, const SCENE_EVENT event, const bool switches)
{
    ASSERT(scene > SCENE_NONE && scene < m_Flow->scene_count);
    const SCENE_EDGES *const block = &m_Flow->edges[scene];
    for (size_t i = 0; i < block->count; i++) {
        const SCENE_EDGE *const edge = &block->edges[i];
        if (edge->on == event && (edge->switch_to != SCENE_NONE) == switches) {
            return edge;
        }
    }
    return nullptr;
}

static void M_Push(const SCENE scene, const SCENE_EVENT event)
{
    if (m_Stack.depth == SCENE_STACK_DEPTH) {
        return;
    }
    const SCENE from = m_Stack.scenes[m_Stack.depth - 1];
    m_Stack.scenes[m_Stack.depth++] = scene;
    m_Stack.event = event;
    Result_Log(m_Flow->begin_scene(scene, from), LOG_LEVEL_ERROR);
}

static void M_Pop(const SCENE_EVENT event)
{
    m_Stack.depth--;
    m_Stack.event = event;
    m_Flow->end_scene(SCENE_NONE);
}

// Ends every open scene, top first, and begins to from from.
static bool M_Switch(const SCENE to, const SCENE from)
{
    m_Stack.event = m_SwitchEvent;
    while (m_Stack.depth > 0) {
        m_Stack.depth--;
        m_Flow->end_scene(to);
    }
    m_Stack.scenes[0] = to;
    m_Stack.depth = 1;
    m_Begun = true;
    return Result_Log(m_Flow->begin_scene(to, from), LOG_LEVEL_ERROR);
}

void Scene_Init(const SCENE_FLOW *const flow)
{
    for (int32_t scene = 0; scene < flow->scene_count; scene++) {
        const SCENE_EDGES *const block = &flow->edges[scene];
        for (size_t i = 0; i < block->count; i++) {
            const SCENE_EDGE *const edge = &block->edges[i];
            ASSERT(
                (edge->switch_to != SCENE_NONE) + (edge->push != SCENE_NONE)
                    + edge->pop
                == 1);
        }
    }
    m_Flow = flow;
    memset(&m_Stack, 0, sizeof(m_Stack));
    m_Stack.event = M_NO_EVENT;
    m_Switch = flow->first;
    m_SwitchEvent = M_NO_EVENT;
    m_Begun = false;
}

void Scene_Notify(const SCENE_EVENT event)
{
    if (m_Stack.depth == 0) {
        return;
    }
    const SCENE top = m_Stack.scenes[m_Stack.depth - 1];
    const SCENE_EDGE *edge = M_Find(top, event, false);
    if (edge != nullptr) {
        if (edge->pop) {
            M_Pop(event);
        } else {
            M_Push(edge->push, event);
        }
        return;
    }
    edge = M_Find(m_Stack.scenes[0], event, true);
    if (edge != nullptr) {
        m_Switch = edge->switch_to;
        m_SwitchEvent = event;
    }
}

SCENE_APPLY_RESULT Scene_Apply(void)
{
    if (m_Begun && m_Stack.depth == 0) {
        return SCENE_APPLY_QUIT;
    }
    if (m_Switch == SCENE_NONE) {
        return SCENE_APPLY_NOTHING;
    }
    SCENE from = m_Stack.depth > 0 ? m_Stack.scenes[0] : SCENE_NONE;
    for (int32_t hop = 0; hop < M_HOPS && m_Switch != SCENE_NONE; hop++) {
        const SCENE to = m_Switch;
        m_Switch = SCENE_NONE;
        if (to == SCENE_QUIT) {
            return SCENE_APPLY_QUIT;
        }
        if (to == SCENE_RESET) {
            return SCENE_APPLY_RESET;
        }
        if (!M_Switch(to, from)) {
            return SCENE_APPLY_QUIT;
        }
        from = to;
    }
    return SCENE_APPLY_SWITCHED;
}

bool Scene_IsOpen(const SCENE scene)
{
    for (int32_t i = 0; i < m_Stack.depth; i++) {
        if (m_Stack.scenes[i] == scene) {
            return true;
        }
    }
    return false;
}
