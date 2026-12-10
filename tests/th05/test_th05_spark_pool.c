#include "tests/test.h"
#include "th05/background.h"
#include "th05/display/draw.h"
#include "th05/spark_pool.h"

#include "pc98/zun/random.h"

typedef struct {
    int16_t left;
    int16_t top;
    uint8_t cel;
    uint8_t color;
} DRAW;

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static DRAW m_Draws[64];
static MATH16_VECTOR m_Invalid[64];
static size_t m_DrawCount;
static size_t m_InvalidCount;

void Draw_Spark(
    const int16_t left, const int16_t top, const uint8_t cel,
    const uint8_t color)
{
    CHECK(m_DrawCount < ARRAY_SIZE(m_Draws));
    m_Draws[m_DrawCount++] = (DRAW) { left, top, cel, color };
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK_EQ_INT(width, 8);
    CHECK_EQ_INT(height, 8);
    CHECK(m_InvalidCount < ARRAY_SIZE(m_Invalid));
    m_Invalid[m_InvalidCount++] = center;
}

static void M_ClearCalls(void)
{
    m_DrawCount = m_InvalidCount = 0;
}

static void M_Begin(void)
{
    memset(&m_Background, 0, sizeof(m_Background));
    M_ClearCalls();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    SparkPool_Begin();
    SparkPool_SeedAngles();
}

static uint32_t M_After(uint32_t seed, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        seed = seed * UINT32_C(0x015a4e35) + 1;
    }
    return seed;
}

TEST(initialization_consumes_direct_rng_without_changing_the_shared_ring)
{
    M_ClearCalls();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Fill(RANDOM_FILL_BACKWARD);
    Random_Rewind();
    const RANDOM_STATE before = *g_Random;
    SparkPool_Begin();
    SparkPool_SeedAngles();
    CHECK_EQ_INT(g_Random->seed, M_After(before.seed, 96));
    CHECK_EQ_INT(g_Random->cursor, before.cursor);
    CHECK_EQ_INT(memcmp(g_Random->ring, before.ring, sizeof(before.ring)), 0);
    SparkPool_Draw(true);
    CHECK_EQ_INT(m_DrawCount, 0);
    SparkPool_End();
}

TEST(
    zero_random_count_attempts_fill_only_free_slots_and_occupied_slots_skip_rng)
{
    M_Begin();
    const MATH16_VECTOR center = { 1600, 1600 };
    const uint32_t seed = g_Random->seed;
    SparkPool_AddRandom(center, 16, 0);
    CHECK_EQ_INT(g_Random->cursor, 64);
    CHECK_EQ_INT(g_Random->seed, seed);
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 64);
    SparkPool_AddRandom(center, 16, 1000);
    CHECK_EQ_INT(g_Random->cursor, 64);
    SparkPool_End();
}

TEST(stage_reset_and_angle_seeding_keep_the_allocation_cursors_high_byte)
{
    M_Begin();
    const MATH16_VECTOR center = { 1600, 1600 };
    SparkPool_AddRandom(center, 16, 64);
    SparkPool_AddRandom(center, 16, 81);
    CHECK_EQ_INT(g_Random->cursor, 64);
    SparkPool_ResetStage();
    uint32_t seed = g_Random->seed;
    uint8_t angle = 0;
    for (size_t i = 0; i < 96; i++) {
        seed = M_After(seed, 1);
        if (i == 16) {
            angle = (uint8_t)(seed >> 16);
        }
    }
    SparkPool_SeedAngles();
    CHECK_EQ_INT(g_Random->seed, seed);
    const uint16_t sample =
        g_Random->ring[64] | ((uint16_t)g_Random->ring[65] << 8);
    const MATH16_VECTOR velocity = Math16_ToVector(256 + (sample & 31), angle);
    SparkPool_AddRandom(center, 256, 1);
    SparkPool_Update();
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 1);
    CHECK_EQ_INT(m_Draws[0].left, Math16_ToPixel(center.x + velocity.x + 448));
    CHECK_EQ_INT(m_Draws[0].top, Math16_ToPixel(center.y + velocity.y + 192));
    CHECK_EQ_INT(m_Draws[0].cel, 1);
    CHECK_EQ_INT(g_Random->cursor, 65);
    SparkPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    CHECK_EQ_INT(m_Invalid[0].x, center.x);
    CHECK_EQ_INT(m_Invalid[0].y, center.y);
    SparkPool_End();
}

TEST(circle_attempts_use_the_wrapped_word_numerator)
{
    M_Begin();
    const RANDOM_STATE random = *g_Random;
    SparkPool_AddCircle((MATH16_VECTOR) { 1600, 1600 }, 16, 257);
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 1);
    SparkPool_ResetStage();
    M_ClearCalls();
    SparkPool_AddCircle((MATH16_VECTOR) { 1600, 1600 }, 16, 512);
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 64);
    CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
    SparkPool_End();
}

TEST(draw_uses_current_scroll_and_invalidation_keeps_pending_removals)
{
    M_Begin();
    m_Background.scroll_line = 399;
    m_Background.prepared_line[0] = 123;
    m_Background.prepared_line[1] = 234;
    SparkPool_AddCircle((MATH16_VECTOR) { 160, 160 }, 0, 1);
    SparkPool_Draw(true);
    CHECK_EQ_INT(m_DrawCount, 1);
    CHECK_EQ_INT(m_Draws[0].left, 38);
    CHECK_EQ_INT(m_Draws[0].top, 21);
    CHECK_EQ_INT(m_Draws[0].color, 12);
    M_ClearCalls();
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_Draws[0].top, 22);
    for (unsigned frame = 0; frame < 40; frame++) {
        SparkPool_Update();
    }
    M_ClearCalls();
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 1);
    SparkPool_Update();
    M_ClearCalls();
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    SparkPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    SparkPool_Update();
    M_ClearCalls();
    SparkPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 0);
    SparkPool_End();
}

TEST(clipped_centers_leave_rng_and_allocation_untouched)
{
    M_Begin();
    const RANDOM_STATE random = *g_Random;
    SparkPool_AddRandom((MATH16_VECTOR) { -1, 0 }, 16, 0);
    SparkPool_AddCircle((MATH16_VECTOR) { 6145, 0 }, 16, 0);
    SparkPool_AddRandom((MATH16_VECTOR) { 0, 5889 }, 16, 1);
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
    SparkPool_AddCircle((MATH16_VECTOR) { 6144, 5888 }, 64, 1);
    SparkPool_Update();
    SparkPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    SparkPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    SparkPool_End();
}
