#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    ELLEN_CLOUD_SPEED = 0,
    ELLEN_EXTRA_COUNT = 1,
    ELLEN_PELLET_SPEED = 2,
    ELLEN_PELLET_PERIOD = 3,
    ELLEN_UNUSED4 = 4,
    ELLEN_UNUSED5 = 5,
    ELLEN_UNUSED6 = 6
};

static uint8_t m_Angles[2];

static const int16_t m_StripOffsets[9] = { 108, 96, 80, 64, 48, 32, 16, 8, 4 };
static const uint8_t m_StripHeights[9] = { 2, 8, 16, 16, 16, 16, 16, 8, 2 };

static void M_Init(void)
{
    memset(&m_Angles, 0, sizeof(m_Angles));
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[ELLEN_CLOUD_SPEED] = (uint8_t)(level * 2 + 50);
    boss->parameters[ELLEN_EXTRA_COUNT] = (uint8_t)(level / 10 + 4);
    boss->parameters[ELLEN_PELLET_SPEED] = (uint8_t)(level + 48);
    boss->parameters[ELLEN_PELLET_PERIOD] = (uint8_t)(10 - level / 3);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 5) {
        if (boss->frame == 16 || boss->frame == 20) {
            Boss_AddEffect(tick, s->center, BOSS_CONVERGENCE);
            return;
        }
        if (boss->frame == 24) {
            Boss_AddEffect(tick, s->center, BOSS_CONVERGENCE);
            m_Angles[0] = 64;
            return;
        }
        if (boss->frame < 28) {
            return;
        }
        BulletPool_SetAngle(m_Angles[0]);
        BulletPool_SetPattern(BULLET_MIRROR);
        BulletPool_SetOrigin(other, s->center);
        BulletPool_SetSpeed(boss->parameters[ELLEN_CLOUD_SPEED]);
        BulletPool_SetType(BULLET_STANDARD);
        BulletPool_SetPlayer((uint8_t)(other));
        BulletPool_SetImage(tick->player, BULLET_IMAGE_STANDARD);
        if (boss->frame < 36) {
            if ((boss->frame % 2) == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                Boss_AddBullets(tick);
                m_Angles[0] = (uint8_t)(m_Angles[0] + 8);
            }
        } else if (boss->frame == 36) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            for (uint16_t i = 0; i < 8; ++i) {
                Boss_AddBullets(tick);
                m_Angles[0] = (uint8_t)(m_Angles[0] + 8);
                BulletPool_SetAngle(m_Angles[0]);
            }
        } else if (boss->frame <= 44 && (boss->frame % 2) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            Boss_AddBullets(tick);
            m_Angles[0] = (uint8_t)(m_Angles[0] + 8);
        }
        if (boss->frame >= 44) {
            s->render_mode = 0;
            s->mode = BOSS_SELECTING;
            boss->frame = 0;
        }
    } else if (s->mode >= 6 && s->mode <= 10) {
        s->render_frame = (uint8_t)(s->render_frame + 3);
        if (boss->frame < 32) {
            return;
        }
        if (boss->frame == 32 || boss->frame == 36 || boss->frame == 40) {
            Boss_AddEffect(tick, s->center, BOSS_CONVERGENCE);
            return;
        }
        if (boss->frame == 48 || boss->frame == 96) {
            uint8_t angle = (uint8_t)(Random_RingU16());
            for (uint16_t i = 0; i < boss->parameters[ELLEN_EXTRA_COUNT]; ++i) {
                Extra_AddSpecial(
                    tick->player, s->center, angle, boss->frame == 48 ? 2 : 254,
                    &tick->input->combat.frame);
                const int32_t step = 256 / boss->parameters[ELLEN_EXTRA_COUNT];
                angle = (uint8_t)(angle + step);
            }
            if (boss->frame == 96) {
                s->mode = BOSS_SELECTING;
                boss->frame = 0;
            }
        }
    } else if (s->mode >= 11 && s->mode <= 17) {
        Boss_MoveSine(boss);
        if (boss->frame % boss->parameters[ELLEN_PELLET_PERIOD] == 1) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            BulletPool_SetPattern(BULLET_FAN4);
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetAngle(m_Angles[1]);
            BulletPool_SetSpeed(boss->parameters[ELLEN_PELLET_SPEED]);
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetPlayer((uint8_t)(other));
            Boss_AddBullets(tick);
            BulletPool_SetAngle((uint8_t)(m_Angles[1] + 128));
            Boss_AddBullets(tick);
            BulletPool_SetSpeed(
                (uint8_t)(boss->parameters[ELLEN_PELLET_SPEED] / 2));
            Boss_AddBullets(tick);
            BulletPool_SetAngle(m_Angles[1]);
            Boss_AddBullets(tick);
            m_Angles[1] = (uint8_t)(m_Angles[1] + 16);
        }
        if (boss->frame >= 96) {
            s->mode = BOSS_SELECTING;
            boss->frame = 0;
        }
    }
}

static void M_Update(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    if (s->mode != BOSS_FALLING) {
        boss->target = (MATH16_VECTOR) {
            s->center.x,
            Math16_Wrap((int32_t)(s->center.y) + 2048),
        };
    }
    ++s->render_frame;
    ++boss->frame;
    switch (s->mode) {
    case BOSS_ENTERING:
        if (boss->frame != 100) {
            return;
        }
        boss->frame = 0;
        s->mode = BOSS_SELECTING;
        break;
    case BOSS_SELECTING:
        Boss_NextPattern(boss);
        break;
    case BOSS_FALLING:
        Boss_Fall(boss, tick);
        break;
    case BOSS_EXPLODING:
        return;
    default:
        M_Pattern(boss, tick);
        break;
    }
    Boss_Hit(boss, tick, 20, 24, 384);
}

static void M_Strips(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra,
    uint8_t frame)
{
    for (uint8_t j = 0; j < 3; j++) {
        const uint8_t i = (frame + 9 - j) % 9;
        Boss_Put(
            tick, extra, 128, m_StripOffsets[i], 96, m_StripHeights[i] / 2,
            Boss_GetScreenX(tick, boss->state.center.x) - 48,
            Math16_ToPixel(boss->state.center.y) + m_StripOffsets[i] - 40, -1,
            DRAW_REPLACE, 0xffff);
    }
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    if (s->mode == BOSS_ENTERING) {
        M_Strips(boss, tick, extra, (uint8_t)boss->frame % 9);
        if ((tick->input->frame & 1) != 0 && boss->frame < 64) {
            return;
        }
        uint8_t angle = (uint8_t)(boss->frame * 3);
        for (uint8_t i = 0; i < 4; i++) {
            for (uint8_t j = 0; j < 8; j++, angle += 32) {
                Boss_PutCentered(
                    tick, extra, 96 - i * 32, 0, 32, 16,
                    Boss_GetOrbitPoint(
                        s->center, angle,
                        Math16_Wrap((200 - boss->frame * 2) * 16)),
                    0);
            }
            angle += 3;
        }
        return;
    }
    Boss_PutCentered(
        tick, extra, s->hit != 0 ? 64 : 0, 32, 64, 48, s->center, 32);
    M_Strips(boss, tick, extra, (s->render_frame / 4) % 9);
}

const BOSS_OPPONENT g_BossEllen = { M_Init, M_Begin, M_Update, M_Draw };
