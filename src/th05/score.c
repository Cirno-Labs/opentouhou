#include "th05/score.h"

#include "th05/high_scores.h"
#include "th05/hud.h"
#include "th05/performance.h"
#include "th05/transition.h"

#include "core/base/assert.h"

#include <string.h>

static const uint16_t m_GrazeRewards[] = { 25, 50, 100, 200, 500 };
static const uint16_t m_Powers[] = { 10000, 1000, 100, 10 };
static SCORE m_Score;
static struct {
    uint32_t delta;
    uint32_t frame_delta;
    uint8_t temporary[8];
    uint8_t record_shown;
    uint8_t extends;
    uint16_t graze_reward;
    bool active;
} m_State;

const SCORE *const g_Score = &m_Score;

static bool M_ConfirmRecord(void)
{
    bool confirmed = m_State.record_shown != 0;
    if (!confirmed) {
        confirmed = true;
        for (size_t i = 8; i-- != 0;) {
            if (m_Score.digits[i] != m_Score.high_score[i]) {
                confirmed = m_Score.digits[i] > m_Score.high_score[i];
                break;
            }
        }
    }
    if (confirmed) {
        memcpy(m_Score.high_score, m_Score.digits, 8);
    }
    return confirmed;
}

RESULT Score_Begin(
    const CHARACTER character, const uint8_t rank, const uint8_t best[8])
{
    ASSERT(!m_State.active);
    ASSERT(character >= 0 && character < CHARACTER_COUNT);
    ASSERT(rank < ARRAY_SIZE(m_GrazeRewards));
    memset(&m_Score, 0, sizeof(m_Score));
    memset(&m_State, 0, sizeof(m_State));
    memcpy(m_Score.best, best, sizeof(m_Score.best));
    m_State.graze_reward = m_GrazeRewards[rank];
    HighScores_LoadTop(character, rank, m_Score.high_score);
    m_State.active = true;
    return OK;
}

void Score_End(void)
{
    memset(&m_Score, 0, sizeof(m_Score));
    memset(&m_State, 0, sizeof(m_State));
}

void Score_Reset(void)
{
    ASSERT(m_State.active);
    bool decided = false;
    bool beaten = false;
    for (size_t i = 7; i != 0; i--) {
        if (!decided && m_Score.best[i] != m_Score.digits[i]) {
            decided = true;
            beaten = m_Score.best[i] < m_Score.digits[i];
        }
        if (beaten) {
            m_Score.best[i] = m_Score.digits[i];
        }
        m_Score.digits[i] = 0;
    }
    m_State.delta = 0;
    m_State.frame_delta = 0;
    m_State.record_shown = 0;
}

void Score_Continue(void)
{
    ASSERT(m_State.active);
    m_Score.digits[0]++;
    Score_Reset();
}

void Score_DisableExtends(void)
{
    ASSERT(m_State.active);
    m_State.extends = 10;
}

void Score_Add(const uint32_t points)
{
    ASSERT(m_State.active);
    m_State.delta += points;
}

void Score_AddGraze(void)
{
    ASSERT(m_State.active);
    m_State.delta += m_State.graze_reward;
}

void Score_UpdateAndDraw(void)
{
    ASSERT(m_State.active);
    if (m_State.delta == 0) {
        return;
    }
    if (m_State.frame_delta > m_State.delta) {
        m_State.frame_delta = (m_State.frame_delta & UINT32_C(0xffff0000))
            | (m_State.delta & UINT32_C(0xffff));
    }
    uint32_t proposed = m_State.delta >> 5;
    if (proposed == 0) {
        proposed = 1;
    } else if (proposed > 6111) {
        proposed = 6111;
    }
    if ((uint16_t)m_State.frame_delta < proposed) {
        m_State.frame_delta =
            (m_State.frame_delta & UINT32_C(0xffff0000)) | proposed;
    }
    uint16_t remaining = (uint16_t)m_State.frame_delta;
    for (size_t i = 0; i < ARRAY_SIZE(m_Powers); i++) {
        m_State.temporary[4 - i] = remaining / m_Powers[i];
        remaining %= m_Powers[i];
    }
    m_State.temporary[0] = (uint8_t)remaining;
    for (size_t i = 0; i < 6; i++) {
        const uint8_t a = m_State.temporary[i];
        const uint8_t b = m_Score.digits[i + 1];
        const uint8_t sum = (uint8_t)(a + b);
        const bool adjust = (sum & 15) > 9 || (a & 15) + (b & 15) > 15;
        const uint16_t adjusted = sum + (adjust ? 0x106 : 0);
        m_Score.digits[i + 1] = adjusted & 15;
        m_Score.digits[i + 2] += adjusted >> 8;
    }
    m_Score.digits[7] += m_State.temporary[6];
    const bool record = M_ConfirmRecord();
    if (m_State.record_shown == 0 && record) {
        m_State.record_shown = 1;
        Transition_ShowPopup(TRANSITION_POPUP_HISCORE);
    }
    m_State.delta -= m_State.frame_delta;
    Hud_DrawScores(m_Score.digits, m_Score.high_score);
}

SCORE_EXTEND_RESULT Score_CheckExtend(const uint16_t extend_point_items)
{
    ASSERT(m_State.active);
    if ((m_State.extends + 1u) * 100u > extend_point_items) {
        return SCORE_EXTEND_NONE;
    }
    Performance_Raise(4);
    m_State.extends++;
    return SCORE_EXTEND_REACHED;
}
