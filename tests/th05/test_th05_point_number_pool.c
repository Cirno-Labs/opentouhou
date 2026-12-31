#include "tests/test.h"
#include "th05/background.h"
#include "th05/display/draw.h"
#include "th05/point_number_pool.h"

#include <string.h>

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
static INVALID m_Invalid[280];
static size_t m_DrawCount;
static size_t m_InvalidCount;
static POINT_NUMBER_ASSETS m_Assets;

void Draw_PointDigit(
    const int16_t left, const int16_t top, const uint8_t rows[8],
    const uint8_t color)
{
    size_t glyph = 0;
    while (glyph < ARRAY_SIZE(m_Assets.digits)
           && memcmp(rows, m_Assets.digits[glyph], 8) != 0) {
        glyph++;
    }
    CHECK(glyph < ARRAY_SIZE(m_Assets.digits));
    CHECK(m_DrawCount < ARRAY_SIZE(m_Draws));
    m_Draws[m_DrawCount++] = (DRAW) { left, top, (uint8_t)glyph, color };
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
    for (size_t i = 0; i < ARRAY_SIZE(m_Assets.digits); i++) {
        memset(m_Assets.digits[i], (int)(i + 1), sizeof(m_Assets.digits[i]));
    }
    PointNumberPool_Begin(&m_Assets);
}

TEST(numbers_wait_for_update_and_center_on_their_x)
{
    M_Begin();
    PointNumberPool_Add((MATH16_VECTOR) { 160, 320 }, 5120, true);
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    CHECK_EQ_INT(m_Invalid[0].center.x, 160);
    CHECK_EQ_INT(m_Invalid[0].center.y, 0);
    CHECK_EQ_INT(m_Invalid[0].width, 40);
    PointNumberPool_Update();
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 5);
    CHECK_EQ_INT(m_Draws[0].left, 22);
    CHECK_EQ_INT(m_Draws[0].top, 32);
    CHECK_EQ_INT(m_Draws[0].glyph, 5);
    CHECK_EQ_INT(m_Draws[0].color, 11);
    CHECK_EQ_INT(m_Draws[1].glyph, 1);
    CHECK_EQ_INT(m_Draws[2].glyph, 2);
    CHECK_EQ_INT(m_Draws[3].glyph, 0);
    CHECK_EQ_INT(m_Draws[4].glyph, 0);
    CHECK_EQ_INT(m_Draws[4].left, 54);
    M_ClearCalls();
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_Invalid[0].center.y, 320);
    CHECK_EQ_INT(m_Invalid[0].width, 40);
    PointNumberPool_End();
}

TEST(widths_count_the_significant_digits_and_the_trailing_zero)
{
    static const uint16_t points[] = { 0, 9, 10, 999, 1000, 65535 };
    static const uint16_t widths[] = { 16, 16, 24, 32, 40, 48 };
    M_Begin();
    for (size_t i = 0; i < ARRAY_SIZE(points); i++) {
        PointNumberPool_Add((MATH16_VECTOR) { 0, 0 }, points[i], false);
    }
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, ARRAY_SIZE(points));
    for (size_t i = 0; i < ARRAY_SIZE(points); i++) {
        CHECK_EQ_INT(m_Invalid[i].width, widths[i]);
    }
    PointNumberPool_End();
}

TEST(ring_overwrites_retain_previous_y_and_use_the_cached_slot_reference)
{
    M_Begin();
    PointNumberPool_Add((MATH16_VECTOR) { 160, 320 }, 1, false);
    PointNumberPool_Update();
    for (unsigned i = 0; i < 200; i++) {
        PointNumberPool_Add((MATH16_VECTOR) { 1600, 1600 }, 65535, false);
    }
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 200);
    CHECK_EQ_INT(m_Invalid[0].center.x, 1600);
    CHECK_EQ_INT(m_Invalid[0].center.y, 320);
    CHECK_EQ_INT(m_Invalid[0].width, 48);
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 6);
    CHECK_EQ_INT(m_Draws[0].glyph, 6);
    CHECK_EQ_INT(m_Draws[0].left, 108);
    CHECK_EQ_INT(m_Draws[0].top, 112);
    CHECK_EQ_INT(m_Draws[0].color, 15);
    CHECK_EQ_INT(m_Draws[4].glyph, 5);
    PointNumberPool_End();
}

TEST(the_yellow_ring_wraps_after_eighty_slots)
{
    M_Begin();
    for (unsigned i = 0; i < 81; i++) {
        PointNumberPool_Add((MATH16_VECTOR) { 0, 0 }, (uint16_t)i, true);
    }
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 80);
    CHECK_EQ_INT(m_Invalid[0].width, 24);
    CHECK_EQ_INT(m_Invalid[1].width, 16);
    PointNumberPool_End();
}

TEST(yellow_order_and_scroll_use_current_origin_with_pixel_rounding)
{
    M_Begin();
    m_Background.scroll_line = 399;
    PointNumberPool_Add((MATH16_VECTOR) { -1, 160 }, 1, true);
    PointNumberPool_Add((MATH16_VECTOR) { 32767, 160 }, 11, false);
    PointNumberPool_Update();
    PointNumberPool_Draw(true);
    CHECK_EQ_INT(m_DrawCount, 5);
    CHECK_EQ_INT(m_Draws[0].left, 2067);
    CHECK_EQ_INT(m_Draws[0].top, 21);
    CHECK_EQ_INT(m_Draws[0].color, 15);
    CHECK_EQ_INT(m_Draws[3].left, 23);
    CHECK_EQ_INT(m_Draws[3].color, 11);
    PointNumberPool_End();
}

TEST(delayed_motion_removal_and_stage_cursor_lifetimes)
{
    M_Begin();
    PointNumberPool_Add((MATH16_VECTOR) { 160, 320 }, 1, false);
    for (unsigned frame = 0; frame < 24; frame++) {
        PointNumberPool_Update();
    }
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_Draws[0].top, 32);
    CHECK_EQ_INT(m_Draws[0].left, 34);
    PointNumberPool_Update();
    M_ClearCalls();
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_Draws[0].top, 31);
    for (unsigned frame = 25; frame < 37; frame++) {
        PointNumberPool_Update();
    }
    M_ClearCalls();
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 1);
    PointNumberPool_Update();
    M_ClearCalls();
    PointNumberPool_Invalidate();
    CHECK_EQ_INT(m_InvalidCount, 0);

    PointNumberPool_ResetStage();
    PointNumberPool_Add((MATH16_VECTOR) { 160, 320 }, 1, false);
    PointNumberPool_ResetCursors();
    PointNumberPool_Add((MATH16_VECTOR) { 320, 320 }, 2, false);
    PointNumberPool_Update();
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 4);
    CHECK_EQ_INT(m_Draws[0].glyph, 2);
    CHECK_EQ_INT(m_Draws[2].glyph, 1);
    PointNumberPool_End();
    M_Begin();
    PointNumberPool_Draw(false);
    CHECK_EQ_INT(m_DrawCount, 0);
    PointNumberPool_End();
}
