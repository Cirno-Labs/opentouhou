#include "th02/scene.h"

#include "th02/scenes/bonus.h"
#include "th02/scenes/ending.h"
#include "th02/scenes/game_over.h"
#include "th02/scenes/gameplay.h"
#include "th02/scenes/logo.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/options.h"
#include "th02/scenes/pause.h"
#include "th02/scenes/scores.h"
#include "th02/scenes/select.h"
#include "th02/scenes/title.h"

#include "core/base/utils.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = &g_SceneLogo,
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_SCORE_BROWSE] = &g_SceneScoreBrowse,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
};

// Lists every switch and push th02 allows.
static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_LOGO, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_OPENING, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_OPENING, SCENE_SCORE_BROWSE, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_GAMEPLAY, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_SCORE_BROWSE, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_MUSIC_ROOM, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_ENDING, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_NONE, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_SCORE_ENTRY, SCENE_SWITCH },
    { SCENE_SCORE_BROWSE, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_MUSIC_ROOM, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_ENDING, SCENE_SWITCH },
    { SCENE_SCORE_ENTRY, SCENE_GAMEPLAY, SCENE_SWITCH },
    { SCENE_SCORE_ENTRY, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_ENDING, SCENE_SCORE_ENTRY, SCENE_SWITCH },
    { SCENE_GAMEPLAY, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_BONUS, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_GAME_OVER, SCENE_PUSH },
    { SCENE_TITLE, SCENE_OPTIONS, SCENE_PUSH },
    { SCENE_TITLE, SCENE_SELECT, SCENE_PUSH },
};

const SCENE_FLOW g_SceneFlow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_LOGO,
};
