#include "th11/scene_strategy.h"

#include "core/base/assert.h"

#include <string.h>

#define M_DEPTH 3

typedef struct {
    const SCENE_STRATEGY *strategy;
    SCENE from;
    SCENE next;
    bool running;
    bool updating;
    bool ending;
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_RUNNING;

static M_RUNNING m_Stack[M_DEPTH];
static int32_t m_Depth;

static CHAIN_STATUS M_Update(void *const arg)
{
    M_RUNNING *const running = arg;
    running->updating = true;
    const CHAIN_STATUS status = running->strategy->update();
    running->updating = false;
    return running->ending ? CHAIN_REMOVE : status;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_RUNNING *const running = arg;
    running->strategy->draw();
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    const M_RUNNING *const running = arg;
    return running->strategy->begin(running->from);
}

static void M_Deleted(void *const arg)
{
    M_RUNNING *const running = arg;
    running->running = false;
    if (running->strategy->end != nullptr) {
        running->strategy->end(running->next);
    }
    Chain_Remove(&running->draw);
}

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
    ASSERT(m_Depth < M_DEPTH && !m_Stack[m_Depth].running);
    M_RUNNING *const running = &m_Stack[m_Depth++];
    running->strategy = strategy;
    running->from = from;
    running->next = (SCENE)0;
    running->running = true;
    running->updating = false;
    running->ending = false;
    if (strategy->update == nullptr) {
        return strategy->begin(from);
    }
    Chain_InitElem(&running->calc, M_Update, running);
    running->calc.added = M_Added;
    running->calc.deleted = M_Deleted;
    Chain_InitElem(&running->draw, M_Draw, running);
    MUST(Chain_AddCalc(&running->calc, strategy->calc_priority));
    return strategy->draw != nullptr
        ? Chain_AddDraw(&running->draw, strategy->draw_priority)
        : OK;
}

void SceneStrategy_BeginCalc(void)
{
    for (int32_t i = 0; i < m_Depth; i++) {
        const SCENE_STRATEGY *const strategy = m_Stack[i].strategy;
        if (strategy->begin_calc != nullptr) {
            strategy->begin_calc();
        }
    }
}

void SceneStrategy_End(const SCENE next)
{
    ASSERT(m_Depth > 0);
    M_RUNNING *const running = &m_Stack[--m_Depth];
    running->next = next;
    running->ending = true;
    if (!running->running || running->updating) {
        return;
    }
    if (running->strategy->update != nullptr) {
        Chain_Remove(&running->calc);
        return;
    }
    running->running = false;
    if (running->strategy->end != nullptr) {
        running->strategy->end(next);
    }
}

void SceneStrategy_UpdateTop(void)
{
    ASSERT(m_Depth > 0);
    M_RUNNING *const running = &m_Stack[m_Depth - 1];
    if (running->strategy->update == nullptr || running->updating) {
        return;
    }
    if (M_Update(running) == CHAIN_REMOVE) {
        Chain_Remove(&running->calc);
    }
}
