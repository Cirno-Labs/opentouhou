#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/effect_pool.h"

#include "pc98/zun/palette.h"

static const uint8_t m_TriangleAngles[6] = { 192, 21, 107, 64, 235, 149 };

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame <= 64) {
        Bomb_Gray(player, frame * 4);
    } else if (frame < 144) {
        if (frame % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            Palette_SetTone(140);
            EffectPool_AddRotatingQuad(
                player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player]);
        } else {
            Palette_SetTone(60);
        }
        Bomb_Shake(player, frame, shifts);
    } else {
        Palette_SetTone(100);
        shifts[player] = 0;
        Bomb_Gray(player, 255 - frame * 8);
    }
}

static int16_t M_DrawUnder(const BOMB_DRAW *const draw)
{
    const uint8_t frame = draw->frame;
    if (frame > 64) {
        return draw->left;
    }
    const uint8_t triangles = frame > 32 ? 2 : 1;
    for (size_t triangle = 0; triangle < triangles; triangle++) {
        MATH16_VECTOR points[3];
        const int16_t radius = triangle != 0 //
            ? 320 - frame * 3
            : frame < 32 //
                ? 224 - frame * 3
                : 128;
        for (size_t i = 0; i < 3; i++) {
            const MATH16_VECTOR vector =
                Math16_ToVector(radius, m_TriangleAngles[triangle * 3 + i]);
            points[i] = (MATH16_VECTOR) {
                draw->left + 144 + vector.x,
                (200 + vector.y) / 2,
            };
        }
        Draw_Triangle(
            &draw->field, points, triangle == 0 && frame >= 32 ? 7 : 8);
    }
    return draw->left;
}

const BOMB_STRATEGY g_BombYumemi = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 0,
    .portrait_start = 65,
    .portrait_end = 144,
    .prepare = M_Prepare,
    .draw_under = M_DrawUnder,
};
