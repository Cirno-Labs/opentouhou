#include "th095/game_time.h"

static float m_Speed = 1.0f;

void GameTime_Resume(void)
{
    m_Speed = 1.0f;
}

void GameTime_SlowDown(const float speed)
{
    m_Speed = speed;
}

float GameTime_GetSpeed(void)
{
    return m_Speed;
}
