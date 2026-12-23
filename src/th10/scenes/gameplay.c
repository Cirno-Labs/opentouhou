#include "th10/scenes/gameplay.h"

#include "th10/bomb.h"
#include "th10/buttons.h"
#include "th10/effect_pool.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/hint.h"
#include "th10/item_pool.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/replay.h"
#include "th10/scene.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/stage.h"

#include "core/base/assert.h"
#include "core/base/log.h"

#include <string.h>

#define M_CALC_PRIORITY 10

// The calc from which faith drains, outside bosses.
#define M_FAITH_DECAY_FRAME 90
// The calc from which the pause opens.
#define M_PAUSE_FRAME 30

static GAMEPLAY m_Gameplay;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

// Sets up the counters of a new game: Extra plays on its difficulty, and
// the best entry of the shot's list on that difficulty is the high score.
// Outside replays, counts the play in the shot's record.
static void M_NewGame(void)
{
    if (g_Session->run.stage == STAGE_EXTRA) {
        Session_SetDifficulty(DIFFICULTY_EXTRA);
    }
    const int32_t character = g_Session->run.character;
    const int32_t shot_type = g_Session->run.shot_type;
    const SCORE_RECORD *const record = Progress_GetRecord(character, shot_type);
    const HIGH_SCORE *const best =
        &record->high_scores[g_Session->run.difficulty][0];
    Session_StartGame(best->score, best->continues);
    if (!g_Session->run.in_replay) {
        Progress_CountPlay(character, shot_type);
    }
}

// Loads the stage in its loading order: the game's counters, the replay's
// recording or playback, the background, the effects, the bomb, the player,
// the items, the interface and its popups, then stops the title's music.
static RESULT M_StartStage(void)
{
    GameTime_Resume();
    M_NewGame();
    Session_StartStage();
    if (g_Session->run.in_replay) {
        MUST(Replay_Register(REPLAY_PLAY, m_Gameplay.replay_path), "replay");
    } else {
        MUST(Replay_Register(REPLAY_RECORD, nullptr), "replay");
    }
    MUST(Stage_Load(g_Session->run.stage), "stage background");
    MUST(Stage_Register(), "stage background");
    MUST(EffectPool_Register(), "effects");
    MUST(Bomb_Register(), "bomb");
    MUST(Player_Register(), "player");
    MUST(ItemPool_Register(), "items");
    MUST(Gui_Register(), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    MUST(Gui_RegisterPopups(), "score popups");
    MUST(Hint_Register(), "hints");
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
    FrameTimer_Reset(&m_Gameplay.timer);
    return OK;
}

// Runs the stage's first calc: starts the stage's inputs and the stage's
// song.
static void M_StartFirstCalc(void)
{
    Replay_StartStage();
    if (g_Session->run.in_demo) {
        return;
    }
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Sound_PlayMusic(route->music_paths[0]);
    Progress_MarkBgmHeard(route->bgm[0]);
}

static CHAIN_STATUS M_Update(void)
{
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.in_demo
        && m_Gameplay.timer.current >= M_PAUSE_FRAME
        && Buttons_IsPressed(BUTTONS_MASK_menu)) {
        Scene_Notify(SCENE_EVENT_PAUSE);
    }
    if (Scene_IsOpen(SCENE_PAUSE)) {
        return CHAIN_STOP;
    }
    if (m_Gameplay.timer.current == 0) {
        M_StartFirstCalc();
    }
    if (g_Session->run.in_replay && Replay_HasPlayedStage()) {
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    if (!g_Session->run.in_replay) {
        Progress_CountPlayFrame(
            g_Session->run.character, g_Session->run.shot_type);
    }
    const float speed = GameTime_GetSpeed();
    if (m_Gameplay.timer.current >= M_FAITH_DECAY_FRAME) {
        Session_DecayFaith(speed);
    }
    FrameTimer_Tick(&m_Gameplay.timer, speed);
    return CHAIN_CONTINUE;
}

// Writes the session up for the run that start describes. Fails for a
// demo, which is not played yet.
static RESULT M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    FAIL_IF(start->kind == SCENE_EVENT_START_DEMO, "demos are not played yet");
    const bool replay = start->kind == SCENE_EVENT_START_REPLAY;
    Session_SetReplay(replay);
    Session_SetDemo(false);
    Session_SetStage(start->stage);
    const size_t size = strlen(start->replay_path) + 1;
    ASSERT(size <= sizeof(m_Gameplay.replay_path));
    memcpy(m_Gameplay.replay_path, start->replay_path, size);
    return OK;
}

static void M_Remove(void)
{
    Hint_Remove();
    Gui_RemovePopups();
    Gui_RemoveDraw();
    Gui_Remove();
    ItemPool_Remove();
    Player_Remove();
    Bomb_Remove();
    Stage_Remove();
    Replay_Discard();
}

static RESULT M_Begin(const SCENE from)
{
    ASSERT(g_SceneStack->payload != nullptr);
    ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
    m_Gameplay.start = *(const SCENE_EVENT_START_ARGS *)g_SceneStack->payload;
    MUST(M_Start(&m_Gameplay.start));
    const RESULT started = M_StartStage();
    if (!IS_OK(started)) {
        M_Remove();
    }
    return started;
}

static void M_End(const SCENE to)
{
    M_Remove();
    Sound_StopMusic();
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
