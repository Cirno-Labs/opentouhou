#include "th04/bomb.h"
#include "th04/effect_pool.h"

#include "pc98/zun/random.h"

static void M_InitStar(BOMB_STAR *const star)
{
    star->angle = 0xe0;
    star->speed = (uint8_t)((Random_RingU16() & 127) + 160);
}

static void M_WrapStar(BOMB_STAR *const star, const size_t i)
{
    if ((i & 1) != 0) {
        star->center.x = -128;
        star->center.y = Random_RingU16() % (368 * 16);
    } else {
        star->center.x = Random_RingU16() % (384 * 16);
        star->center.y = 376 * 16;
    }
}

static void M_AddCircles(const uint8_t frame, const uint16_t stage_frame)
{
    int16_t x = (frame - 80) * 4;
    const int16_t y = (161 - frame) * 3 + 40;
    if (frame < 120) {
        x = Math16_Wrap(
            x + Random_RingU16() % ((frame - 80) * 8) - (frame - 64) * 4);
    } else {
        x = Math16_Wrap(
            x + Random_RingU16() % ((161 - frame) * 8) - (161 - frame) * 4);
    }
    EffectPool_AddCircle(
        (MATH16_VECTOR) { Math16_FromPixel(x), Math16_FromPixel(y) }, true);
}

const BOMB_STRATEGY g_BombMarisa = {
    .mask_path = "main/BB1.BB",
    .picture_path = "main/BB1.CDG",
    .mask_color = 2,
    .frame_color = 1,
    .circle_color = 15,
    .star_color = 8,
    .init_star = M_InitStar,
    .wrap_star = M_WrapStar,
    .add_circles = M_AddCircles,
};
