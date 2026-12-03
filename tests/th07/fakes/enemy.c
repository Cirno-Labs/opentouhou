// Implements th07/enemy.h: records the calls in fake_Enemy and runs no
// enemies.
#include "th07/enemy.h"

#include "tests/th07/fakes/fake.h"

#include <string.h>

ENEMY_MANAGER g_Enemies;
FAKE_ENEMY fake_Enemy;

static ENEMY m_Enemy;

RESULT Enemy_Register(void)
{
    return fake_Enemy.on_register != nullptr ? fake_Enemy.on_register() : OK;
}

void Enemy_Remove(void)
{
    if (fake_Enemy.on_remove != nullptr) {
        fake_Enemy.on_remove();
    }
}

ENEMY *Enemy_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored)
{
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    return &m_Enemy;
}

ENEMY *Enemy_SpawnWithVars(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const ECL_VARS *const vars)
{
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    return &m_Enemy;
}

void Enemy_ClampPos(ENEMY *const enemy)
{
    fake_Enemy.clamp_count++;
}

void Enemy_RenewPresentation(ENEMY *const enemy)
{
    fake_Enemy.renew_count++;
}

void Enemy_FadeOutOrbits(ENEMY *const enemy)
{
    fake_Enemy.release_orbits_count++;
}

int32_t Enemy_ClearForBonus(const int32_t max_bonus, const int32_t start)
{
    fake_Enemy.clear_count++;
    fake_Enemy.clear_max_bonus = max_bonus;
    fake_Enemy.clear_start = start;
    return 0;
}

bool Enemy_IsBossActive(void)
{
    return fake_Enemy.boss_active;
}
