// Implements th07/bullet.h: records the clears in fake_Bullet, answers the
// count from there and fires nothing. Tests fill fake_Bullets; the pattern
// verbs leave it alone.
#include "th07/bullet.h"

#include "tests/th07/fakes/fake.h"

#include <string.h>

BULLET_MANAGER fake_Bullets;
const BULLET_MANAGER *const g_Bullets = &fake_Bullets;
FAKE_BULLET fake_Bullet;

static LASER m_Laser;

RESULT Bullet_Register(
    CHAIN_STATUS (*const calc)(void *arg),
    CHAIN_STATUS (*const draw)(void *arg))
{
    fake_Bullet.calc = calc;
    fake_Bullet.draw = draw;
    return fake_Bullet.on_register != nullptr ? fake_Bullet.on_register() : OK;
}

void Bullet_Remove(void)
{
    if (fake_Bullet.on_remove != nullptr) {
        fake_Bullet.on_remove();
    }
}

BULLET_DROPS Bullet_Update(void)
{
    if (fake_Bullet.on_update != nullptr) {
        fake_Bullet.on_update();
    }
    return (BULLET_DROPS) {};
}

void Bullet_DrawLasers(void)
{
    if (fake_Bullet.on_draw_lasers != nullptr) {
        fake_Bullet.on_draw_lasers();
    }
}

void Bullet_DrawBullets(void)
{
    if (fake_Bullet.on_draw_bullets != nullptr) {
        fake_Bullet.on_draw_bullets();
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

BULLET_DROPS Bullet_ClearAllToItems(void)
{
    fake_Bullet.clear_to_items_count++;
    if (fake_Bullet.on_clear_to_items != nullptr) {
        fake_Bullet.on_clear_to_items();
    }
    return (BULLET_DROPS) {};
}

BULLET_DROPS Bullet_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items, int32_t *const total)
{
    fake_Bullet.clear_with_bonus_count++;
    fake_Bullet.clear_max_bonus = max_bonus;
    *total = fake_Bullet.bonus;
    return (BULLET_DROPS) {};
}

BULLET_DROPS Bullet_ClearCircleToItems(const VEC3 pos, const float radius)
{
    return (BULLET_DROPS) {};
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

void Bullet_Free(const BULLET *const bullet)
{
}

void Bullet_Spin(const int32_t which)
{
}

void Bullet_TurnAtLaserEdges(const int32_t frame)
{
}

void Bullet_DeflectOffLasers(const int32_t frame)
{
}

void Bullet_SlowDown(void)
{
}

void Bullet_EndSlowDown(void)
{
}

void Bullet_TurnBelow(const VEC3 pos)
{
}

void Bullet_AimTurned(void)
{
}

void Bullet_ClearToBossStars(void)
{
    fake_Bullets.clear_item = ITEM_BOSS_STAR;
}
