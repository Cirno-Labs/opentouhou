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

#include "core/base/utils.h"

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
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_BONUS] = &g_SceneBonus,
};

static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_NONE, SCENE_TITLE, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_TITLE_REPLAYS, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_GAMEPLAY, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_NEXT_STAGE, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_RETRY, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_SCORE_BROWSE, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_SCORE_ENTRY, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_MUSIC_ROOM, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_ENDING, SCENE_KEEP_REPLAY },
    { SCENE_NONE, SCENE_RESET, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_GAMEPLAY, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_SCORE_BROWSE, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_MUSIC_ROOM, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_ENDING, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_TITLE, SCENE_RESET, SCENE_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_NEXT_STAGE, SCENE_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_SCORE_ENTRY, SCENE_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_ENDING, SCENE_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE, SCENE_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_TITLE_REPLAYS, SCENE_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_RETRY, SCENE_DISCARD_REPLAY },
    { SCENE_GAMEPLAY, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_NEXT_STAGE, SCENE_GAMEPLAY, SCENE_KEEP_REPLAY },
    { SCENE_RETRY, SCENE_GAMEPLAY, SCENE_KEEP_REPLAY },
    { SCENE_TITLE_REPLAYS, SCENE_TITLE, SCENE_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_TITLE, SCENE_KEEP_REPLAY },
    { SCENE_SCORE_BROWSE, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_TITLE, SCENE_DISCARD_REPLAY },
    { SCENE_SCORE_ENTRY, SCENE_NONE, SCENE_DISCARD_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_TITLE, SCENE_KEEP_REPLAY },
    { SCENE_MUSIC_ROOM, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_TITLE, SCENE_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_SCORE_ENTRY, SCENE_KEEP_REPLAY },
    { SCENE_ENDING, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_GAMEPLAY, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_TITLE, SCENE_OPTIONS, SCENE_PUSH },
    { SCENE_TITLE, SCENE_SELECT, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_GAME_OVER, SCENE_PUSH },
    { SCENE_GAMEPLAY, SCENE_BONUS, SCENE_PUSH },
    { SCENE_BONUS, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_BONUS, SCENE_GAME_OVER, SCENE_PUSH },
};

// Opens the continue menu at the start of the calc after a death sets the
// flag, so that a stage clear in the frame of the death comes first and its
// bonus is added once the menu closes. The push does nothing while the menu
// is open.
static void M_BeginCalc(void)
{
    if (!g_GameManager->mode.calc_dropped) {
        Buttons_Update(g_Input, g_Settings.shoot_focuses);
        Replay_TakeLiveButtons();
    } else {
        Buttons_Merge(g_Input, g_Settings.shoot_focuses);
    }
    if (g_GameManager->mode.in_continue_menu) {
        Scene_Push(SCENE_GAME_OVER);
    }
}

const SCENE_FLOW g_SceneFlow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_TITLE,
    .begin_calc = M_BeginCalc,
    .end_switch = Buttons_Clear,
    .discard_replay = Replay_Discard,
    .drops_begin_requests = true,
};
