#include "th03/effects.h"

#include "th03/display/draw.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR top_left;
    uint8_t age;
    uint8_t player;
} HIT_CIRCLE;

typedef struct {
    HIT_CIRCLE circles[12];
    uint8_t cursor;
} EFFECTS;

static EFFECTS m_Effects;

void Effects_Init(void)
{
    memset(&m_Effects, 0, sizeof(m_Effects));
}

void Effects_AddHit(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    m_Effects.cursor++;
    if (m_Effects.cursor >= 12) {
        m_Effects.cursor = 0;
    }
    HIT_CIRCLE *const circle = &m_Effects.circles[m_Effects.cursor];
    circle->age = 1;
    circle->player = player;
    circle->top_left = (MATH16_VECTOR) {
        Math16_Wrap(
            16 + player * 320 + Math16_ToPixel(center.x) + foreground_shift
            - 24),
        Math16_ToPixel(center.y) - 8,
    };
}

void Effects_Update(void)
{
    for (size_t i = 0; i < 12; i++) {
        HIT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->age != 0 && ++circle->age > 16) {
            circle->age = 0;
        }
    }
}

void Effects_Draw(const PI_IMAGE *const frame, const uint16_t result_frame)
{
    ASSERT(frame->width == 640 && frame->height == 48);
    for (size_t i = 0; i < 12; i++) {
        const HIT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->age == 0) {
            continue;
        }
        const SPRITE_VIEW sprite = {
            .pixels = frame->pixels + 128 + ((circle->age - 1) / 4) * 48,
            .width = 48,
            .height = 24,
            .stride = 1280,
        };
        const CLIP clip = { circle->player * 320, 0, circle->player * 320 + 319,
                            399 };
        Draw_BattleSprite(
            &sprite, &clip, circle->top_left.x, circle->top_left.y,
            11 + (result_frame & 1), DRAW_REPLACE, 0xffff);
    }
}
