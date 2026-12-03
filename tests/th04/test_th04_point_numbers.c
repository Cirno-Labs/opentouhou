#include "tests/test.h"
#include "th04/background.h"
#include "th04/display/draw.h"
#include "th04/point_numbers.h"

typedef struct {
    int16_t left;
    int16_t top;
    uint8_t glyph;
    uint8_t color;
} DRAW;

typedef struct {
    MATH16_VECTOR center;
    uint16_t width;
} INVALID;

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static DRAW m_Draws[2800];
static INVALID m_Invalid[400];
static size_t m_DrawCount;
static size_t m_InvalidCount;

void Draw_PointDigit(
    const int16_t left, const int16_t top, const uint8_t glyph,
    const uint8_t color)
{
    CHECK(m_DrawCount < ARRAY_SIZE(m_Draws));
    m_Draws[m_DrawCount++] = (DRAW) { left, top, glyph, color };
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK_EQ_INT(height, 8);
    CHECK(m_InvalidCount < ARRAY_SIZE(m_Invalid));
    m_Invalid[m_InvalidCount++] = (INVALID) { center, width };
}

static void M_ClearCalls(void)
{
    m_DrawCount = 0;
    m_InvalidCount = 0;
}

static void M_Begin(void)
{
    memset(&m_Background, 0, sizeof(m_Background));
    M_ClearCalls();
    PointNumbers_Begin();
}

TEST(pickups_wait_for_update_and_draw_records_the_invalidation_width)
{
    M_Begin();
    PointNumbers_Add((MATH16_VECTOR) { 160, 320 }, 5120, true, true);
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumbers_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    CHECK_EQ_INT(m_Invalid[0].center.x, 288);
    CHECK_EQ_INT(m_Invalid[0].center.y, 0);
    CHECK_EQ_INT(m_Invalid[0].width, 0);
    PointNumbers_Update();
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 7);
    CHECK_EQ_INT(m_Draws[0].left, 22);
    CHECK_EQ_INT(m_Draws[0].top, 32);
    CHECK_EQ_INT(m_Draws[0].glyph, 5);
    CHECK_EQ_INT(m_Draws[0].color, 11);
    CHECK_EQ_INT(m_Draws[5].glyph, 10);
    CHECK_EQ_INT(m_Draws[6].glyph, 11);
    M_ClearCalls();
    PointNumbers_Invalidate();
    CHECK_EQ_INT(m_Invalid[0].center.y, 320);
    CHECK_EQ_INT(m_Invalid[0].width, 56);
    PointNumbers_End();
}

TEST(ring_overwrites_retain_previous_y_and_use_the_cached_slot_reference)
{
    M_Begin();
    PointNumbers_Add((MATH16_VECTOR) { 160, 320 }, 1, false, false);
    PointNumbers_Update();
    for (unsigned i = 0; i < 200; i++) {
        PointNumbers_Add((MATH16_VECTOR) { 1600, 1600 }, 10000, false, false);
    }
    PointNumbers_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 200);
    CHECK_EQ_INT(m_Invalid[0].center.y, 320);
    CHECK_EQ_INT(m_Invalid[0].width, 0);
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 5);
    CHECK_EQ_INT(m_Draws[0].glyph, 10);
    CHECK_EQ_INT(m_Draws[0].left, 112);
    CHECK_EQ_INT(m_Draws[0].top, 112);
    CHECK_EQ_INT(m_Draws[0].color, 15);
    PointNumbers_End();
}

TEST(yellow_order_and_scroll_use_current_origin_with_pixel_rounding)
{
    M_Begin();
    m_Background.scroll_line = 399;
    m_Background.prepared_line[0] = 123;
    PointNumbers_Add((MATH16_VECTOR) { -1, 160 }, 1, true, false);
    PointNumbers_Add((MATH16_VECTOR) { 32767, 160 }, 11, false, false);
    PointNumbers_Update();
    PointNumbers_Draw(true);
    CHECK_EQ_INT(m_DrawCount, 5);
    CHECK_EQ_INT(m_Draws[0].left, 2067);
    CHECK_EQ_INT(m_Draws[0].top, 21);
    CHECK_EQ_INT(m_Draws[0].color, 15);
    CHECK_EQ_INT(m_Draws[3].left, 23);
    CHECK_EQ_INT(m_Draws[3].color, 11);
    PointNumbers_End();
}

TEST(delayed_motion_removal_and_stage_cursor_lifetimes)
{
    M_Begin();
    PointNumbers_Add((MATH16_VECTOR) { 160, 320 }, 1, false, false);
    for (unsigned frame = 0; frame < 24; frame++) {
        PointNumbers_Update();
    }
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_Draws[0].top, 32);
    PointNumbers_Update();
    M_ClearCalls();
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_Draws[0].top, 31);
    for (unsigned frame = 25; frame < 37; frame++) {
        PointNumbers_Update();
    }
    M_ClearCalls();
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumbers_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    PointNumbers_Update();
    M_ClearCalls();
    PointNumbers_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 0);

    PointNumbers_ResetStage();
    PointNumbers_Add((MATH16_VECTOR) { 160, 320 }, 1, false, false);
    PointNumbers_ResetCursors();
    PointNumbers_Add((MATH16_VECTOR) { 320, 320 }, 2, false, false);
    PointNumbers_Update();
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 4);
    CHECK_EQ_INT(m_Draws[0].glyph, 2);
    CHECK_EQ_INT(m_Draws[2].glyph, 1);
    PointNumbers_End();
    M_Begin();
    PointNumbers_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumbers_End();
}
