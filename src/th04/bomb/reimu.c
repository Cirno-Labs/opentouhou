#include "th04/bomb.h"
#include "th04/effect_pool.h"

#include "pc98/zun/random.h"

static void M_InitStar(BOMB_STAR *const star)
{
    star->angle = 0xc0;
    while (star->center.x >= 128 * 16 && star->center.x <= 256 * 16) {
        star->center.x = Random_RingU16() % (384 * 16);
    }
    const int16_t distance = star->center.x <= 192 * 16
        ? 130 * 16 - star->center.x
        : star->center.x - 254 * 16;
    star->speed = distance / 9;
}

static void M_WrapStar(BOMB_STAR *const star, const size_t i)
{
    star->center.y = 384 * 16;
}

static void M_AddCircles(const uint8_t frame, const uint16_t stage_frame)
{
    uint8_t angle = (uint8_t)(stage_frame * 4u);
    EffectPool_AddCircle(
        (MATH16_VECTOR) {
            Math16_PolarX(192 * 16, 128 * 16, angle),
            Math16_PolarY(184 * 16, 128 * 16, angle),
        },
        true);
    angle = (uint8_t)(0x80 - angle);
    EffectPool_AddCircle(
        (MATH16_VECTOR) {
            Math16_PolarX(192 * 16, 128 * 16, angle),
            Math16_PolarY(184 * 16, 128 * 16, angle),
        },
        true);
}

const BOMB_STRATEGY g_BombReimu = {
    .mask_path = "main/BB0.BB",
    .picture_path = "main/BB0.CDG",
    .mask_color = 15,
    .frame_color = 15,
    .circle_color = 9,
    .star_color = 14,
    .init_star = M_InitStar,
    .wrap_star = M_WrapStar,
    .add_circles = M_AddCircles,
};
