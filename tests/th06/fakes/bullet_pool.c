// Implements th06/bullet_pool.h: records the shots, clears and pattern verbs
// in fake_Bullet and moves no bullets. Tests fill fake_Bullets.
#include "th06/bullet_pool.h"

#include "tests/th06/fakes/fake.h"

#include "core/base/utils.h"

BULLET_POOL fake_Bullets;
const BULLET_POOL *const g_BulletPool = &fake_Bullets;
FAKE_BULLET fake_Bullet;

RESULT BulletPool_Register(
    CHAIN_STATUS (*const calc)(void *arg),
    CHAIN_STATUS (*const draw)(void *arg))
{
    return OK;
}

void BulletPool_Remove(void)
{
}

BULLET_DROPS BulletPool_Update(void)
{
    return (BULLET_DROPS) {};
}

void BulletPool_DrawLasers(void)
{
}

void BulletPool_DrawBullets(void)
{
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    if (fake_Bullet.fire_count < FAKE_MAX_CALLS) {
        fake_Bullet.fired[fake_Bullet.fire_count] = *shooter;
    }
    fake_Bullet.fire_count++;
}

LASER *BulletPool_SpawnLaser(const BULLET_SHOOTER *const shooter)
{
    const int32_t index = MIN(fake_Bullet.laser_count, FAKE_MAX_CALLS - 1);
    fake_Bullet.laser_shots[index] = *shooter;
    fake_Bullet.laser_count++;
    return &fake_Bullet.lasers[index];
}

void BulletPool_ClearAll(void)
{
    fake_Bullet.clear_count++;
}

BULLET_DROPS BulletPool_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
    return (BULLET_DROPS) {};
}

BULLET_DROPS BulletPool_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    fake_Bullet.clear_to_items = to_items;
    return (BULLET_DROPS) {};
}

bool Bullet_IsLarge(const BULLET *const bullet)
{
    return bullet->sprites.flying.sprite_data != nullptr
        && bullet->sprites.flying.sprite_data->height >= 30.0f;
}

void BulletPool_StopAll(const int32_t mode)
{
    fake_Bullet.freeze_count++;
    fake_Bullet.freeze_mode = mode;
}

void BulletPool_SendOffLarge(
    const int32_t count, const float range, const float offset)
{
    fake_Bullet.send_off_count++;
    fake_Bullet.send_off_max = count;
    fake_Bullet.send_off_range = range;
    fake_Bullet.send_off_offset = offset;
}

void BulletPool_SwirlStopped(const VEC3 center, const float base)
{
    fake_Bullet.swirl_count++;
    fake_Bullet.swirl_center = center;
    fake_Bullet.swirl_base = base;
}

void BulletPool_ScatterStopped(void)
{
    fake_Bullet.scatter_count++;
}

int32_t BulletPool_BurstAroundLarge(const VEC3 center)
{
    fake_Bullet.burst_count++;
    fake_Bullet.burst_center = center;
    return fake_Bullet.burst_large;
}
