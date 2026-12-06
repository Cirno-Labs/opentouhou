#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/palette.h"

static int16_t m_Y;

static void M_Init(void)
{
    m_Y = 0;
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        Bomb_Color(player, frame * 3 + 64, frame * 3 + 32, frame * 3);
        if (frame % 8 == 0) {
            m_Y = frame * 92 + 92;
            Bomb_Effect(player, 4536 - frame * 72, m_Y, shifts[player]);
        }
    } else if (frame < 128) {
        Bomb_Shake(player, frame, shifts);
        if ((frame & 3) < 2) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            Palette_SetToneQuiet(170);
        } else {
            Palette_SetToneQuiet(100);
        }
        if (frame % 8 == 0) {
            for (int16_t x = 0; x <= 4608; x += 1536) {
                Bomb_Effect(player, x, m_Y, shifts[player]);
            }
            m_Y = Math16_Wrap(m_Y - 736);
        }
    } else {
        Palette_SetToneQuiet(100);
        Bomb_Fade(player, frame, shifts);
    }
}

const BOMB_STRATEGY g_BombKotohime = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 128,
    .init = M_Init,
    .prepare = M_Prepare,
};
