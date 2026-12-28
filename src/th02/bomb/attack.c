#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullet_pool.h"
#include "th02/display/draw.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

static const int8_t m_Speeds[48] = {
    4, 3, 3, 2, 2, 1, 1, 0, 0, 2, 3, 2, 1, 0, 1, 2, 1, 0, 0, 0, 2, 3, 3, 2,
    3, 1, 2, 0, 0, 1, 1, 2, 2, 3, 1, 2, 3, 2, 1, 0, 1, 1, 2, 2, 3, 3, 4, 4,
};

static bool M_Update(
    BOMB *const bomb, const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    const int16_t frame = bomb->frame;
    if (frame < 32) {
        Bomb_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread, 2);
    } else if (frame == 32) {
        bomb->tile_modes[2] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 2);
        for (size_t i = 0; i < 48; i++) {
            bomb->columns[i].y = 20;
        }
        Audio_PlayEffect(AUDIO_EFFECT_BOMB_3);
    } else if (frame < 100) {
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 2);
        if (frame >= 80) {
            Palette_SetTone(Math16_Wrap(frame * 5 - 300));
            *slowdown = 2;
        }
        Bomb_Particles(assets, g_PlayfieldPages->scroll, 14);
        for (size_t i = 0; i < 48; i++) {
            bomb->columns[i].y = Math16_Wrap(bomb->columns[i].y + m_Speeds[i]);
            Bomb_Smear(
                assets, g_PlayfieldPages->scroll, (int16_t)(i * 8 + 32),
                bomb->columns[i].y, 1);
        }
    } else if (frame < 112) {
        Palette_SetTone(100);
        if ((frame & 1) != 0) {
            Bomb_PutIllustration(assets, g_PlayfieldPages->scroll, 32, 16);
            Audio_PlayEffect(AUDIO_EFFECT_BOMB_2);
        } else {
            Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        }
    } else if (frame == 112) {
        Background_SetMode(bomb->tile_modes[2]);
        *slowdown = 1;
        Palette_SetTone(200);
        BulletPool_RemoveAll();
    } else if (frame < 128) {
        Palette_SetTone(Math16_Wrap(740 - frame * 5));
    } else {
        return true;
    }
    return false;
}

const BOMB_STRATEGY g_BombAttack = {
    .update = M_Update,
    .restore_frame = 112,
};
