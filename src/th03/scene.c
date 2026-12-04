#include "th03/scene.h"

#include "th03/scenes/battle.h"
#include "th03/scenes/dialogue.h"
#include "th03/scenes/ending.h"
#include "th03/scenes/game_over.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/opening.h"
#include "th03/scenes/pause.h"
#include "th03/scenes/scores.h"
#include "th03/scenes/selection.h"
#include "th03/scenes/stage_intro.h"
#include "th03/scenes/title.h"
#include "th03/scenes/winner.h"

#include "core/base/utils.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_SELECTION] = &g_SceneSelection,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_STAGE_INTRO] = &g_SceneStageIntro,
    [SCENE_BATTLE] = &g_SceneBattle,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_WINNER] = &g_SceneWinner,
    [SCENE_DIALOGUE] = &g_SceneDialogue,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_SCORES] = &g_SceneScores,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_BONUS] = &g_SceneBonus,
};

// Lists every switch and push th03 allows.
static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_OPENING, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_OPENING, SCENE_SELECTION, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_SELECTION, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_STAGE_INTRO, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_MUSIC_ROOM, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_SCORES, SCENE_SWITCH },
    { SCENE_TITLE, SCENE_NONE, SCENE_SWITCH },
    { SCENE_SELECTION, SCENE_STAGE_INTRO, SCENE_SWITCH },
    { SCENE_SELECTION, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_MUSIC_ROOM, SCENE_TITLE, SCENE_SWITCH },
    { SCENE_STAGE_INTRO, SCENE_BATTLE, SCENE_SWITCH },
    { SCENE_BATTLE, SCENE_WINNER, SCENE_SWITCH },
    { SCENE_BATTLE, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_BATTLE, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_WINNER, SCENE_STAGE_INTRO, SCENE_SWITCH },
    { SCENE_WINNER, SCENE_DIALOGUE, SCENE_SWITCH },
    { SCENE_WINNER, SCENE_ENDING, SCENE_SWITCH },
    { SCENE_WINNER, SCENE_SCORES, SCENE_SWITCH },
    { SCENE_WINNER, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_DIALOGUE, SCENE_STAGE_INTRO, SCENE_SWITCH },
    { SCENE_ENDING, SCENE_SCORES, SCENE_SWITCH },
    { SCENE_SCORES, SCENE_BONUS, SCENE_SWITCH },
    { SCENE_SCORES, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_SCORES, SCENE_GAME_OVER, SCENE_SWITCH },
    { SCENE_GAME_OVER, SCENE_STAGE_INTRO, SCENE_SWITCH },
    { SCENE_GAME_OVER, SCENE_OPENING, SCENE_SWITCH },
    { SCENE_BONUS, SCENE_OPENING, SCENE_SWITCH },
};

const SCENE_FLOW g_SceneFlow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_OPENING,
};
