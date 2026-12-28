#include "th02/shot_pool.h"

#include "pc98/zun/random.h"

static const int16_t m_MidX[][4] = {
    { 4, -4, 0, 0 },
    { 6, -6, 0, 0 },
    { 6, -6, 0, 0 },
    { 10, -10, -4, 4 },
};

static const int16_t m_MidY[] = { -16, -24, -26, -48 };
static const int16_t m_HighX[] = { -10, 10, 20, -20, -7, 7 };
static const int16_t m_HighY[] = { -160, -160, -140, -140, -120, -120 };

static void M_Prepare(SHOT_POOL *const shots)
{
    shots->fire_cycle++;
    if (shots->weapon.level >= 2) {
        shots->weapon.parameter[0] = 124;
    }
}

static SHOT_BODY M_Body(
    SHOT_POOL *const shots, const ENTITY_POINT origin, const uint8_t i)
{
    SHOTS_WEAPON *const weapon = &shots->weapon;
    const uint8_t level = weapon->level;
    SHOT_BODY shot = { 8, 0xc0, 0, false };
    if (level >= 3 && level <= 5) {
        shot.angle = Random_RingU8And(3) + 0xbe;
    } else if (level >= 6 && level <= 8) {
        shot.angle = Random_RingU8And(7) + 0xbc;
    } else if (level == 9) {
        shot.last = shots->fire_cycle % 3 == 0 ? 4 : 0;
        if (i != 0) {
            if (i == 1) {
                weapon->parameter[0] = 49;
            }
            shot.offset = (i & 1) != 0 ? -16 : 32;
            shot.lift = i >= 3;
        }
    }
    return shot;
}

static bool M_OptionReady(SHOT_POOL *const shots)
{
    const uint8_t level = shots->weapon.level;
    const uint8_t cycle = shots->fire_cycle;
    if (level < 2) {
        return false;
    }
    if (level == 2) {
        return shots->option_active == 0;
    }
    if (level == 3) {
        return cycle % 5 == 0;
    }
    if (level < 6) {
        return (cycle & 3) == 0;
    }
    if (level < 9) {
        return cycle % 3 == 0;
    }
    return (cycle & 1) == 0;
}

static SHOT_OPTION M_Option(const SHOT_POOL *const shots, const uint8_t i)
{
    const uint8_t level = shots->weapon.level;
    SHOT_OPTION shot = { { 0, -4 }, 1 };
    if (level == 4) {
        shot.velocity.y = -16;
    } else if (level >= 5 && level <= 8) {
        const uint8_t row = level - 5;
        shot.velocity = (ENTITY_POINT) { m_MidX[row][i], m_MidY[row] };
        shot.last = 3;
    } else if (level == 9) {
        shot.velocity = (ENTITY_POINT) { m_HighX[i], m_HighY[i] };
        shot.last = (shots->fire_cycle & 3) == 0 ? 5 : 3;
    }
    return shot;
}

const SHOT_POOL_STRATEGY g_ShotPoolAttack = {
    .prepare = M_Prepare,
    .body = M_Body,
    .option_ready = M_OptionReady,
    .option = M_Option,
};
