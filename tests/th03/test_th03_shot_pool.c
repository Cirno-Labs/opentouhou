#include "tests/test.h"
#include "th03/display/draw.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"
#include "th03/shot_pool.h"

#include "core/base/arena.h"

static const MATH16_VECTOR m_Center = { 2304, 5376 };
static const int16_t m_Shifts[2] = { 0, 0 };

static PI_IMAGE M_Shots(ARENA *const arena, const uint8_t color)
{
    uint8_t *const pixels = Arena_AllocZ(arena, 320 * 16);
    for (size_t y = 0; y < 16; y++) {
        for (size_t x = 0; x < 64; x++) {
            pixels[y * 320 + x] = color + x / 16;
        }
    }
    return (PI_IMAGE) { .width = 320, .height = 16, .pixels = pixels };
}

static PI_IMAGE M_Circles(ARENA *const arena)
{
    uint8_t *const pixels = Arena_AllocZ(arena, 640 * 48);
    for (size_t cel = 0; cel < 4; cel++) {
        for (size_t y = 0; y < 48; y++) {
            for (size_t x = 0; x <= cel; x++) {
                pixels[y * 640 + 128 + cel * 48 + x] = 3;
            }
        }
    }
    return (PI_IMAGE) { .width = 640, .height = 48, .pixels = pixels };
}

static void M_Init(ARENA *const arena)
{
    Arena_Create(arena, "shot fixtures", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    EffectPool_Init();
    ShotPool_Init();
}

static size_t M_Colored(void)
{
    size_t count = 0;
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        count += g_Video->pages[0][i] != 0;
    }
    return count;
}

TEST(pair_counts_and_both_player_edges_follow_whole_sprite_clipping)
{
    ARENA arena;
    M_Init(&arena);
    const PI_IMAGE picture = M_Shots(&arena, 1);
    const PI_IMAGE *const pictures[2] = { &picture, &picture };
    const uint8_t counts[] = { 1, 2, 4 };
    for (size_t i = 0; i < 3; i++) {
        ShotPool_BeginRound();
        Video_Clear();
        ShotPool_Add(0, m_Center, counts[i]);
        ShotPool_Draw(pictures, m_Shifts);
        CHECK_EQ_INT(M_Colored(), counts[i] * 32 * 8);
    }
    ShotPool_BeginRound();
    Video_Clear();
    ShotPool_Add(0, (MATH16_VECTOR) { 128, 5376 }, 4);
    ShotPool_Add(1, (MATH16_VECTOR) { 4480, 5376 }, 4);
    ShotPool_Draw(pictures, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 2 * 80 * 8);
    CHECK_EQ_INT(g_Video->pages[0][176 * 640], 0);
    CHECK_EQ_INT(g_Video->pages[0][176 * 640 + 8], 1);
    CHECK_EQ_INT(g_Video->pages[0][176 * 640 + 632], 0);
    Arena_Free(&arena);
}

TEST(updates_move_but_only_actual_draws_advance_animation)
{
    ARENA arena;
    M_Init(&arena);
    const PI_IMAGE first = M_Shots(&arena, 1);
    const PI_IMAGE second = M_Shots(&arena, 5);
    const PI_IMAGE *const pictures[2] = { &first, &second };
    ShotPool_Add(0, m_Center, 1);
    ShotPool_Add(1, m_Center, 1);
    for (size_t i = 0; i < 5; i++) {
        if (i == 0) {
            ShotPool_Update();
            ShotPool_Update();
        }
        Video_Clear();
        Draw_Pixel(144, 164, 2);
        ShotPool_Draw(pictures, m_Shifts);
        CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 144], 1 + i % 4);
        CHECK_EQ_INT(g_Video->pages[0][164 * 640 + 464], 5 + i % 4);
        CHECK_EQ_INT(M_Colored(), 512);
    }
    Arena_Free(&arena);
}

TEST(top_removal_and_round_reset_free_pairs)
{
    ARENA arena;
    M_Init(&arena);
    const PI_IMAGE picture = M_Shots(&arena, 1);
    const PI_IMAGE *const pictures[2] = { &picture, &picture };
    ShotPool_Add(0, (MATH16_VECTOR) { 2304, 384 }, 1);
    ShotPool_Update();
    ShotPool_Update();
    ShotPool_Draw(pictures, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 256);
    ShotPool_Update();
    Video_Clear();
    ShotPool_Draw(pictures, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);
    ShotPool_Add(0, m_Center, 1);
    ShotPool_BeginRound();
    ShotPool_Draw(pictures, m_Shifts);
    CHECK_EQ_INT(M_Colored(), 0);
    Arena_Free(&arena);
}

TEST(full_shared_pool_drops_fire_and_reuses_first_freed_pairs)
{
    ShotPool_Init();
    EffectPool_Init();
    const MATH16_VECTOR radius = { 1024, 160 };
    const MATH16_VECTOR hit = { 2304, 5504 };
    for (size_t i = 0; i < 8; i++) {
        ShotPool_Add(0, m_Center, 4);
    }
    ShotPool_Add(1, m_Center, 1);
    CHECK_EQ_INT(ShotPool_Hit(1, hit, radius, 0), 0);
    CHECK_EQ_INT(ShotPool_Hit(0, hit, radius, 0), 64);
    ShotPool_Add(1, m_Center, 2);
    CHECK_EQ_INT(ShotPool_Hit(1, hit, radius, 0), 4);
    CHECK_EQ_INT(ShotPool_Hit(1, hit, radius, 0), 0);
}

TEST(hit_tests_use_inclusive_x_edges_and_only_the_center_y_line)
{
    const MATH16_VECTOR radius = { 160, 160 };
    const MATH16_VECTOR hits[] = {
        { 118 * 16, 344 * 16 },
        { 170 * 16, 344 * 16 },
        { 144 * 16, 334 * 16 },
        { 144 * 16, 354 * 16 },
    };
    for (size_t i = 0; i < 4; i++) {
        ShotPool_Init();
        EffectPool_Init();
        ShotPool_Add(0, m_Center, 1);
        CHECK_EQ_INT(ShotPool_Hit(1, hits[i], radius, 0), 0);
        CHECK_EQ_INT(ShotPool_Hit(0, hits[i], radius, 0), 2);
        CHECK_EQ_INT(ShotPool_Hit(0, hits[i], radius, 0), 0);
    }
    ShotPool_Init();
    ShotPool_Add(0, m_Center, 1);
    CHECK_EQ_INT(
        ShotPool_Hit(0, (MATH16_VECTOR) { 144 * 16, 333 * 16 }, radius, 0), 0);
    CHECK_EQ_INT(
        ShotPool_Hit(0, (MATH16_VECTOR) { 144 * 16, 344 * 16 }, radius, 0), 2);
}

TEST(hit_circles_capture_shift_flash_change_cels_and_survive_round_reset)
{
    ARENA arena;
    M_Init(&arena);
    const PI_IMAGE circles = M_Circles(&arena);
    ShotPool_Add(0, m_Center, 1);
    CHECK_EQ_INT(
        ShotPool_Hit(
            0, (MATH16_VECTOR) { 2304, 5504 }, (MATH16_VECTOR) { 160, 160 }, 6),
        2);
    ShotPool_BeginRound();
    for (size_t frame = 0; frame < 16; frame++) {
        Video_Clear();
        EffectPool_DrawHits(&circles, (uint16_t)frame);
        CHECK_EQ_INT(M_Colored(), (1 + frame / 4) * 24);
        CHECK_EQ_INT(g_Video->pages[0][168 * 640 + 142], 11 + frame % 2);
        Video_Clear();
        EffectPool_DrawHits(&circles, (uint16_t)frame);
        CHECK_EQ_INT(M_Colored(), (1 + frame / 4) * 24);
        EffectPool_UpdateHits();
    }
    Video_Clear();
    EffectPool_DrawHits(&circles, 16);
    CHECK_EQ_INT(M_Colored(), 0);
    Arena_Free(&arena);
}

TEST(hit_circle_ring_overwrites_the_oldest_of_twelve_circles)
{
    ARENA arena;
    M_Init(&arena);
    const PI_IMAGE circles = M_Circles(&arena);
    for (int16_t i = 0; i < 13; i++) {
        EffectPool_AddHit(
            0, (MATH16_VECTOR) { (24 + i * 16) * 16, 100 * 16 }, 0);
    }
    EffectPool_DrawHits(&circles, 0);
    CHECK_EQ_INT(M_Colored(), 12 * 24);
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 16], 0);
    CHECK_EQ_INT(g_Video->pages[0][46 * 640 + 32], 11);
    Arena_Free(&arena);
}
