#include "th01/scenes/bonus.h"

#include "th01/assets/state.h"
#include "th01/session.h"
#include "th01/stage.h"
#include "th01/stage_bonus.h"
#include "th01/wait.h"

static bool m_Total;

static RESULT M_Begin(const SCENE from)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    const int16_t stage = g_Session->stage_id;
    m_Total = g_Stage->boss != BOSS_NONE;
    const uint64_t tick = Wait_HostTicks();
    const bool done = m_Total
        ? StageBonus_BeginTotal(&a->total, stage, g_InputSample, tick)
        : StageBonus_Begin(a->bonus, &a->bonus_font, stage, g_InputSample);
    if (done) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    return OK;
}

static void M_Update(void)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    const bool done = m_Total
        ? StageBonus_ResumeTotal(&a->total, g_InputSample, Wait_HostTicks())
        : StageBonus_Resume(a->bonus, &a->bonus_font, g_InputSample);
    if (done) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
};
