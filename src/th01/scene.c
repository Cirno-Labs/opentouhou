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

#include "core/base/utils.h"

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

// Lists every switch and push th01 allows.
static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_LOGO, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_GAMEPLAY, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_NONE, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_ENDING, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_NEXT_STAGE, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_CONTINUE, SCENE_SWITCH },
    { SCENE_NEXT_STAGE, SCENE_GAMEPLAY, SCENE_SWITCH },
    { SCENE_CONTINUE, SCENE_GAMEPLAY, SCENE_SWITCH },
    { SCENE_ENDING, SCENE_SCORE_ENTRY, SCENE_SWITCH },
    { SCENE_SCORE_ENTRY, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_OPTIONS, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_ROUTE_SELECT, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_BONUS, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_GAME_OVER, SCENE_PUSH },
    { SCENE_GAME_OVER, SCENE_SCORE_ENTRY, SCENE_PUSH },
};

const SCENE_FLOW g_SceneFlow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_LOGO,
    .top_only = true,
};
