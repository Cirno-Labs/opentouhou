#include "th01/scenes/bonus.h"

#include "th01/assets.h"
#include "th01/bonus.h"
#include "th01/game_manager.h"
#include "th01/program.h"
#include "th01/stage.h"
#include "th01/vsync_irq.h"

static bool m_Total;

static void M_End(void)
{
    GameManager_EndBonus();
    Scene_Pop();
}

static RESULT M_Begin(const SCENE from)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    const int16_t stage = g_Session.stage_id;
    m_Total = g_Stage.boss != BOSS_NONE;
    const bool done = m_Total
        ? Bonus_BeginTotal(&a->total, stage, g_Tick->raw, g_Tick->host_tick)
        : Bonus_BeginStage(a->bonus, &a->bonus_font, stage, g_Tick->raw);
    if (done) {
        M_End();
    }
    return OK;
}

static void M_Update(void)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    if (g_Tick->reference_edge) {
        VSyncIrq_Edge();
    }
    const bool done = m_Total
        ? Bonus_ResumeTotal(&a->total, g_Tick->raw, g_Tick->host_tick)
        : Bonus_Resume(a->bonus, &a->bonus_font, g_Tick->raw);
    if (done) {
        M_End();
    }
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
};
