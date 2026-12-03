// Implements th06/enemy.h: records the calls in fake_Enemy and runs no
// enemies.
#include "th06/enemy.h"

#include "tests/th06/fakes/fake.h"

ENEMY_MANAGER g_Enemies;
FAKE_ENEMY fake_Enemy;

RESULT Enemy_Register(void)
{
    return OK;
}

void Enemy_Remove(void)
{
}

ENEMY *Enemy_Spawn(
    const int32_t sub, const VEC3 pos, const int16_t life, const int16_t item,
    const int32_t score)
{
    fake_Enemy.spawn = (FAKE_ENEMY_SPAWN) { sub, pos, life, item, score };
    fake_Enemy.spawn_count++;
    return &fake_Enemy.enemy;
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

void Enemy_KillAll(void)
{
    fake_Enemy.kill_all_count++;
}
