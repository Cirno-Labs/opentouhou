// Implements th07/bullet.h: records the clears in fake_Bullet, answers the
// count from there and fires nothing.
#include "th07/bullet.h"

#include "tests/th07/fakes/fake.h"

#include <string.h>

BULLET_MANAGER g_Bullets;
FAKE_BULLET fake_Bullet;

static LASER m_Laser;

RESULT Bullet_Register(void)
{
    return fake_Bullet.on_register != nullptr ? fake_Bullet.on_register() : OK;
}

void Bullet_Remove(void)
{
    if (fake_Bullet.on_remove != nullptr) {
        fake_Bullet.on_remove();
    }
}

void Bullet_FirePattern(const BULLET_SHOOTER *const shooter)
{
}

LASER *Bullet_SpawnLaser(const BULLET_SHOOTER *const shooter)
{
    memset(&m_Laser, 0, sizeof(m_Laser));
    return &m_Laser;
}

void Bullet_ClearAll(void)
{
    fake_Bullet.clear_count++;
}

void Bullet_ClearAllAndKeptLasers(void)
{
    fake_Bullet.clear_and_kept_lasers_count++;
}

void Bullet_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
}

int32_t Bullet_ClearAllWithBonus(const int32_t max_bonus, const bool to_items)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    return fake_Bullet.bonus;
}

void Bullet_ClearCircleToItems(const VEC3 pos, const float radius)
{
}

void Bullet_StopAll(void)
{
    fake_Bullet.stop_count++;
}

int32_t Bullet_Count(void)
{
    return fake_Bullet.count;
}

void Bullet_ResetShooter(BULLET_SHOOTER *const shooter)
{
    *shooter = (BULLET_SHOOTER) {};
    shooter->bullet_sound = -1;
}

void Bullet_SetShooterCommand(
    BULLET_SHOOTER *const shooter, const int32_t index,
    const BULLET_COMMAND command)
{
    shooter->commands[index] = command;
    shooter->flags |= (int32_t)command.flag;
}

void Bullet_SetCommand(
    BULLET *const bullet, const int32_t index, const BULLET_COMMAND command)
{
    bullet->commands[index] = command;
    bullet->flags |= (uint16_t)command.flag;
    bullet->next_command = 0;
}
