#include "th01/stage_timer.h"

#include "th01/audio.h"
#include "th01/display/text.h"
#include "th01/hud.h"
#include "th01/pellet_pool.h"
#include "th01/session.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/random.h"

#include <string.h>

static STAGE_TIMER m_Timer;

const STAGE_TIMER *const g_StageTimer = &m_Timer;

static bool M_Continue(void)
{
    if (m_Timer.phase == STAGE_TIMER_WAIT_HURRY) {
        if (!Wait_DelayReady(27)) {
            return false;
        }
        Hud_PutMessage(g_Strings[STRING_HUD_HURRY_UP]);
        m_Timer.phase = STAGE_TIMER_WAIT_UP;
    }
    if (!Wait_DelayReady(27)) {
        return false;
    }
    Text_Clear(TEXT_TRANSPARENT);
    m_Timer.phase = STAGE_TIMER_IDLE;
    return true;
}

static void M_Rain(void)
{
    m_Timer.frames_since_hurry++;
    m_Timer.hurry_cycle++;
    const uint16_t frames = m_Timer.frames_since_hurry;
    const uint8_t frequency = frames < 200 //
        ? 5
        : frames < 300 //
            ? 4
            : frames < 400 //
                ? 3
                : frames < 500 //
                    ? 2
                    : 1;
    if (m_Timer.hurry_cycle % frequency != 0) {
        return;
    }
    for (uint32_t i = 0; i <= (uint32_t)g_Session->settings.difficulty; i++) {
        const int16_t left = (int16_t)(Random_U15() % 640);
        PelletPool_AddGroup(
            g_Session->settings.difficulty, left, 64, PELLET_GROUP_RANDOM_WIDE,
            48);
    }
}

static void M_InitFor(const int16_t stage_id, const int16_t route)
{
    static const uint16_t times[35] = {
        1000, 1000, 1000, 1000, 2000, 1200, 1200, 1200, 1200, 3000, 1400, 1400,
        1400, 1400, 4000, 1600, 1600, 1600, 600,  6000, 1200, 1200, 1200, 1200,
        2000, 1400, 1400, 1400, 1400, 4000, 1600, 1800, 1800, 1600, 8000,
    };
    ASSERT(
        stage_id >= 0 && stage_id < 20 && route >= SESSION_ROUTE_MAKAI
        && route <= SESSION_ROUTE_JIGOKU);
    ASSERT(m_Timer.phase == STAGE_TIMER_IDLE);
    m_Timer.time = times[stage_id < 5 ? stage_id : route * 15 + stage_id];
    Hook_Call(STAGE_TIMER_EVENT_START, &m_Timer.time);
    m_Timer.frames_since_hurry = 0;
}

void StageTimer_Init(void)
{
    memset(&m_Timer, 0, sizeof(m_Timer));
}

void StageTimer_Redraw(
    const bool first_stage, const bool timer_initialized, const int16_t route,
    const int16_t bombs, const uint32_t score, const int16_t combo)
{
    Hud_PutMask();
    if (!timer_initialized) {
        M_InitFor(g_Session->stage_id, route);
    }
    Hud_Redraw(first_stage, bombs, m_Timer.time, score, combo);
}

bool StageTimer_TickAndPut(void)
{
    if (m_Timer.phase != STAGE_TIMER_IDLE) {
        return M_Continue();
    }
    if (m_Timer.time == 0) {
        M_Rain();
        return true;
    }
    m_Timer.time = (uint16_t)(m_Timer.time - 2);
    Hud_PutTimer(m_Timer.time);
    if (m_Timer.time == 0) {
        PelletPool_SpeedRaise(2);
        Audio_PlayEffect(AUDIO_EFFECT_TIME_UP);
        Hud_PutMessage(g_Strings[STRING_HUD_HURRY]);
        m_Timer.phase = STAGE_TIMER_WAIT_HURRY;
        return M_Continue();
    }
    return true;
}

void StageTimer_ExtendAndPut(void)
{
    ASSERT(m_Timer.phase == STAGE_TIMER_IDLE);
    m_Timer.time = (uint16_t)(m_Timer.time + (m_Timer.time != 0 ? 200 : 1000));
    Hud_PutTimer(m_Timer.time);
    m_Timer.frames_since_hurry = 0;
}
