#include "tests/test.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

static void M_Begin(ARENA *const arena)
{
    Arena_Create(arena, "TH03 effects test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    EffectPool_Init();
}

static uint8_t M_Pixel(const int x, const int y)
{
    return g_Video->pages[g_Video->drawing_page][y * 640 + x];
}

TEST(explosions_capture_the_shift_and_grow_only_on_burst_updates)
{
    ARENA arena;
    M_Begin(&arena);
    EffectPool_AddExplosion(1, (MATH16_VECTOR) { 2304, 3200 }, -6);
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(474 + 8, 108), 13);
    EffectPool_UpdateHits();
    Video_Clear();
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(474 + 8, 108), 13);
    EffectPool_UpdateBursts();
    Video_Clear();
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(474 + 16, 108), 13);
    CHECK_EQ_INT(M_Pixel(474 + 8, 108), 0);
    Arena_Free(&arena);
}

TEST(convergence_survives_sixteen_updates_and_expires_on_seventeen)
{
    ARENA arena;
    M_Begin(&arena);
    EffectPool_AddConvergence(0, (MATH16_VECTOR) { 2304, 3200 }, 0);
    for (size_t i = 0; i < 16; i++) {
        EffectPool_UpdateBursts();
    }
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(168, 108), 13);
    EffectPool_UpdateBursts();
    Video_Clear();
    EffectPool_DrawBursts();
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Arena_Free(&arena);
}

TEST(thirteenth_burst_overwrites_the_oldest_and_hit_circles_have_their_own_ring)
{
    ARENA arena;
    M_Begin(&arena);
    for (int16_t i = 0; i < 13; i++) {
        EffectPool_AddExplosion(
            0, (MATH16_VECTOR) { (24 + i * 20) * 16, 1600 }, 0);
        EffectPool_AddHit(1, (MATH16_VECTOR) { 2304, 3200 }, 0);
    }
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(40, 50), 0);
    for (int i = 1; i < 13; i++) {
        CHECK_EQ_INT(M_Pixel(40 + i * 20, 50), 13);
    }
    Arena_Free(&arena);
}

TEST(quads_consume_one_angle_and_rotate_on_each_actual_draw)
{
    ARENA arena;
    M_Begin(&arena);
    Random_Reset();
    Random_Seed(0x12345678);
    Random_Fill(RANDOM_FILL_BACKWARD);
    const uint8_t cursor = g_Random->cursor;
    EffectPool_AddRotatingQuad(0, (MATH16_VECTOR) { 2304, 3200 }, 0);
    CHECK_EQ_INT(g_Random->cursor, (uint8_t)(cursor + 1));
    EffectPool_DrawBursts();
    uint8_t *const first = Arena_Alloc(&arena, VIDEO_VISIBLE_SIZE);
    memcpy(first, g_Video->pages[0], VIDEO_VISIBLE_SIZE);
    Video_Clear();
    EffectPool_DrawBursts();
    CHECK(memcmp(first, g_Video->pages[0], VIDEO_VISIBLE_SIZE) != 0);
    CHECK_EQ_INT(g_Random->cursor, (uint8_t)(cursor + 1));
    EffectPool_Init();
    Random_Reset();
    Random_Seed(0x12345678);
    Random_Fill(RANDOM_FILL_BACKWARD);
    EffectPool_AddRotatingQuad(0, (MATH16_VECTOR) { 2304, 3200 }, 0);
    for (size_t i = 0; i < 8; i++) {
        EffectPool_UpdateHits();
    }
    Video_Clear();
    EffectPool_DrawBursts();
    CHECK(memcmp(first, g_Video->pages[0], VIDEO_VISIBLE_SIZE) == 0);
    Arena_Free(&arena);
}

TEST(bursts_clip_to_the_field_selected_by_the_captured_screen_center)
{
    ARENA arena;
    M_Begin(&arena);
    EffectPool_AddExplosion(0, (MATH16_VECTOR) { 4864, 3200 }, 6);
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(334, 108), 0);
    EffectPool_UpdateBursts();
    Video_Clear();
    EffectPool_DrawBursts();
    CHECK_EQ_INT(M_Pixel(342, 108), 13);
    Arena_Free(&arena);
}
