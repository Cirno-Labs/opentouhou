#include "pc98/scene.h"

#include "core/base/assert.h"
#include "core/base/log.h"

// Bounds the switches after one tick's updates: a scene can request again
// as it begins.
#define M_HOPS 3

// Bounds the stack: the bottom scene and two pushed over it.
#define M_DEPTH 3

static const SCENE_FLOW *m_Flow;
static SCENE m_Current;
static SCENE m_Requested;
static SCENE m_Stack[M_DEPTH];
static int32_t m_Depth;

static const SCENE_STRATEGY *M_Strategy(const SCENE scene)
{
    ASSERT(scene >= 0 && scene < m_Flow->scene_count);
    return m_Flow->scenes[scene];
}

// Returns whether the flow lists a transition of kind from from to to.
static bool M_Allows(
    const SCENE from, const SCENE to, const SCENE_TRANSITION_KIND kind)
{
    for (size_t i = 0; i < m_Flow->transition_count; i++) {
        const SCENE_TRANSITION *const transition = &m_Flow->transitions[i];
        if (transition->from == from && transition->to == to) {
            return transition->kind == kind;
        }
    }
    return false;
}

static RESULT M_Begin(const SCENE scene, const SCENE from)
{
    m_Stack[m_Depth++] = scene;
    return M_Strategy(scene)->begin(from);
}

static void M_End(const SCENE next)
{
    const SCENE_STRATEGY *const strategy = M_Strategy(m_Stack[--m_Depth]);
    if (strategy->end != nullptr) {
        strategy->end(next);
    }
}

// Takes the request from the bottom scene and begins it.
static bool M_Switch(void)
{
    const SCENE from = m_Current;
    const SCENE to = m_Requested;
    if (!M_Allows(from, to, SCENE_SWITCH)) {
        m_Requested = m_Current;
        return true;
    }
    if (to == SCENE_NONE) {
        return false;
    }
    while (m_Depth > 0) {
        M_End(to);
    }
    m_Current = to;
    return Result_Log(M_Begin(to, from), LOG_LEVEL_ERROR);
}

RESULT Scene_Init(const SCENE_FLOW *const flow)
{
    m_Flow = flow;
    m_Current = m_Requested = flow->first;
    m_Depth = 0;
    for (int32_t scene = 0; scene < flow->scene_count; scene++) {
        const SCENE_STRATEGY *const strategy = flow->scenes[scene];
        if (strategy != nullptr && strategy->init != nullptr) {
            MUST(strategy->init());
        }
    }
    return M_Begin(flow->first, SCENE_NONE);
}

bool Scene_Update(void)
{
    for (int32_t i = m_Depth - 1; i >= 0; i--) {
        if (m_Flow->top_only && i < m_Depth - 1) {
            break;
        }
        M_Strategy(m_Stack[i])->update();
    }
    if (m_Depth == 0) {
        return false;
    }
    for (int32_t hop = 0; hop < M_HOPS && m_Current != m_Requested; hop++) {
        if (!M_Switch()) {
            return false;
        }
    }
    return true;
}

void Scene_Push(const SCENE scene)
{
    if (m_Depth == 0 || m_Depth == M_DEPTH) {
        return;
    }
    const SCENE from = m_Stack[m_Depth - 1];
    if (M_Allows(from, scene, SCENE_PUSH)) {
        Result_Log(M_Begin(scene, from), LOG_LEVEL_ERROR);
    }
}

void Scene_Pop(void)
{
    if (m_Depth == 0) {
        return;
    }
    if (m_Depth == 1 && !M_Allows(m_Current, SCENE_NONE, SCENE_SWITCH)) {
        return;
    }
    M_End(SCENE_NONE);
}

void Scene_Request(const SCENE scene)
{
    m_Requested = scene;
}

SCENE Scene_Get(void)
{
    return m_Current;
}

SCENE Scene_GetTop(void)
{
    return m_Depth == 0 ? SCENE_NONE : m_Stack[m_Depth - 1];
}
