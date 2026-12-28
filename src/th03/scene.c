#include "th03/scene.h"

#include "th03/scenes/battle.h"
#include "th03/scenes/bonus_story.h"
#include "th03/scenes/dialogue.h"
#include "th03/scenes/ending.h"
#include "th03/scenes/game_over.h"
#include "th03/scenes/high_scores.h"
#include "th03/scenes/logo.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/opening.h"
#include "th03/scenes/pause.h"
#include "th03/scenes/select.h"
#include "th03/scenes/stage_intro.h"
#include "th03/scenes/title.h"
#include "th03/scenes/winner.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = &g_SceneLogo,
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_STAGE_INTRO] = &g_SceneStageIntro,
    [SCENE_BATTLE] = &g_SceneBattle,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_WINNER] = &g_SceneWinner,
    [SCENE_DIALOGUE] = &g_SceneDialogue,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_HIGH_SCORES] = &g_SceneHighScores,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_BONUS_STORY] = &g_SceneBonusStory,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_LOGO] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_LOGO_END, .switch_to = SCENE_OPENING }),
    [SCENE_OPENING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_OPEN_SELECT, .switch_to = SCENE_SELECT }),
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .switch_to = SCENE_SELECT },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_STAGE_INTRO },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .switch_to = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_SCORES, .switch_to = SCENE_HIGH_SCORES },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_SELECT] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_START, .switch_to = SCENE_STAGE_INTRO },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_STAGE_INTRO] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_INTRO_END, .switch_to = SCENE_BATTLE }),
    [SCENE_BATTLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_BATTLE_END, .switch_to = SCENE_WINNER },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_OPENING }),
    [SCENE_PAUSE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
        { .on = SCENE_EVENT_ABORT_GAME, .pop = true }),
    [SCENE_WINNER] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_STAGE_INTRO },
        { .on = SCENE_EVENT_OPEN_DIALOGUE, .switch_to = SCENE_DIALOGUE },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_HIGH_SCORES },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING }),
    [SCENE_DIALOGUE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_STAGE_INTRO }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_HIGH_SCORES }),
    [SCENE_HIGH_SCORES] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_BONUS_STORY, .switch_to = SCENE_BONUS_STORY },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_CONTINUE_PROMPT, .switch_to = SCENE_GAME_OVER }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_CONTINUE, .switch_to = SCENE_STAGE_INTRO },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING }),
    [SCENE_BONUS_STORY] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .switch_to = SCENE_OPENING }),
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
