// Implements th06/bullet.h: records the shots and clears in fake_Bullet
// and moves no bullets.
#include "th06/bullet.h"

#include "tests/th06/fakes/fake.h"

#include "core/base/utils.h"

BULLET_MANAGER g_Bullets;
FAKE_BULLET fake_Bullet;

RESULT Bullet_Register(void)
{
    return OK;
}

void Bullet_Remove(void)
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

void Bullet_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
}

void Bullet_ClearAllWithBonus(const int32_t max_bonus, const bool to_items)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    fake_Bullet.clear_to_items = to_items;
}
