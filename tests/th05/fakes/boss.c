#include "tests/th05/fakes/boss.h"

#include "tests/test.h"

#include <string.h>

static bool m_Begun;

uint8_t fake_BossPhase;
int16_t fake_BossPhaseFrame;
BOSS fake_BossState;
int32_t fake_BossHp;
const BOSS *const g_Boss = &fake_BossState;

void Boss_Begin(void)
{
    memset(&fake_BossState, 0, sizeof(fake_BossState));
    fake_BossHp = 0;
    fake_BossPhase = 0;
    fake_BossPhaseFrame = 0;
    m_Begun = true;
}

void Boss_End(void)
{
    memset(&fake_BossState, 0, sizeof(fake_BossState));
    fake_BossHp = 0;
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

int32_t Boss_GetHp(void)
{
    CHECK(m_Begun);
    return fake_BossHp;
}
