// Implements th08/bullet_pool.h: records the clears and the patterns fired
// in fake_Bullet, answers the count and the bonus from there, and spawns
// no bullet.
#include "th08/bullet_pool.h"

#include "tests/th08/fakes/fake.h"

#include <string.h>

FAKE_BULLET fake_Bullet;

static BULLET_POOL m_Bullets;
const BULLET_POOL *const g_BulletPool = &m_Bullets;

static LASER m_Laser;

RESULT BulletPool_Register(void)
{
    return OK;
}

void BulletPool_Remove(void)
{
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    fake_Bullet.fire_count++;
    fake_Bullet.fired = *shooter;
}

LASER *BulletPool_SpawnLaser(const BULLET_SHOOTER *const shooter)
{
    memset(&m_Laser, 0, sizeof(m_Laser));
    return &m_Laser;
}

void BulletPool_ClearAll(void)
{
    fake_Bullet.clear_count++;
}

void BulletPool_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
}

int32_t BulletPool_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    return fake_Bullet.bonus;
}

void BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    fake_Bullet.clear_circle_count++;
}

int32_t BulletPool_Count(void)
{
    return fake_Bullet.count;
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    *shooter = (BULLET_SHOOTER) {};
    shooter->bullet_sound = -1;
}

void BulletPool_SetShooterCommand(
    BULLET_SHOOTER *const shooter, const int32_t index,
    const BULLET_COMMAND command)
{
    shooter->commands[index] = command;
    shooter->flags |= (int32_t)command.flag;
}

void Bullet_Free(const BULLET *const bullet)
{
}
