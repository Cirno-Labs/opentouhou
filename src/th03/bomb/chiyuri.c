#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/effect_pool.h"

#include "pc98/zun/palette.h"

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        Bomb_Gray(player, 255 - frame * 4);
        if (frame % 8 == 0) {
            EffectPool_AddConvergence(
                player, (MATH16_VECTOR) { 2304, 2944 }, shifts[player]);
        }
    } else if (frame < 144) {
        Bomb_Shake(player, frame, shifts);
        Palette_SetToneQuiet((frame & 3) < 2 ? 60 : 120);
        if (frame % 16 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            const int16_t distance = (frame - 64) * 32;
            const MATH16_VECTOR centers[4] = {
                { 2304 - distance, 2944 },
                { 2304 + distance, 2944 },
                { 2304, 2944 - distance },
                { 2304, 2944 + distance },
            };
            for (size_t i = 0; i < 4; i++) {
                EffectPool_AddRotatingQuad(player, centers[i], shifts[player]);
            }
        }
    } else {
        Palette_SetToneQuiet(100);
        Bomb_Fade(player, frame, shifts);
    }
}

const BOMB_STRATEGY g_BombChiyuri = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 144,
    .prepare = M_Prepare,
};
