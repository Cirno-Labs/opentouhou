// Implements th07/bullet_pool.h: records the clears in fake_Bullet, answers the
// count from there and fires nothing. Tests fill fake_Bullets; the pattern
// verbs leave it alone.
#include "th07/bullet_pool.h"

#include "tests/th07/fakes/fake.h"

#include <string.h>

BULLET_POOL fake_Bullets;
const BULLET_POOL *const g_BulletPool = &fake_Bullets;
FAKE_BULLET fake_Bullet;

static LASER m_Laser;

RESULT BulletPool_Register(
    CHAIN_STATUS (*const calc)(void *arg),
    CHAIN_STATUS (*const draw)(void *arg))
{
    fake_Bullet.calc = calc;
    fake_Bullet.draw = draw;
    return fake_Bullet.on_register != nullptr ? fake_Bullet.on_register() : OK;
}

void BulletPool_Remove(void)
{
    if (fake_Bullet.on_remove != nullptr) {
        fake_Bullet.on_remove();
    }
}

BULLET_DROPS BulletPool_Update(void)
{
    if (fake_Bullet.on_update != nullptr) {
        fake_Bullet.on_update();
    }
    return (BULLET_DROPS) {};
}

void BulletPool_DrawLasers(void)
{
    if (fake_Bullet.on_draw_lasers != nullptr) {
        fake_Bullet.on_draw_lasers();
    }
}

void BulletPool_DrawBullets(void)
{
    if (fake_Bullet.on_draw_bullets != nullptr) {
        fake_Bullet.on_draw_bullets();
    }
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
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

void BulletPool_ClearAllAndKeptLasers(void)
{
    fake_Bullet.clear_and_kept_lasers_count++;
}

BULLET_DROPS BulletPool_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
    if (fake_Bullet.on_clear_to_items != nullptr) {
        fake_Bullet.on_clear_to_items();
    }
    return (BULLET_DROPS) {};
}

BULLET_DROPS BulletPool_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items, int32_t *const total)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    *total = fake_Bullet.bonus;
    return (BULLET_DROPS) {};
}

BULLET_DROPS BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    return (BULLET_DROPS) {};
}

void BulletPool_StopAll(void)
{
    fake_Bullet.stop_count++;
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

void BulletPool_Spin(const int32_t which)
{
}

void BulletPool_TurnAtLaserEdges(const int32_t frame)
{
}

void BulletPool_DeflectOffLasers(const int32_t frame)
{
}

void BulletPool_SlowDown(void)
{
}

void BulletPool_EndSlowDown(void)
{
}

void BulletPool_TurnBelow(const VEC3 pos)
{
}

void BulletPool_AimTurned(void)
{
}

void BulletPool_ClearToBossStars(void)
{
    fake_Bullets.clear_item = ITEM_BOSS_STAR;
}
