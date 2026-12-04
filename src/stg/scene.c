#include "stg/scene.h"

#include "core/base/log.h"

#include <string.h>

// Bounds the switches of one calc: a one-shot, the scene it requests, and
// the scene that one requests as it begins.
#define M_HOPS 3

// Bounds the stack: the bottom scene, one pushed over it and a menu over
// that.
#define M_DEPTH 3

// Holds a scene on the stack and the elements that run it.
typedef struct {
    const SCENE_STRATEGY *strategy;
    SCENE scene;
    SCENE from;
    bool running;
    bool updating;
    bool popped;
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_RUNNING;

static const SCENE_FLOW *m_Flow;
static SCENE m_Current;
static SCENE m_Requested;
static M_RUNNING m_Stack[M_DEPTH];
static int32_t m_Depth;
static CHAIN_ELEM m_Elem;

static const SCENE_STRATEGY *M_Strategy(const SCENE scene)
{
    if (scene < 0 || scene >= m_Flow->scene_count) {
        return nullptr;
    }
    return m_Flow->scenes[scene];
}

// Returns the transition from from to to, or nullptr.
static const SCENE_TRANSITION *M_FindTransition(
    const SCENE from, const SCENE to)
{
    for (size_t i = 0; i < m_Flow->transition_count; i++) {
        const SCENE_TRANSITION *const transition = &m_Flow->transitions[i];
        if (transition->from == from && transition->to == to) {
            return transition;
        }
    }
    return nullptr;
}

// Removes a scene that popped in its own update as the update returns, so
// that the calc goes on past it.
static CHAIN_STATUS M_Update(void *const arg)
{
    M_RUNNING *const running = arg;
    running->updating = true;
    const CHAIN_STATUS status = running->strategy->update();
    running->updating = false;
    return running->popped ? CHAIN_REMOVE : status;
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
    running->strategy->end(running->popped ? SCENE_NONE : m_Requested);
    Chain_Remove(&running->draw);
}

// Begins scene from the scene from. A scene that updates begins as its
// update element is added.
static RESULT M_Begin(
    M_RUNNING *const running, const SCENE scene, const SCENE from)
{
    const SCENE_STRATEGY *const strategy = M_Strategy(scene);
    running->strategy = strategy;
    running->scene = scene;
    running->from = from;
    running->running = true;
    running->updating = false;
    running->popped = false;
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

static void M_End(M_RUNNING *const running)
{
    if (!running->running || running->updating) {
        return;
    }
    if (running->strategy->update != nullptr) {
        Chain_Remove(&running->calc);
        return;
    }
    running->running = false;
    if (running->strategy->end != nullptr) {
        running->strategy->end(running->popped ? SCENE_NONE : m_Requested);
    }
}

// Takes the request to from the bottom scene, as App::OnUpdate does, and
// begins it from the scene from.
static CHAIN_STATUS M_Switch(const SCENE to, const SCENE from)
{
    const SCENE_TRANSITION *const transition = M_FindTransition(m_Current, to);
    if (transition == nullptr || transition->kind == SCENE_PUSH
        || to == SCENE_NONE) {
        m_Current = to;
        return CHAIN_CONTINUE;
    }
    if (M_Strategy(to) == nullptr) {
        return CHAIN_RESET;
    }
    while (m_Depth > 0) {
        M_End(&m_Stack[--m_Depth]);
    }
    if (transition->kind == SCENE_DISCARD_REPLAY) {
        m_Flow->discard_replay();
    }
    m_Depth = 1;
    if (!IS_OK(M_Begin(&m_Stack[0], to, from))) {
        return CHAIN_QUIT;
    }
    m_Current = to;
    return CHAIN_CONTINUE;
}

// Switches to the scene requested, and again while a scene requests another
// as it begins, up to M_HOPS times, so that a one-shot scene takes no frame.
static CHAIN_STATUS M_Calc(void *const arg)
{
    m_Flow->begin_calc();
    if (m_Depth == 0 && m_Current != SCENE_NONE) {
        const SCENE_TRANSITION *const transition =
            M_FindTransition(m_Current, SCENE_NONE);
        if (transition != nullptr && transition->kind == SCENE_DISCARD_REPLAY) {
            m_Flow->discard_replay();
        }
        return CHAIN_QUIT;
    }
    if (m_Current == m_Requested) {
        return CHAIN_CONTINUE;
    }
    const SCENE from = m_Current;
    for (int32_t hop = 0; hop < M_HOPS && m_Current != m_Requested; hop++) {
        const CHAIN_STATUS status = M_Switch(m_Requested, from);
        if (status != CHAIN_CONTINUE) {
            return status;
        }
        if (hop > 0 && m_Flow->drops_begin_requests) {
            m_Requested = m_Current;
        }
    }
    m_Flow->end_switch();
    return CHAIN_CONTINUE;
}

RESULT Scene_Register(const SCENE_FLOW *const flow)
{
    for (int32_t scene = 0; scene < flow->scene_count; scene++) {
        const SCENE_STRATEGY *const strategy = flow->scenes[scene];
        if (strategy != nullptr && strategy->init != nullptr) {
            MUST(strategy->init());
        }
    }
    m_Flow = flow;
    m_Current = SCENE_NONE;
    m_Requested = flow->first;
    memset(m_Stack, 0, sizeof(m_Stack));
    m_Depth = 0;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 0);
}

void Scene_Push(const SCENE scene)
{
    if (m_Depth == 0 || m_Depth == M_DEPTH || m_Stack[m_Depth].running) {
        return;
    }
    const M_RUNNING *const top = &m_Stack[m_Depth - 1];
    const SCENE_TRANSITION *const transition =
        M_FindTransition(top->scene, scene);
    if (!top->running || transition == nullptr
        || transition->kind != SCENE_PUSH) {
        return;
    }
    m_Depth++;
    Result_Log(
        M_Begin(&m_Stack[m_Depth - 1], scene, top->scene), LOG_LEVEL_ERROR);
}

void Scene_Pop(void)
{
    if (m_Depth == 0
        || (m_Depth == 1
            && M_FindTransition(m_Current, SCENE_NONE) == nullptr)) {
        return;
    }
    M_RUNNING *const top = &m_Stack[--m_Depth];
    top->popped = true;
    M_End(top);
}

void Scene_Request(const SCENE scene)
{
    m_Requested = scene;
}

SCENE Scene_Get(void)
{
    return m_Current;
}
