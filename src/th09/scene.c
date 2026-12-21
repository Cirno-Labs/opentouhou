#include "th09/scene.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/playfield.h"
#include "th09/scenes/ending.h"
#include "th09/scenes/game_over.h"
#include "th09/scenes/gameplay.h"
#include "th09/scenes/music_room.h"
#include "th09/scenes/options.h"
#include "th09/scenes/pause.h"
#include "th09/scenes/replays.h"
#include "th09/scenes/score_entry.h"
#include "th09/scenes/scores.h"
#include "th09/scenes/select.h"
#include "th09/scenes/title.h"
#include "th09/screen_effect.h"

#include "core/base/log.h"
#include "stg/chain.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_SCORES] = &g_SceneScores,
    [SCENE_REPLAYS] = &g_SceneReplays,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_PAUSE] = &g_ScenePause,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_RESELECT_MATCH, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_OPEN_SCORES, .push = SCENE_SCORES },
        { .on = SCENE_EVENT_SCORE_ENTRY, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_OPEN_REPLAYS, .push = SCENE_REPLAYS },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .push = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_RESTART, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_MATCH_OVER, .push = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_SCORE_ENTRY, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORES] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_REPLAYS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC_ROOM] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_PAUSE] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORE_ENTRY] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_SCORE_ENTRY, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
};

static CHAIN_ELEM m_Elem;

// Reports failure for a scene that is not ported yet, which leaves the game
// in no scene and quits.
static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    FAIL_IF(m_Scenes[scene] == nullptr, "scene %d is not ported", scene);
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

// Reads the three inputs, then applies the switch that the last calc asked
// for.
static CHAIN_STATUS M_Calc(void *const arg)
{
    // Each calc starts unmodulated and unshaken, as the original's
    // App::OnUpdate makes it, so a tint kept past its last stage draw ends
    // with that frame, and a shake that ends among calcs that share a draw
    // leaves no offset behind.
    Anm_ResetColorModulation();
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        Playfield_SetShake(side, (VEC2) {});
    }
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        Buttons_Update(side);
    }
    const SCENE_APPLY_RESULT result = Scene_Apply();
    ScreenEffect_CountFrame();
    switch (result) {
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
    return Chain_AddCalc(&m_Elem, 0);
}
