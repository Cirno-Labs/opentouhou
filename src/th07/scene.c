#include "th07/scene.h"

#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/replay.h"
#include "th07/scenes/bonus.h"
#include "th07/scenes/ending.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/gameplay.h"
#include "th07/scenes/music_room.h"
#include "th07/scenes/options.h"
#include "th07/scenes/pause.h"
#include "th07/scenes/scores.h"
#include "th07/scenes/select.h"
#include "th07/scenes/title.h"
#include "th07/settings.h"

#include "stg/chain.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_TITLE_REPLAYS] = &g_SceneTitleReplays,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_NEXT_STAGE] = &g_SceneGameplayAgain,
    [SCENE_RETRY] = &g_SceneGameplayAgain,
    [SCENE_SCORE_BROWSE] = &g_SceneScoreBrowse,
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OPEN_SCORES, .switch_to = SCENE_SCORE_BROWSE },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .switch_to = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_NEXT_STAGE },
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_RETRY },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_REPLAY_END, .switch_to = SCENE_TITLE_REPLAYS },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_NEXT_STAGE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY }),
    [SCENE_SCORE_BROWSE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_SCORE_ENTRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_TITLE_REPLAYS] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_REPLAY_END, .switch_to = SCENE_TITLE }),
    [SCENE_MUSIC_ROOM] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_RETRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_BONUS] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER }),
};

static CHAIN_ELEM m_Elem;
static bool m_Started;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    m_Started = true;
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

// Merges the buttons of a dropped calc into the next one. Opens the
// continue menu at the start of the calc after a death sets the flag, so
// that a stage clear in the frame of the death comes first and its bonus is
// added once the menu closes. The notify does nothing while the menu is
// open. Then applies the switch that the last calc asked for.
static CHAIN_STATUS M_Calc(void *const arg)
{
    if (!g_GameManager->mode.calc_dropped) {
        Buttons_Update(g_Settings->shoot_focuses);
        Replay_TakeLiveButtons();
    } else {
        Buttons_Merge(g_Settings->shoot_focuses);
    }
    if (g_GameManager->mode.in_continue_menu) {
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
    Scene_Init(&g_SceneFlow);
    m_Started = false;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 0);
}

bool Scene_IsStarted(void)
{
    return m_Started;
}
