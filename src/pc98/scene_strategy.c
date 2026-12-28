#include "pc98/scene_strategy.h"

#include "core/base/assert.h"

#include <string.h>

#define M_DEPTH 3

static const SCENE_STRATEGY *m_Stack[M_DEPTH];
static int32_t m_Depth;

RESULT SceneStrategy_InitAll(
    const SCENE_STRATEGY *const *const strategies, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const SCENE_STRATEGY *const strategy = strategies[i];
        if (strategy != nullptr && strategy->init != nullptr) {
            MUST(strategy->init());
        }
    }
    memset(m_Stack, 0, sizeof(m_Stack));
    m_Depth = 0;
    return OK;
}

RESULT SceneStrategy_Begin(
    const SCENE_STRATEGY *const strategy, const SCENE from)
{
    ASSERT(m_Depth < M_DEPTH);
    m_Stack[m_Depth++] = strategy;
    return strategy->begin(from);
}

void SceneStrategy_End(const SCENE next)
{
    ASSERT(m_Depth > 0);
    const SCENE_STRATEGY *const strategy = m_Stack[--m_Depth];
    if (strategy->end != nullptr) {
        strategy->end(next);
    }
}

void SceneStrategy_EndAll(void)
{
    while (m_Depth > 0) {
        SceneStrategy_End((SCENE)0);
    }
}

void SceneStrategy_Update(void)
{
    // A scene that pops itself in its update hands the rest of the tick to
    // the scene it uncovers.
    for (int32_t top = m_Depth - 1; top >= 0; top--) {
        m_Stack[top]->update();
        if (m_Depth != top) {
            break;
        }
    }
}
