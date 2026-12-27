#include "th095/scenes/gameplay.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 6

static GAMEPLAY m_Gameplay;

static CHAIN_ELEM m_LoadElem;
static int32_t m_LoadCalcs;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    FrameTimer_Reset(&m_Gameplay.timer);
    Session_SetTimeLimit(0);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Player->failed) {
        // Holds the play area on its last frame; no result screen opens.
        return CHAIN_STOP;
    }
    if (!Anm_IsPhotoHeld() && Session_CountDownTime()) {
        EnemyPool_RestartPhotoTargets();
    }
    FrameTimer_Tick(&m_Gameplay.timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static void M_End(const SCENE next)
{
    Chain_Remove(&m_LoadElem);
    LaserPool_Remove();
    BulletPool_Remove();
    EnemyPool_Remove();
    Player_Remove();
    PlayerCamera_Remove();
    Stage_Remove();
    Render_SetClearColor(COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
}

static CHAIN_STATUS M_RunLoad(void *const arg)
{
    if (m_LoadCalcs > 0) {
        m_LoadCalcs--;
        return CHAIN_CONTINUE;
    }
    Result_Log(Stage_Register(), LOG_LEVEL_ERROR);
    Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR);
    Result_Log(Player_Register(), LOG_LEVEL_ERROR);
    Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR);
    Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR);
    Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR);
    return CHAIN_REMOVE;
}

RESULT Gameplay_Load(void)
{
    MUST(Stage_Load(g_Session->world));
    MUST(PlayerCamera_Load());
    MUST(Player_Load());
    char path[24];
    const char letter = (char)('a' + g_Session->ecl);
    snprintf(path, sizeof(path), "ecl%d_%c.ecl", g_Session->enemy, letter);
    MUST(EnemyPool_Load(g_Session->enemy, path));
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
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
