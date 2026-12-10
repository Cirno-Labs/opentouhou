#include "th05/effect_pool.h"

#include "th05/background.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"

#include "core/base/utils.h"

#include <string.h>

static EFFECT_POOL m_Effects;

static const CLIP m_Clip = { 32, 16, 415, 383 };

const EFFECT_POOL *const g_EffectPool = &m_Effects;

static void M_Shift(
    const int16_t x, const int16_t y, const int16_t top, const int16_t bottom)
{
    const uint8_t *const pixels = g_Video->pages[g_Video->drawing_page];
    const bool backward = x > 0 || y > 0;
    const int32_t delta = (int32_t)y * VIDEO_WIDTH + x;
    for (int32_t row = 0; row <= bottom - top; row++) {
        const int32_t line = backward ? bottom - row : top + row;
        for (int32_t column = 0; column < 384; column++) {
            const int32_t left = backward ? 415 - column : 32 + column;
            const int32_t source = line * VIDEO_WIDTH + left;
            const uint32_t destination =
                (uint32_t)(source + delta) % VIDEO_PAGE_SIZE;
            Video_WritePixel(destination, 0, pixels[source]);
        }
    }
}

void EffectPool_Init(void)
{
    memset(&m_Effects, 0, sizeof(m_Effects));
    EffectPool_ResetStage();
}

void EffectPool_ResetStage(void)
{
    memset(m_Effects.circles, 0, sizeof(m_Effects.circles));
    m_Effects.circle_color = 13;
    m_Effects.shake.x = 0;
    m_Effects.shake.y = 0;
}

void EffectPool_Shutdown(void)
{
    memset(&m_Effects, 0, sizeof(m_Effects));
}

void EffectPool_AddCircle(const MATH16_VECTOR center, const bool growing)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Effects.circles); i++) {
        EFFECT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->flag != CIRCLE_FREE) {
            continue;
        }
        circle->flag = CIRCLE_ALIVE;
        circle->age = 0;
        circle->center = (MATH16_VECTOR) {
            Math16_Wrap(center.x / 16 + 32),
            Math16_Wrap(center.y / 16 + 16),
        };
        circle->radius = growing ? 4 : 132;
        circle->delta = growing ? 8 : -8;
        return;
    }
}

void EffectPool_SetCircleColor(const uint8_t color)
{
    m_Effects.circle_color = color;
}

void EffectPool_UpdateCircles(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Effects.circles); i++) {
        EFFECT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->flag == CIRCLE_REMOVE) {
            circle->flag = CIRCLE_FREE;
        }
        if (circle->flag != CIRCLE_ALIVE) {
            continue;
        }
        circle->radius = Math16_Wrap(circle->radius + circle->delta);
        circle->age++;
        if (circle->age > 16) {
            circle->flag = CIRCLE_REMOVE;
        }
    }
}

void EffectPool_DrawCircles(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Effects.circles); i++) {
        const EFFECT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->flag == CIRCLE_ALIVE) {
            Draw_Circle(
                &m_Clip, circle->center, (uint16_t)circle->radius,
                m_Effects.circle_color);
        }
    }
}

void EffectPool_StartShake(const int16_t frames)
{
    m_Effects.shake_time = frames;
}

void EffectPool_SetShakeOffset(const MATH16_VECTOR offset)
{
    m_Effects.shake = offset;
}

void EffectPool_ApplyShake(const uint32_t frame)
{
    if (m_Effects.shake_time != 0) {
        m_Effects.shake.x = (frame & 1) == 0 ? -2 : 2;
        m_Effects.shake.y = (frame & 3) <= 1 ? -2 : 2;
        m_Effects.shake_time = Math16_Wrap(m_Effects.shake_time - 1);
    }
    const int16_t x = m_Effects.shake.x;
    const int16_t y = m_Effects.shake.y;
    if (x != 0 || y != 0) {
        m_Effects.redraw_time = 2;
    }
    if (x < 0) {
        M_Shift(x, 0, 0, VIDEO_HEIGHT - 1);
    }
    if (x != 0) {
        M_Shift(x, 0, 0, VIDEO_HEIGHT - 1);
    }
    if (y != 0 && g_Background->scroll_line == 0) {
        M_Shift(0, y, 16, 383);
    } else if (y != 0) {
        M_Shift(0, y, 0, VIDEO_HEIGHT - 1);
    }
    if (m_Effects.redraw_time != 0) {
        m_Effects.redraw_time--;
        Background_InvalidateAll();
        m_Effects.shake.x = 0;
        m_Effects.shake.y = 0;
    }
}
