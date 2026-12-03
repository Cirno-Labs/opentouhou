#include "tests/test.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/effects.h"

#include "core/base/memory.h"

#include <string.h>

static const MATH16_VECTOR m_ShakeOffsets[] = {
    { 2, -3 }, { -4, 4 }, { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 },
};

static size_t M_UndoShift(const size_t pixel, const int16_t x, const int16_t y)
{
    const uint32_t source =
        (uint32_t)((int32_t)pixel - y * VIDEO_WIDTH - x) % VIDEO_PAGE_SIZE;
    return source < VIDEO_VISIBLE_SIZE && source % VIDEO_WIDTH >= 32
            && source % VIDEO_WIDTH < 416
        ? source
        : pixel;
}

TEST(circles_divide_toward_zero_and_wait_for_removal)
{
    Effects_Init();
    Effects_AddCircle((MATH16_VECTOR) { -1, -31 }, true);
    CHECK_EQ_INT(g_Effects->circles[0].center.x, 32);
    CHECK_EQ_INT(g_Effects->circles[0].center.y, 15);
    CHECK_EQ_INT(g_Effects->circles[0].radius, 4);
    Effects_UpdateCircles();
    CHECK_EQ_INT(g_Effects->circles[0].radius, 12);
    Effects_AddCircle((MATH16_VECTOR) { 0, 0 }, false);
    CHECK_EQ_INT(g_Effects->circles[1].radius, 132);
    for (size_t i = 2; i < 16; i++) {
        Effects_AddCircle((MATH16_VECTOR) { 0, 0 }, true);
    }
    for (size_t frame = 0; frame < 16; frame++) {
        Effects_UpdateCircles();
    }
    CHECK_EQ_INT(g_Effects->circles[0].flag, CIRCLE_REMOVE);
    CHECK_EQ_INT(g_Effects->circles[1].flag, CIRCLE_ALIVE);
    CHECK_EQ_INT(g_Effects->circles[1].radius, 4);
    Effects_AddCircle((MATH16_VECTOR) { 160, 160 }, true);
    CHECK_EQ_INT(g_Effects->circles[0].flag, CIRCLE_REMOVE);
    Effects_UpdateCircles();
    CHECK_EQ_INT(g_Effects->circles[0].flag, CIRCLE_FREE);
    CHECK_EQ_INT(g_Effects->circles[1].flag, CIRCLE_REMOVE);
    Effects_AddCircle((MATH16_VECTOR) { 160, 160 }, true);
    CHECK_EQ_INT(g_Effects->circles[0].radius, 4);
    CHECK_EQ_INT(g_Effects->circles[0].center.x, 42);
    Effects_Shutdown();
}

TEST(circle_drawing_keeps_state_and_removes_before_age_seventeen)
{
    Video_Init(&g_HeapAllocator);
    Effects_Init();
    Effects_AddCircle((MATH16_VECTOR) { 1600, 1600 }, true);
    Effects_SetCircleColor(6);
    const EFFECTS before = *g_Effects;
    Effects_DrawCircles();
    CHECK(memcmp(&before, g_Effects, sizeof(before)) == 0);
    CHECK_EQ_INT(g_Video->pages[0][116 * 640 + 136], 6);
    for (size_t frame = 0; frame < 17; frame++) {
        Effects_UpdateCircles();
    }
    Video_Clear();
    Effects_DrawCircles();
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Effects_Shutdown();
    Video_Shutdown();
}

TEST(circles_clip_to_the_playfield_and_stage_reset_keeps_timers)
{
    Video_Init(&g_HeapAllocator);
    Effects_Init();
    Effects_AddCircle((MATH16_VECTOR) { 0, 0 }, true);
    Effects_AddCircle((MATH16_VECTOR) { 383 * 16, 367 * 16 }, true);
    Effects_DrawCircles();
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 36], 13);
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 0; x < 640; x++) {
            if (x < 32 || x > 415 || y < 16 || y > 383) {
                CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], 0);
            }
        }
    }
    Effects_StartShake(10);
    Effects_ApplyShake(0);
    Effects_SetCircleColor(5);
    Effects_SetShakeOffset((MATH16_VECTOR) { 4, 4 });
    Effects_ResetStage();
    CHECK_EQ_INT(g_Effects->shake_time, 9);
    CHECK_EQ_INT(g_Effects->redraw_time, 1);
    CHECK_EQ_INT(g_Effects->shake.x, 0);
    CHECK_EQ_INT(g_Effects->shake.y, 0);
    CHECK_EQ_INT(g_Effects->circle_color, 13);
    CHECK_EQ_INT(g_Effects->circles[0].flag, CIRCLE_FREE);
    Effects_Shutdown();
    Video_Shutdown();
}

TEST(shake_orders_axes_and_preserves_vacated_strips_pages_and_tram)
{
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Text_PutGaiji(4, 2, 1, TEXT_RED);
    const TEXT_DISPLAY text = *g_Text;
    Effects_Init();
    uint8_t *const original = Mem_Alloc(VIDEO_PAGE_SIZE);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        original[i] = (i / 640 * 7 + i % 640 * 3) & 15;
    }
    for (uint8_t page = 0; page < 2; page++) {
        for (size_t offset = 0; offset < ARRAY_SIZE(m_ShakeOffsets); offset++) {
            for (uint8_t target = 0; target < 2; target++) {
                Video_AccessPage(target);
                for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                    Video_WritePixel(i, 0, target == page ? original[i] : 0);
                }
            }
            Video_AccessPage(page);
            Video_ShowPage(page ^ 1);
            Video_ScrollUp(399);
            Effects_Init();
            const MATH16_VECTOR shake = m_ShakeOffsets[offset];
            Effects_SetShakeOffset(shake);
            Effects_ApplyShake(0);
            for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                size_t source = M_UndoShift(i, 0, shake.y);
                source = M_UndoShift(source, shake.x, 0);
                CHECK_EQ_INT(g_Video->pages[page][i], original[source]);
                CHECK_EQ_INT(g_Video->pages[page ^ 1][i], 0);
            }
            CHECK_EQ_INT(g_Video->drawing_page, page);
            CHECK_EQ_INT(g_Video->visible_page, page ^ 1);
            CHECK_EQ_INT(g_Video->scroll, 399);
            CHECK(memcmp(g_Text, &text, sizeof(text)) == 0);
            CHECK_EQ_INT(g_Effects->shake.x, 0);
            CHECK_EQ_INT(g_Effects->shake.y, 0);
            CHECK_EQ_INT(g_Effects->redraw_time, 1);
            const uint8_t pixel = g_Video->pages[page][100 * 640 + 100];
            Effects_ApplyShake(1);
            CHECK_EQ_INT(g_Video->pages[page][100 * 640 + 100], pixel);
            CHECK_EQ_INT(g_Effects->redraw_time, 0);
        }
    }
    Effects_StartShake(-32768);
    Effects_ApplyShake(2);
    CHECK_EQ_INT(g_Effects->shake_time, 32767);
    CHECK_EQ_INT(g_Effects->redraw_time, 1);
    Mem_Free(original);
    Effects_Shutdown();
    Text_ShutdownRam();
    Video_Shutdown();
}
