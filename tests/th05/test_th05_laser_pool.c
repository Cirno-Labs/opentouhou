#include "tests/test.h"
#include "th05/audio.h"
#include "th05/display/video.h"
#include "th05/laser_pool.h"
#include "th05/performance.h"

static unsigned m_AddEffects;
static unsigned m_GrowEffects;

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id == AUDIO_EFFECT_LASER || id == AUDIO_EFFECT_LASER_BEAM);
    if (id == AUDIO_EFFECT_LASER) {
        m_AddEffects++;
    } else {
        m_GrowEffects++;
    }
}

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
}

static void M_Begin(const LASER_TEMPLATE *const value)
{
    m_AddEffects = m_GrowEffects = 0;
    Video_Init(&g_HeapAllocator);
    Performance_Begin(0);
    LaserPool_Begin();
    LaserPool_SetTemplate(value);
}

static void M_End(void)
{
    LaserPool_End();
    Performance_End();
    Video_Shutdown();
}

static void M_Update(const unsigned frames)
{
    const MATH16_VECTOR player = { 0, 0 };
    for (unsigned i = 0; i < frames; i++) {
        CHECK(!LaserPool_Update(player, false));
    }
}

static const LASER *M_Laser(const uint8_t slot)
{
    return &g_LaserPool->slots[slot];
}

TEST(shoot_out_grows_moves_out_and_decays_at_half_speed)
{
    const LASER_TEMPLATE value = {
        .origin = { 1600, 800 },
        .color = 9,
        .angle = 64,
        .speed = 32,
        .active_age = 4,
    };
    M_Begin(&value);
    LaserPool_Add();
    CHECK_EQ_INT(m_AddEffects, 1);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_SHOOT_OUT);
    CHECK_EQ_INT(M_Laser(0)->origin.x, 1600);
    CHECK_EQ_INT(M_Laser(0)->origin.y, 928);
    CHECK_EQ_INT(M_Laser(0)->width, 6);
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 1600, 1313 }, false));
    CHECK(LaserPool_Update((MATH16_VECTOR) { 1600, 1313 }, false));
    M_Update(3);
    CHECK_EQ_INT(M_Laser(0)->end, 416);
    CHECK_EQ_INT(M_Laser(0)->start, 288);
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 0, 0 }, true));
    CHECK_EQ_INT(M_Laser(0)->state, LASER_DECAY);
    CHECK_EQ_INT(M_Laser(0)->speed, 16);
    CHECK_EQ_INT(M_Laser(0)->end, 432);
    CHECK_EQ_INT(M_Laser(0)->start, 304);
    CHECK_EQ_INT(M_Laser(0)->width, 8);
    M_Update(9);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_DECAY);
    M_Update(1);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_FREE);
    M_End();
}

TEST(fixed_lasers_wait_grow_hold_and_shrink_on_their_timers)
{
    const LASER_TEMPLATE value = {
        .origin = { 3072, 1024 },
        .color = 9,
        .angle = 64,
        .width = 10,
        .active_age = 2,
        .shrink_age = 12,
    };
    M_Begin(&value);
    LaserPool_AddFixed(5);
    LaserPool_AddFixed(5);
    CHECK_EQ_INT(m_AddEffects, 1);
    CHECK_EQ_INT(M_Laser(5)->width, 1);
    CHECK_EQ_INT(M_Laser(5)->start, 256);
    CHECK_EQ_INT(M_Laser(5)->end, 8800);
    M_Update(2);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_WAIT_TO_GROW);
    M_Update(1);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_GROW);
    CHECK_EQ_INT(m_GrowEffects, 1);
    M_Update(8);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_GROW);
    M_Update(1);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_ACTIVE);
    CHECK_EQ_INT(M_Laser(5)->width, 11);
    M_Update(1);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_SHRINK);
    M_Update(10);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_SHRINK);
    CHECK_EQ_INT(M_Laser(5)->width, 1);
    M_Update(1);
    CHECK_EQ_INT(M_Laser(5)->state, LASER_FREE);
    M_End();
}

TEST(active_lasers_hit_through_boxes_with_gaps_between_them)
{
    const LASER_TEMPLATE value = {
        .origin = { 3072, 1024 },
        .angle = 64,
        .width = 10,
        .active_age = 2,
        .shrink_age = 2,
    };
    M_Begin(&value);
    LaserPool_AddManual(0);
    M_Update(4);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_WAIT_TO_GROW);
    CHECK_EQ_INT(m_GrowEffects, 0);
    LaserPool_Grow(0);
    LaserPool_Grow(0);
    CHECK_EQ_INT(m_GrowEffects, 1);
    M_Update(10);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_ACTIVE);
    CHECK(LaserPool_Update((MATH16_VECTOR) { 3072, 1472 }, false));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 3072, 1473 }, false));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 3072, 1536 }, false));
    CHECK(LaserPool_Update((MATH16_VECTOR) { 3072, 1537 }, false));
    CHECK(LaserPool_Update((MATH16_VECTOR) { 2977, 1376 }, false));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 2976, 1376 }, false));
    CHECK(LaserPool_Update((MATH16_VECTOR) { 3168, 1376 }, false));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 3169, 1376 }, false));
    CHECK_EQ_INT(M_Laser(0)->state, LASER_ACTIVE);
    LaserPool_Rewind(0);
    M_Update(8);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_SHRINK_AND_WAIT);
    CHECK_EQ_INT(M_Laser(0)->width, 3);
    M_Update(2);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_WAIT_TO_GROW);
    CHECK_EQ_INT(M_Laser(0)->age, 1);
    LaserPool_Stop(0);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_FREE);
    M_End();
}

TEST(stop_shrinks_active_decays_shoot_out_and_frees_the_rest)
{
    const LASER_TEMPLATE value = { .origin = { 3072, 1024 }, .width = 4 };
    M_Begin(&value);
    LaserPool_Add();
    LaserPool_Stop(0);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_DECAY);
    LaserPool_Stop(0);
    CHECK_EQ_INT(M_Laser(0)->state, LASER_DECAY);
    LaserPool_AddManual(1);
    LaserPool_Grow(1);
    LaserPool_Stop(1);
    CHECK_EQ_INT(M_Laser(1)->state, LASER_FREE);
    LaserPool_AddManual(1);
    LaserPool_Grow(1);
    M_Update(4);
    CHECK_EQ_INT(M_Laser(1)->state, LASER_ACTIVE);
    LaserPool_Stop(1);
    CHECK_EQ_INT(M_Laser(1)->state, LASER_SHRINK);
    LaserPool_Stop(1);
    CHECK_EQ_INT(M_Laser(1)->state, LASER_SHRINK);
    LaserPool_ResetStage();
    CHECK_EQ_INT(M_Laser(0)->state, LASER_FREE);
    CHECK_EQ_INT(M_Laser(1)->state, LASER_FREE);
    CHECK_EQ_INT(g_LaserPool->template.width, 4);
    M_End();
}

TEST(draw_fills_a_colored_ray_around_a_white_core_and_frees_missing_rays)
{
    const LASER_TEMPLATE value = {
        .origin = { 3072, 1024 },
        .color = 9,
        .angle = 64,
        .width = 10,
    };
    M_Begin(&value);
    LaserPool_AddManual(0);
    LaserPool_Grow(0);
    M_Update(10);
    CHECK_EQ_INT(M_Laser(0)->width, 11);
    LaserPool_SetOrigin(0, (MATH16_VECTOR) { 3072, 1024 });
    LaserPool_Draw();
    CHECK_EQ_INT(M_Laser(0)->width, 11);
    CHECK_EQ_INT(M_Pixel(217, 200), 0);
    CHECK_EQ_INT(M_Pixel(218, 200), 9);
    CHECK_EQ_INT(M_Pixel(219, 200), 9);
    CHECK_EQ_INT(M_Pixel(220, 200), 15);
    CHECK_EQ_INT(M_Pixel(227, 200), 15);
    CHECK_EQ_INT(M_Pixel(228, 200), 9);
    CHECK_EQ_INT(M_Pixel(229, 200), 9);
    CHECK_EQ_INT(M_Pixel(230, 200), 0);
    CHECK_EQ_INT(M_Pixel(224, 383), 15);
    CHECK_EQ_INT(M_Pixel(224, 384), 0);
    CHECK_EQ_INT(M_Pixel(224, 84), 0);
    CHECK_EQ_INT(M_Pixel(224, 85), 9);
    CHECK_EQ_INT(M_Pixel(224, 88), 15);
    LaserPool_SetOrigin(0, (MATH16_VECTOR) { -3000, 1024 });
    LaserPool_SetAngle(0, 128);
    LaserPool_Draw();
    CHECK_EQ_INT(M_Laser(0)->state, LASER_FREE);
    M_End();
}
