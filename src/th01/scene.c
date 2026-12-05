#include "th01/scene.h"

#include "th01/scenes/bonus.h"
#include "th01/scenes/ending.h"
#include "th01/scenes/game_over.h"
#include "th01/scenes/gameplay.h"
#include "th01/scenes/logo.h"
#include "th01/scenes/options.h"
#include "th01/scenes/pause.h"
#include "th01/scenes/route_select.h"
#include "th01/scenes/scores.h"
#include "th01/scenes/title.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = &g_SceneLogo,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_NEXT_STAGE] = &g_SceneGameplayAgain,
    [SCENE_CONTINUE] = &g_SceneGameplayAgain,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_ROUTE_SELECT] = &g_SceneRouteSelect,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_LOGO] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_LOGO_END, .switch_to = SCENE_TITLE }),
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OPEN_ROUTE_SELECT, .push = SCENE_ROUTE_SELECT },
        { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_NEXT_STAGE },
        { .on = SCENE_EVENT_CONTINUE, .switch_to = SCENE_CONTINUE },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_TITLE }),
    [SCENE_NEXT_STAGE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY }),
    [SCENE_CONTINUE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_CONTINUE, .switch_to = SCENE_GAMEPLAY }),
    [SCENE_PAUSE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
        { .on = SCENE_EVENT_ABORT_GAME, .pop = true }),
    [SCENE_BONUS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_ENTER_SCORE, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORE_ENTRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .pop = true },
        { .on = SCENE_EVENT_RUN_OVER, .switch_to = SCENE_TITLE }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_SCORE_ENTRY }),
    [SCENE_ROUTE_SELECT] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_LOGO,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

RESULT Scene_Register(void)
{
    MUST(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    Scene_Init(&m_Flow);
    return Scene_Apply() != SCENE_APPLY_QUIT
        ? OK
        : FAIL("the first scene failed to begin");
}

bool Scene_Update(void)
{
    // A pushed scene holds the ones under it.
    SceneStrategy_Update(true);
    return Scene_Apply() != SCENE_APPLY_QUIT;
}
