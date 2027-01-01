#include "tests/test.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/hud.h"
#include "th04/performance.h"
#include "th04/point_number_pool.h"
#include "th04/score.h"
#include "th04/spark_pool.h"
#include "th04/transition.h"

#include "pc98/zun/random.h"

static const BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static uint8_t m_SmallBytes[88 * 160];
static uint8_t m_LargeBytes[24 * 640];
static const BFNT_PATTERN_BANK m_Small = {
    .width = 16,
    .height = 16,
    .count = 88,
    .bytes = m_SmallBytes,
};

static const BFNT_PATTERN_BANK m_Large = {
    .width = 32,
    .height = 32,
    .count = 24,
    .bytes = m_LargeBytes,
};

static uint8_t m_HeroBytes[3 * 960];
static const BFNT_PATTERN_BANK m_Hero = {
    .width = 32,
    .height = 48,
    .count = 3,
    .bytes = m_HeroBytes,
};

static const BFNT_PATTERN_BANK *m_Banks[440];
static uint16_t m_Images[440];
static uint8_t m_Performance;
static uint32_t m_Score;
static uint32_t m_Bonus;
static uint16_t m_Rewards[440];
static unsigned m_RewardCount;
static unsigned m_Popups;
static unsigned m_Sparks;
static unsigned m_GrazeAwards;
static unsigned m_GrazeDraws;
static unsigned m_TinyCount;
static unsigned m_PelletCount;
static int16_t m_Left[440];
static int16_t m_Top[440];
static uint8_t m_Extent[440];

uint8_t Performance_GetValue(void)
{
    return m_Performance;
}

void Score_Add(const uint32_t points)
{
    m_Score += points;
}

void Score_AddGraze(void)
{
    m_GrazeAwards++;
}

void Hud_DrawGraze(const uint16_t count)
{
    m_GrazeDraws++;
}

void SparkPool_AddRandom(
    const MATH16_VECTOR center, const int16_t radius, const uint16_t count)
{
    m_Sparks += count;
}

void Transition_SetBonus(const uint32_t points)
{
    m_Bonus = points;
}

void Transition_ShowPopup(const TRANSITION_POPUP popup)
{
    CHECK_EQ_INT(popup, TRANSITION_POPUP_BONUS);
    m_Popups++;
}

void PointNumberPool_Add(
    const MATH16_VECTOR center, const uint16_t points, const bool yellow,
    const bool times_two)
{
    CHECK(!yellow && !times_two);
    CHECK(m_RewardCount < 440);
    m_Rewards[m_RewardCount++] = points;
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
}

void Draw_GatherPoint(
    const int16_t left, const int16_t top, const uint8_t color)
{
}

void Draw_Pellet(
    const int16_t left, const int16_t top, const bool bottom,
    const uint8_t color)
{
    CHECK(!bottom);
    CHECK_EQ_INT(color, 15);
    m_PelletCount++;
}

void Draw_PackedTinyPattern(
    const BFNT_PATTERN_BANK *const bank, const uint16_t image,
    const int16_t left, const int16_t top, const uint8_t extent)
{
    CHECK(m_TinyCount < 440);
    m_Banks[m_TinyCount] = bank;
    m_Images[m_TinyCount] = image;
    m_Left[m_TinyCount] = left;
    m_Top[m_TinyCount] = top;
    m_Extent[m_TinyCount++] = extent;
}

static void M_Begin(const uint8_t rank)
{
    m_Performance = 16;
    m_Score = m_Bonus = 0;
    m_RewardCount = m_Popups = m_Sparks = m_GrazeAwards = m_GrazeDraws = 0;
    m_TinyCount = m_PelletCount = 0;
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(318);
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    Video_Init(&g_HeapAllocator);
    BulletPool_Begin(rank, false, &m_Small, &m_Large, &m_Hero);
    BulletPool_ResetStage();
}

static void M_End(void)
{
    BulletPool_End();
    Video_Shutdown();
}

static BULLET_TEMPLATE M_Template(const uint8_t group)
{
    const BULLET_TEMPLATE value = {
        .spawn_type = BULLET_SPRITE,
        .pattern = 52,
        .origin = { 1600, 1600 },
        .group = group,
        .speed = 64,
        .count = 1,
    };
    return value;
}

TEST(empty_ring_fires_one_bullet_after_clipping_and_tuning)
{
    const MATH16_VECTOR player = { 4800, 4800 };
    M_Begin(0);
    BULLET_TEMPLATE value = M_Template(BULLET_RING);
    value.count = 0;
    value.speed = 63;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    BulletPool_SetClearTime(1);
    CHECK(Result_Ignore(BulletPool_Add(player, false, false, &hit)));
    CHECK_EQ_INT(g_BulletPool->template.speed, 63);
    BulletPool_SetClearTime(0);
    CHECK(Result_Ignore(BulletPool_Add(player, false, false, &hit)));
    CHECK_EQ_INT(g_BulletPool->template.speed, 63);
    CHECK(!hit);
    uint8_t slowdown = 1;
    BulletPool_Update(player, 0, 0, false, &hit, &slowdown);
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_TinyCount, 1);
    M_End();

    M_Begin(0);
    value.origin = player;
    BulletPool_SetTemplate(&value);
    CHECK(Result_Ignore(BulletPool_Add(player, true, false, &hit)));
    CHECK(hit);
    CHECK_EQ_INT(g_BulletPool->template.speed, 63);
    M_End();
}

TEST(full_pool_bypasses_ring_division_and_unknown_group_aims_every_slot)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 4800, 1600 };
    BULLET_TEMPLATE value = M_Template(0xfe);
    value.count = 0;
    BulletPool_SetTemplate(&value);
    bool hit = true;
    CHECK(Result_Ignore(BulletPool_Add(player, false, true, &hit)));
    CHECK(hit);
    value.group = BULLET_RING;
    BulletPool_SetTemplate(&value);
    CHECK(Result_Ignore(BulletPool_Add(player, false, false, &hit)));
    uint8_t slowdown = 1;
    BulletPool_Update(player, 0, 0, false, &hit, &slowdown);
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_TinyCount, 200);
    CHECK_EQ_INT(m_Left[0], 128);
    CHECK_EQ_INT(m_Top[0], 108);
    CHECK_EQ_INT(m_Left[199], 128);
    CHECK_EQ_INT(slowdown, 2);
    M_End();
}

TEST(large_ring_uses_signed_word_numerator)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 4800, 4800 };
    BULLET_TEMPLATE value = M_Template(BULLET_RING);
    value.count = 200;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    CHECK(Result_Ignore(BulletPool_Add(player, false, true, &hit)));
    uint8_t slowdown = 3;
    BulletPool_Update(player, 0, 1, false, &hit, &slowdown);
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_TinyCount, 200);
    const MATH16_VECTOR velocity = Math16_ToVector(64, 94);
    CHECK_EQ_INT(m_Left[129], Math16_ToPixel(1600 + velocity.x) + 24);
    CHECK_EQ_INT(m_Top[129], Math16_ToPixel(1600 + velocity.y + 128));
    CHECK_EQ_INT(slowdown, 3);
    M_End();
}

TEST(first_overlap_grazes_and_second_overlap_hits)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 3072, 5120 };
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE);
    value.origin.x = player.x - 128;
    value.origin.y = player.y;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    CHECK(Result_Ignore(BulletPool_Add(player, false, true, &hit)));
    uint8_t slowdown = 1;
    BulletPool_Update(player, 0, 0, false, &hit, &slowdown);
    CHECK(!hit);
    CHECK_EQ_INT(g_BulletPool->graze, 1);
    CHECK_EQ_INT(m_Sparks, 2);
    CHECK_EQ_INT(m_GrazeAwards, 1);
    CHECK_EQ_INT(m_GrazeDraws, 1);
    BulletPool_Update(player, 0, 1, false, &hit, &slowdown);
    CHECK(hit);
    CHECK_EQ_INT(g_BulletPool->graze, 1);
    hit = false;
    BulletPool_Update(player, 0, 2, false, &hit, &slowdown);
    CHECK(!hit);
    M_End();
}

TEST(zap_animation_awards_in_reverse_pool_order_and_clear_time_still_runs)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 4800, 4800 };
    BULLET_TEMPLATE value = M_Template(BULLET_RING);
    value.count = 3;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    CHECK(Result_Ignore(BulletPool_Add(player, false, true, &hit)));
    BulletPool_SetClearTime(30);
    BulletPool_SetZap(1);
    uint8_t slowdown = 3;
    for (uint16_t frame = 0; frame < 15; frame++) {
        BulletPool_Update(player, 0, frame, false, &hit, &slowdown);
        CHECK_EQ_INT(m_RewardCount, 0);
    }
    BulletPool_Update(player, 0, 15, false, &hit, &slowdown);
    CHECK_EQ_INT(m_RewardCount, 3);
    CHECK_EQ_INT(m_Rewards[0], 1);
    CHECK_EQ_INT(m_Rewards[1], 2);
    CHECK_EQ_INT(m_Rewards[2], 6);
    CHECK_EQ_INT(m_Bonus, 9);
    CHECK_EQ_INT(m_Score, 9);
    CHECK_EQ_INT(m_Popups, 1);
    CHECK_EQ_INT(g_BulletPool->zap, 0);
    CHECK_EQ_INT(g_BulletPool->clear_time, 14);
    CHECK_EQ_INT(slowdown, 3);
    M_End();
}

TEST(gather_template_lifetimes_and_late_spawns_keep_the_existing_pellet_cache)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 4800, 4800 };
    GATHER_TEMPLATE gather = {
        .center = { 1600, 1600 },
        .radius = 32,
        .ring_points = 8,
        .color = 7,
        .angle_delta = 3,
    };
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherStack(0, 12, 14);
    BulletPool_AddGatherStack(2, 12, 14);
    CHECK_EQ_INT(g_BulletPool->gather_template.color, 14);
    gather = g_BulletPool->gather_template;
    gather.color = 6;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherStack(4, 12, 14);
    CHECK_EQ_INT(g_BulletPool->gather_template.color, 6);
    BulletPool_SetClearTime(30);
    BulletPool_ResetStage();
    CHECK_EQ_INT(g_BulletPool->gather_template.center.x, 1600);
    CHECK_EQ_INT(g_BulletPool->gather_template.radius, 1024);
    CHECK_EQ_INT(g_BulletPool->gather_template.color, 9);
    CHECK_EQ_INT(g_BulletPool->clear_time, 30);
    BulletPool_SetClearTime(0);
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE);
    value.spawn_type = BULLET_GATHER_PELLET;
    BulletPool_SetTemplate(&value);
    bool hit = false;
    CHECK(Result_Ignore(BulletPool_Add(player, false, false, &hit)));
    CHECK_EQ_INT(g_BulletPool->template.spawn_type, BULLET_PELLET);
    uint8_t slowdown = 1;
    BulletPool_Update(player, 0, 0, false, &hit, &slowdown);
    for (size_t i = 0; i < 32; i++) {
        CHECK(Result_Ignore(BulletPool_UpdateGathers(player, &hit)));
    }
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_PelletCount, 0);
    BulletPool_Update(player, 0, 1, false, &hit, &slowdown);
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_PelletCount, 1);
    M_End();
}

TEST(late_pattern_zero_pellet_uses_raw_hero_bank_during_long_clear)
{
    M_Begin(1);
    const MATH16_VECTOR player = { 4800, 4800 };
    BULLET_TEMPLATE value = M_Template(BULLET_SINGLE);
    value.spawn_type = BULLET_PELLET;
    value.pattern = 0;
    BulletPool_SetTemplate(&value);
    BulletPool_SetClearTime(192);
    bool hit = false;
    uint8_t slowdown = 1;
    BulletPool_Update(player, 255, 0, false, &hit, &slowdown);
    CHECK(Result_Ignore(BulletPool_Add(player, false, true, &hit)));
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_TinyCount, 1);
    CHECK(m_Banks[0] == &m_Hero);
    CHECK_EQ_INT(m_Images[0], 0);
    CHECK_EQ_INT(m_Extent[0], 16);
    CHECK_EQ_INT(m_Score, 0);
    BulletPool_Update(player, 255, 1, false, &hit, &slowdown);
    BulletPool_Draw(false);
    CHECK_EQ_INT(m_TinyCount, 2);
    CHECK(m_Banks[1] == &m_Small);
    CHECK_EQ_INT(m_Images[1], 80);
    CHECK_EQ_INT(m_Score, 10);
    M_End();
}
