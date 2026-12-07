// Implements th07/enemy.h: shows fake_Enemies as g_EnemyPool, records the
// calls in fake_Enemy and runs no enemies.
#include "th07/enemy.h"

#include "tests/th07/fakes/fake.h"
#include "th07/session.h"

#include <string.h>

ENEMY_POOL fake_Enemies;
const ENEMY_POOL *const g_EnemyPool = &fake_Enemies;
FAKE_ENEMY fake_Enemy;

static ENEMY m_Enemy;

RESULT EnemyPool_Register(void)
{
    return fake_Enemy.on_register != nullptr ? fake_Enemy.on_register() : OK;
}

void EnemyPool_Remove(void)
{
    if (fake_Enemy.on_remove != nullptr) {
        fake_Enemy.on_remove();
    }
}

RESULT EnemyPool_Load(void)
{
    return fake_Enemy.on_load != nullptr //
        ? fake_Enemy.on_load()
        : EnemyEcl_Load();
}

void EnemyPool_Free(void)
{
    if (fake_Enemy.on_free != nullptr) {
        fake_Enemy.on_free();
    } else {
        EnemyEcl_Free();
    }
}

ENEMY *EnemyPool_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored)
{
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    return &m_Enemy;
}

ENEMY *EnemyPool_SpawnWithVars(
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

int32_t EnemyPool_ClearForBonus(const int32_t max_bonus, const int32_t start)
{
    fake_Enemy.clear_count++;
    fake_Enemy.clear_max_bonus = max_bonus;
    fake_Enemy.clear_start = start;
    return 0;
}

void EnemyPool_StartSpellCard(
    const int32_t index, const int32_t bonus, const int32_t seconds)
{
    fake_Enemies.spell_card.state = ENEMY_SPELL_RUNNING;
    Session_SetSpellCard(true);
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.index = index;
    fake_Enemies.spell_card.bonus = bonus;
    fake_Enemies.spell_card.graze_bonus = 0;
    fake_Enemies.spell_card.bonus_step = bonus / seconds;
}

void EnemyPool_TickSpellCardBonus(const int32_t start_bonus, const bool keep)
{
}

void EnemyPool_AddGrazeBonus(const int32_t bonus)
{
    fake_Enemies.spell_card.graze_bonus += bonus;
}

void EnemyPool_EndSpellCard(void)
{
    fake_Enemies.spell_card.state = ENEMY_SPELL_NONE;
    Session_SetSpellCard(false);
}

void EnemyPool_FailSpellCard(void)
{
    fake_Enemies.spell_card.bonus = 0;
    fake_Enemies.spell_card.capturable = false;
}

void EnemyPool_BombSpellCard(void)
{
    fake_Enemies.spell_card.bonus = 0;
    fake_Enemies.spell_card.capturable = false;
    fake_Enemies.spell_card.bombed =
        fake_Enemies.spell_card.state != ENEMY_SPELL_NONE;
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    fake_Enemies.bosses[index] = enemy;
}
