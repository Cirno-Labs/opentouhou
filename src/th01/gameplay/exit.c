#include "th01/boss.h"
#include "th01/extend.h"
#include "th01/gameplay/private.h"
#include "th01/miss.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/sound.h"
#include "th01/stage.h"
#include "th01/video.h"
#include "th01/vsync_irq.h"

typedef enum {
    GP_EXIT_WAIT,
    GP_EXIT_MISS,
    GP_EXIT_BONUS,
} GAMEPLAY_EXIT_PHASE;

static GAMEPLAY_EXIT_PHASE m_ExitPhase;

void GameplayExit_Begin(void)
{
    VSyncIrq_BeginWait(&g_GameManager.wait);
    g_GameManager.sequence = GAMEPLAY_SEQUENCE_EXIT;
    m_ExitPhase = GP_EXIT_WAIT;
}

bool GameplayExit_Step(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    switch (m_ExitPhase) {
    case GP_EXIT_WAIT:
        if (!VSyncIrq_WaitReady(&g_GameManager.wait)) {
            return false;
        }
        Video_SetScroll(0);
        g_Session.exit_rand = g_Session.frame_rand;
        Boss_ClearTestDamage();
        Player_SetBombFrame(200);
        if (g_Stage.cleared) {
            g_Stage.cleared = false;
            Player_ClearHit();
            if (g_Stage.boss != BOSS_NONE) {
                g_GameManager.wait_for_shot = true;
                g_Stage.first_stage = true;
            }
            g_Session.stage_id++;
            m_ExitPhase = GP_EXIT_BONUS;
            Scene_Push(SCENE_BONUS);
            return false;
        }
        if (g_Session.lives <= 0) {
            Scene_Push(SCENE_GAME_OVER);
            return false;
        }
        Sound_Effect(SOUND_EFFECT_MISS);
        g_Session.lives--;
        Extend_SyncResidentLives(g_Session.lives);
        Miss_Begin(&g_GameplayAssets->miko, GameManager_StageSprites());
        m_ExitPhase = GP_EXIT_MISS;
        return true;
    case GP_EXIT_MISS:
        if (!Miss_Resume(
                &g_GameplayAssets->miko, GameManager_StageSprites(), 1)) {
            return false;
        }
        Player_ClearHit();
        Player_GrantInvincibility(150);
        GameplayLife_Begin();
        return true;
    case GP_EXIT_BONUS:
        GameplayEnd_BeginNextStage();
        return true;
    }
    return true;
}
