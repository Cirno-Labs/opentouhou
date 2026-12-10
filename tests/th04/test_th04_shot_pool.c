#include "tests/test.h"
#include "th04/background.h"
#include "th04/display/video.h"
#include "th04/hud.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "pc98/zun/random.h"

static const uint8_t m_Powers[] = { 1, 6, 12, 16, 24, 32, 48, 72, 96, 128 };
static const uint16_t m_Damage[2][2][10] = {
    {
        { 10, 10, 18, 20, 18, 18, 16, 16, 16, 14 },
        { 10, 10, 18, 18, 19, 21, 21, 21, 22, 22 },
    },
    {
        { 10, 10, 16, 18, 18, 18, 18, 18, 19, 19 },
        { 10, 10, 12, 14, 14, 13, 12, 12, 13, 10 },
    },
};

static uint8_t m_Bytes[100 * 160];
static const BFNT_PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 100,
    .bytes = m_Bytes,
};

static uint32_t m_Score;
static unsigned m_Adds;
static unsigned m_HudCalls;
static unsigned m_Invalidations;
static uint16_t m_LastWidth;
static uint16_t m_LastHeight;
static const BACKGROUND m_Background;
const BACKGROUND *const g_Background = &m_Background;

void Score_Add(const uint32_t points)
{
    m_Score += points;
    m_Adds++;
}

void Hud_DrawPower(const uint8_t power, const uint8_t level)
{
    CHECK_EQ_INT(power, g_ShotPower->power);
    CHECK_EQ_INT(level, g_ShotPower->level);
    m_HudCalls++;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    m_Invalidations++;
    m_LastWidth = width;
    m_LastHeight = height;
}

static void M_Begin(const CHARACTER character, const SHOT_TYPE type)
{
    m_Score = 0;
    m_Adds = 0;
    m_HudCalls = 0;
    m_Invalidations = 0;
    memset(m_Bytes, 0, sizeof(m_Bytes));
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    SparkPool_Begin();
    ShotPool_Begin(character, type, &m_Patterns);
}

static void M_End(void)
{
    ShotPool_End();
    SparkPool_End();
}

TEST(all_four_loadouts_and_ten_power_levels_hit_the_cached_volley)
{
    const MATH16_VECTOR player = { 192 * 16, 320 * 16 };
    const MATH16_VECTOR absent = { -15984, -15984 };
    const MATH16_VECTOR radius = { 1600, 1600 };
    for (CHARACTER character = 0; character < CHARACTER_COUNT; character++) {
        for (SHOT_TYPE type = 0; type < SHOT_COUNT; type++) {
            for (size_t level = 0; level < 10; level++) {
                M_Begin(character, type);
                SHOT_TAIL_VALUES tail = {};
                ShotPool_SetPower(m_Powers[level]);
                CHECK_EQ_INT(m_HudCalls, 0);
                ShotPool_RefreshLevel();
                CHECK_EQ_INT(g_ShotPower->level, level);
                CHECK_EQ_INT(m_HudCalls, 1);
                CHECK(ShotPool_UpdateFire(true, player, player, absent, &tail));
                ShotPool_Update(player);
                const uint16_t damage =
                    ShotPool_Hit(player, radius, false, false, 0);
                CHECK_EQ_INT(damage, m_Damage[character][type][level]);
                CHECK_EQ_INT(m_Score, damage);
                CHECK_EQ_INT(m_Adds, 1);
                CHECK_EQ_INT(
                    ShotPool_Hit(player, radius, false, false, 0), damage);
                CHECK_EQ_INT(m_Score, damage * 2);
                M_End();
            }
        }
    }
}

TEST(released_trigger_keeps_two_volleys_and_stage_resets_keep_power_overflow)
{
    M_Begin(CHARACTER_REIMU, SHOT_A);
    const MATH16_VECTOR player = { 3072, 5120 };
    const MATH16_VECTOR absent = { -15984, -15984 };
    SHOT_TAIL_VALUES tail = {};
    for (unsigned frame = 0; frame < 20; frame++) {
        CHECK_EQ_INT(
            ShotPool_UpdateFire(frame == 0, player, player, absent, &tail),
            frame == 0 || frame == 6 || frame == 12);
    }
    ShotPool_SetPower(128);
    ShotPool_RefreshLevel();
    for (size_t i = 0; i < 50; i++) {
        CHECK_EQ_INT(ShotPool_AddOverflow(1), i < 42 ? i + 1 : 42);
    }
    ShotPool_ResetPool();
    ShotPool_ResetFiring();
    CHECK_EQ_INT(g_ShotPower->power, 128);
    CHECK_EQ_INT(g_ShotPower->level, 9);
    CHECK_EQ_INT(g_ShotPower->overflow, 42);
    ShotPool_ResetOverflow();
    CHECK_EQ_INT(ShotPool_AddOverflow(5), 5);
    ShotPool_Update(player);
    const MATH16_VECTOR radius = { 1600, 1600 };
    CHECK_EQ_INT(ShotPool_Hit(player, radius, false, false, 0), 0);
    M_End();
    M_Begin(CHARACTER_MARISA, SHOT_A);
    CHECK_EQ_INT(g_ShotPower->power, 1);
    CHECK_EQ_INT(g_ShotPower->level, 0);
    CHECK_EQ_INT(g_ShotPower->overflow, 0);
    M_End();
}

TEST(laser_uses_old_options_and_bomb_division_precedes_laser_damage)
{
    M_Begin(CHARACTER_MARISA, SHOT_A);
    Video_Init(&g_HeapAllocator);
    const MATH16_VECTOR player = { 3072, 5120 };
    const MATH16_VECTOR old_options = { 1024, 4096 };
    const MATH16_VECTOR new_options = { 2048, 4608 };
    const MATH16_VECTOR absent = { -15984, -15984 };
    SHOT_TAIL_VALUES tail = {};
    ShotPool_SetPower(12);
    ShotPool_RefreshLevel();
    CHECK(ShotPool_UpdateFire(true, player, old_options, absent, &tail));
    ShotPool_Update(new_options);
    const MATH16_VECTOR center = { 2048, 2000 };
    const MATH16_VECTOR radius = { 400, 200 };
    CHECK_EQ_INT(ShotPool_Hit(center, radius, true, true, 0), 1);
    CHECK_EQ_INT(ShotPool_Hit(center, radius, true, true, 1), 6);
    ShotPool_Draw(0, false);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 132 + 3], 8);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 180 + 3], 8);
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 132 + 2], 0);
    ShotPool_Invalidate();
    CHECK_EQ_INT(m_LastWidth, 8);
    CHECK_EQ_INT(m_LastHeight, 256);
    ShotPool_LimitLaser();
    ShotPool_Update(new_options);
    CHECK_EQ_INT(ShotPool_Hit(center, radius, false, false, 1), 0);
    Video_Shutdown();
    M_End();
}

TEST(final_pool_slot_does_not_count_successes_toward_the_occupied_budget)
{
    M_Begin(CHARACTER_REIMU, SHOT_B);
    const MATH16_VECTOR player = { 3072, 5120 };
    const MATH16_VECTOR absent = { -15984, -15984 };
    SHOT_TAIL_VALUES tail = {
        .mask_color = 7,
        .background_state = 17,
        .background_fade = 255,
    };

    for (size_t i = 0; i < 12; i++) {
        tail.shapes[i].position.x = 0x1200;
        tail.shapes[i].position.y = 0x2345;
        tail.shapes[i].angle = 0x56;
        tail.shapes[i].speed = 0x78;
    }
    unsigned fired = 0;
    for (unsigned frame = 0; frame < 500 && fired < 67; frame++) {
        fired += ShotPool_UpdateFire(true, player, player, absent, &tail);
    }
    CHECK_EQ_INT(fired, 67);
    CHECK_EQ_INT(tail.mask_color, 7);
    CHECK_EQ_INT(tail.background_state, 17);
    ShotPool_SetPower(128);
    ShotPool_RefreshLevel();
    bool volley = false;
    for (unsigned frame = 0; frame < 20 && !volley; frame++) {
        volley = ShotPool_UpdateFire(true, player, player, absent, &tail);
    }
    CHECK(volley);
    CHECK_EQ_INT(tail.mask_color, 218);
    CHECK_EQ_INT(tail.background_state, 8);
    CHECK_EQ_INT(tail.background_fade, 255);
    CHECK_EQ_INT(tail.shapes[0].position.x, 1);
    CHECK_EQ_INT(tail.shapes[9].position.x, 1);
    CHECK_EQ_INT(tail.shapes[11].speed, 0x78);
    ShotPool_Update(player);
    const MATH16_VECTOR radius = { 1600, 1600 };
    CHECK_EQ_INT(ShotPool_Hit(player, radius, false, false, 0), 27);
    ShotPool_ResetPool();
    ShotPool_ResetFiring();
    ShotPool_SetPower(1);
    ShotPool_RefreshLevel();
    CHECK(ShotPool_UpdateFire(true, player, player, absent, &tail));
    CHECK_EQ_INT(tail.mask_color, 218);
    CHECK_EQ_INT(tail.background_state, 8);
    M_End();
}
