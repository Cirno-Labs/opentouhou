#include "th02/shot_pool.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/random.h"

static const int16_t m_HighX[] = { 0, 0, -16, 16, -32, 32 };
static const int16_t m_HighY[] = { -54, -54, -50, -50, -40, -40 };
static const int16_t m_MidX[] = { 0, 0, -3, 3 };

static SHOT_BODY M_Body(
    SHOT_POOL *const shots, const ENTITY_POINT origin, const uint8_t i)
{
    SHOTS_WEAPON *const weapon = &shots->weapon;
    const uint8_t level = weapon->level;
    SHOT_BODY shot = { 8, 0xc0, 0, false };
    if (level == 1 || level == 2) {
        shot.angle = level == 1 //
            ? Random_RingU8And(3) + 0xbe
            : Random_RingU8And(7) + 0xbc;
    } else if (level >= 3 && level <= 5) {
        shot.last = 1;
        shot.offset = i * 16;
        if (level == 3) {
            shot.angle = Random_RingU8And(7) + 0xbc;
        } else if (level == 5) {
            shot.angle = i == 0 ? 0xbe : 0xc2;
        }
    } else if (level == 6 || level == 7) {
        const int spread = level == 7 ? 2 : 0;
        shot.last = 2;
        shot.angle = i == 0 ? 0xc0 : i == 1 ? 0xbb - spread : 0xc5 + spread;
    } else if (level == 8) {
        shot.last = 3;
        shot.offset = i < 2 ? i * 16 : 8;
        if (i >= 2) {
            shot.angle = Random_RingU8And(31) + 0xb1;
        }
    } else if (level == 9) {
        shot.last = 3;
        shot.offset = (i & 1) * 16;
        if (i == 2) {
            weapon->parameter[0] = 50;
        }
        if (i >= 2) {
            if (shots->target.y > 0) {
                const int16_t y =
                    Math16_Wrap((int32_t)shots->target.y - origin.y - 32);
                const int16_t x = Math16_Wrap(
                    (int32_t)shots->target.x - origin.x - shot.offset);
                shot.angle = Math16_AngleAbs32(y, x) + Random_RingU8And(7) - 3;
            } else {
                shot.angle = i == 2 ? 0xb7 : 0xc9;
            }
        }
    }
    return shot;
}

static bool M_OptionReady(SHOT_POOL *const shots)
{
    const uint8_t level = shots->weapon.level;
    if (level < 2) {
        return false;
    }
    shots->unused_target_x = level == 9 ? shots->target.x : -1;
    return shots->option_active == 0;
}

static SHOT_OPTION M_Option(const SHOT_POOL *const shots, const uint8_t i)
{
    const uint8_t level = shots->weapon.level;
    SHOT_OPTION shot = { { 0, -4 }, 1 };
    if (level >= 8) {
        shot.velocity = (ENTITY_POINT) { m_HighX[i], m_HighY[i] };
        shot.last = 5;
    } else if (level >= 5) {
        shot.velocity = (ENTITY_POINT) { m_MidX[i], i < 2 ? -16 : -6 };
        shot.last = 3;
    }
    return shot;
}

const SHOT_POOL_STRATEGY g_ShotPoolDefense = {
    .body = M_Body,
    .option_ready = M_OptionReady,
    .option = M_Option,
};
