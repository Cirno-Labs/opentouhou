#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/random.h"

#include <string.h>

static MATH16_VECTOR m_Point;

static void M_Init(void)
{
    memset(&m_Point, 0, sizeof(m_Point));
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        Bomb_Gray(player, -frame * 4);
    } else if (frame < 128) {
        if ((frame & 1) != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_RUMBLE);
        }
        Bomb_Shake(player, frame, shifts);
        if (frame % 8 == 0) {
            m_Point.x = Random_RingU16() % 4608;
            m_Point.y = Random_RingU16() % 5888;
            Bomb_Effect(player, m_Point.x, m_Point.y, shifts[player]);
            const int16_t x = Bomb_ScreenX(player, m_Point.x, shifts[player]);
            m_Point.x = x;
            m_Point.y = Math16_ToPixel(m_Point.y) + 16;
        }
    } else {
        shifts[player] = 0;
        Bomb_Gray(player, 255 - frame * 8);
    }
}

static int16_t M_DrawUnder(const BOMB_DRAW *const draw)
{
    return (draw->frame & 3) < 2 ? draw->left : draw->left - 8;
}

static void M_DrawOver(const BOMB_DRAW *const draw)
{
    if (draw->portrait) {
        Bomb_Sprite(
            draw->images->extra, (draw->frame & 3) < 2 ? 224 : 176, 80, 48, 24,
            m_Point.x - 24, m_Point.y - 24, &draw->screen);
    }
}

const BOMB_STRATEGY g_BombMarisa = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 128,
    .init = M_Init,
    .prepare = M_Prepare,
    .draw_under = M_DrawUnder,
    .draw_over = M_DrawOver,
};
