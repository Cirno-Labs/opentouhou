#include "th095/scenes/gameplay.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/buttons.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/gui.h"
#include "th095/item_pool.h"
#include "th095/laser_pool.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/replay.h"
#include "th095/result_menu.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/spell_card.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 6
// The steps after the scene's last photo, by Aya's frames since it: the
// original's timings for when its photos are done.
#define M_PHOTOS_DONE_CLEAR_ENEMIES 4
#define M_PHOTOS_DONE_CLEAR_BULLETS 15
#define M_PHOTOS_DONE_END 30

static GAMEPLAY m_Gameplay;

static CHAIN_ELEM m_LoadElem;
static int32_t m_LoadCalcs;
static bool m_Loaded; // the load's elements run

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    FrameTimer_Reset(&m_Gameplay.timer);
    if (from == SCENE_GAMEPLAY) {
        // A retry's load ends in the calc that it begins.
        MUST(Gameplay_Load());
        m_LoadCalcs = 0;
    } else {
        // The scene starts on black, over the clear colour that the stage
        // set while it loaded.
        Render_SetClearColor(COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
    }
    return OK;
}

// Runs the steps after the scene's last photo, in Aya's calc: the enemies
// other than the photo targets go and the targets restart on their photo
// limit subroutines, then the bullets and lasers clear, then the scene
// ends.
static void M_FinishPhotos(const int32_t frame)
{
    switch (frame) {
    case M_PHOTOS_DONE_CLEAR_ENEMIES:
        EnemyPool_ClearNonTargets();
        EnemyPool_RestartPhotoTargets(ECL_SLOT_PHOTO_LIMIT);
        break;
    case M_PHOTOS_DONE_CLEAR_BULLETS:
        BulletPool_FadeAll();
        LaserPool_CancelAll();
        break;
    case M_PHOTOS_DONE_END:
        m_Gameplay.photos_done = true;
        break;
    default:
        break;
    }
}

// Opens the pause menu on the menu button, the failed menu once Aya's hit
// has failed the scene, or the result screen once its photos are done.
static void M_BeginCalc(void)
{
    if (!m_Loaded || Scene_IsOpen(SCENE_PAUSE) || Scene_IsOpen(SCENE_RESULT)) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_menu)) {
        Scene_Notify(SCENE_EVENT_PAUSE);
    } else if (g_Player->failed) {
        Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    } else if (m_Gameplay.photos_done) {
        Scene_Notify(SCENE_EVENT_SCENE_CLEARED);
    }
}

static CHAIN_STATUS M_Update(void)
{
    const bool menu = Scene_IsOpen(SCENE_PAUSE) || Scene_IsOpen(SCENE_RESULT);
    if (menu || g_Player->failed || m_Gameplay.photos_done) {
        // Once the photos are done, the album's prints keep moving,
        // except while a failed scene waits for its menu.
        const bool failed_waits = g_Player->failed && !menu;
        if (m_Gameplay.photos_done && !failed_waits) {
            PhotoPrint_StepAlbum();
        }
        return CHAIN_STOP;
    }
    if (Session_CountDownTime()) {
        EnemyPool_RestartPhotoTargets(ECL_SLOT_TIMEOUT);
    }
    FrameTimer_Tick(&m_Gameplay.timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static void M_End(const SCENE next)
{
    Chain_Remove(&m_LoadElem);
    m_Loaded = false;
    Replay_Discard();
    // A retry plays the same replay again.
    if (next != SCENE_GAMEPLAY) {
        Replay_Select(nullptr);
    }
    ResultMenu_Remove();
    ItemPool_Remove();
    LaserPool_Remove();
    BulletPool_Remove();
    EnemyPool_Remove();
    SpellCard_Remove();
    Player_Remove();
    PlayerCamera_Remove();
    PhotoPrint_Remove();
    Gui_Remove();
    Stage_Remove();
    // A restarted run keeps the stage's clear colour and its music.
    if (!g_Session->restarted) {
        Render_SetClearColor(COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
        Sound_StopMusic();
    }
}

static CHAIN_STATUS M_RunLoad(void *const arg)
{
    if (m_LoadCalcs > 0) {
        m_LoadCalcs--;
        return CHAIN_CONTINUE;
    }
    Result_Log(Replay_StartInputs(), LOG_LEVEL_ERROR);
    Result_Log(Stage_Register(), LOG_LEVEL_ERROR);
    Result_Log(Gui_Register(), LOG_LEVEL_ERROR);
    Result_Log(PhotoPrint_Register(), LOG_LEVEL_ERROR);
    Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR);
    Result_Log(Player_Register(M_FinishPhotos), LOG_LEVEL_ERROR);
    Result_Log(SpellCard_Register(), LOG_LEVEL_ERROR);
    Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR);
    Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR);
    Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR);
    Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR);
    if (!g_Session->restarted) {
        Sound_PlayMusic(Session_GetMusicPath());
    }
    Session_SetRestarted(false);
    m_Loaded = true;
    return CHAIN_REMOVE;
}

RESULT Gameplay_Load(void)
{
    Session_StartScene();
    MUST(Replay_Register());
    MUST(Stage_Load(g_Session->world));
    MUST(Gui_Load());
    MUST(PlayerCamera_Load());
    MUST(Player_Load());
    char path[24];
    const char letter = (char)('a' + g_Session->ecl);
    snprintf(path, sizeof(path), "ecl%d_%c.ecl", g_Session->enemy, letter);
    MUST(EnemyPool_Load(g_Session->enemy, path));
    MUST(ResultMenu_Load());
    // The load makes one texture of the files that it reads each calc,
    // the stage's and then the enemies', and ends in the calc after.
    const int32_t stage = Anm_GetFile(STAGE_ANM_SLOT)->texture_count;
    const int32_t enemy = Anm_GetFile(ENEMY_POOL_ANM_SLOT)->texture_count;
    m_LoadCalcs = stage + enemy + 1;
    Chain_InitElem(&m_LoadElem, M_RunLoad, nullptr);
    return Chain_AddCalc(&m_LoadElem, M_CALC_PRIORITY);
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .begin_calc = M_BeginCalc,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
