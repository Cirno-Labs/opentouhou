#include "th07/scene.h"

#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/replay.h"
#include "th07/scenes/ending.h"
#include "th07/scenes/gameplay.h"
#include "th07/scenes/music_room.h"
#include "th07/scenes/scores.h"
#include "th07/scenes/title.h"
#include "th07/settings.h"

#include "core/base/log.h"
#include "core/base/utils.h"

// Bounds the switches of one calc: a one-shot, the scene it requests, and
// the scene that one requests as it begins.
#define M_HOPS 3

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
};

// Holds one request that App::OnUpdate takes from a scene; it ignores the
// requests with no edge.
typedef enum {
    M_KEEP_REPLAY,
    M_DISCARD_REPLAY,
} M_REPLAY;

typedef struct {
    SCENE from;
    SCENE to;
    M_REPLAY replay;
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
    { SCENE_NONE, SCENE_QUIT, M_KEEP_REPLAY },
    { SCENE_NONE, SCENE_RESET, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_SCORE_BROWSE, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_MUSIC_ROOM, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_ENDING, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_QUIT, M_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_RESET, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_NEXT_STAGE, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_RETRY, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_SCORE_ENTRY, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_ENDING, M_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE_REPLAYS, M_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_QUIT, M_KEEP_REPLAY },
    { SCENE_NEXT_STAGE, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_RETRY, SCENE_GAMEPLAY, M_KEEP_REPLAY },
    { SCENE_TITLE_REPLAYS, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_QUIT, M_KEEP_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_TITLE, M_DISCARD_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_QUIT, M_DISCARD_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_QUIT, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_TITLE, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_SCORE_ENTRY, M_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_QUIT, M_KEEP_REPLAY },
};

// Holds a running scene and the elements that run it.
typedef struct {
    const SCENE_STRATEGY *strategy;
    SCENE from;
    bool running;
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_RUNNING;

static SCENE m_Current;
static SCENE m_Requested;
static M_RUNNING m_Scene;
static M_RUNNING m_Child;
static CHAIN_ELEM m_Elem;

static CHAIN_STATUS M_Update(void *const arg)
{
    const M_RUNNING *const running = arg;
    return running->strategy->update();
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
    running->strategy->end(m_Requested);
    Chain_Remove(&running->draw);
}

// Begins strategy from the scene from. A scene that updates begins as its
// update element is added.
static RESULT M_Begin(
    M_RUNNING *const running, const SCENE_STRATEGY *const strategy,
    const SCENE from)
{
    running->strategy = strategy;
    running->from = from;
    running->running = true;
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
    if (!running->running) {
        return;
    }
    if (running->strategy->update != nullptr) {
        Chain_Remove(&running->calc);
        return;
    }
    running->running = false;
    if (running->strategy->end != nullptr) {
        running->strategy->end(m_Requested);
    }
}

// Takes the request to from the current scene, as App::OnUpdate does, and
// begins it from the scene from.
static CHAIN_STATUS M_Switch(const SCENE to, const SCENE from)
{
    const M_EDGE *edge = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_Edges) && edge == nullptr; i++) {
        if (m_Edges[i].from == m_Current && m_Edges[i].to == to) {
            edge = &m_Edges[i];
        }
    }
    if (edge == nullptr) {
        m_Current = to;
        return CHAIN_CONTINUE;
    }
    const bool discards = edge->replay == M_DISCARD_REPLAY;
    if (to == SCENE_QUIT) {
        if (discards) {
            Replay_Discard();
        }
        return CHAIN_QUIT;
    }
    if (to == SCENE_RESET) {
        return CHAIN_RESET;
    }
    M_End(&m_Child);
    M_End(&m_Scene);
    if (discards) {
        Replay_Discard();
    }
    if (!IS_OK(M_Begin(&m_Scene, m_Scenes[to].strategy, from))) {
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
    m_Scene.running = false;
    m_Child.running = false;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 0);
}

void Scene_Request(const SCENE scene)
{
    m_Requested = scene;
}

void Scene_OpenChild(void)
{
    if (!m_Scene.running || m_Scene.strategy->child == nullptr
        || m_Child.running) {
        return;
    }
    Result_Log(
        M_Begin(&m_Child, m_Scene.strategy->child, m_Current), LOG_LEVEL_ERROR);
}

SCENE Scene_Get(void)
{
    return m_Current;
}
