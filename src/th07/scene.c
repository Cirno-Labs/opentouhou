#include "th07/scene.h"

#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/replay.h"
#include "th07/scenes/ending.h"
#include "th07/scenes/gameplay.h"
#include "th07/scenes/music_room.h"
#include "th07/scenes/options.h"
#include "th07/scenes/pause.h"
#include "th07/scenes/scores.h"
#include "th07/scenes/select.h"
#include "th07/scenes/title.h"
#include "th07/settings.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <string.h>

// Bounds the switches of one calc: a one-shot, the scene it requests, and
// the scene that one requests as it begins.
#define M_HOPS 3

// Bounds the stack: the bottom scene and one pushed over it.
#define M_DEPTH 2

// Holds a scene's strategy.
typedef struct {
    const SCENE_STRATEGY *strategy;
} M_SCENE;

static const M_SCENE m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = { &g_SceneTitle },
    [SCENE_TITLE_REPLAYS] = { &g_SceneTitleReplays },
    [SCENE_GAMEPLAY] = { &g_SceneGameplay },
    [SCENE_NEXT_STAGE] = { &g_SceneGameplayAgain },
    [SCENE_RETRY] = { &g_SceneGameplayAgain },
    [SCENE_SCORE_BROWSE] = { &g_SceneScoreBrowse },
    [SCENE_SCORE_ENTRY] = { &g_SceneScoreEntry },
    [SCENE_MUSIC_ROOM] = { &g_SceneMusicRoom },
    [SCENE_ENDING] = { &g_SceneEnding },
    [SCENE_PAUSE] = { &g_ScenePause },
    [SCENE_OPTIONS] = { &g_SceneOptions },
    [SCENE_SELECT] = { &g_SceneSelect },
};

// Holds one switch that App::OnUpdate takes from a scene, or one push; the
// driver ignores the requests with no edge. A switch to SCENE_NONE quits.
typedef enum {
    M_KEEP_REPLAY,
    M_DISCARD_REPLAY,
    M_PUSH,
} M_EDGE_KIND;

typedef struct {
    SCENE from;
    SCENE to;
    M_EDGE_KIND kind;
} M_EDGE;

static const M_EDGE m_Edges[] = {
    { SCENE_NONE, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_TITLE_REPLAYS, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_NEXT_STAGE, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_RETRY, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_SCORE_BROWSE, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_SCORE_ENTRY, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_MUSIC_ROOM, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_ENDING, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_RESET, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_SCORE_BROWSE, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_MUSIC_ROOM, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_ENDING, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_NONE, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_RESET, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_NEXT_STAGE, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_SCORE_ENTRY, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_ENDING, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE_REPLAYS, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_RETRY, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_NONE, M_KEEP_REPLAY },
    { SCENE_NEXT_STAGE, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_RETRY, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_TITLE_REPLAYS, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_NONE, M_KEEP_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_TITLE, M_DISCARD_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_NONE, M_DISCARD_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_NONE, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_SCORE_ENTRY, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_NONE, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_PAUSE, M_PUSH },
    { SCENE_TITLE, SCENE_OPTIONS, M_PUSH },
    { SCENE_TITLE, SCENE_SELECT, M_PUSH },
};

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

static SCENE m_Current;
static SCENE m_Requested;
static M_RUNNING m_Stack[M_DEPTH];
static int32_t m_Depth;
static CHAIN_ELEM m_Elem;

// Returns the edge from from to to, or nullptr.
static const M_EDGE *M_FindEdge(const SCENE from, const SCENE to)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Edges); i++) {
        if (m_Edges[i].from == from && m_Edges[i].to == to) {
            return &m_Edges[i];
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
    const SCENE_STRATEGY *const strategy = m_Scenes[scene].strategy;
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
    const M_EDGE *const edge = M_FindEdge(m_Current, to);
    if (edge == nullptr || edge->kind == M_PUSH || to == SCENE_NONE) {
        m_Current = to;
        return CHAIN_CONTINUE;
    }
    if (to == SCENE_RESET) {
        return CHAIN_RESET;
    }
    while (m_Depth > 0) {
        M_End(&m_Stack[--m_Depth]);
    }
    if (edge->kind == M_DISCARD_REPLAY) {
        Replay_Discard();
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
    if (!g_GameManager.mode.calc_dropped) {
        Buttons_Update(g_Input, g_Settings.shoot_focuses);
        Replay_TakeLiveButtons();
    } else {
        Buttons_Merge(g_Input, g_Settings.shoot_focuses);
    }
    if (m_Depth == 0 && m_Current != SCENE_NONE) {
        const M_EDGE *const edge = M_FindEdge(m_Current, SCENE_NONE);
        if (edge != nullptr && edge->kind == M_DISCARD_REPLAY) {
            Replay_Discard();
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
        // th07's original drops a request made as gameplay begins again.
        if (hop > 0) {
            m_Requested = m_Current;
        }
    }
    Buttons_Clear();
    return CHAIN_CONTINUE;
}

RESULT Scene_Register(void)
{
    m_Current = SCENE_NONE;
    m_Requested = SCENE_TITLE;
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
    const M_EDGE *const edge = M_FindEdge(top->scene, scene);
    if (!top->running || edge == nullptr || edge->kind != M_PUSH) {
        return;
    }
    m_Depth++;
    Result_Log(
        M_Begin(&m_Stack[m_Depth - 1], scene, top->scene), LOG_LEVEL_ERROR);
}

void Scene_Pop(void)
{
    if (m_Depth == 0
        || (m_Depth == 1 && M_FindEdge(m_Current, SCENE_NONE) == nullptr)) {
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
