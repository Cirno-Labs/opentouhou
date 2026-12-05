#include "th06/game_time.h"

static float m_Speed = 1.0f;
static bool m_Frozen;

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

void GameTime_Freeze(const bool frozen)
{
    m_Frozen = frozen;
}

bool GameTime_IsFrozen(void)
{
    return m_Frozen;
}
