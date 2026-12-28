#include "th02/shot_pool.h"

#include "pc98/zun/random.h"

static const uint8_t m_Angles[] = { 0xc0, 0xb8, 0xc8, 0xb0, 0xd0 };
static const int16_t m_Offsets[] = { 0, 16, 8, 8, -24, 40 };

static SHOT_BODY M_Body(
    SHOT_POOL *const shots, const ENTITY_POINT origin, const uint8_t i)
{
    SHOTS_WEAPON *const weapon = &shots->weapon;
    const uint8_t level = weapon->level;
    SHOT_BODY shot = { 8, 0xc0, 0, false };
    if (level == 1) {
        shot.angle = Random_RingU8And(3) + 0xbe;
    } else if (level == 2 || level == 3) {
        shot.offset = i * 16;
        shot.last = 1;
        if (level == 2) {
            shot.angle = Random_RingU8And(7) + 0xbc;
        }
    } else if (level == 4 || level == 5) {
        const int spread = level == 5 ? 2 : 0;
        shot.last = 2;
        shot.angle = i == 0 ? 0xc0 : i == 1 ? 0xbb - spread : 0xc5 + spread;
    } else if (level == 6 || level == 7) {
        shot.last = 3;
        shot.offset = i < 2 ? i * 16 : 8;
        if (i >= 2) {
            shot.angle = level == 6 //
                ? Random_RingU8And(31) + 0xb1
                : i == 2 //
                    ? 0xb8
                    : 0xc8;
        }
    } else if (level == 8) {
        shot.last = 4;
        shot.angle = m_Angles[i];
    } else if (level == 9) {
        shot.last = 5;
        shot.offset = m_Offsets[i];
        if (i == 2) {
            weapon->parameter[0] = 52;
        } else if (i == 4) {
            weapon->parameter[0] = 54;
        }
        if (i >= 2) {
            shot.angle = i == 2 //
                ? 0xb3
                : i == 3 //
                    ? 0xcd
                    : i == 4 //
                        ? 0xc0 - weapon->spread
                        : 0xc0 + weapon->spread;
        }
    }
    return shot;
}

const SHOT_POOL_STRATEGY g_ShotPoolMobility = {
    .body = M_Body,
};
