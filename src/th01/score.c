#include "th01/score.h"

#include "th01/hud.h"

#include "pc98/zun/math16.h"

#include <string.h>

static SCORE m_Score;
const SCORE *const g_Score = &m_Score;

void Score_Init(void)
{
    memset(&m_Score, 0, sizeof(m_Score));
}

void Score_Set(const uint32_t value)
{
    m_Score.value = value;
}

void Score_AddPoints(const uint32_t points)
{
    m_Score.value += points;
}

void Score_AddCombo(void)
{
    m_Score.combo = Math16_Wrap(m_Score.combo + 1);
    if (m_Score.maximum_combo < m_Score.combo) {
        m_Score.maximum_combo = m_Score.combo;
    }
}

void Score_BreakCombo(void)
{
    m_Score.combo = 0;
}

void Score_ResetCombo(void)
{
    m_Score.maximum_combo = 0;
    m_Score.combo = 0;
}

void Score_Put(void)
{
    Hud_ScoreAndCombo(m_Score.value, m_Score.combo);
}
