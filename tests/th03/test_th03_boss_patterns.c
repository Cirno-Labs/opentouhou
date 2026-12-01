#include "tests/test.h"
#include "th03/audio.h"
#include "th03/bosses/boss.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/effects.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/shots.h"

static RANDOM m_Random;
static BOSS_INPUT m_Input;
static GFX_COLOR m_Colors[16];
static MATH16_VECTOR m_Positions[16];
static size_t m_Count;

void Audio_PlayEffect(const int16_t sound)
{
}

void Audio_ResetEffects(void)
{
}

void Extra_Add(
    const uint8_t owner, const MATH16_VECTOR center, RANDOM *const random,
    const PLAYFIELD_FRAME *const frame)
{
}

void Extra_AddSpecial(
    const uint8_t owner, const MATH16_VECTOR center, const uint8_t angle,
    const uint8_t mode, const PLAYFIELD_FRAME *const frame)
{
    CHECK_EQ_INT(owner, 0);
    CHECK(m_Count < ARRAY_SIZE(m_Positions));
    m_Positions[m_Count++] = center;
}

static void M_Tick(void)
{
    Bullets_BeginUpdate();
    Boss_Update(0, &m_Random, &m_Input);
    m_Input.frame++;
    m_Input.combat.frame.result_frame++;
}

static void M_Advance(const size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        M_Tick();
    }
}

static void M_Begin(const uint8_t choice)
{
    const uint8_t characters[2] = { 2, 2 };
    const uint8_t levels[2] = { 1, 1 };
    Player_Init(characters);
    Charge_Init(characters);
    Effects_Init();
    Bullets_Init();
    Shots_Init();
    Collision_Init();
    Combat_Init();
    Boss_Init(characters);
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 1);
    Random_Init(&m_Random, 1);
    m_Random.bytes[0] = 7;
    m_Random.bytes[1] = choice;
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.palette = m_Colors;
    m_Count = 0;
    CHECK(Gauge_CheckCombo(0, 5120));
    Gauge_ActivatePending(0);
    M_Advance(180);
}

static void M_CheckColumns(
    const uint8_t choice, const int16_t first_left, const int16_t first_right,
    const int16_t second_left, const int16_t second_right)
{
    M_Begin(choice);
    M_Advance(63);
    CHECK_EQ_INT(m_Count, 0);
    M_Tick();
    CHECK_EQ_INT(m_Count, 2);
    CHECK_EQ_INT(m_Positions[0].x, first_left);
    CHECK_EQ_INT(m_Positions[1].x, first_right);
    CHECK_EQ_INT(m_Positions[0].y, 5888);
    CHECK_EQ_INT(m_Positions[1].y, 5888);
    M_Advance(15);
    CHECK_EQ_INT(m_Count, 2);
    M_Tick();
    CHECK_EQ_INT(m_Count, 4);
    CHECK_EQ_INT(m_Positions[2].x, second_left);
    CHECK_EQ_INT(m_Positions[3].x, second_right);
}

TEST(marisa_narrow_columns_start_at_frame_64_and_wait_16_ticks_between_pairs)
{
    M_CheckColumns(4, 512, 4096, 1280, 3328);
}

TEST(marisa_wide_columns_use_their_own_positions_with_the_same_launch_clock)
{
    M_CheckColumns(8, 128, 4480, 896, 3712);
}

void Audio_UpdateEffects(void)
{
}
