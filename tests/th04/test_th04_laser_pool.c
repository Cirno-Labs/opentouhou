#include "tests/test.h"
#include "th04/audio.h"
#include "th04/display/video.h"
#include "th04/laser_pool.h"

static unsigned m_AddEffects;
static unsigned m_GrowEffects;

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK(id == 5 || id == 6);
    if (id == 5) {
        m_AddEffects++;
    } else {
        m_GrowEffects++;
    }
}

static void M_Begin(void)
{
    m_AddEffects = m_GrowEffects = 0;
    Video_Init(&g_HeapAllocator);
    LaserPool_Begin();
}

static void M_End(void)
{
    LaserPool_End();
    Video_Shutdown();
}

TEST(two_slots_line_duration_growth_and_stage_reset)
{
    M_Begin();
    const LASER_TEMPLATE value = {
        .origin = { 3072, 1024 },
        .color = 8,
        .maximum_radius = 8,
        .radius_speed = 3,
        .line_frames = 2,
        .static_frames = 2,
    };
    LaserPool_SetTemplate(&value);
    LaserPool_Add();
    LaserPool_Add();
    LaserPool_Add();
    CHECK_EQ_INT(m_AddEffects, 2);
    LaserPool_Draw();
    CHECK_EQ_INT(g_Video->pages[0][80 * 640 + 224], 15);
    CHECK_EQ_INT(g_Video->pages[0][79 * 640 + 224], 0);
    CHECK_EQ_INT(g_Video->pages[0][383 * 640 + 224], 15);
    CHECK_EQ_INT(g_Video->pages[0][384 * 640 + 224], 0);
    const MATH16_VECTOR player = { 3072, 1032 };
    CHECK(!LaserPool_Update(player));
    CHECK(!LaserPool_Update(player));
    CHECK_EQ_INT(m_GrowEffects, 0);
    CHECK(LaserPool_Update(player));
    CHECK_EQ_INT(m_GrowEffects, 2);
    LaserPool_ResetStage();
    Video_Clear();
    LaserPool_Draw();
    CHECK_EQ_INT(g_Video->pages[0][80 * 640 + 224], 0);
    LaserPool_Add();
    CHECK_EQ_INT(m_AddEffects, 3);
    CHECK(!LaserPool_Update(player));
    CHECK(!LaserPool_Update(player));
    CHECK(LaserPool_Update(player));
    CHECK_EQ_INT(m_GrowEffects, 3);
    M_End();
}

TEST(static_collision_edges_and_three_render_bands)
{
    M_Begin();
    const LASER_TEMPLATE value = {
        .origin = { 3072, 1024 },
        .color = 8,
        .maximum_radius = 8,
        .radius_speed = 3,
        .line_frames = 0,
        .static_frames = 100,
    };
    LaserPool_SetTemplate(&value);
    LaserPool_Add();
    const MATH16_VECTOR far = { 0, 0 };
    for (size_t i = 0; i < 4; i++) {
        CHECK(!LaserPool_Update(far));
    }
    CHECK(LaserPool_Update((MATH16_VECTOR) { 3072 + 96, 1024 + 64 }));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 3072 + 97, 1024 + 64 }));
    CHECK(!LaserPool_Update((MATH16_VECTOR) { 3072, 1024 + 63 }));
    CHECK(LaserPool_Update((MATH16_VECTOR) { 3072 - 96, 1024 + 64 }));
    LaserPool_Draw();
    const size_t row = 383 * 640;
    CHECK_EQ_INT(g_Video->pages[0][row + 215], 0);
    CHECK_EQ_INT(g_Video->pages[0][row + 216], 8);
    CHECK_EQ_INT(g_Video->pages[0][row + 217], 9);
    CHECK_EQ_INT(g_Video->pages[0][row + 218], 15);
    CHECK_EQ_INT(g_Video->pages[0][row + 230], 15);
    CHECK_EQ_INT(g_Video->pages[0][row + 231], 9);
    CHECK_EQ_INT(g_Video->pages[0][row + 232], 8);
    CHECK_EQ_INT(g_Video->pages[0][row + 233], 0);
    CHECK_EQ_INT(m_AddEffects, 1);
    CHECK_EQ_INT(m_GrowEffects, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_End();
}
