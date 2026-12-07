#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    MIMA_CLOUD_SPEED = 0,
    MIMA_RANDOM_COUNT = 1,
    MIMA_RANDOM_SPEED = 2,
    MIMA_TRAIL_PERIOD = 3,
    MIMA_PELLET_SPEED = 4,
    MIMA_PELLET_DURATION = 5,
    MIMA_ORBIT_SPEED = 6
};

static uint8_t m_Angles[4];

static void M_Init(void)
{
    memset(&m_Angles, 0, sizeof(m_Angles));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->render_mode = 0;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[MIMA_CLOUD_SPEED] = (uint8_t)(32 + level);
    boss->parameters[MIMA_RANDOM_COUNT] = (uint8_t)(2 + level / 4);
    boss->parameters[MIMA_RANDOM_SPEED] = (uint8_t)(32 + level);
    boss->parameters[MIMA_TRAIL_PERIOD] = (uint8_t)(64 - 2 * level);
    boss->parameters[MIMA_PELLET_SPEED] = (uint8_t)(40 + level);
    boss->parameters[MIMA_PELLET_DURATION] = (uint8_t)(64 + level * 4);
    boss->parameters[MIMA_ORBIT_SPEED] = (uint8_t)(54 + level);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 5) {
        if (boss->frame < 2) {
            s->render_mode = 2;
            s->render_frame = 0;
            m_Angles[0] = 0;
            m_Angles[1] = 192;
            return;
        }
        if (boss->frame < 32) {
            return;
        }
        if ((boss->frame % 2) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            BulletPool_SetAngle(m_Angles[0]);
            BulletPool_SetPattern(BULLET_MIRROR);
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetSpeed(boss->parameters[MIMA_CLOUD_SPEED]);
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetAnimated(false);
            Boss_AddBullets(tick);
            BulletPool_SetAnimated(true);
            m_Angles[0] = (uint8_t)(m_Angles[0] + 9);
            if (boss->frame < boss->parameters[MIMA_PELLET_DURATION]
                && (boss->frame % 6) == 0) {
                BulletPool_SetType(BULLET_PELLET);
                BulletPool_SetPattern(BULLET_FAN4_MEDIUM);
                BulletPool_SetSpeed(boss->parameters[MIMA_PELLET_SPEED]);
                BulletPool_SetAngle(m_Angles[1]);
                Boss_AddBullets(tick);
                BulletPool_SetAngle((uint8_t)(128 - m_Angles[1]));
                Boss_AddBullets(tick);
            }
            m_Angles[1] = (uint8_t)(m_Angles[1] + 3);
        }
        if (boss->frame > 130) {
            M_Finish(boss);
        }
    } else if (s->mode >= 6 && s->mode <= 10) {
        if (boss->frame == 16) {
            s->render_mode = 5;
        } else if (boss->frame < 32) {
            return;
        }
        const MATH16_VECTOR center = {
            Math16_Wrap((int32_t)(s->center.x) + 384),
            Math16_Wrap((int32_t)(s->center.y) - 512),
        };
        if (boss->frame == 32 || boss->frame == 36 || boss->frame == 40) {
            Boss_AddEffect(tick, center, BOSS_CONVERGENCE);
            return;
        }
        if (boss->frame <= 48) {
            return;
        }
        if ((boss->frame % 4) == 0) {
            BulletPool_SetAngle(0);
            BulletPool_SetPattern(BULLET_RANDOM_SPEED);
            BulletPool_SetOrigin(other, center);
            BulletPool_SetCount(boss->parameters[MIMA_RANDOM_COUNT]);
            BulletPool_SetSpeed(boss->parameters[MIMA_RANDOM_SPEED]);
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetAnimated(false);
            Boss_AddBullets(tick);
            BulletPool_SetType(BULLET_PELLET);
            Boss_AddBullets(tick);
            BulletPool_SetAnimated(true);
        }
        if (boss->frame == 64) {
            BulletPool_SetAngle((uint8_t)(Random_RingU16()));
            BulletPool_SetPattern(BULLET_RING32);
            BulletPool_SetOrigin(other, center);
            BulletPool_SetSpeed(32);
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetAnimated(false);
            Boss_AddBullets(tick);
            BulletPool_SetAnimated(true);
        }
        if ((boss->frame % 2) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        if (boss->frame >= 128) {
            M_Finish(boss);
        }
    } else if (s->mode >= 11 && s->mode <= 13) {
        const uint8_t remainder =
            (uint8_t)(boss->frame % boss->parameters[MIMA_TRAIL_PERIOD]);
        Boss_MoveSine(boss);
        s->render_mode = 5;
        if (remainder == 1
            || remainder == boss->parameters[MIMA_TRAIL_PERIOD] / 2) {
            BulletPool_SetPattern(
                remainder == boss->parameters[MIMA_TRAIL_PERIOD] / 2 ? 18 : 24);
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            BulletPool_SetAngle(0);
            BulletPool_SetOrigin(
                other,
                (MATH16_VECTOR) {
                    Math16_Wrap((int32_t)(s->center.x) + 384),
                    Math16_Wrap((int32_t)(s->center.y) - 512),
                });
            BulletPool_SetSpeed(88);
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetAnimated(false);
            BulletPool_SetTrail(true);
            Boss_AddBullets(tick);
            BulletPool_SetTrail(false);
            BulletPool_SetAnimated(true);
        }
        if (boss->frame >= 150) {
            M_Finish(boss);
        }
    } else if (s->mode >= 14 && s->mode <= 17) {
        Boss_MoveSine(boss);
        if (boss->frame == 1) {
            m_Angles[2] = (Random_RingU16() & 1) ? 7 : (uint8_t)(-7);
            m_Angles[3] = (uint8_t)(Random_RingU16());
        }
        if ((boss->frame % 2) == 0) {
            BulletPool_SetOrigin(
                other, Boss_GetOrbitPoint(s->center, m_Angles[3], 768));
            BulletPool_SetAngle((uint8_t)(m_Angles[3] + 64));
            BulletPool_SetType(BULLET_CLOUD);
            BulletPool_SetPattern(BULLET_RING2);
            BulletPool_SetSpeed(boss->parameters[MIMA_ORBIT_SPEED]);
            Boss_AddBullets(tick);
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            m_Angles[3] = (uint8_t)(m_Angles[3] + m_Angles[2]);
        }
        if (boss->frame >= 72) {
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
    BulletPool_SetPlayer((uint8_t)(tick->player ^ 1));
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
    Boss_Hit(boss, tick, 28, 28, 512);
}

static void M_Paint(
    const BOSS_TICK *tick, const PI_IMAGE *extra, int16_t sx, int16_t sy,
    uint16_t w, uint16_t h, int16_t x, int16_t y, uint16_t mask)
{
    Boss_Put(tick, extra, sx, sy, w, h, x, y, -1, DRAW_REPLACE, mask);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    BOSS_STATE *s = &boss->state;
    const int16_t left = Boss_GetScreenX(tick, s->center.x) - 72;
    const int16_t top = Math16_ToPixel(s->center.y) - 40;
    if (s->mode == BOSS_ENTERING) {
        MATH16_VECTOR p = Boss_GetOrbitPoint(
            (MATH16_VECTOR) { left, top }, (uint8_t)(boss->frame * 3),
            Math16_Wrap(200 - boss->frame * 2));
        M_Paint(tick, extra, 96, 0, 144, 56, p.x, p.y, 0xaaaa);
        p = Boss_GetOrbitPoint(
            (MATH16_VECTOR) { left, top }, (uint8_t)(boss->frame * 3 + 128),
            Math16_Wrap(200 - boss->frame * 2));
        M_Paint(tick, extra, 96, 0, 144, 56, p.x, p.y, 0x5555);
        return;
    }
    M_Paint(tick, extra, 96, 0, 144, 56, left, top, 0xffff);
    if (s->hit != 0) {
        M_Paint(tick, extra, 240, 0, 64, 40, left + 32, top + 16, 0xffff);
        return;
    }
    if (s->render_mode == 2 || s->render_mode == 5) {
        const uint8_t frame = s->render_mode == 5 ? 0 : s->render_frame;
        M_Paint(tick, extra, 304, 0, 16, 8, left + 48, top + 32, 0xffff);
        M_Paint(
            tick, extra, frame >= 16 ? 32 : 0, 96, 32, 16, left + 80, top,
            0xffff);
        if (s->render_mode == 5) {
            s->render_frame = 0;
        }
        if (s->render_frame >= 32) {
            s->render_mode = 3;
        }
        s->render_frame++;
    } else if (s->render_mode == 3) {
        M_Paint(tick, extra, 240, 80, 80, 24, left + 32, top + 16, 0xffff);
    } else if (s->render_mode == 4) {
        M_Paint(tick, extra, 304, 0, 16, 8, left + 48, top + 32, 0xffff);
    }
}

const BOSS_OPPONENT g_BossMima = { M_Init, M_Begin, M_Update, M_Draw };
