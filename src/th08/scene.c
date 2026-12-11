#include "th08/scene.h"

#include "th08/buttons.h"
#include "th08/scenes/music_room.h"
#include "th08/session.h"

#include "stg/chain.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_MUSIC_ROOM] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
};

static CHAIN_ELEM m_Elem;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

// Opens the continue menu at the start of the calc after a death sets the
// flag, so that a stage clear in the frame of the death comes first and its
// bonus is added once the menu closes. The notify does nothing while the
// menu is open. Then applies the switch that the last calc asked for.
static CHAIN_STATUS M_Calc(void *const arg)
{
    Buttons_Update();
    if (g_Session->run.out_of_lives) {
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    }
    switch (Scene_Apply()) {
    case SCENE_APPLY_NOTHING:
        return CHAIN_CONTINUE;
    case SCENE_APPLY_SWITCHED:
        Buttons_Clear();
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
    return Chain_AddCalc(&m_Elem, 0);
}
