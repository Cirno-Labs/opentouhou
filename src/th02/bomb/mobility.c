#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullet_pool.h"
#include "th02/display/draw.h"
#include "th02/effect_pool.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

#include <string.h>

static bool M_Update(
    BOMB *const bomb, const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    const int16_t frame = bomb->frame;
    if (frame == 1) {
        memcpy(bomb->color_zero, g_Palette->colors[0], 3);
        memcpy(bomb->color_three, g_Palette->colors[3], 3);
        Palette_SetColor(3, 64, 16, 64);
        Palette_Show();
    }
    if (frame < 32) {
        Bomb_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread, 3);
    } else if (frame == 32) {
        Palette_SetColor(
            3, bomb->color_three[0], bomb->color_three[1],
            bomb->color_three[2]);
        Palette_SetColor(0, 128, 0, 128);
        Palette_Show();
        bomb->tile_modes[0] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 0);
    } else if (frame < 136) {
        const uint8_t color = frame > 64 ? 11 : 0;
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, color);
        if (frame <= 64) {
            const uint8_t value = (uint8_t)(256 - frame * 4);
            Palette_SetColor(0, value, 0, value);
            if (frame == 64) {
                Palette_SetTone(200);
                Palette_SetColor(0, 255, 255, 255);
            }
            Palette_Show();
        } else {
            EffectPool_AddSparks(
                g_PlayfieldPages->back, 212, 190, 50, 1, false);
            if (frame == 70) {
                Palette_SetTone(100);
            } else if (!reduce_effects || (frame & 1) != 0) {
                Bomb_PutIllustration(assets, g_PlayfieldPages->scroll, 112, 90);
            }
            if (frame >= 86) {
                const uint8_t tint = frame % 3 != 0 ? 255 : 160;
                Palette_SetColor(0, tint, tint, tint);
                Palette_SetTone(frame * 2 - 72);
                if (frame > 111) {
                    *slowdown = 2;
                }
            }
        }
        if (frame < 86) {
            if ((frame & 3) == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_BOMB_1);
            }
            Bomb_Particles(assets, g_PlayfieldPages->scroll, 15);
        }
        if (frame == 86) {
            Audio_PlayEffect(AUDIO_EFFECT_BOMB_3);
        }
    } else if (frame == 136) {
        Palette_SetColor(
            0, bomb->color_zero[0], bomb->color_zero[1], bomb->color_zero[2]);
        Palette_Show();
        Audio_PlayEffect(AUDIO_EFFECT_BOMB_2);
        Background_SetMode(bomb->tile_modes[0]);
        *slowdown = 1;
        Palette_SetTone(200);
        BulletPool_RemoveAll();
    } else if (frame < 156) {
        Palette_SetTone(Math16_Wrap(880 - frame * 5));
    } else {
        return true;
    }
    return false;
}

const BOMB_STRATEGY g_BombMobility = {
    .update = M_Update,
    .restore_frame = 136,
};
