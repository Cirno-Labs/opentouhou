#include "th05/shot_pool.h"

// Reimu: a forward fan, with homing amulets from the options.

// Fans out the forward shots: shot left_i restarts the fan at first, and
// each shot turns it by step.
static uint8_t M_Forward(
    SHOT *const shot, const uint8_t i, const uint8_t left_i,
    const uint8_t first, const uint8_t step, const uint8_t angle)
{
    shot->damage = 9;
    return (uint8_t)((i == left_i ? first : angle) + step);
}

// Sends the outer option shots at fixed angles.
static uint8_t M_SpreadConstant(
    SHOT *const shot, const uint8_t i, const uint8_t left_i)
{
    const bool left = i == left_i;
    ShotPool_MoveToOption(shot, left ? -1 : 1, 0);
    return left ? 0xb8 : 0xc8;
}

// Sends the outer option shots at random angles. Without the main shots,
// the right one ends the volley.
static uint8_t M_SpreadRandom(
    SHOT *const shot, uint8_t *const i, const uint8_t left_i,
    const bool with_main)
{
    if (*i == left_i) {
        ShotPool_MoveToOption(shot, -1, 0);
        return ShotPool_RandomAngle(0xb6, 0xba);
    }
    ShotPool_MoveToOption(shot, 1, 0);
    if (!with_main) {
        *i = 1;
    }
    return ShotPool_RandomAngle(0xc6, 0xca);
}

static void M_Homing(SHOT *const shot, const uint8_t damage)
{
    shot->pattern = SHOT_OPTION_PATTERN;
    shot->damage = damage;
    shot->kind = SHOT_HOMING;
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
            shot->damage = 10;
        } else {
            ShotPool_Aim(shot, M_SpreadConstant(shot, i, 3));
            M_Homing(shot, 4);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level3(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 2, 2);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 2) {
            shot->position.x =
                Math16_Wrap(shot->position.x + (i == 2 ? -128 : 128));
            shot->damage = 9;
        } else {
            ShotPool_Aim(shot, M_SpreadConstant(shot, i, 4));
            M_Homing(shot, 4);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level4(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 3, 2);
    if (i == 0) {
        return;
    }
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 3) {
            angle = M_Forward(shot, i, 3, 0xb4, 6, angle);
        } else {
            angle = M_SpreadConstant(shot, i, 5);
            M_Homing(shot, 3);
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

// Levels 5 and 6.
static void M_Level5(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_9, 3, 2);
    if (i == 0) {
        return;
    }
    const bool with_main = (cycle & SHOT_EVERY_6) != 0;
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 3) {
            angle = M_Forward(shot, i, 3, 0xb2, 7, angle);
        } else {
            angle = M_SpreadRandom(shot, &i, 5, with_main);
            M_Homing(shot, 3);
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level7(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_9, 5, 2);
    if (i == 0) {
        return;
    }
    const bool with_main = (cycle & SHOT_EVERY_6) != 0;
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 5) {
            angle = M_Forward(shot, i, 5, 0xb1, 5, angle);
        } else {
            angle = M_SpreadRandom(shot, &i, 7, with_main);
            M_Homing(shot, 3);
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level8(const uint8_t cycle)
{
    if ((cycle & SHOT_EVERY_6) == 0) {
        return;
    }
    uint8_t i = 7;
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 5) {
            angle = M_Forward(shot, i, 5, 0xb1, 5, angle);
        } else {
            angle = M_SpreadRandom(shot, &i, 7, true);
            M_Homing(shot, 3);
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level9(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_9, 7, 2);
    if (i == 0) {
        return;
    }
    const bool with_main = (cycle & SHOT_EVERY_6) != 0;
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 5) {
            angle = M_Forward(shot, i, 5, 0xb1, 5, angle);
        } else {
            if (i <= 7) {
                angle = M_SpreadConstant(shot, i, 7);
            } else if (i == 9) {
                ShotPool_MoveToOption(shot, -1, 0);
                angle = 0xaa;
            } else {
                ShotPool_MoveToOption(shot, 1, 0);
                angle = 0xd6;
                if (!with_main) {
                    i = 1;
                }
            }
            M_Homing(shot, 2);
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

const SHOT_POOL_STRATEGY g_ShotPoolReimu = {
    .fire = {
        M_Level2,
        M_Level3,
        M_Level4,
        M_Level5,
        M_Level5,
        M_Level7,
        M_Level8,
        M_Level9,
    },
};
