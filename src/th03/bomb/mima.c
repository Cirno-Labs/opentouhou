#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    int16_t x;
    uint8_t image;
} MIMA_COLUMN;

static MIMA_COLUMN m_Columns[2][8];

static void M_Init(void)
{
    memset(m_Columns, 0, sizeof(m_Columns));
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame <= 80) {
        Bomb_Gray(player, -frame * 3);
    } else if (frame < 144) {
        if ((frame & 1) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_RUMBLE);
        }
        Bomb_Color(player, (frame & 1) != 0 ? 0 : 100, 0, 0);
        if (frame % 8 == 0) {
            Bomb_Effect(player, 2304, 2944, shifts[player]);
        }
        Bomb_Shake(player, frame, shifts);
    } else {
        shifts[player] = 0;
        Bomb_Gray(player, 255 - frame * 8);
    }
}

static void M_Start(const uint8_t player)
{
    for (size_t i = 0; i < 8; i++) {
        m_Columns[player][i].image = 0;
    }
}

static void M_Update(const uint8_t player, const uint8_t frame)
{
    const int16_t i = frame / 8 - 1;
    if (i < 8 && frame % 8 == 0) {
        m_Columns[player][i].x = Random_RingU16() % 4608;
        m_Columns[player][i].image = 1 + i / 3;
    }
}

static int16_t M_DrawUnder(const BOMB_DRAW *const draw)
{
    if (draw->frame <= 80) {
        for (size_t i = 0; i < 8; i++) {
            const MIMA_COLUMN *const column = &m_Columns[draw->player][i];
            if (column->image == 0) {
                break;
            }
            const int16_t x =
                Bomb_ScreenX(draw->player, column->x, draw->shift);
            for (int16_t y = 16; y < 400; y += 16) {
                Bomb_Sprite(
                    draw->images->normal, 224 + (column->image - 1) * 16, 0, 16,
                    8, x, y, &draw->screen);
            }
        }
    }
    return draw->left + draw->shift;
}

const BOMB_STRATEGY g_BombMima = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 81,
    .portrait_start = 81,
    .portrait_end = 144,
    .init = M_Init,
    .start = M_Start,
    .update = M_Update,
    .prepare = M_Prepare,
    .draw_under = M_DrawUnder,
};
