#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullet_pool.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/hud.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

static void M_Text(const BOMB_ASSETS *const assets, const uint8_t frame)
{
    ASSERT(assets->shot_type == SHOT_TYPE_DEFENSE && frame < 18);
    const uint8_t *source = assets->text[frame];
    const TEXT_GLYPH blank = { .advance = 8 };
    for (uint16_t y = 1; y <= 23; y++) {
        for (uint16_t x = 4; x < 52; x += 4) {
            for (uint16_t half = 0; half < 2; half++) {
                const uint8_t mask = half == 0 ? 0xf0 : 0x0f;
                const uint16_t attribute = (*source & mask) != 0 ? 0x45 : 0xe1;
                Text_PutGlyph(x + half * 2, y, &blank, attribute);
                Text_PutGlyph(x + half * 2 + 1, y, &blank, attribute);
            }
            source++;
        }
    }
}

static bool M_Update(
    BOMB *const bomb, const BOMB_ASSETS *const assets, uint8_t *const slowdown,
    const bool reduce_effects, const uint8_t *const transition_tail,
    const bool fix_transition_overread)
{
    if (bomb->frame < 32) {
        Bomb_Transition(
            assets, g_PlayfieldPages->scroll, transition_tail,
            fix_transition_overread, 15);
    } else if (bomb->frame == 32) {
        bomb->row = 0;
        bomb->tile_modes[1] = g_Background->cache.mode;
        Background_SetMode(TILE_DISABLED);
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
    } else if (bomb->frame < 132) {
        if (bomb->frame > 32 && (bomb->frame & 3) == 0) {
            if ((bomb->frame & 7) == 4) {
                Audio_PlayEffect(AUDIO_EFFECT_BOMB_2);
            }
            M_Text(assets, bomb->row);
            bomb->row++;
            if (bomb->row >= 18) {
                Hud_WipePlayfield();
                bomb->frame = 132;
            }
        }
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        Bomb_Particles(assets, g_PlayfieldPages->scroll, 4);
    } else if (bomb->frame < 164) {
        Draw_BoxFill(g_DrawClip, 32, 0, 415, 399, 15);
        *slowdown = 2;
        if (!reduce_effects || (bomb->frame & 1) != 0) {
            Bomb_PutIllustration(assets, g_PlayfieldPages->scroll, 32, 84);
        }
        if ((bomb->frame & 3) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_BOMB_1);
        }
        const int16_t frame = bomb->frame;
        const int16_t ring = frame <= 140 //
            ? frame - 132
            : frame <= 148 //
                ? frame - 140
                : frame <= 156 //
                    ? frame - 148
                    : frame - 156;
        Bomb_Circle(
            assets, g_PlayfieldPages->scroll, Math16_Wrap(ring * 32),
            (uint8_t)ring, false, 14);
        Palette_SetTone(Math16_Wrap(596 - frame * 3));
    } else if (bomb->frame == 164) {
        Audio_PlayEffect(AUDIO_EFFECT_BOMB_2);
        Background_SetMode(bomb->tile_modes[1]);
        *slowdown = 1;
        Palette_SetTone(200);
        BulletPool_RemoveAll();
    } else if (bomb->frame < 184) {
        Palette_SetTone(Math16_Wrap(1020 - bomb->frame * 5));
    } else {
        return true;
    }
    return false;
}

const BOMB_STRATEGY g_BombDefense = {
    .update = M_Update,
    .restore_frame = 164,
};
