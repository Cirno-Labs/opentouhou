// Implements th06/enemy.h: shows fake_Enemies as g_Enemies, records the
// calls in fake_Enemy and runs no enemies.
#include "th06/enemy.h"

#include "tests/th06/fakes/fake.h"
#include "th06/enemy/ecl/file.h"

ENEMY_MANAGER fake_Enemies;
const ENEMY_MANAGER *const g_Enemies = &fake_Enemies;
FAKE_ENEMY fake_Enemy;

RESULT Enemy_Register(void)
{
    return OK;
}

void Enemy_Remove(void)
{
}

RESULT Enemy_Load(void)
{
    return EnemyEcl_Load();
}

void Enemy_Free(void)
{
    EnemyEcl_Free();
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

void Enemy_StartSpellCard(const int32_t index, const int32_t bonus)
{
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.state = ENEMY_SPELL_RUNNING;
    fake_Enemies.spell_card.index = index;
    fake_Enemies.spell_card.bonus = bonus;
}

void Enemy_EndSpellCard(void)
{
    fake_Enemies.spell_card.state = ENEMY_SPELL_NONE;
}

void Enemy_FailSpellCard(void)
{
    fake_Enemies.spell_card.capturable = false;
}

void Enemy_BombSpellCard(void)
{
    fake_Enemies.spell_card.capturable = false;
    fake_Enemies.spell_card.bombed =
        fake_Enemies.spell_card.state != ENEMY_SPELL_NONE;
}

void Enemy_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    fake_Enemies.bosses[index] = enemy;
}
