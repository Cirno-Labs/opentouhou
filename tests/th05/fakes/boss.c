#include "tests/th05/fakes/boss.h"

#include "tests/test.h"

static BOSS m_Boss;
static bool m_Begun;

uint8_t fake_BossPhase;
int16_t fake_BossPhaseFrame;
const BOSS *const g_Boss = &m_Boss;

void Boss_Begin(void)
{
    fake_BossPhase = 0;
    fake_BossPhaseFrame = 0;
    m_Begun = true;
}

void Boss_End(void)
{
    fake_BossPhase = 0;
    fake_BossPhaseFrame = 0;
    m_Begun = false;
}

uint8_t Boss_GetPhase(void)
{
    CHECK(m_Begun);
    return fake_BossPhase;
}

int16_t Boss_GetPhaseFrame(void)
{
    CHECK(m_Begun);
    return fake_BossPhaseFrame;
}
