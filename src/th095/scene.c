#include "th095/scene.h"

#include "th095/scenes/gameplay.h"
#include "th095/scenes/help.h"
#include "th095/scenes/music_room.h"
#include "th095/scenes/options.h"
#include "th095/scenes/pause.h"
#include "th095/scenes/replays.h"
#include "th095/scenes/result.h"
#include "th095/scenes/select.h"
#include "th095/scenes/title.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#define M_CALC_PRIORITY 0

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &g_SceneTitle,          [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom, [SCENE_HELP] = &g_SceneHelp,
    [SCENE_SELECT] = &g_SceneSelect,        [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_PAUSE] = &g_ScenePause,          [SCENE_RESULT] = &g_SceneResult,
    [SCENE_REPLAYS] = &g_SceneReplays,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .push = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_HELP, .push = SCENE_HELP },
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_REPLAYS, .push = SCENE_REPLAYS },
        { .on = SCENE_EVENT_START_SCENE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_HELP] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAYS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_SCENE_FAILED, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_SCENE_CLEARED, .push = SCENE_RESULT },
        { .on = SCENE_EVENT_RETRY_SCENE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_NEXT_SCENE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_QUIT_SCENE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_QUIT_REPLAY, .switch_to = SCENE_TITLE }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_SCENE, .pop = true }),
};

static CHAIN_ELEM m_Elem;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    FAIL_IF(m_Scenes[scene] == nullptr, "scene %d is not ported", scene);
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    SceneStrategy_BeginCalc();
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
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, M_CALC_PRIORITY);
}
