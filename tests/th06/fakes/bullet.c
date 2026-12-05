// Implements th06/bullet.h: records the shots, clears and pattern verbs
// in fake_Bullet and moves no bullets. Tests fill fake_Bullets.
#include "th06/bullet.h"

#include "tests/th06/fakes/fake.h"

#include "core/base/utils.h"

BULLET_MANAGER fake_Bullets;
const BULLET_MANAGER *const g_Bullets = &fake_Bullets;
FAKE_BULLET fake_Bullet;

RESULT Bullet_Register(
    CHAIN_STATUS (*const calc)(void *arg),
    CHAIN_STATUS (*const draw)(void *arg))
{
    return OK;
}

void Bullet_Remove(void)
{
}

BULLET_DROPS Bullet_Update(void)
{
    return (BULLET_DROPS) {};
}

void Bullet_DrawLasers(void)
{
}

void Bullet_DrawBullets(void)
{
}

void Bullet_FirePattern(const BULLET_SHOOTER *const shooter)
{
    if (fake_Bullet.fire_count < FAKE_MAX_CALLS) {
        fake_Bullet.fired[fake_Bullet.fire_count] = *shooter;
    }
    fake_Bullet.fire_count++;
}

LASER *Bullet_SpawnLaser(const BULLET_SHOOTER *const shooter)
{
    const int32_t index = MIN(fake_Bullet.laser_count, FAKE_MAX_CALLS - 1);
    fake_Bullet.laser_shots[index] = *shooter;
    fake_Bullet.laser_count++;
    return &fake_Bullet.lasers[index];
}

void Bullet_ClearAll(void)
{
    fake_Bullet.clear_count++;
}

BULLET_DROPS Bullet_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
    return (BULLET_DROPS) {};
}

BULLET_DROPS Bullet_ClearAllWithBonus(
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

void Bullet_StopAll(const int32_t mode)
{
    fake_Bullet.freeze_count++;
    fake_Bullet.freeze_mode = mode;
}

void Bullet_SendOffLarge(
    const int32_t count, const float range, const float offset)
{
    fake_Bullet.send_off_count++;
    fake_Bullet.send_off_max = count;
    fake_Bullet.send_off_range = range;
    fake_Bullet.send_off_offset = offset;
}

void Bullet_SwirlStopped(const VEC3 center, const float base)
{
    fake_Bullet.swirl_count++;
    fake_Bullet.swirl_center = center;
    fake_Bullet.swirl_base = base;
}

void Bullet_ScatterStopped(void)
{
    fake_Bullet.scatter_count++;
}

int32_t Bullet_BurstAroundLarge(const VEC3 center)
{
    fake_Bullet.burst_count++;
    fake_Bullet.burst_center = center;
    return fake_Bullet.burst_large;
}
