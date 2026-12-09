#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
} ELLEN_PARTICLE;

static ELLEN_PARTICLE m_Particles[2][8];
static int16_t m_SpawnCount;

static void M_Init(void)
{
    memset(m_Particles, 0, sizeof(m_Particles));
    m_SpawnCount = 0;
}

static void M_Advance(MATH16_VECTOR *const p, const MATH16_VECTOR v)
{
    p->x = Math16_Wrap(p->x + v.x);
    p->y = Math16_Wrap(p->y + v.y);
}

static bool M_Outside(const MATH16_VECTOR p)
{
    return p.x <= -512 || p.x >= 5120 || p.y <= -512 || p.y >= 6400;
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    if (frame < 64) {
        Bomb_Color(player, frame * 4, frame * 2, frame * 2);
        m_SpawnCount = 0;
    } else if (frame < 128) {
        if ((frame & 1) != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            Bomb_Color(player, 255, 128, 128);
        } else {
            Bomb_Color(player, 0, 0, 32);
        }
        Bomb_Shake(player, frame, shifts);
        if (frame % 4 == 0) {
            Bomb_Effect(player, 2304, 2944, shifts[player]);
            if (m_SpawnCount < 8) {
                m_Particles[player][m_SpawnCount++].center.x = 9999;
            }
        }
    } else {
        shifts[player] = 0;
        const uint8_t value = (uint8_t)(255 - frame * 8);
        Bomb_Color(player, value * 2, value, value);
    }
}

static void M_Start(const uint8_t player)
{
    for (size_t i = 0; i < 8; i++) {
        m_Particles[player][i].center.x = 19999;
    }
}

static void M_Update(const uint8_t player, const uint8_t frame)
{
    for (size_t i = 0; i < 8; i++) {
        ELLEN_PARTICLE *const particle = &m_Particles[player][i];
        if (particle->center.x != 9999) {
            if (particle->center.x == 19999) {
                continue;
            }
            M_Advance(&particle->center, particle->velocity);
            if (!M_Outside(particle->center)) {
                continue;
            }
        }
        particle->center = (MATH16_VECTOR) { 2304, 2944 };
        particle->velocity = Math16_ToVector(224, (uint8_t)Random_RingU16());
    }
}

static void M_DrawOver(const BOMB_DRAW *const draw)
{
    if (!draw->portrait) {
        return;
    }
    const uint8_t player = draw->player;
    const CLIP clip = { player * 320, 0, player * 320 + 319, 399 };
    for (size_t i = 0; i < 8; i++) {
        const ELLEN_PARTICLE *const particle = &m_Particles[player][i];
        if (particle->center.x != 19999 && particle->center.x != 9999) {
            Bomb_Sprite(
                draw->images->extra, 224, 0, 64, 32,
                Bomb_ScreenX(player, particle->center.x, 0) - 32,
                Math16_ToPixel(particle->center.y) - 16, &clip);
        }
    }
}

const BOMB_STRATEGY g_BombEllen = {
    .sound = AUDIO_EFFECT_ELLEN_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 128,
    .init = M_Init,
    .start = M_Start,
    .update = M_Update,
    .prepare = M_Prepare,
    .draw_over = M_DrawOver,
};
