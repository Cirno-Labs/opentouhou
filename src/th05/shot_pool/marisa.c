#include "th05/shot_pool.h"

// Marisa: stars ahead, with missiles from the options that speed up.

// One option missile: the option's side, its kind and starting velocity.
typedef struct {
    int8_t side;
    uint8_t kind;
    MATH16_VECTOR velocity;
} MISSILE;

static const MISSILE m_Missiles2[] = {
    { 1, SHOT_MISSILE_RIGHT, { 26, 32 } },
    { -1, SHOT_MISSILE_LEFT, { -26, 32 } },
};

static const MISSILE m_Missiles3[] = {
    { -1, SHOT_MISSILE_LEFT, { -22, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 22, 36 } },
    { -1, SHOT_MISSILE, { 0, -48 } },
    { 1, SHOT_MISSILE, { 0, -48 } },
};

static const MISSILE m_Missiles4[] = {
    { -1, SHOT_MISSILE_LEFT, { -22, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 22, 36 } },
    { -1, SHOT_MISSILE, { -16, -48 } },
    { 1, SHOT_MISSILE, { 16, -48 } },
    { -1, SHOT_MISSILE, { 0, -64 } },
    { 1, SHOT_MISSILE, { 0, -64 } },
};

static const MISSILE m_Missiles5[] = {
    { -1, SHOT_MISSILE_LEFT, { -22, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 22, 36 } },
    { -1, SHOT_MISSILE, { -16, -48 } },
    { 1, SHOT_MISSILE, { 16, -48 } },
    { -1, SHOT_MISSILE, { 8, -64 } },
    { 1, SHOT_MISSILE, { -8, -64 } },
};

static const MISSILE m_Missiles6[] = {
    { -1, SHOT_MISSILE_LEFT, { -22, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 22, 36 } },
    { -1, SHOT_MISSILE, { -16, -48 } },
    { 1, SHOT_MISSILE, { 16, -48 } },
    { -1, SHOT_MISSILE, { 0, -80 } },
    { 1, SHOT_MISSILE, { 0, -80 } },
    { -1, SHOT_MISSILE, { 0, -32 } },
    { 1, SHOT_MISSILE, { 0, -32 } },
};

static const MISSILE m_Missiles7[] = {
    { -1, SHOT_MISSILE_LEFT, { -28, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 28, 36 } },
    { -1, SHOT_MISSILE_RIGHT, { 32, 32 } },
    { 1, SHOT_MISSILE_LEFT, { -32, 32 } },
    { -1, SHOT_MISSILE, { -16, 48 } },
    { 1, SHOT_MISSILE, { 16, 48 } },
    { -1, SHOT_MISSILE, { 0, -80 } },
    { 1, SHOT_MISSILE, { 0, -80 } },
    { -1, SHOT_MISSILE, { 0, -32 } },
    { 1, SHOT_MISSILE, { 0, -32 } },
};

static const MISSILE m_Missiles9[] = {
    { -1, SHOT_MISSILE_LEFT, { -32, 36 } },
    { 1, SHOT_MISSILE_RIGHT, { 32, 36 } },
    { -1, SHOT_MISSILE_RIGHT, { 32, 32 } },
    { 1, SHOT_MISSILE_LEFT, { -32, 32 } },
    { -1, SHOT_MISSILE, { 0, 48 } },
    { 1, SHOT_MISSILE, { 0, 48 } },
    { -1, SHOT_MISSILE, { -16, 0 } },
    { 1, SHOT_MISSILE, { 16, 0 } },
    { -1, SHOT_MISSILE, { 0, -128 } },
    { 1, SHOT_MISSILE, { 0, -128 } },
    { -1, SHOT_MISSILE, { 0, -64 } },
    { 1, SHOT_MISSILE, { 0, -64 } },
};

// Sends a shot from an option as the missile.
static void M_Missile(
    SHOT *const shot, const MISSILE *const missile, const uint8_t damage)
{
    ShotPool_MoveToOption(shot, missile->side, 0);
    shot->kind = missile->kind;
    shot->velocity = missile->velocity;
    shot->pattern = SHOT_OPTION_PATTERN;
    shot->damage = damage;
}

// Puts stars in a row 16 pixels apart, centered on the player, flying
// straight up. Returns the next star's offset.
static int16_t M_Star(
    SHOT *const shot, const int16_t offset, const uint8_t damage)
{
    shot->position.x = Math16_Wrap(shot->position.x + offset);
    shot->damage = damage;
    shot->velocity.y = -192;
    return (int16_t)(offset + 256);
}

static void M_Level2(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 1, 2);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i == 1) {
            ShotPool_Aim(shot, ShotPool_RandomAngle(0xb8, 0xc8));
            shot->damage = 8;
        } else {
            M_Missile(shot, &m_Missiles2[i - 2], 16);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level3(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 2, 4);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 2) {
            shot->position.x =
                Math16_Wrap(shot->position.x + (i == 2 ? -128 : 128));
            shot->damage = 7;
        } else {
            M_Missile(shot, &m_Missiles3[i - 3], 13);
        }
        if (--i == 0) {
            break;
        }
    }
}

// Levels 4 and 5: a fan of three stars.
static void M_Fan(
    const uint8_t cycle, const uint8_t first, const uint8_t step,
    const MISSILE missiles[6], const uint8_t damage)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 3, 6);
    if (i == 0) {
        return;
    }
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 3) {
            angle = (uint8_t)((i == 3 ? first : angle) + step);
            shot->damage = 6;
            ShotPool_Aim(shot, angle);
        } else {
            M_Missile(shot, &missiles[i - 4], damage);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level4(const uint8_t cycle)
{
    M_Fan(cycle, 0xb4, 6, m_Missiles4, 12);
}

static void M_Level5(const uint8_t cycle)
{
    M_Fan(cycle, 0xb2, 7, m_Missiles5, 11);
}

// Levels 6 to 9: a row of stars.
static void M_Row(
    const uint8_t cycle, const uint8_t stars, const uint8_t star_damage,
    const MISSILE *const missiles, const uint8_t missile_count,
    const uint8_t missile_damage)
{
    uint8_t i = ShotPool_CountVolley(
        cycle, SHOT_EVERY_6, SHOT_EVERY_18, stars, missile_count);
    if (i == 0) {
        return;
    }
    int16_t offset = (int16_t)(128 - stars / 2 * 256);
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= stars) {
            offset = M_Star(shot, offset, star_damage);
        } else {
            M_Missile(shot, &missiles[i - stars - 1], missile_damage);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level6(const uint8_t cycle)
{
    M_Row(cycle, 4, 5, m_Missiles6, 8, 11);
}

static void M_Level7(const uint8_t cycle)
{
    M_Row(cycle, 4, 5, m_Missiles7, 10, 11);
}

static void M_Level8(const uint8_t cycle)
{
    M_Row(cycle, 4, 4, m_Missiles7, 10, 10);
}

static void M_Level9(const uint8_t cycle)
{
    M_Row(cycle, 6, 4, m_Missiles9, 12, 9);
}

const SHOT_POOL_STRATEGY g_ShotPoolMarisa = {
    .fire = {
        M_Level2,
        M_Level3,
        M_Level4,
        M_Level5,
        M_Level6,
        M_Level7,
        M_Level8,
        M_Level9,
    },
};
