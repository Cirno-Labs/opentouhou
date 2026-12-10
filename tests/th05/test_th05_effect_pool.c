#include "tests/test.h"
#include "th05/background.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/effect_pool.h"

#include "core/base/memory.h"

#include <string.h>

static const MATH16_VECTOR m_ShakeOffsets[] = {
    { 2, -3 }, { -4, 4 }, { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 },
};

static BACKGROUND m_Background;
static unsigned m_Invalidations;

const BACKGROUND *const g_Background = &m_Background;

void Background_InvalidateAll(void)
{
    m_Invalidations++;
}

static size_t M_UndoShift(
    const size_t pixel, const int16_t x, const int16_t y, const size_t top,
    const size_t bottom)
{
    const uint32_t source =
        (uint32_t)((int32_t)pixel - y * VIDEO_WIDTH - x) % VIDEO_PAGE_SIZE;
    return source < VIDEO_VISIBLE_SIZE && source % VIDEO_WIDTH >= 32
            && source % VIDEO_WIDTH < 416 && source / VIDEO_WIDTH >= top
            && source / VIDEO_WIDTH <= bottom
        ? source
        : pixel;
}

TEST(circles_divide_toward_zero_and_wait_for_removal)
{
    EffectPool_Init();
    EffectPool_AddCircle((MATH16_VECTOR) { -1, -31 }, true);
    CHECK_EQ_INT(g_EffectPool->circles[0].center.x, 32);
    CHECK_EQ_INT(g_EffectPool->circles[0].center.y, 15);
    CHECK_EQ_INT(g_EffectPool->circles[0].radius, 4);
    EffectPool_UpdateCircles();
    CHECK_EQ_INT(g_EffectPool->circles[0].radius, 12);
    EffectPool_AddCircle((MATH16_VECTOR) { 0, 0 }, false);
    CHECK_EQ_INT(g_EffectPool->circles[1].radius, 132);
    for (size_t i = 2; i < 8; i++) {
        EffectPool_AddCircle((MATH16_VECTOR) { 0, 0 }, true);
    }
    for (size_t frame = 0; frame < 16; frame++) {
        EffectPool_UpdateCircles();
    }
    CHECK_EQ_INT(g_EffectPool->circles[0].flag, CIRCLE_REMOVE);
    CHECK_EQ_INT(g_EffectPool->circles[1].flag, CIRCLE_ALIVE);
    CHECK_EQ_INT(g_EffectPool->circles[1].radius, 4);
    EffectPool_AddCircle((MATH16_VECTOR) { 160, 160 }, true);
    CHECK_EQ_INT(g_EffectPool->circles[0].flag, CIRCLE_REMOVE);
    EffectPool_UpdateCircles();
    CHECK_EQ_INT(g_EffectPool->circles[0].flag, CIRCLE_FREE);
    CHECK_EQ_INT(g_EffectPool->circles[1].flag, CIRCLE_REMOVE);
    EffectPool_AddCircle((MATH16_VECTOR) { 160, 160 }, true);
    CHECK_EQ_INT(g_EffectPool->circles[0].radius, 4);
    CHECK_EQ_INT(g_EffectPool->circles[0].center.x, 42);
    EffectPool_Shutdown();
}

TEST(circle_drawing_keeps_state_and_removes_before_age_seventeen)
{
    Video_Init(&g_HeapAllocator);
    EffectPool_Init();
    EffectPool_AddCircle((MATH16_VECTOR) { 1600, 1600 }, true);
    EffectPool_SetCircleColor(6);
    const EFFECT_POOL before = *g_EffectPool;
    EffectPool_DrawCircles();
    CHECK(memcmp(&before, g_EffectPool, sizeof(before)) == 0);
    CHECK_EQ_INT(g_Video->pages[0][116 * 640 + 136], 6);
    for (size_t frame = 0; frame < 17; frame++) {
        EffectPool_UpdateCircles();
    }
    Video_Clear();
    EffectPool_DrawCircles();
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    EffectPool_Shutdown();
    Video_Shutdown();
}

TEST(circles_clip_to_the_playfield_and_stage_reset_keeps_timers)
{
    Video_Init(&g_HeapAllocator);
    EffectPool_Init();
    EffectPool_AddCircle((MATH16_VECTOR) { 0, 0 }, true);
    EffectPool_AddCircle((MATH16_VECTOR) { 383 * 16, 367 * 16 }, true);
    EffectPool_DrawCircles();
    CHECK_EQ_INT(g_Video->pages[0][16 * 640 + 36], 13);
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 0; x < 640; x++) {
            if (x < 32 || x > 415 || y < 16 || y > 383) {
                CHECK_EQ_INT(g_Video->pages[0][y * 640 + x], 0);
            }
        }
    }
    EffectPool_StartShake(10);
    EffectPool_ApplyShake(0);
    EffectPool_SetCircleColor(5);
    EffectPool_SetShakeOffset((MATH16_VECTOR) { 4, 4 });
    EffectPool_ResetStage();
    CHECK_EQ_INT(g_EffectPool->shake_time, 9);
    CHECK_EQ_INT(g_EffectPool->redraw_time, 1);
    CHECK_EQ_INT(g_EffectPool->shake.x, 0);
    CHECK_EQ_INT(g_EffectPool->shake.y, 0);
    CHECK_EQ_INT(g_EffectPool->circle_color, 13);
    CHECK_EQ_INT(g_EffectPool->circles[0].flag, CIRCLE_FREE);
    EffectPool_Shutdown();
    Video_Shutdown();
}

TEST(shake_doubles_left_moves_and_keeps_y_in_the_playfield_without_scroll)
{
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Text_PutGaiji(4, 2, 1, TEXT_RED);
    const TEXT_DISPLAY text = *g_Text;
    EffectPool_Init();
    uint8_t *const original = Mem_Alloc(VIDEO_PAGE_SIZE);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        original[i] = (i / 640 * 7 + i % 640 * 3) & 15;
    }
    for (uint8_t run = 0; run < 4; run++) {
        m_Background.scroll_line = run < 2 ? 0 : 120;
        const size_t top = run < 2 ? 16 : 0;
        const size_t bottom = run < 2 ? 383 : 399;
        for (size_t offset = 0; offset < ARRAY_SIZE(m_ShakeOffsets); offset++) {
            for (uint8_t target = 0; target < 2; target++) {
                Video_AccessPage(target);
                for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                    Video_WritePixel(
                        i, 0, target == (run & 1) ? original[i] : 0);
                }
            }
            Video_AccessPage(run & 1);
            Video_ShowPage((run & 1) ^ 1);
            Video_ScrollUp(399);
            EffectPool_Init();
            const MATH16_VECTOR shake = m_ShakeOffsets[offset];
            EffectPool_SetShakeOffset(shake);
            EffectPool_ApplyShake(0);
            const uint8_t drawn = run & 1;
            for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
                size_t source = M_UndoShift(i, 0, shake.y, top, bottom);
                source = M_UndoShift(source, shake.x, 0, 0, 399);
                if (shake.x < 0) {
                    source = M_UndoShift(source, shake.x, 0, 0, 399);
                }
                CHECK_EQ_INT(g_Video->pages[drawn][i], original[source]);
                CHECK_EQ_INT(g_Video->pages[drawn ^ 1][i], 0);
            }
            CHECK_EQ_INT(g_Video->drawing_page, drawn);
            CHECK_EQ_INT(g_Video->visible_page, drawn ^ 1);
            CHECK_EQ_INT(g_Video->scroll, 399);
            CHECK(memcmp(g_Text, &text, sizeof(text)) == 0);
            CHECK_EQ_INT(g_EffectPool->shake.x, 0);
            CHECK_EQ_INT(g_EffectPool->shake.y, 0);
            CHECK_EQ_INT(g_EffectPool->redraw_time, 1);
            const uint8_t pixel = g_Video->pages[drawn][100 * 640 + 100];
            EffectPool_ApplyShake(1);
            CHECK_EQ_INT(g_Video->pages[drawn][100 * 640 + 100], pixel);
            CHECK_EQ_INT(g_EffectPool->redraw_time, 0);
        }
    }
    EffectPool_StartShake(-32768);
    EffectPool_ApplyShake(2);
    CHECK_EQ_INT(g_EffectPool->shake_time, 32767);
    CHECK_EQ_INT(g_EffectPool->redraw_time, 1);
    Mem_Free(original);
    EffectPool_Shutdown();
    Text_ShutdownRam();
    Video_Shutdown();
}
