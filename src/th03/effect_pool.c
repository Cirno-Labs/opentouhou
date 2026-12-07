#include "th03/effect_pool.h"

#include "th03/display/draw.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR top_left;
    uint8_t age;
    uint8_t player;
} HIT_CIRCLE;

typedef struct {
    HIT_CIRCLE circles[13];
    uint8_t cursor;
} EFFECT_POOL;

typedef enum {
    BURST_FREE,
    BURST_CIRCLE,
    BURST_QUAD,
} BURST_KIND;

typedef struct {
    BURST_KIND kind;
    MATH16_VECTOR center;
    uint8_t age;
    uint8_t radius;
    int8_t radius_delta;
    uint8_t angle;
} BURST;

typedef struct {
    BURST slots[12];
    uint8_t cursor;
} BURSTS;

static EFFECT_POOL m_Effects;
static BURSTS m_Bursts;

static BURST *M_AddBurst(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift, const uint8_t radius,
    const int8_t radius_delta)
{
    ASSERT(player < 2);
    m_Bursts.cursor = (m_Bursts.cursor + 1) % 12;
    BURST *const burst = &m_Bursts.slots[m_Bursts.cursor];
    burst->kind = BURST_CIRCLE;
    burst->age = 0;
    burst->center = (MATH16_VECTOR) {
        Math16_Wrap(
            16 + player * 320 + Math16_ToPixel(center.x) + foreground_shift),
        Math16_Wrap(Math16_ToPixel(center.y) + 16),
    };
    burst->radius = radius;
    burst->radius_delta = radius_delta;
    return burst;
}

static void M_SetCircle(
    HIT_CIRCLE *const circle, const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    circle->age = 1;
    circle->player = player;
    circle->top_left = (MATH16_VECTOR) {
        Math16_Wrap(
            16 + player * 320 + Math16_ToPixel(center.x) + foreground_shift
            - 24),
        Math16_ToPixel(center.y) - 8,
    };
}

void EffectPool_Init(void)
{
    memset(&m_Effects, 0, sizeof(m_Effects));
    memset(&m_Bursts, 0, sizeof(m_Bursts));
}

void EffectPool_AddHit(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    m_Effects.cursor++;
    if (m_Effects.cursor >= 12) {
        m_Effects.cursor = 0;
    }
    M_SetCircle(
        &m_Effects.circles[m_Effects.cursor], player, center, foreground_shift);
}

void EffectPool_AddPlayerHit(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    ASSERT(player < 2);
    M_SetCircle(&m_Effects.circles[12], player, center, foreground_shift);
}

void EffectPool_UpdateHits(void)
{
    for (size_t i = 0; i < 13; i++) {
        HIT_CIRCLE *const circle = &m_Effects.circles[i];
        if (circle->age != 0 && ++circle->age > 16) {
            circle->age = 0;
        }
    }
}

void EffectPool_DrawHits(
    const PI_IMAGE *const frame, const uint16_t result_frame)
{
    ASSERT(frame->width == 640 && frame->height == 48);
    for (size_t i = 0; i < 13; i++) {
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
        const CLIP clip = {
            circle->player * 320,
            0,
            circle->player * 320 + 319,
            399,
        };
        Draw_BattleSprite(
            &sprite, &clip, circle->top_left.x, circle->top_left.y,
            i == 12 ? 15 : 11 + (result_frame & 1), DRAW_REPLACE, 0xffff);
    }
}

void EffectPool_AddExplosion(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    M_AddBurst(player, center, foreground_shift, 8, 8);
}

void EffectPool_AddConvergence(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    M_AddBurst(player, center, foreground_shift, 136, -8);
}

void EffectPool_AddRotatingQuad(
    const uint8_t player, const MATH16_VECTOR center,
    const int16_t foreground_shift)
{
    BURST *const burst = M_AddBurst(player, center, foreground_shift, 162, -10);
    burst->kind = BURST_QUAD;
    burst->angle = (uint8_t)Random_RingU16();
}

void EffectPool_UpdateBursts(void)
{
    for (size_t i = 0; i < 12; i++) {
        BURST *const burst = &m_Bursts.slots[i];
        if (burst->kind != BURST_FREE) {
            if (++burst->age > 16) {
                burst->kind = BURST_FREE;
            }
            burst->radius = (uint8_t)(burst->radius + burst->radius_delta);
        }
    }
}

void EffectPool_DrawBursts(void)
{
    for (size_t i = 0; i < 12; i++) {
        BURST *const burst = &m_Bursts.slots[i];
        if (burst->kind == BURST_FREE) {
            continue;
        }
        const CLIP clip = burst->center.x < 320 //
            ? (CLIP) { 16, 8, 303, 191 }
            : (CLIP) { 336, 8, 623, 191 };
        if (burst->kind == BURST_CIRCLE) {
            const MATH16_VECTOR center = {
                burst->center.x,
                burst->center.y >= 0 //
                    ? burst->center.y / 2
                    : (burst->center.y - 1) / 2,
            };
            Draw_Circle(&clip, center, burst->radius, 13);
        } else {
            burst->angle += (i & 1) != 0 ? -8 : 8;
            MATH16_VECTOR corners[4];
            for (size_t vertex = 0; vertex < 4; vertex++) {
                const uint8_t angle = burst->angle + vertex * 64;
                corners[vertex] = (MATH16_VECTOR) {
                    Math16_PolarX(burst->center.x, burst->radius, angle),
                    Math16_PolarY(burst->center.y, burst->radius, angle) / 2,
                };
            }
            for (size_t edge = 0; edge < 4; edge++) {
                Draw_Line(&clip, corners[edge], corners[(edge + 1) % 4], 13);
            }
        }
    }
}
