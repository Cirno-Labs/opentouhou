#include "th04/shot_pool.h"

static const uint8_t m_ACount[] = { 1, 2, 3, 3, 3, 5, 7, 7 };
static const uint8_t m_BCount[] = { 1, 2, 3, 3, 3, 3, 5, 7 };
static const uint8_t m_ADamage[] = { 8, 8, 7, 7, 7, 6 };
static const int16_t m_BAngles[] = { -57, -50, -71, -78 };

static uint8_t M_CountA(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    const bool extra = ShotPool_CountExtra(level != 8, level <= 4 ? 3 : 2);
    volley->angle = level == 5 || level == 6 ? -72 : -70;
    return m_ACount[level - 2] + ((level != 8 && extra) ? 2 : 0);
}

static void M_ShootA(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    if (level == 2 && remaining == 1) {
        Shot_Aim(shot, ShotPool_Jitter(15, -72));
        shot->pattern = 28;
        shot->damage = 10;
    } else if (level == 3 && remaining <= 2) {
        Shot_Offset(shot, remaining == 2 ? -8 : 8);
        shot->pattern = 28;
        shot->damage = 9;
    } else if (level >= 4 && remaining <= 3) {
        Shot_Aim(shot, volley->angle);
        volley->angle += level == 5 || level == 6 ? 8 : 6;
        shot->pattern = 28;
        shot->damage = m_ADamage[level - 4];
    } else if (level >= 7 && remaining <= 5) {
        Shot_Offset(shot, remaining == 5 ? -24 : 24);
        Shot_Aim(shot, remaining == 5 ? -72 : -56);
        shot->pattern = 28;
        shot->damage = 7;
    } else {
        const int left_remaining = level == 2 //
            ? 3
            : level == 3 //
                ? 4
                : level <= 6 //
                    ? 5
                    : remaining <= 7 //
                        ? 7
                        : 9;
        const bool left = remaining == left_remaining;
        Shot_Offset(shot, left ? -24 : 24);
        shot->pattern = 30;
        shot->damage = level <= 3 //
            ? 10
            : level <= 5 //
                ? 9
                : level == 6 //
                    ? 8
                    : 7;
        if (level == 9 && remaining <= 7) {
            shot->damage = 5;
            if (volley->target) {
                Shot_Home(
                    shot, volley->player, volley->homing,
                    ShotPool_Jitter(7, -4));
            } else {
                Shot_Aim(shot, remaining == 7 ? -76 : -52);
            }
        } else if (volley->target) {
            const int16_t offset = level == 9 ? 0 : ShotPool_Jitter(7, -4);
            Shot_Home(shot, volley->player, volley->homing, offset);
        }
    }
}

static uint8_t M_CountB(SHOT_VOLLEY *const volley)
{
    const uint8_t level = volley->level;
    const bool extra = ShotPool_CountExtra(true, level <= 3 ? 3 : 2);
    volley->angle = level >= 8 ? -72 : -70;
    return m_BCount[level - 2] + (extra ? (level <= 4 ? 2 : 4) : 0);
}

static void M_ShootB(
    SHOT_VOLLEY *const volley, SHOT *const shot, const uint8_t remaining)
{
    const uint8_t level = volley->level;
    const uint8_t core =
        level == 2 ? 1 : (level == 3 ? 2 : (level <= 7 ? 3 : 5));
    if (remaining <= core) {
        if (level == 2) {
            Shot_Aim(shot, ShotPool_Jitter(15, -72));
        } else if (level == 3) {
            Shot_Offset(shot, remaining == 2 ? -8 : 8);
        } else {
            Shot_Aim(shot, volley->angle);
            volley->angle += level == 5 ? 7 : (level >= 8 ? 4 : 6);
        }
        shot->pattern = 28;
        shot->damage = level <= 2 ? 10 : (level <= 4 ? 9 : 8);
        return;
    }
    int16_t angle = -54;
    if (level <= 4) {
        const bool left = remaining == core + 2;
        Shot_Offset(shot, left ? -24 : 24);
        angle = left ? -72 : -56;
    } else if (level <= 8) {
        angle = m_BAngles[remaining - core - 1];
        Shot_Offset(shot, remaining - core >= 3 ? -24 : 24);
    } else {
        switch (remaining) {
        case 11:
        case 10:
            angle = -64;
            break;
        case 9:
            angle = -84;
            break;
        case 8:
            angle = -44;
            break;
        case 7:
            angle = -74;
            break;
        default:
            angle = -54;
            break;
        }
        Shot_Offset(shot, (remaining & 1) != 0 ? -24 : 24);
    }
    Shot_Aim(shot, angle);
    shot->pattern = 32;
    shot->damage = level == 2 ? 10 : 9;
}

const SHOT_POOL_STRATEGY g_ShotPoolReimu = {
    .weapons = {
        [SHOT_A] = {
            .pattern = 28,
            .count = M_CountA,
            .shoot = M_ShootA,
        },
        [SHOT_B] = {
            .pattern = 28,
            .count = M_CountB,
            .shoot = M_ShootB,
        },
    },
};
