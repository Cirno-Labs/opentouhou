#include "th06/game_time.h"

static float m_Step = 1.0f;

void GameTime_Resume(void)
{
    m_Step = 1.0f;
}

void GameTime_SlowDown(const float step)
{
    m_Step = step;
}

float GameTime_Step(void)
{
    return m_Step;
}
