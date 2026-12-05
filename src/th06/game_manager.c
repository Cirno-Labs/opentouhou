#include "th06/game_manager.h"

#include "th06/anm.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/item.h"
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

static GAME_MANAGER m_GameManager;

const GAME_MANAGER *const g_GameManager = &m_GameManager;

#define M_CALC_PRIORITY 4

static CHAIN_ELEM m_CalcElem;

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
        Item_DropDeathItems(result.drop_pos, result.last_life);
    }
    if (result.clear_bullets) {
        Bullet_ClearAll();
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
    while (Item_Update().clear_bullets) {
        const BULLET_DROPS drops = Bullet_ClearAllToItems();
        Item_SpawnDrops(drops.drops, drops.count);
    }
    const BULLET_DROPS drops = Bullet_Update();
    Item_SpawnDrops(drops.drops, drops.count);
    return CHAIN_CONTINUE;
}

// Draws the items between the lasers and the bullets.
static CHAIN_STATUS M_DrawBullets(void *const arg)
{
    Bullet_DrawLasers();
    Item_Draw();
    Bullet_DrawBullets();
    return CHAIN_CONTINUE;
}

// Goes on from a stage whose dialogue ended: shows the whole score, then
// enters the score in practice and after Extra, plays the next stage, or
// ends the replay or the game.
static void M_EndStage(void)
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
        M_EndStage();
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!g_Session->run.stage_cleared) {
        M_NewGame();
    }
    Session_StartStage();
    Progress_MarkStageReached();
    bool replay_failed = false;
    if (g_Session->run.in_replay) {
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, gm->mode.replay_path),
            LOG_LEVEL_ERROR);
        Session_ResumeReplay();
    }
    Random_ResetGenerated();
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(Player_Register(M_CalcPlayer), "player");
    MUST(Bullet_Register(M_CalcBullets, M_DrawBullets), "bullets");
    Item_Reset();
    MUST(Enemy_Register(), "enemies");
    MUST(Enemy_Load(), "enemy scripts");
    MUST(Effect_Register(), "effects");
    MUST(Gui_Register(M_CalcGui), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th6_00.rpy"));
    }
    if (!g_Session->run.in_demo && g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    Session_SetOutOfLives(false);
    gm->mode.playing = true;
    if (!g_Session->run.stage_cleared) {
        Saves_ResetFrames();
    }
    GameTime_Freeze(false);
    Session_OpenStage();
    if (replay_failed) {
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
    }
    return OK;
}

static void M_Deleted(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!g_Session->run.in_demo) {
        Sound_StopMusic();
    }
    Stage_Remove();
    Bullet_Remove();
    Player_Remove();
    Enemy_Remove();
    Enemy_Free();
    Effect_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    Replay_EndStage();
    gm->mode.playing = false;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (g_Session->run.in_demo) {
        if (Buttons_Pressed(BUTTONS_MASK_any)) {
            Scene_Notify(SCENE_EVENT_DONE);
        }
        gm->mode.demo_frames++;
        if (gm->mode.demo_frames == gm->mode.demo_fade_frame) {
            ScreenEffect_FadeOut(120, 0);
        }
        if (gm->mode.demo_frames >= gm->mode.demo_fade_frame + 120) {
            Scene_Notify(SCENE_EVENT_DONE);
        }
    }
    if (!g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE)
        && !g_Session->run.in_demo && g_Buttons->pressed.menu) {
        Scene_Notify(SCENE_EVENT_PAUSE);
        Playfield_ResetArea();
    }
    gm->mode.playing =
        !g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE);
    Playfield_Update();
    if (Scene_IsOpen(SCENE_PAUSE) || g_Session->run.out_of_lives) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    gm->stage_frames++;
    return CHAIN_CONTINUE;
}

void GameManager_Reset(void)
{
    memset(&m_GameManager, 0, sizeof(m_GameManager));
    GameTime_Freeze(false);
    Playfield_Reset();
}

RESULT GameManager_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Calc, &m_GameManager);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    m_GameManager.stage_frames = 0;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void GameManager_SetReplay(const char *const path)
{
    const size_t size = strlen(path) + 1;
    ASSERT(size <= sizeof(m_GameManager.mode.replay_path));
    memcpy(m_GameManager.mode.replay_path, path, size);
}

void GameManager_StartDemo(const char *const path, const int32_t fade_frame)
{
    const size_t size = strlen(path) + 1;
    ASSERT(size <= sizeof(m_GameManager.mode.replay_path));
    memcpy(m_GameManager.mode.replay_path, path, size);
    m_GameManager.mode.demo_frames = 0;
    m_GameManager.mode.demo_fade_frame = fade_frame;
}
