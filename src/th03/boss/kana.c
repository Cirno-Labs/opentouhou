#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    KANA_ACCELERATING_COUNT = 0,
    KANA_SLOW_RING_COUNT = 1,
    KANA_MEDIUM_RING_COUNT = 2,
    KANA_FAST_RING_COUNT = 3,
    KANA_EXTRA_PERIOD = 4,
    KANA_CLOUD_RING_COUNT = 5,
    KANA_ROTATING_SPEED = 6
};

static uint8_t m_Angles[2];

static const uint8_t m_RotatingDeltas[4] = { 253, 255, 1, 3 };
static const uint8_t m_SpecialAngles[4] = { 224, 8, 120, 160 };

static void M_Init(void)
{
    memset(&m_Angles, 0, sizeof(m_Angles));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->render_mode = 0;
    boss->frame = 0;
    s->mode = BOSS_SELECTING;
}

static void M_Explosion(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    Boss_AddEffect(tick, s->center, BOSS_EXPLOSION);
}

static void M_Ring(const BOSS_TICK *tick, uint16_t speed, uint16_t count)
{
    BulletPool_SetSpeed((uint8_t)(speed));
    BulletPool_SetCount((uint8_t)(count));
    Boss_AddBullets(tick);
    Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    const uint8_t half = level / 2;
    boss->parameters[KANA_ACCELERATING_COUNT] = (uint8_t)(half + 16);
    boss->parameters[KANA_SLOW_RING_COUNT] = (uint8_t)(half + 24);
    boss->parameters[KANA_MEDIUM_RING_COUNT] = (uint8_t)(half + 16);
    boss->parameters[KANA_FAST_RING_COUNT] = (uint8_t)(half + 20);
    boss->parameters[KANA_EXTRA_PERIOD] = (uint8_t)(32 - level);
    boss->parameters[KANA_CLOUD_RING_COUNT] = (uint8_t)(half + 24);
    boss->parameters[KANA_ROTATING_SPEED] = (uint8_t)(level + 64);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 13 && s->mode <= 15) {
        Boss_MoveSine(boss);
        if ((boss->frame % boss->parameters[KANA_EXTRA_PERIOD]) == 0) {
            uint8_t angle = (uint8_t)((Random_RingU16() & 31) - 16);
            if ((Random_RingU16() & 1) != 0) {
                angle = (uint8_t)(128 - angle);
            }
            Extra_AddSpecial(
                tick->player, s->center, angle, 0, &tick->input->combat.frame);
            BulletPool_SetType(BULLET_CLOUD);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(boss->parameters[KANA_CLOUD_RING_COUNT]);
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetSpeed(48);
            Boss_AddBullets(tick);
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
        }
        if (boss->frame > 100) {
            M_Finish(boss);
        }
        return;
    }
    if (boss->frame == 1) {
        s->render_mode = 1;
        return;
    }
    const bool rotating =
        s->mode == 5 || s->mode == 6 || s->mode == 16 || s->mode == 17;
    if (boss->frame == 16) {
        s->render_frame = 0;
        s->render_mode = 2;
        Boss_AddEffect(tick, s->center, BOSS_CONVERGENCE);
        if (rotating) {
            m_Angles[0] = 192;
            m_Angles[1] = m_RotatingDeltas[Random_RingU16() & 3];
        }
        return;
    }
    if (s->mode >= 2 && s->mode <= 4) {
        if (boss->frame == 40) {
            M_Explosion(boss, tick);
            for (uint8_t i = 0; i < 4; i++) {
                Extra_AddSpecial(
                    tick->player, s->center, (uint8_t)(m_SpecialAngles[i]), 0,
                    &tick->input->combat.frame);
            }
            BulletPool_SetType(BULLET_ACCELERATING_STANDARD);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(boss->parameters[KANA_ACCELERATING_COUNT]);
            BulletPool_SetGravity();
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetSpeed(48);
            Boss_AddBullets(tick);
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            return;
        }
        if (boss->frame > 80) {
            M_Finish(boss);
        }
    } else if (s->mode >= 7 && s->mode <= 12) {
        if (boss->frame >= 40 && boss->frame < 80) {
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetOrigin(other, s->center);
            if (boss->frame == 40) {
                M_Explosion(boss, tick);
                M_Ring(tick, 16, boss->parameters[KANA_SLOW_RING_COUNT]);
                return;
            }
            if (boss->frame == 64) {
                M_Explosion(boss, tick);
                M_Ring(tick, 40, boss->parameters[KANA_MEDIUM_RING_COUNT]);
                BulletPool_SetType(BULLET_PELLET);
                BulletPool_SetAngle(32);
                BulletPool_SetSpeed(16);
                BulletPool_SetPattern(BULLET_MIRROR);
                for (uint16_t i = 0; i < 16; ++i) {
                    Boss_AddBullets(tick);
                    BulletPool_AdvanceAngle(6);
                    BulletPool_AdvanceSpeed(3);
                }
                return;
            }
            if (boss->frame == 72) {
                M_Explosion(boss, tick);
                M_Ring(tick, 56, boss->parameters[KANA_FAST_RING_COUNT]);
                return;
            }
            return;
        }
        if (boss->frame > 96) {
            M_Finish(boss);
        }
    } else if (rotating) {
        if (boss->frame >= 32 && boss->frame < 108) {
            if ((boss->frame % 4) == 0) {
                BulletPool_SetType(BULLET_STANDARD);
                BulletPool_SetPattern(BULLET_RING);
                BulletPool_SetCount(5);
                BulletPool_SetOrigin(other, s->center);
                BulletPool_SetSpeed(boss->parameters[KANA_ROTATING_SPEED]);
                BulletPool_SetAngle(m_Angles[0]);
                Boss_AddBullets(tick);
                Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            }
            if (boss->frame > 64) {
                m_Angles[0] = (uint8_t)(m_Angles[0] + m_Angles[1]);
            }
            return;
        }
        if (boss->frame > 112) {
            M_Finish(boss);
        }
    }
}

static void M_Update(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    BulletPool_SetPlayer((uint8_t)(tick->player ^ 1));
    if (s->mode != BOSS_FALLING) {
        boss->target = (MATH16_VECTOR) {
            s->center.x,
            Math16_Wrap((int32_t)(s->center.y) + 2048),
        };
    }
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
    ++s->render_frame;
    Boss_Hit(boss, tick, 32, 24, 512);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    if (s->mode == BOSS_ENTERING) {
        if (boss->frame < 32 && (tick->input->frame & 1) != 0) {
            return;
        }
        for (uint8_t i = 0; i < 16; i++) {
            Boss_PutCentered(
                tick, extra, 32, ((boss->frame >> 2) & 3) * 32, 32, 16,
                Boss_GetOrbitPoint(
                    s->center, (uint8_t)(-s->move_phase + i * 16),
                    Math16_Wrap(3200 - boss->frame * 32)),
                0);
        }
        return;
    }
    const int16_t left = Boss_GetScreenX(tick, s->center.x) - 64;
    const int16_t top = Math16_ToPixel(s->center.y) - 24;
    Boss_Put(
        tick, extra, s->hit != 0 ? 192 : 64, 0, 128, 40, left, top, -1,
        DRAW_REPLACE, 0xffff);
    if (s->render_mode == 1) {
        Boss_Put(
            tick, extra, 64, 80, 64, 32, left + 32, top, -1, DRAW_REPLACE,
            0xffff);
    } else if (s->render_mode == 2) {
        Boss_Put(
            tick, extra,
            s->render_frame >= 24 //
                ? 256
                : s->render_frame >= 16 //
                    ? 192
                    : s->render_frame >= 8 //
                        ? 128
                        : 64,
            80, 64, 32, left + 32, top, -1, DRAW_REPLACE, 0xffff);
    }
}

const BOSS_OPPONENT g_BossKana = { M_Init, M_Begin, M_Update, M_Draw };
