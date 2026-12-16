// Implements th08/enemy/pool.h: shows fake_EnemyPoolState as g_EnemyPool,
// whose bosses a test sets; nothing spawns or runs, and the calls are
// counted in fake_Enemy.
#include "th08/enemy.h"

#include "tests/th08/fakes/fake.h"

ENEMY_POOL fake_EnemyPoolState;
FAKE_ENEMY fake_Enemy;
const ENEMY_POOL *const g_EnemyPool = &fake_EnemyPoolState;

static ENEMY m_Spare;

RESULT EnemyPool_Register(void)
{
    return OK;
}

void EnemyPool_Remove(void)
{
}

ENEMY *EnemyPool_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored)
{
    return &m_Spare;
}

ENEMY *EnemyPool_SpawnWithVars(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const ECL_VARS *const vars)
{
    fake_Enemy.spawn_count++;
    fake_Enemy.spawn_sub = sub;
    fake_Enemy.spawn_pos = pos;
    fake_Enemy.spawn_vars = *vars;
    fake_Enemy.spawn_life = life;
    return &m_Spare;
}

void Enemy_ClampPos(ENEMY *const enemy)
{
}

void Enemy_FadeOutOrbits(ENEMY *const enemy)
{
}

void Enemy_FreeThreads(ENEMY *const enemy)
{
}

void Enemy_Despawn(ENEMY *const enemy)
{
}

void Enemy_ReleaseFollowers(ENEMY *const enemy, const bool collect)
{
}

void Enemy_LeaveFollowers(ENEMY *const enemy)
{
}

int32_t Enemy_CountFollowers(const ENEMY *const enemy)
{
    int32_t count = 0;
    if (enemy->followers.leader == nullptr) {
        for (const ENEMY *e = enemy->followers.next; e != nullptr;
             e = e->followers.next) {
            count++;
        }
    }
    return count;
}

int32_t EnemyPool_ClearForBonus(const int32_t max_bonus, const int32_t start)
{
    fake_Enemy.clear_count++;
    fake_Enemy.clear_max_bonus = max_bonus;
    return start;
}

void EnemyPool_HoldSpawns(const bool hold)
{
    fake_EnemyPoolState.hold_spawns = hold;
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    fake_EnemyPoolState.bosses[index] = enemy;
}
