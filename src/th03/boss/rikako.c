#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    RIKAKO_RING_COUNT = 0,
    RIKAKO_EXTRA_COUNT = 1,
    RIKAKO_PELLET_COUNT = 2,
    RIKAKO_FAN_PERIOD = 3,
    RIKAKO_FAN_SPEED = 4,
    RIKAKO_UNUSED5 = 5,
    RIKAKO_UNUSED6 = 6
};

static uint8_t m_Angles[2];

static void M_Init(void)
{
    memset(&m_Angles, 0, sizeof(m_Angles));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    boss->frame = 0;
    s->mode = BOSS_SELECTING;
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[RIKAKO_RING_COUNT] = (uint8_t)(level / 2 + 16);
    boss->parameters[RIKAKO_EXTRA_COUNT] = (uint8_t)(level / 4 + 8);
    boss->parameters[RIKAKO_PELLET_COUNT] = (uint8_t)(level / 2 + 28);
    boss->parameters[RIKAKO_FAN_PERIOD] = (uint8_t)(32 - level);
    boss->parameters[RIKAKO_FAN_SPEED] = (uint8_t)(level + 64);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 5) {
        if (s->spin <= 8 && (boss->frame % 8) == 0) {
            ++s->spin;
        }
        if (boss->frame == 16) {
            Boss_AddEffect(tick, s->center, BOSS_CONVERGENCE);
        } else if (boss->frame == 40) {
            Boss_AddEffect(tick, s->center, BOSS_EXPLOSION);
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetPattern(BULLET_FAN5_WIDE);
            BulletPool_SetSpeed(28);
            const int delta = (Random_RingU16() & 1) ? 48 : -48;
            for (uint16_t i = 0; i < boss->parameters[RIKAKO_RING_COUNT]; ++i) {
                const uint8_t angle =
                    (uint8_t)(i * 256 / boss->parameters[RIKAKO_RING_COUNT]);
                BulletPool_SetOrigin(
                    other, Boss_GetOrbitPoint(s->center, angle, 768));
                BulletPool_SetAngle((uint8_t)(angle + delta));
                Boss_AddBullets(tick);
            }
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        } else if (boss->frame > 80) {
            M_Finish(boss);
        }
    } else if (s->mode >= 7 && s->mode <= 12) {
        if (s->spin >= -8 && (boss->frame % 8) == 0) {
            --s->spin;
        }
        if (boss->frame == 16) {
            Boss_AddEffect(tick, s->center, BOSS_QUAD);
        } else if (boss->frame == 40) {
            Boss_AddEffect(tick, s->center, BOSS_EXPLOSION);
            Random_RingU16();
            for (uint16_t i = 0; i < boss->parameters[RIKAKO_EXTRA_COUNT];
                 ++i) {
                Extra_AddSpecial(
                    tick->player, s->center,
                    (uint8_t)(i * 256 / boss->parameters[RIKAKO_EXTRA_COUNT]),
                    0, &tick->input->combat.frame);
            }
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        } else if (boss->frame == 64) {
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(boss->parameters[RIKAKO_PELLET_COUNT]);
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetSpeed(32);
            for (uint16_t i = 0; i < 4; ++i) {
                BulletPool_SetAngle((uint8_t)(Random_RingU16()));
                BulletPool_AdvanceSpeed(8);
                Boss_AddBullets(tick);
            }
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
        } else if (boss->frame > 80) {
            M_Finish(boss);
        }
    } else if (s->mode == 6 || (s->mode >= 13 && s->mode <= 17)) {
        Boss_MoveSine(boss);
        if (s->spin != 2 && (boss->frame % 8) == 0) {
            s->spin = (int8_t)(s->spin + (s->spin > 2 ? -1 : 1));
        }
        const uint8_t remainder =
            (uint8_t)(boss->frame % boss->parameters[RIKAKO_FAN_PERIOD]);
        if (remainder == 1) {
            m_Angles[0] = (uint8_t)(Random_RingU16());
            m_Angles[1] = (uint8_t)((Random_RingU16() & 1) + 1);
        }
        BulletPool_SetType(m_Angles[1]);
        BulletPool_SetPattern(BULLET_FAN4);
        BulletPool_SetOrigin(other, s->center);
        BulletPool_SetAngle(m_Angles[0]);
        BulletPool_SetSpeed(boss->parameters[RIKAKO_FAN_SPEED]);
        if (remainder == 1 || remainder == 5 || remainder == 9
            || remainder == 13) {
            Audio_PlayEffect(AUDIO_EFFECT_ATTACK_RELEASE);
            Boss_AddBullets(tick);
            BulletPool_SetAngle((uint8_t)(m_Angles[0] + 128));
            Boss_AddBullets(tick);
        }
        if (boss->frame >= 128) {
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
    s->render_frame = (uint8_t)(s->render_frame + s->spin);
    Boss_Hit(boss, tick, 32, 24, 512);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    if (s->mode == BOSS_ENTERING) {
        if (boss->frame < 64
            && (tick->input->combat.frame.result_frame & 1) != 0) {
            return;
        }
        for (uint8_t i = 0; i < 16; i++) {
            Boss_PutCentered(
                tick, extra, 0, (boss->frame & 1) != 0 ? 80 : 32, 48, 24,
                Boss_GetOrbitPoint(
                    s->center, (uint8_t)(-boss->frame * 4 + i * 16),
                    Math16_Wrap(3200 - boss->frame * 32)),
                8);
        }
        return;
    }
    Boss_PutCentered(
        tick, extra, s->hit != 0 ? 144 : 48, 0, 96, 48, s->center, 32);
    const MATH16_VECTOR center = {
        Boss_GetScreenX(tick, s->center.x) - 8,
        Math16_ToPixel(s->center.y) + 8,
    };
    for (uint8_t i = 0; i < 8; i++) {
        const MATH16_VECTOR p =
            Boss_GetOrbitPoint(center, (uint8_t)(s->render_frame + i * 32), 48);
        Boss_Put(
            tick, extra, i % 4 != 0 ? (i % 4 - 1) * 16 : 32,
            i % 4 != 0 ? 128 : 0, 16, 8, p.x, p.y, -1, DRAW_REPLACE, 0xffff);
    }
}

const BOSS_OPPONENT g_BossRikako = { M_Init, M_Begin, M_Update, M_Draw };
