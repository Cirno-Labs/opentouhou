#include "tests/test.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/performance.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/spark_pool.h"
#include "th05/transition.h"

#include "pc98/zun/random.h"

#define SMALL_FIRST 20
#define SMALL_COUNT 300
#define LARGE_FIRST 4
#define LARGE_COUNT 20

static const BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static uint8_t m_SmallBytes[SMALL_COUNT * 160];
static uint8_t m_LargeBytes[LARGE_COUNT * 640];
static const BFNT_PATTERN_BANK m_Small = {
    .width = 16,
    .height = 16,
    .count = SMALL_COUNT,
    .bytes = m_SmallBytes,
};

static const BFNT_PATTERN_BANK m_Large = {
    .width = 32,
    .height = 32,
    .count = LARGE_COUNT,
    .bytes = m_LargeBytes,
};

// MAIN's global pattern 0 is the first hero image.
static uint8_t m_HeroBytes[960];
static const BFNT_PATTERN_BANK m_Hero = {
    .width = 32,
    .height = 48,
    .count = 1,
    .bytes = m_HeroBytes,
};

static BFNT_PATTERN_IMAGE m_Patterns[256];

static uint8_t m_Performance;
static uint32_t m_Score;
static uint32_t m_Bonus;
static uint16_t m_Rewards[400];
static unsigned m_RewardCount;
static unsigned m_TinyCount;
static unsigned m_PelletCount;
static unsigned m_InvalidateCount;
static unsigned m_OverrunCount;
static const BFNT_PATTERN_BANK *m_Banks[400];
static uint16_t m_Images[400];

uint8_t Performance_GetValue(void)
{
    return m_Performance;
}

uint8_t Performance_TuneSpeed(const uint8_t speed)
{
    const uint8_t half = speed / 2;
    const uint8_t value =
        (uint8_t)(((uint16_t)(half * m_Performance) >> 5) + half);
    return value > 128 ? 128 : value < 8 ? 8 : value;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void Score_AddGraze(void)
{
}

void Hud_DrawGraze(const uint16_t count)
{
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
}

void Transition_SetBonus(const uint32_t points)
{
    m_Bonus = points;
}

void Transition_ShowPopup(const TRANSITION_POPUP popup)
{
    CHECK_EQ_INT(popup, TRANSITION_POPUP_BONUS);
}

void PointNumberPool_Add(
    const MATH16_VECTOR center, const uint16_t points, const bool yellow)
{
    CHECK(!yellow);
    CHECK(m_RewardCount < 400);
    m_Rewards[m_RewardCount++] = points;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    m_InvalidateCount++;
    if (center.x == 10272 && center.y == 0) {
        CHECK_EQ_INT(width, 8);
        CHECK_EQ_INT(height, 8);
        m_OverrunCount++;
    }
}

void Draw_GatherPoint(
    const int16_t left, const int16_t top, const uint8_t color)
{
}

void Draw_Pellet(
    const int16_t left, const int16_t top, const bool bottom,
    const uint8_t color)
{
    CHECK_EQ_INT(color, bottom ? 9 : 15);
    m_PelletCount++;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    CHECK(m_TinyCount < 400);
    CHECK_EQ_INT(extent, bank == &m_Large ? 32 : 16);
    m_Banks[m_TinyCount] = bank;
    m_Images[m_TinyCount++] = image;
}

static void M_Begin(const uint8_t rank)
{
    m_Performance = 30;
    m_Score = m_Bonus = 0;
    m_RewardCount = m_TinyCount = m_PelletCount = 0;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    memset(m_Patterns, 0, sizeof(m_Patterns));
    m_Patterns[0] = (BFNT_PATTERN_IMAGE) { &m_Hero, 0 };
    for (uint16_t image = 0; image < 256 - SMALL_FIRST; image++) {
        m_Patterns[SMALL_FIRST + image] =
            (BFNT_PATTERN_IMAGE) { &m_Small, image };
    }
    BulletPool_Begin(rank, false, &m_Large, LARGE_FIRST);
    BulletPool_ResetStage();
}

static BULLET_TEMPLATE M_Template(const uint8_t group, const uint8_t spread)
{
    const BULLET_TEMPLATE value = {
        .spawn_type = BULLET_NO_DECELERATE,
        .pattern = 40,
        .origin = { 1600, 1600 },
        .group = group,
        .spread = spread,
        .speed = 32,
    };
    return value;
}

static void M_Spawn(BULLET_TEMPLATE value)
{
    const MATH16_VECTOR player = { 4800, 4800 };
    bool hit = false;
    BulletPool_SetTemplate(&value);
    BulletPool_Add(player, false, true, &hit);
    CHECK(!hit);
}

static void M_Step(const uint16_t frame, uint8_t *const slowdown)
{
    const MATH16_VECTOR player = { 4800, 4800 };
    bool hit = false;
    m_TinyCount = m_PelletCount = 0;
    BulletPool_Update(player, 0, frame, false, &hit, slowdown);
    BulletPool_Draw(m_Patterns, false);
}

static BULLET_TEMPLATE M_Tuned(
    const uint8_t rank, const uint8_t group, const uint8_t spread)
{
    M_Begin(rank);
    BULLET_TEMPLATE value = M_Template(group, spread);
    value.stack = 3;
    value.stack_delta = 8;
    value.spread_delta = 1;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    value = g_BulletPool->template;
    BulletPool_End();
    return value;
}

TEST(tuning_follows_each_rank_table)
{
    BULLET_TEMPLATE value = M_Tuned(0, BULLET_STACK, 0);
    CHECK_EQ_INT(value.stack_delta, 6);
    CHECK_EQ_INT(value.stack, 3);
    CHECK_EQ_INT(M_Tuned(0, BULLET_RING, 9).spread, 4);
    CHECK_EQ_INT(M_Tuned(0, BULLET_SPREAD_STACK_AIMED, 5).spread, 3);
    value = M_Tuned(2, BULLET_SINGLE_AIMED, 0);
    CHECK_EQ_INT(value.group, BULLET_STACK_AIMED);
    CHECK_EQ_INT(value.stack, 2);
    CHECK_EQ_INT(value.stack_delta, 6);
    CHECK_EQ_INT(M_Tuned(2, BULLET_SPREAD, 5).spread, 5);
    CHECK_EQ_INT(M_Tuned(2, BULLET_RING, 40).spread, 46);
    CHECK_EQ_INT(M_Tuned(2, BULLET_RANDOM, 40).spread, 60);
    CHECK_EQ_INT(M_Tuned(2, BULLET_STACK, 0).stack_delta, 12);
    value = M_Tuned(3, BULLET_SINGLE, 0);
    CHECK_EQ_INT(value.group, BULLET_SPREAD);
    CHECK_EQ_INT(value.spread, 3);
    CHECK_EQ_INT(value.spread_delta, 6);
    CHECK_EQ_INT(M_Tuned(3, BULLET_RING_STACK, 60).spread, 72);
    CHECK_EQ_INT(M_Tuned(3, BULLET_RING, 30).spread, 40);
    CHECK_EQ_INT(M_Tuned(3, BULLET_RANDOM_SPEED, 7).spread, 14);
    CHECK_EQ_INT(M_Tuned(3, BULLET_STACK, 0).stack, 4);
    CHECK_EQ_INT(M_Tuned(3, BULLET_FORCE_SINGLE, 7).spread, 7);
    CHECK_EQ_INT(M_Tuned(4, BULLET_RING, 9).spread, 9);
}

TEST(easy_stack_tests_the_stale_spread_delta)
{
    M_Begin(0);
    BULLET_TEMPLATE value = M_Template(BULLET_STACK, 0);
    value.stack = 3;
    value.spread_delta = 2;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    CHECK_EQ_INT(g_BulletPool->template.stack, 2);
    m_Performance = 38;
    BulletPool_TuneTemplate();
    CHECK_EQ_INT(g_BulletPool->template.stack, 2);
    BulletPool_End();

    M_Begin(1);
    m_Performance = 38;
    value.stack = 1;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    CHECK_EQ_INT(g_BulletPool->template.stack, 2);
    m_Performance = 24;
    BulletPool_TuneTemplate();
    BulletPool_TuneTemplate();
    CHECK_EQ_INT(g_BulletPool->template.stack, 1);
    BulletPool_End();
}

TEST(spread_stack_spawns_every_level_and_restores_the_template)
{
    M_Begin(1);
    BULLET_TEMPLATE value = M_Template(BULLET_SPREAD_STACK, 3);
    value.stack = 2;
    value.stack_delta = 16;
    value.spread_delta = 10;
    value.angle = 64;
    M_Spawn(value);
    CHECK_EQ_INT(g_BulletPool->template.angle, 64);
    CHECK_EQ_INT(g_BulletPool->template.speed, 32);
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 6);
    CHECK_EQ_INT(m_Images[0], 40 - SMALL_FIRST);
    BulletPool_End();
}

TEST(clip_reports_a_template_on_the_player_and_still_spawns)
{
    M_Begin(1);
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE, 0);
    value.origin = (MATH16_VECTOR) { 4800, 4800 };
    value.speed = 200;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    BulletPool_Add(value.origin, false, false, &hit);
    CHECK(hit);
    CHECK_EQ_INT(g_BulletPool->template.speed, 200);
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 1);

    BulletPool_SetClearTime(16);
    value.origin = (MATH16_VECTOR) { 1600, 1600 };
    M_Spawn(value);
    BulletPool_SetClearTime(0);
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 1);
    BulletPool_End();
}

TEST(a_clear_draws_a_pellet_spawned_after_the_update_as_pattern_0)
{
    M_Begin(1);
    BulletPool_SetClearTime(20);
    const MATH16_VECTOR player = { 4800, 4800 };
    bool hit = false;
    uint8_t slowdown = 1;
    BulletPool_Update(player, 0, 1, false, &hit, &slowdown);
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE, 0);
    value.pattern = 0;
    M_Spawn(value);
    m_TinyCount = 0;
    BulletPool_Draw(m_Patterns, false);
    CHECK_EQ_INT(m_TinyCount, 1);
    CHECK(m_Banks[0] == &m_Hero);
    CHECK_EQ_INT(m_Images[0], 0);
    M_Step(2, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 1);
    CHECK(m_Banks[0] == &m_Small);
    BulletPool_End();
}

TEST(bullets_draw_the_pattern_that_mains_table_holds)
{
    // The Extra fight replaces the shared 16 by 16 patterns in MAIN's
    // table; bullets draw what the table holds.
    M_Begin(1);
    static const BFNT_PATTERN_BANK extra = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = m_HeroBytes,
    };
    m_Patterns[52] = (BFNT_PATTERN_IMAGE) { &extra, 0 };
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE, 0);
    value.pattern = 52;
    M_Spawn(value);
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK(m_TinyCount >= 1);
    CHECK(m_Banks[0] == &extra);
    BulletPool_End();
}

TEST(angled_patterns_follow_the_spawn_angle)
{
    M_Begin(1);
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE, 0);
    value.pattern = 52;
    value.angle = 64;
    M_Spawn(value);
    value.pattern = 116;
    value.angle = 200;
    M_Spawn(value);
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 2);
    CHECK_EQ_INT(m_Images[0], 60 - SMALL_FIRST);
    CHECK_EQ_INT(m_Images[1], 141 - SMALL_FIRST);
    BulletPool_End();
}

TEST(zap_to_points_drops_every_fourth_bullet_and_caps_rewards)
{
    M_Begin(0);
    M_Spawn(M_Template(BULLET_RING, 9));
    BulletPool_ZapToPoints();
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 0);
    CHECK_EQ_INT(g_BulletPool->zap, 0);
    CHECK_EQ_INT(g_BulletPool->point_drop_count, 3);
    CHECK_EQ_INT(m_Score, 297);
    CHECK_EQ_INT(m_Bonus, 297);
    CHECK_EQ_INT(m_Rewards[8], 93);

    m_RewardCount = 0;
    BulletPool_EndZapPoints();
    M_Step(2, &slowdown);
    M_Spawn(M_Template(BULLET_RING, 30));
    BulletPool_SetZap(1);
    M_Step(3, &slowdown);
    CHECK_EQ_INT(g_BulletPool->point_drop_count, 0);
    CHECK_EQ_INT(m_RewardCount, 30);
    CHECK_EQ_INT(m_Rewards[25], 926);
    CHECK_EQ_INT(m_Rewards[26], 960);
    CHECK_EQ_INT(m_Rewards[29], 960);
    BulletPool_End();
}

TEST(slowdown_starts_at_forty_two_plus_eight_per_rank)
{
    M_Begin(0);
    M_Spawn(M_Template(BULLET_RING, 41));
    uint8_t slowdown = 1;
    M_Step(0, &slowdown);
    CHECK_EQ_INT(slowdown, 1);
    CHECK(!g_BulletPool->slowed);
    M_Spawn(M_Template(BULLET_SINGLE, 0));
    M_Step(1, &slowdown);
    CHECK_EQ_INT(slowdown, 1);
    M_Step(2, &slowdown);
    CHECK_EQ_INT(slowdown, 2);
    CHECK(g_BulletPool->slowed);
    BulletPool_End();
}

TEST(pellet_clouds_draw_as_sprites_and_gathers_fire_special)
{
    M_Begin(1);
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE, 0);
    value.pattern = 0;
    value.spawn_type = BULLET_CLOUD_FORWARDS;
    M_Spawn(value);
    uint8_t slowdown = 1;
    M_Step(1, &slowdown);
    CHECK_EQ_INT(m_TinyCount, 1);
    CHECK_EQ_INT(m_Images[0], 148 - SMALL_FIRST);
    CHECK_EQ_INT(m_PelletCount, 0);

    const MATH16_VECTOR player = { 4800, 4800 };
    bool hit = false;
    value.spawn_type = BULLET_GATHER_PELLET | BULLET_NO_DECELERATE;
    BulletPool_SetTemplate(&value);
    BulletPool_Add(player, true, false, &hit);
    CHECK_EQ_INT(g_BulletPool->template.spawn_type, value.spawn_type);
    for (int frame = 0; frame < 32; frame++) {
        BulletPool_UpdateGathers(player, &hit);
    }
    CHECK_EQ_INT(g_BulletPool->template.spawn_type, BULLET_NORMAL);

    BulletPool_SetTemplate(&value);
    BulletPool_Add(player, false, false, &hit);
    for (int frame = 0; frame < 32; frame++) {
        BulletPool_UpdateGathers(player, &hit);
    }
    CHECK_EQ_INT(g_BulletPool->template.spawn_type, BULLET_NO_DECELERATE);
    BulletPool_End();
}

TEST(invalidate_marks_the_spark_walk_over_the_first_fourteen_pellets)
{
    M_Begin(1);
    BULLET_TEMPLATE value = M_Template(BULLET_RING, 180);
    value.pattern = 0;
    M_Spawn(value);
    m_InvalidateCount = m_OverrunCount = 0;
    BulletPool_Invalidate();
    CHECK_EQ_INT(m_OverrunCount, 14);
    CHECK_EQ_INT(m_InvalidateCount, 180 + 14 + 14);
    BulletPool_End();
}
