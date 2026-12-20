#include "tests/th04/fakes/boss.h"

#include "tests/test.h"

static BOSS m_Boss;
static bool m_Begun;

uint8_t fake_BossPhase;
int32_t fake_BossHp;
const BOSS *const g_Boss = &m_Boss;

void Boss_Begin(void)
{
    fake_BossPhase = 0;
    fake_BossHp = 0;
    m_Begun = true;
}

void Boss_End(void)
{
    fake_BossPhase = 0;
    fake_BossHp = 0;
    m_Begun = false;
}

uint8_t Boss_GetPhase(void)
{
    CHECK(m_Begun);
    return fake_BossPhase;
}

int32_t Boss_GetHp(void)
{
    CHECK(m_Begun);
    return fake_BossHp;
}
