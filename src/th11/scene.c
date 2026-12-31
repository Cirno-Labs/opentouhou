#include "th11/scene.h"

#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/scenes/ending.h"
#include "th11/scenes/gameplay.h"
#include "th11/scenes/music_room.h"
#include "th11/scenes/options.h"
#include "th11/scenes/pause.h"
#include "th11/scenes/replays.h"
#include "th11/scenes/scores.h"
#include "th11/scenes/select.h"
#include "th11/scenes/title.h"

#include "core/base/log.h"
#include "core/base/memory.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_REPLAY_SAVE] = &g_SceneReplaySave,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_SCORES] = &g_SceneScores,
    [SCENE_REPLAYS] = &g_SceneReplays,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_OPTIONS] = &g_SceneOptions,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .push = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_REPLAYS, .push = SCENE_REPLAYS },
        { .on = SCENE_EVENT_OPEN_SCORES, .push = SCENE_SCORES },
        { .on = SCENE_EVENT_OPEN_REPLAY_SAVE, .push = SCENE_REPLAY_SAVE },
        { .on = SCENE_EVENT_ENTER_NAME, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_SCORE_ENTRY] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAY_SAVE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAYS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORES] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_GAME_OVER] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OPEN_GAME_OVER, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ENTER_NAME, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ENTER_NAME, .switch_to = SCENE_TITLE }),
};

static bool m_Started;
static bool m_Failed;
static CHAIN_ELEM m_Elem;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (scene == SCENE_TITLE) {
        MusicRoom_Reset();
    }
    RESULT result;
    if (scene <= 0 || scene >= SCENE_COUNT || m_Scenes[scene] == nullptr) {
        result = FAIL("scene %d is not ported", scene);
    } else {
        result = SceneStrategy_Begin(m_Scenes[scene], from);
    }
    if (!IS_OK(result)) {
        m_Failed = true;
    }
    return result;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    if (m_Failed) {
        return CHAIN_QUIT;
    }
    if (!g_Loading->done) {
        return CHAIN_CONTINUE;
    }
    Menu_BeginCalc();
    if (m_Started) {
        SceneStrategy_BeginCalc();
    }
    m_Started = true;
    switch (Scene_Apply()) {
    case SCENE_APPLY_NOTHING:
    case SCENE_APPLY_SWITCHED:
        return CHAIN_CONTINUE;
    case SCENE_APPLY_QUIT:
        return CHAIN_QUIT;
    case SCENE_APPLY_RESET:
        return CHAIN_RESET;
    }
    return CHAIN_CONTINUE;
}

const SCENE_FLOW g_SceneFlow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_TITLE,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

RESULT Scene_Register(void)
{
    MUST(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    Scene_Init(&g_SceneFlow, &g_HeapAllocator);
    m_Started = false;
    m_Failed = false;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 1);
}
