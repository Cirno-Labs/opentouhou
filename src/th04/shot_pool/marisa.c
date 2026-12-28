#include "th04/shot_pool.h"

static const uint8_t m_BCount[] = { 3, 4, 4, 5, 7, 7, 8, 10 };
static const int16_t m_Offsets4[] = { -16, -32, 16, 32 };
static const int16_t m_Offsets6[] = { -16, -32, -48, 16, 32, 48 };

static void M_PrepareA(const SHOT_VOLLEY *const volley)
{
    ShotPool_FireLaser(volley->level, volley->player, volley->options);
}

static uint8_t M_CountA(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    volley->angle = level <= 7 ? -72 : -76;
    return level == 2 ? 1 : (level <= 4 ? 2 : (level <= 7 ? 3 : 5));
}

static void M_ShootA(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    shot->pattern = 34;
    if (level == 2) {
        Shot_Aim(shot, ShotPool_Jitter(7, -68));
        shot->damage = 9;
    } else if (level <= 4) {
        Shot_Offset(shot, remaining == 2 ? -8 : 8);
        shot->damage = 9;
    } else {
        Shot_Aim(shot, volley->angle);
        volley->angle += level <= 7 ? 8 : 6;
        shot->damage = level <= 7 ? 8 : 7;
    }
}

static uint8_t M_CountB(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    volley->angle = level <= 6 ? -72 : -74;
    return m_BCount[level - 2];
}

static void M_ShootB(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    const uint8_t core =
        level == 2 ? 1 : (level <= 4 ? 2 : (level <= 7 ? 3 : 4));
    if (remaining > core) {
        shot->pattern = 36;
        shot->damage = level <= 4 ? 6 : (level <= 8 ? 5 : 4);
        if (level <= 5) {
            Shot_Offset(shot, remaining == core + 2 ? -24 : 24);
            if (level >= 4) {
                shot->velocity = Math16_ToVector(256, ShotPool_Jitter(7, -68));
            } else {
                shot->velocity.y = -256;
            }
        } else {
            const int16_t *const offsets = level == 9 ? m_Offsets6 : m_Offsets4;
            Shot_Offset(shot, offsets[remaining - core - 1]);
            shot->velocity.y = -256;
        }
        return;
    }
    shot->pattern = 34;
    if (level == 2) {
        Shot_Aim(shot, ShotPool_Jitter(7, -68));
        shot->damage = 10;
    } else if (level <= 4) {
        Shot_Offset(shot, remaining == 2 ? -8 : 8);
        shot->damage = 9;
    } else {
        if (level >= 8 && remaining == 3) {
            Shot_Offset(shot, -8);
        }
        if (level >= 8 && remaining == 2) {
            Shot_Offset(shot, 8);
        }
        Shot_Aim(shot, volley->angle);
        if (!(level >= 8 && remaining == 3)) {
            volley->angle += level <= 6 ? 8 : 10;
        }
        shot->damage = level <= 6 ? 9 : 8;
    }
}

const SHOT_POOL_STRATEGY g_ShotPoolMarisa = {
    .weapons = {
        [SHOT_A] = {
            .pattern = 34,
            .prepare = M_PrepareA,
            .count = M_CountA,
            .shoot = M_ShootA,
        },
        [SHOT_B] = {
            .pattern = 34,
            .count = M_CountB,
            .shoot = M_ShootB,
        },
    },
};
