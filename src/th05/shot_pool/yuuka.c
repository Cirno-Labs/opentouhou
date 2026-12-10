#include "th05/shot_pool.h"

// Yuuka: main shots ahead, with options that spread wider every 9 frames.

// One option shot: the option's side and its angle.
typedef struct {
    int8_t side;
    uint8_t angle;
} OPTION_SHOT;

// Places main shot i, counted from 1, and aims it; angle carries a fan
// from shot to shot.
typedef void (*MAIN_SHOT)(SHOT *shot, uint8_t i, uint8_t *angle);

static const OPTION_SHOT m_Options3[] = { { 1, 0xc8 }, { -1, 0xb8 } };
static const OPTION_SHOT m_Options5[] = {
    { -1, 0xb2 },
    { 1, 0xce },
    { -1, 0xba },
    { 1, 0xc6 },
};

static const OPTION_SHOT m_Options6[] = {
    { -1, 0xb0 },
    { 1, 0xd0 },
    { -1, 0xb8 },
    { 1, 0xc8 },
};

static const OPTION_SHOT m_Options7[] = {
    { -1, 0xb0 }, { 1, 0xd0 },  { -1, 0xb7 },
    { 1, 0xc9 },  { -1, 0xbe }, { 1, 0xc2 },
};

static const OPTION_SHOT m_Options9[] = {
    { -1, 0xa8 }, { 1, 0xd8 }, { -1, 0xb0 }, { 1, 0xd0 },
    { -1, 0xb8 }, { 1, 0xc8 }, { -1, 0xc1 }, { 1, 0xbf },
};

static const uint8_t m_Angles4[] = { 0xba, 0xc0, 0xc0, 0xc6 };
static const int16_t m_Offsets4[] = { 0, -128, 128, 0 };
static const uint8_t m_Angles5[] = { 0xb4, 0xba, 0xc0, 0xc6, 0xcc };

static void M_Option(SHOT *const shot, const int8_t side)
{
    ShotPool_MoveToOption(shot, side, 0);
    shot->pattern = SHOT_OPTION_PATTERN;
    shot->damage = 6;
}

// The main shots of level 3, 8 pixels left and right, flying straight.
static void M_Pair(SHOT *const shot, const uint8_t i, uint8_t *const angle)
{
    shot->position.x = Math16_Wrap(shot->position.x + (i == 2 ? -128 : 128));
    shot->damage = 8;
}

// The main shots of levels 4 and 5, in a fan from the left.
static void M_Fan(SHOT *const shot, const uint8_t i, uint8_t *const angle)
{
    if (i == 3) {
        *angle = 0xb4;
    }
    shot->damage = 7;
    *angle += 6;
    ShotPool_Aim(shot, *angle);
}

// The four main shots of levels 6 and 7.
static void M_Four(SHOT *const shot, const uint8_t i, uint8_t *const angle)
{
    *angle = m_Angles4[i - 1];
    shot->position.x = Math16_Wrap(shot->position.x + m_Offsets4[i - 1]);
    shot->damage = 7;
    ShotPool_Aim(shot, *angle);
}

// The five main shots of levels 8 and 9.
static void M_Five(SHOT *const shot, const uint8_t i, uint8_t *const angle)
{
    *angle = m_Angles5[i - 1];
    shot->damage = 7;
    ShotPool_Aim(shot, *angle);
}

// Fires mains main shots and, on the 9-frame bit, the option shots above
// them. Without the main shots' bit, the last option shot ends the volley.
static void M_Volley(
    const uint8_t cycle, const MAIN_SHOT main, const uint8_t mains,
    const OPTION_SHOT *const options, const uint8_t option_count)
{
    uint8_t i = ShotPool_CountVolley(
        cycle, SHOT_EVERY_6, SHOT_EVERY_9, mains, option_count);
    if (i == 0) {
        return;
    }
    const bool with_main = (cycle & SHOT_EVERY_6) != 0;
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i <= mains) {
            main(shot, i, &angle);
        } else {
            const OPTION_SHOT *const option = &options[i - mains - 1];
            if (i == mains + 1 && !with_main) {
                i = 1;
            }
            M_Option(shot, option->side);
            ShotPool_Aim(shot, option->angle);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level2(const uint8_t cycle)
{
    uint8_t i = ShotPool_CountVolley(cycle, SHOT_EVERY_6, SHOT_EVERY_18, 1, 2);
    if (i == 0) {
        return;
    }
    uint8_t angle = 0;
    SHOT *shot = nullptr;
    while ((shot = ShotPool_Add()) != nullptr) {
        if (i == 1) {
            angle = ShotPool_RandomAngle(0xb8, 0xc8);
            shot->damage = 9;
        } else {
            const bool left = i == 3;
            M_Option(shot, left ? -1 : 1);
            angle = left ? 0xb8 : 0xc8;
        }
        ShotPool_Aim(shot, angle);
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level3(const uint8_t cycle)
{
    M_Volley(cycle, M_Pair, 2, m_Options3, 2);
}

// The options fire at random angles.
static void M_Level4(const uint8_t cycle)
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
            M_Fan(shot, i, &angle);
        } else {
            if (i == 5) {
                M_Option(shot, -1);
                angle = ShotPool_RandomAngle(0xb4, 0xbc);
            } else {
                M_Option(shot, 1);
                angle = ShotPool_RandomAngle(0xc4, 0xcc);
                if (!with_main) {
                    i = 1;
                }
            }
            ShotPool_Aim(shot, angle);
        }
        if (--i == 0) {
            break;
        }
    }
}

static void M_Level5(const uint8_t cycle)
{
    M_Volley(cycle, M_Fan, 3, m_Options5, 4);
}

static void M_Level6(const uint8_t cycle)
{
    M_Volley(cycle, M_Four, 4, m_Options6, 4);
}

static void M_Level7(const uint8_t cycle)
{
    M_Volley(cycle, M_Four, 4, m_Options7, 6);
}

static void M_Level8(const uint8_t cycle)
{
    M_Volley(cycle, M_Five, 5, m_Options7, 6);
}

static void M_Level9(const uint8_t cycle)
{
    M_Volley(cycle, M_Five, 5, m_Options9, 8);
}

const SHOT_POOL_STRATEGY g_ShotPoolYuuka = {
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
