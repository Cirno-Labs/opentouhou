#include "th05/shot_pool.h"

// Mima: fast option shots every third frame, with main shots ahead.

// One option shot: the option's side, how much further out it starts,
// and its velocity.
typedef struct {
    int8_t side;
    uint8_t distance;
    MATH16_VECTOR velocity;
} OPTION_SHOT;

static const OPTION_SHOT m_Options2[] = {
    { 1, 0, { 0, -320 } },
    { -1, 0, { 0, -320 } },
};

static const OPTION_SHOT m_Options4[] = {
    { 1, 0, { 16, -320 } },
    { -1, 0, { -16, -320 } },
    { 1, 0, { 0, -320 } },
    { -1, 0, { 0, -320 } },
};

static const OPTION_SHOT m_Options5[] = {
    { -1, 0, { 16, -320 } },
    { 1, 0, { -16, -320 } },
    { 1, 0, { 0, -320 } },
    { -1, 0, { 0, -320 } },
};

static const OPTION_SHOT m_Options6[] = {
    { 1, 0, { 16, -320 } },
    { -1, 0, { -16, -320 } },
    { 1, 0, { -8, -320 } },
    { -1, 0, { 8, -320 } },
};

static const OPTION_SHOT m_Options7[] = {
    { 1, 4, { 16, -320 } }, { -1, 4, { -16, -320 } }, { 1, 0, { -8, -320 } },
    { -1, 0, { 8, -320 } }, { 1, 0, { 0, -320 } },    { -1, 0, { 0, -320 } },
};

static const OPTION_SHOT m_Options8[] = {
    { 1, 8, { 28, -320 } }, { -1, 8, { -28, -320 } }, { 1, 0, { -8, -320 } },
    { -1, 0, { 8, -320 } }, { 1, 0, { 0, -320 } },    { -1, 0, { 0, -320 } },
};

static const OPTION_SHOT m_Options9[] = {
    { 1, 8, { 42, -288 } }, { -1, 8, { -42, -288 } }, { 1, 0, { -8, -320 } },
    { -1, 0, { 8, -320 } }, { 1, 0, { 8, -320 } },    { -1, 0, { -8, -320 } },
};

static const uint8_t m_Angles9[] = { 0xb8, 0xc0, 0xc0, 0xc8 };
static const int16_t m_Offsets9[] = { 0, -128, 128, 0 };

// Sends shot i of the option shots, counted from 1.
static void M_Option(
    SHOT *const shot, const OPTION_SHOT *const options, const uint8_t i,
    const uint8_t damage)
{
    const OPTION_SHOT *const option = &options[i - 1];
    ShotPool_MoveToOption(shot, option->side, option->distance);
    shot->velocity = option->velocity;
    shot->pattern = SHOT_OPTION_PATTERN;
    shot->damage = damage;
}

// Puts the main shots of levels 3 and 4 8 pixels left and right.
static void M_Pair(SHOT *const shot, const bool left)
{
    shot->position.x = Math16_Wrap(shot->position.x + (left ? -128 : 128));
    shot->velocity.y = -192;
    shot->damage = 7;
}

static void M_Level2(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_3, SHOT_EVERY_6, 2, 1);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 2) {
            M_Option(shot, m_Options2, i, 5);
        } else {
            ShotPool_Aim(shot, ShotPool_RandomAngle(0xb8, 0xc8));
            shot->damage = 8;
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level3(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_3, SHOT_EVERY_6, 2, 2);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 2) {
            M_Option(shot, m_Options2, i, 5);
        } else {
            M_Pair(shot, i == 4);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level4(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_3, SHOT_EVERY_6, 4, 2);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 4) {
            M_Option(shot, m_Options4, i, 4);
        } else {
            M_Pair(shot, i == 6);
        }
        if (--i == 0) {
            break;
        }
    }
}

// Levels 5 to 8: a fan of three main shots.
static void M_Fan(
    const uint8_t cycle, const OPTION_SHOT *const options,
    const uint8_t option_count)
{
    uint8_t i = ShotPool_CountVolley(
        cycle, SHOT_EVERY_3, SHOT_EVERY_6, option_count, 3);
    if (i == 0) {
        return;
    }
    uint8_t angle = 0xba;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= option_count) {
            M_Option(shot, options, i, 4);
        } else {
            ShotPool_Aim(shot, angle);
            angle += 6;
            shot->damage = 7;
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level5(const uint8_t cycle)
{
    M_Fan(cycle, m_Options5, 4);
}

static void M_Level6(const uint8_t cycle)
{
    M_Fan(cycle, m_Options6, 4);
}

static void M_Level7(const uint8_t cycle)
{
    M_Fan(cycle, m_Options7, 6);
}

static void M_Level8(const uint8_t cycle)
{
    M_Fan(cycle, m_Options8, 6);
}

static void M_Level9(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_3, SHOT_EVERY_6, 6, 4);
    if (i == 0) {
        return;
    }
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= 6) {
            M_Option(shot, m_Options9, i, 4);
        } else {
            shot->position.x =
                Math16_Wrap(shot->position.x + m_Offsets9[i - 7]);
            ShotPool_Aim(shot, m_Angles9[i - 7]);
            shot->damage = 7;
        }
        if (--i == 0) {
            break;
        }
    }
}

const SHOT_POOL_STRATEGY g_ShotPoolMima = {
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
