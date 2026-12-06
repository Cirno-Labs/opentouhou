#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity_y;
    bool active;
} REIMU_PARTICLE;

static REIMU_PARTICLE m_Particles[2][32];

static void M_Init(void)
{
    memset(m_Particles, 0, sizeof(m_Particles));
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        if (frame < 32) {
            REIMU_PARTICLE *const particle = &m_Particles[player][frame];
            particle->active = true;
            particle->velocity_y = -96 - (int16_t)(Random_RingU16() & 127);
            particle->center =
                (MATH16_VECTOR) { Random_RingU16() % 4608, 6144 };
        }
        Bomb_Color(player, frame * 4, frame * 3, frame * 3);
    } else if (frame < 112) {
        if ((frame & 1) != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_RUMBLE);
        }
        Palette_SetToneQuiet(frame <= 96 ? (frame & 1) * 80 + 100 : 100);
        Bomb_Shake(player, frame, shifts);
    } else {
        shifts[player] = 0;
        Bomb_Gray(player, 255 - frame * 8);
    }
}

static void M_Start(const uint8_t player)
{
    for (size_t i = 0; i < 32; i++) {
        m_Particles[player][i].active = false;
    }
}

static void M_Update(const uint8_t player, const uint8_t frame)
{
    for (size_t i = 0; i < 32; i++) {
        REIMU_PARTICLE *const particle = &m_Particles[player][i];
        if (particle->active) {
            particle->center.y =
                Math16_Wrap(particle->center.y + particle->velocity_y);
            if (particle->center.y <= -128) {
                particle->center.y = 6144;
                particle->velocity_y = Math16_Wrap(particle->velocity_y + 8);
            }
        }
    }
}

static void M_DrawOver(const BOMB_DRAW *const draw)
{
    if (draw->frame >= 96) {
        return;
    }
    for (size_t i = 0; i < 32; i++) {
        const REIMU_PARTICLE *const particle = &m_Particles[draw->player][i];
        if (particle->active) {
            const int16_t x =
                Bomb_ScreenX(draw->player, particle->center.x, draw->shift);
            Bomb_Sprite(
                draw->images->normal, 192, 0, 16, 8, x - 8,
                Math16_ToPixel(particle->center.y) + 8, &draw->screen);
        }
    }
}

const BOMB_STRATEGY g_BombReimu = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 97,
    .init = M_Init,
    .start = M_Start,
    .update = M_Update,
    .prepare = M_Prepare,
    .draw_over = M_DrawOver,
};
