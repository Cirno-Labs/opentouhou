#include "th02/scene.h"

#include "th02/scenes/bonus.h"
#include "th02/scenes/ending.h"
#include "th02/scenes/game_over.h"
#include "th02/scenes/gameplay.h"
#include "th02/scenes/high_scores.h"
#include "th02/scenes/logo.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/name_entry.h"
#include "th02/scenes/opening.h"
#include "th02/scenes/options.h"
#include "th02/scenes/pause.h"
#include "th02/scenes/select.h"
#include "th02/scenes/title.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = &g_SceneLogo,
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_HIGH_SCORES] = &g_SceneHighScores,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_NAME_ENTRY] = &g_SceneNameEntry,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_LOGO] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_LOGO_END, .switch_to = SCENE_TITLE }),
    [SCENE_OPENING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_OPEN_SCORES, .switch_to = SCENE_HIGH_SCORES }),
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OPEN_SCORES, .switch_to = SCENE_HIGH_SCORES },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .switch_to = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_NAME_ENTRY },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_OPENING }),
    [SCENE_HIGH_SCORES] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_NAME_ENTRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_CONTINUE_PROMPT, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_NAME_ENTRY }),
    [SCENE_PAUSE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
        { .on = SCENE_EVENT_ABORT_GAME, .pop = true }),
    [SCENE_BONUS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
};

static SCENE_ENTER m_Enter;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    m_Enter(from);
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

RESULT Scene_Register(const SCENE first, const SCENE_ENTER enter)
{
    m_Enter = enter;
    m_Flow.first = first;
    MUST(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    return Scene_Apply() != SCENE_APPLY_QUIT
        ? OK
        : FAIL("the first scene failed to begin");
}

bool Scene_Update(void)
{
    SceneStrategy_Update();
    return Scene_Apply() != SCENE_APPLY_QUIT;
}

void Scene_Shutdown(void)
{
    SceneStrategy_EndAll();
}
