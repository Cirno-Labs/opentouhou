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
#define M_DRAW_PRIORITY 2

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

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

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!g_Session->run.stage_cleared) {
        M_NewGame();
    }
    Session_StartStage();
    gm->mode.pause = GAME_MANAGER_PAUSE_NONE;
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
    MUST(Gui_Register(), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th6_00.rpy"));
    }
    if (!g_Session->run.in_demo && g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    gm->mode.in_continue_menu = false;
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
    if (!gm->mode.in_continue_menu && gm->mode.pause == GAME_MANAGER_PAUSE_NONE
        && !g_Session->run.in_demo && g_Buttons->pressed.menu) {
        gm->mode.pause = GAME_MANAGER_PAUSE_OPENING;
        Scene_Notify(SCENE_EVENT_PAUSE);
        Playfield_ResetArea();
    }
    gm->mode.playing =
        !gm->mode.in_continue_menu && gm->mode.pause == GAME_MANAGER_PAUSE_NONE;
    Playfield_Update();
    if (gm->mode.pause != GAME_MANAGER_PAUSE_NONE
        || gm->mode.in_continue_menu) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    gm->stage_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (gm->mode.pause != GAME_MANAGER_PAUSE_NONE) {
        gm->mode.pause = GAME_MANAGER_PAUSE_OPEN;
    }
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
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &m_GameManager);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

void GameManager_OpenContinueMenu(void)
{
    m_GameManager.mode.in_continue_menu = true;
}

void GameManager_CloseContinueMenu(void)
{
    m_GameManager.mode.in_continue_menu = false;
}

void GameManager_ClosePause(void)
{
    m_GameManager.mode.pause = GAME_MANAGER_PAUSE_NONE;
}

RESULT GameManager_SetReplay(const char *const path)
{
    const size_t size = strlen(path) + 1;
    FAIL_IF(
        size > sizeof(m_GameManager.mode.replay_path),
        "replay path is too long");
    memcpy(m_GameManager.mode.replay_path, path, size);
    return OK;
}

void GameManager_StartDemo(const char *const path, const int32_t fade_frame)
{
    const size_t size = strlen(path) + 1;
    ASSERT(size <= sizeof(m_GameManager.mode.replay_path));
    memcpy(m_GameManager.mode.replay_path, path, size);
    m_GameManager.mode.demo_frames = 0;
    m_GameManager.mode.demo_fade_frame = fade_frame;
}
