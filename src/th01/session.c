#include "th01/session.h"

#include "core/base/hook.h"

#include <string.h>

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

void Session_Init(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
}

void Session_Begin(const SESSION_BEGIN begin, const SETTINGS *const settings)
{
    const uint32_t frame_rand = m_Session.frame_rand;
    if (begin == SESSION_START) {
        memset(&m_Session, 0, sizeof(m_Session));
    }
    m_Session.settings = *settings;
    m_Session.frame_rand = frame_rand;
    m_Session.exit_rand = frame_rand;
    m_Session.score = 0;
    m_Session.lives = (int16_t)(settings->lives_extra + 2);
    m_Session.bombs = (int16_t)settings->bombs;
    m_Session.pellet_speed = -4;
    m_Session.point_value = 0;
}

uint8_t Session_GetStageGroup(void)
{
    return m_Session.stage_id < 5
        ? 0
        : (uint8_t)((m_Session.stage_id / 5) * 2 - 1 + m_Session.route);
}

void Session_Store(
    const uint32_t score, const int16_t bombs, const int16_t pellet_speed)
{
    m_Session.score = score;
    m_Session.bombs = bombs;
    m_Session.pellet_speed = pellet_speed;
}

void Session_CountContinue(void)
{
    m_Session.continues_total =
        (int32_t)((uint32_t)m_Session.continues_total + 1);
    const int16_t group = m_Session.stage_id / 5;
    m_Session.continues_per_group[group]++;
}

void Session_StoreResidentLives(void)
{
    m_Session.resident_lives = (int8_t)m_Session.lives;
}

void Session_ResetResidentLives(void)
{
    m_Session.resident_lives = (int8_t)(m_Session.settings.lives_extra + 2);
}

void Session_Restart(const int16_t pellet_speed)
{
    m_Session.point_value = 0;
    m_Session.pellet_speed = pellet_speed;
    m_Session.lives = m_Session.resident_lives;
}

void Session_ClearHistory(void)
{
    m_Session.score = 0;
    m_Session.highest_score = 0;
    m_Session.continues_total = 0;
    memset(
        m_Session.continues_per_group, 0,
        sizeof(m_Session.continues_per_group));
}

void Session_ClearProgress(void)
{
    m_Session.ending = SESSION_END_NONE;
    m_Session.stage_id = 0;
}

void Session_Continue(const uint32_t score)
{
    Session_CountContinue();
    Session_RaiseHighest(score);
    m_Session.score = 0;
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_ChooseRoute(const uint8_t route)
{
    m_Session.route = route;
}

void Session_Reseed(const uint32_t seed)
{
    m_Session.frame_rand = seed;
}

void Session_AdvanceFrame(void)
{
    m_Session.frame_rand++;
}

void Session_KeepExitRand(void)
{
    m_Session.exit_rand = m_Session.frame_rand;
}

void Session_AdvanceStage(void)
{
    m_Session.stage_id++;
}

void Session_LoseLife(void)
{
    m_Session.lives--;
}

void Session_AddLife(void)
{
    m_Session.lives++;
}

void Session_RaiseHighest(const uint32_t score)
{
    if (score > m_Session.highest_score) {
        m_Session.highest_score = score;
    }
}

void Session_RaiseHighScore(const uint32_t score)
{
    if (score > m_Session.high_score) {
        m_Session.high_score = score;
    }
}

void Session_SetTableHighScore(const uint32_t score)
{
    m_Session.table_high_score = score;
}

void Session_ShowTableHighScore(void)
{
    m_Session.high_score = m_Session.table_high_score;
}

void Session_RaisePointValue(void)
{
    uint16_t *const value = &m_Session.point_value;
    if (*value < 59999) {
        *value = (uint16_t)(*value + (*value < 10000 ? 1000 : 10000));
    }
    if (*value >= 60000) {
        *value = 65530;
    }
}

void Session_ClearPointValue(void)
{
    m_Session.point_value = 0;
}

void Session_FinishStory(void)
{
    m_Session.ending = m_Session.route == SESSION_ROUTE_MAKAI
        ? SESSION_END_MAKAI
        : SESSION_END_JIGOKU;
}

void Session_StoreStageBonus(const int32_t stage, const int32_t bonus)
{
    m_Session.bonus_per_stage[stage] = bonus;
}

void Session_StoreGroupContinues(const int32_t group)
{
    m_Session.continues_per_group[group] = (uint16_t)m_Session.continues_total;
}
