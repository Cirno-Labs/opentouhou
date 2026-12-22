#include "th06/scenes/gameplay.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/bullet_pool.h"
#include "th06/buttons.h"
#include "th06/effect_pool.h"
#include "th06/enemy.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/item_pool.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/base/assert.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 4

// Holds what a run keeps from stage to stage.
static struct {
    int32_t demo_frames;
    int32_t demo_fade_frame; // the calc on which the demo fades out
    char replay_path[0x200];
} m_Gameplay;

static void M_NewGame(void)
{
    Playfield_ResetArea();
    Session_StartGame();
    Progress_LoadGameProgress();
    Session_ResetRank();
}

// Runs the player in its slot of the update chain, and applies what it
// asks of the bullets and items between its two steps.
static CHAIN_STATUS M_CalcPlayer(void *const arg)
{
    const PLAYER_RESULT result = Player_UpdateState();
    if (result.out_of_lives) {
        Session_SetOutOfLives(true);
    }
    if (result.drop_items) {
        ItemPool_DropDeathItems(result.drop_pos, result.last_life);
    }
    if (result.clear_bullets) {
        BulletPool_ClearAll();
    }
    Player_UpdateMove();
    return CHAIN_CONTINUE;
}

// Runs the items and the bullets in the bullets' slot of the update
// chain, clearing the bullets whenever the items ask for it.
static CHAIN_STATUS M_CalcBullets(void *const arg)
{
    if (GameTime_IsFrozen()) {
        return CHAIN_CONTINUE;
    }
    while (ItemPool_Update().clear_bullets) {
        const BULLET_DROPS drops = BulletPool_ClearAllToItems();
        ItemPool_SpawnDrops(drops.drops, drops.count);
    }
    const BULLET_DROPS drops = BulletPool_Update();
    ItemPool_SpawnDrops(drops.drops, drops.count);
    return CHAIN_CONTINUE;
}

// Draws the items between the lasers and the bullets.
static CHAIN_STATUS M_DrawBullets(void *const arg)
{
    BulletPool_DrawLasers();
    ItemPool_Draw();
    BulletPool_DrawBullets();
    return CHAIN_CONTINUE;
}

// Goes on from a stage whose dialogue ended: shows the whole score, then
// enters the score in practice and after Extra, plays the next stage, or
// ends the replay or the game.
static void M_LeaveStage(void)
{
    Session_ShowScore();
    if (g_Session->run.in_practice) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else if (
        g_Session->run.stage < STAGE_5
        || (g_Session->run.difficulty != DIFFICULTY_EASY
            && g_Session->run.stage == STAGE_5)) {
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    } else if (g_Session->run.in_replay) {
        Scene_Notify(SCENE_EVENT_REPLAY_END);
    } else if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
        Session_MarkCleared();
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else {
        Scene_Notify(SCENE_EVENT_GAME_CLEAR);
    }
}

// Runs the interface in its slot of the update chain, and opens the stage
// clear bonus and ends the stage as the dialogue asks.
static CHAIN_STATUS M_CalcGui(void *const arg)
{
    const GUI_RESULT result = Gui_Update();
    if (result.stage_cleared) {
        Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
    }
    if (result.stage_ended) {
        M_LeaveStage();
    }
    return CHAIN_CONTINUE;
}

// Starts the stage: a new game unless the stage before was cleared, the
// replay to play or the one to record, and the stage's modules.
static RESULT M_StartStage(void)
{
    if (!g_Session->run.stage_cleared) {
        M_NewGame();
    }
    Session_StartStage();
    Progress_MarkStageReached();
    bool replay_failed = false;
    if (g_Session->run.in_replay) {
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, m_Gameplay.replay_path),
            LOG_LEVEL_ERROR);
        Session_ResumeReplay();
    }
    Random_ResetGenerated();
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(Player_Register(M_CalcPlayer), "player");
    MUST(BulletPool_Register(M_CalcBullets, M_DrawBullets), "bullets");
    ItemPool_Reset();
    MUST(EnemyPool_Register(), "enemies");
    MUST(EnemyPool_Load(), "enemy scripts");
    MUST(EffectPool_Register(), "effects");
    MUST(Gui_Register(M_CalcGui), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th6_00.rpy"));
    }
    if (!g_Session->run.in_demo && g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    Session_SetOutOfLives(false);
    Session_SetPlaying(true);
    if (!g_Session->run.stage_cleared) {
        Saves_ResetFrames();
    }
    GameTime_Freeze(false);
    Session_PrepareStage();
    if (replay_failed) {
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
    }
    return OK;
}

// Ends the stage: removes its modules and ends the replay stage.
static void M_EndStage(void)
{
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
    Stage_Remove();
    BulletPool_Remove();
    Player_Remove();
    EnemyPool_Remove();
    EnemyPool_Free();
    EffectPool_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    Replay_EndStage();
    Session_SetPlaying(false);
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Session->run.in_demo) {
        if (Buttons_IsPressed(BUTTONS_MASK_any)) {
            Scene_Notify(SCENE_EVENT_DONE);
        }
        m_Gameplay.demo_frames++;
        if (m_Gameplay.demo_frames == m_Gameplay.demo_fade_frame) {
            ScreenEffect_FadeOut(120, 0);
        }
        if (m_Gameplay.demo_frames >= m_Gameplay.demo_fade_frame + 120) {
            Scene_Notify(SCENE_EVENT_DONE);
        }
    }
    if (!g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE)
        && !g_Session->run.in_demo && g_Buttons->pressed.menu) {
        Scene_Notify(SCENE_EVENT_PAUSE);
        Playfield_ResetArea();
        Gui_RedrawHud();
    }
    Session_SetPlaying(
        !g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE));
    Playfield_Update();
    if (Scene_IsOpen(SCENE_PAUSE) || g_Session->run.out_of_lives) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    Session_SetStageFrames(g_Session->run.stage_frames + 1);
    return CHAIN_CONTINUE;
}

// Writes the session and the replay or demo up for the run that start
// describes.
static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    if (start->kind == SCENE_EVENT_START_GAME) {
        return;
    }
    const size_t size = strlen(start->replay_path) + 1;
    ASSERT(size <= sizeof(m_Gameplay.replay_path));
    memcpy(m_Gameplay.replay_path, start->replay_path, size);
    if (start->kind == SCENE_EVENT_START_DEMO) {
        m_Gameplay.demo_frames = 0;
        m_Gameplay.demo_fade_frame = start->demo_fade_frame;
    }
}

static RESULT M_Init(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    if (g_SceneStack->payload != nullptr) {
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        M_Start(g_SceneStack->payload);
    }
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    Session_SetStageFrames(0);
    MUST(M_StartStage());
    Ascii_Reset();
    return OK;
}

static void M_End(const SCENE to)
{
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    M_EndStage();
    Ascii_Reset();
    if (to == SCENE_TITLE) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
