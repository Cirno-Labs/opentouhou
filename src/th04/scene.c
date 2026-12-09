#include "th04/scene.h"

#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/dialogue.h"
#include "th04/scenes/ending.h"
#include "th04/scenes/game_over.h"
#include "th04/scenes/gameplay.h"
#include "th04/scenes/high_scores.h"
#include "th04/scenes/logo.h"
#include "th04/scenes/main_end_fade.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/name_entry.h"
#include "th04/scenes/name_entry_delay.h"
#include "th04/scenes/opening.h"
#include "th04/scenes/pause.h"
#include "th04/scenes/select.h"
#include "th04/scenes/setup.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/title.h"
#include "th04/scenes/verdict.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_SETUP] = &g_SceneSetup,
    [SCENE_LOGO] = &g_SceneLogo,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_HIGH_SCORES] = &g_SceneHighScores,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_DIALOGUE] = &g_SceneDialogue,
    [SCENE_DIALOGUE_BAD] = &g_SceneDialogue,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_MAIN_END_FADE] = &g_SceneMainEndFade,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_NAME_ENTRY_DELAY] = &g_SceneNameEntryDelay,
    [SCENE_NAME_ENTRY] = &g_SceneNameEntry,
    [SCENE_CUTSCENE] = &g_SceneCutscene,
    [SCENE_STAFF_ROLL] = &g_SceneStaffRoll,
    [SCENE_VERDICT] = &g_SceneVerdict,
    [SCENE_CONGRATULATIONS] = &g_SceneCongratulations,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_OPENING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SETUP, .push = SCENE_SETUP },
        { .on = SCENE_EVENT_OPEN_LOGO, .push = SCENE_LOGO },
        { .on = SCENE_EVENT_OPEN_TITLE, .push = SCENE_TITLE },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_SETUP] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_LOGO] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_HIGH_SCORES, .push = SCENE_HIGH_SCORES },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .push = SCENE_MUSIC_ROOM }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_HIGH_SCORES] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_DIALOGUE, .push = SCENE_DIALOGUE },
        { .on = SCENE_EVENT_BAD_ENDING, .push = SCENE_DIALOGUE_BAD },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_GAME_CLEAR, .push = SCENE_MAIN_END_FADE },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_RUN_OVER, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_DIALOGUE] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_DIALOGUE_BAD] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_CONTINUE, .pop = true },
        { .on = SCENE_EVENT_BAD_ENDING, .push = SCENE_MAIN_END_FADE }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_CUTSCENE, .switch_to = SCENE_CUTSCENE },
        {
            .on = SCENE_EVENT_ENTER_SCORE,
            .switch_to = SCENE_NAME_ENTRY_DELAY,
        }),
    [SCENE_NAME_ENTRY_DELAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_NAME_ENTRY }),
    [SCENE_NAME_ENTRY] = SCENE_EDGES_OF(
        {
            .on = SCENE_EVENT_OPEN_CONGRATULATIONS,
            .switch_to = SCENE_CONGRATULATIONS,
        },
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_CUTSCENE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_STAFF_ROLL, .switch_to = SCENE_STAFF_ROLL },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_STAFF_ROLL] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_VERDICT] = SCENE_EDGES_OF(
        {
            .on = SCENE_EVENT_OPEN_CONGRATULATIONS,
            .switch_to = SCENE_CONGRATULATIONS,
        },
        {
            .on = SCENE_EVENT_ENTER_SCORE,
            .switch_to = SCENE_NAME_ENTRY_DELAY,
        },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING }),
    [SCENE_CONGRATULATIONS] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        {
            .on = SCENE_EVENT_ENTER_SCORE,
            .switch_to = SCENE_NAME_ENTRY_DELAY,
        }),
};

static SCENE_ENTER m_Enter;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (m_Enter != nullptr) {
        m_Enter(from);
    }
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
    SceneStrategy_Update(true);
    return Scene_Apply() != SCENE_APPLY_QUIT;
}

void Scene_Shutdown(void)
{
    SceneStrategy_EndAll();
}
