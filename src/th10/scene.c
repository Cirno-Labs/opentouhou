#include "th10/scene.h"

#include "th10/loading.h"
#include "th10/menu.h"
#include "th10/player.h"
#include "th10/scenes/ending.h"
#include "th10/scenes/game_over.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/music_room.h"
#include "th10/scenes/options.h"
#include "th10/scenes/pause.h"
#include "th10/scenes/replays.h"
#include "th10/scenes/scores.h"
#include "th10/scenes/select.h"
#include "th10/scenes/title.h"
#include "th10/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#define M_CALC_PRIORITY 1

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_REPLAYS] = &g_SceneReplays,
    [SCENE_SCORES] = &g_SceneScores,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_REPLAY_SAVE] = &g_SceneReplaySave,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .push = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_REPLAYS, .push = SCENE_REPLAYS },
        { .on = SCENE_EVENT_OPEN_SCORES, .push = SCENE_SCORES },
        { .on = SCENE_EVENT_OPEN_REPLAY_SAVE, .push = SCENE_REPLAY_SAVE },
        // The name entry after a clear, a screen of the original's title
        // in its mode 15.
        { .on = SCENE_EVENT_ENTER_NAME, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAYS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORES] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_TITLE },
        // An Extra clear brings up the title for the name entry.
        { .on = SCENE_EVENT_ENTER_NAME, .switch_to = SCENE_TITLE },
        // A stage 6 clear: the original's GUI update (0x00414900) sets
        // mode 14 120 frames after it.
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        // The original's ending (0x0040b9f0) sets mode 15 as its script
        // ends: the title with the name entry.
        { .on = SCENE_EVENT_ENTER_NAME, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF(
        // The original enters the name over gameplay, in its mode 7.
        { .on = SCENE_EVENT_ENTER_SCORE, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_OPEN_REPLAY_SAVE, .push = SCENE_REPLAY_SAVE }),
    [SCENE_SCORE_ENTRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_RESUME_GAME, .pop = true },
        { .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAY_SAVE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
};

// Names the modes of the main element: the boot, the loading screen, then
// the scenes.
typedef enum {
    M_MODE_BOOT,
    M_MODE_LOADING,
    M_MODE_SCENES,
} M_MODE;

static M_MODE m_Mode;
static CHAIN_ELEM m_Elem;

// Reports failure for a scene that is not ported yet, which leaves the game
// in no scene and quits.
static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    FAIL_IF(m_Scenes[scene] == nullptr, "scene %d is not ported", scene);
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    switch (m_Mode) {
    case M_MODE_BOOT:
        if (!Result_Log(Loading_Register(), LOG_LEVEL_ERROR)) {
            return CHAIN_QUIT;
        }
        m_Mode = M_MODE_LOADING;
        return CHAIN_CONTINUE;
    case M_MODE_LOADING:
        if (!Loading_IsDone()) {
            return CHAIN_CONTINUE;
        }
        m_Mode = M_MODE_SCENES;
        break;
    case M_MODE_SCENES:
        break;
    }
    Menu_BeginCalc();
    // The original leaves a replay, or opens the game over, as the calc
    // after the last life is lost begins.
    if (Scene_IsOpen(SCENE_GAMEPLAY) && g_Player->out_of_lives) {
        if (g_Session->run.in_replay) {
            Scene_Notify(SCENE_EVENT_ABORT_GAME);
        } else if (!Scene_IsOpen(SCENE_GAME_OVER)) {
            Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
        }
    }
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
    m_Mode = M_MODE_BOOT;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, M_CALC_PRIORITY);
}
