#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "tests/th03/fakes/extra.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/effect_pool.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/shot_pool.h"

#include <string.h>

static BOSS_INPUT m_Input;
static GFX_COLOR m_Colors[16];

// Checks that player 0 owns every special attack added.
static void M_CheckOwners(void)
{
    for (size_t i = 0; i < fake_Extra.special_count; i++) {
        CHECK_EQ_INT(fake_Extra.specials[i].owner, 0);
    }
}

static void M_Tick(void)
{
    BulletPool_BeginUpdate();
    Boss_Update(0, &m_Input);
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
    EffectPool_Init();
    BulletPool_Init();
    ShotPool_Init();
    Collision_Init();
    Combat_Init();
    Boss_Init(characters);
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 1);
    Random_Reset();
    RANDOM_STATE state = *g_Random;
    state.ring[0] = 7;
    state.ring[1] = choice;
    FakeRandom_Set(&state);
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.palette = m_Colors;
    memset(&fake_Extra, 0, sizeof(fake_Extra));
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
    CHECK_EQ_INT(fake_Extra.special_count, 0);
    M_Tick();
    CHECK_EQ_INT(fake_Extra.special_count, 2);
    CHECK_EQ_INT(fake_Extra.specials[0].center.x, first_left);
    CHECK_EQ_INT(fake_Extra.specials[1].center.x, first_right);
    CHECK_EQ_INT(fake_Extra.specials[0].center.y, 5888);
    CHECK_EQ_INT(fake_Extra.specials[1].center.y, 5888);
    M_Advance(15);
    CHECK_EQ_INT(fake_Extra.special_count, 2);
    M_Tick();
    CHECK_EQ_INT(fake_Extra.special_count, 4);
    CHECK_EQ_INT(fake_Extra.specials[2].center.x, second_left);
    CHECK_EQ_INT(fake_Extra.specials[3].center.x, second_right);
    M_CheckOwners();
}

TEST(marisa_narrow_columns_start_at_frame_64_and_wait_16_ticks_between_pairs)
{
    M_CheckColumns(4, 512, 4096, 1280, 3328);
}

TEST(marisa_wide_columns_use_their_own_positions_with_the_same_launch_clock)
{
    M_CheckColumns(8, 128, 4480, 896, 3712);
}
