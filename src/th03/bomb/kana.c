#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/effect_pool.h"

static uint8_t m_Angle;

static void M_Init(void)
{
    m_Angle = 0;
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        Bomb_Gray(player, 64 - frame);
        if (frame % 8 == 0) {
            EffectPool_AddConvergence(
                player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player]);
        }
        m_Angle = 0;
    } else if (frame < 128) {
        Bomb_Shake(player, frame, shifts);
        if ((frame & 3) < 2) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            Bomb_Gray(player, 160);
        } else {
            Bomb_Gray(player, 0);
        }
        if (frame % 4 == 0) {
            for (size_t i = 0; i < 2; i++) {
                const MATH16_VECTOR vector = Math16_ToVector(144, m_Angle);
                Bomb_Effect(
                    player, (144 + vector.x) * 16, (184 + vector.y) * 16,
                    shifts[player]);
                m_Angle = 128 - m_Angle;
            }
            m_Angle += 16;
        }
    } else {
        Bomb_Fade(player, frame, shifts);
    }
}

const BOMB_STRATEGY g_BombKana = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 0,
    .portrait_start = 64,
    .portrait_end = 128,
    .init = M_Init,
    .prepare = M_Prepare,
};
