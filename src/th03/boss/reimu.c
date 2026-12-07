#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    REIMU_CLOUD_PERIOD = 0,
    REIMU_UNUSED_SPEED = 1,
    REIMU_SHOT_SPEED = 2,
    REIMU_ORB_COUNT = 3,
    REIMU_RING_SPEED = 4,
    REIMU_RING_COUNT = 5,
    REIMU_UNUSED = 6
};

static struct {
    uint8_t direction;
    uint8_t speed;
    uint8_t angle;
    MATH16_VECTOR orbit[6];
} m_Reimu;

static void M_Init(void)
{
    memset(&m_Reimu, 0, sizeof(m_Reimu));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
}

static void M_Bullet(BOSS_FIGHT *boss, const BOSS_TICK *tick, uint16_t speed)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    BulletPool_SetType(BULLET_STANDARD);
    BulletPool_SetSpeed((uint8_t)(speed));
    BulletPool_SetPlayer((uint8_t)(other));
    BulletPool_SetOrigin(other, s->center);
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[REIMU_CLOUD_PERIOD] = (uint8_t)(5 - level / 5);
    boss->parameters[REIMU_UNUSED_SPEED] = (uint8_t)(level + 24);
    boss->parameters[REIMU_SHOT_SPEED] = (uint8_t)(level * 2 + 40);
    boss->parameters[REIMU_ORB_COUNT] = (uint8_t)(level / 8 + 4);
    boss->parameters[REIMU_RING_SPEED] = (uint8_t)(level + 16);
    boss->parameters[REIMU_RING_COUNT] = (uint8_t)(level + 16);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 6) {
        if (boss->frame == 0) {
            s->scratch = (MATH16_VECTOR) {
                s->center.x,
                Math16_Wrap((int32_t)(s->center.y) + 768),
            };
            m_Reimu.direction = (uint8_t)(Random_RingU16() & 1);
            m_Reimu.speed = 16;
        }
        uint8_t angle = (uint8_t)(boss->frame * 2);
        if (m_Reimu.direction != 0) {
            angle = (uint8_t)(-angle);
        }
        if ((boss->frame % boss->parameters[REIMU_CLOUD_PERIOD]) == 0) {
            BulletPool_SetType(BULLET_CLOUD);
            BulletPool_SetPattern(BULLET_SINGLE);
            BulletPool_SetPlayer((uint8_t)(other));
            BulletPool_SetAngle((uint8_t)(angle * 2));
            BulletPool_SetSpeed(m_Reimu.speed);
            BulletPool_SetOrigin(
                other, Boss_GetOrbitPoint(s->center, angle, 512));
            Boss_AddBullets(tick);
            BulletPool_SetAngle((uint8_t)(angle * 2 + 128));
            angle = (uint8_t)(angle + 128);
            BulletPool_SetOrigin(
                other, Boss_GetOrbitPoint(s->center, angle, 512));
            Boss_AddBullets(tick);
        }
        if ((boss->frame % 2) == 0) {
            ++m_Reimu.speed;
        }
        s->center.y =
            Boss_GetOrbitPoint(s->scratch, (uint8_t)(boss->frame * 2 - 64), 768)
                .y;
        if (boss->frame >= 128) {
            M_Finish(boss);
        }
    } else if (s->mode == 8 || s->mode == 9 || s->mode == 10 || s->mode == 13) {
        Boss_MoveSine(boss);
        M_Bullet(boss, tick, boss->parameters[REIMU_SHOT_SPEED]);
        if (boss->frame < 64) {
            if ((tick->input->frame % 16) != 0) {
                return;
            }
            BulletPool_SetAngle(32);
            BulletPool_SetPattern(BULLET_FAN3);
            Boss_AddBullets(tick);
            BulletPool_SetAngle(96);
            Boss_AddBullets(tick);
            return;
        }
        if (boss->frame < 100) {
            if ((tick->input->frame % 16) != 0) {
                return;
            }
            BulletPool_SetPattern(BULLET_FAN5_MEDIUM);
            BulletPool_SetAngle(64);
            Boss_AddBullets(tick);
        } else {
            M_Finish(boss);
        }
    } else if (s->mode >= 15 && s->mode <= 17) {
        Boss_MoveSine(boss);
        if (boss->frame == 0) {
            s->render_mode = 1;
            m_Reimu.angle = (uint8_t)(Random_RingU16());
        }
        if (boss->frame < 80) {
            for (uint16_t i = 0; i < boss->parameters[REIMU_ORB_COUNT]; ++i) {
                const int32_t spread =
                    i * 256 / boss->parameters[REIMU_ORB_COUNT];
                m_Reimu.orbit[i] = Boss_GetOrbitPoint(
                    s->center, (uint8_t)(spread + m_Reimu.angle),
                    boss->frame < 24 ? boss->frame * 32 : 768);
            }
            m_Reimu.angle = (uint8_t)(m_Reimu.angle + 8);
            if (boss->frame >= 24 && (tick->input->frame % 16) == 0) {
                M_Bullet(boss, tick, boss->parameters[REIMU_RING_SPEED]);
                BulletPool_SetAngle((uint8_t)(Random_RingU16()));
                BulletPool_SetPattern(BULLET_RING);
                BulletPool_SetCount(boss->parameters[REIMU_RING_COUNT]);
                Boss_AddBullets(tick);
            }
        } else if (boss->frame == 80) {
            for (uint16_t i = 0; i < boss->parameters[REIMU_ORB_COUNT]; ++i) {
                const int32_t spread =
                    i * 256 / boss->parameters[REIMU_ORB_COUNT];
                Extra_AddSpecial(
                    tick->player, m_Reimu.orbit[i],
                    (uint8_t)(spread + m_Reimu.angle), 0,
                    &tick->input->combat.frame);
            }
            M_Finish(boss);
            s->render_mode = 0;
        }
    } else if (
        s->mode == 7 || s->mode == 11 || s->mode == 12 || s->mode == 14) {
        Boss_MoveSine(boss);
        if (boss->frame < 128) {
            if ((boss->frame % 16) != 0) {
                return;
            }
            M_Bullet(boss, tick, boss->parameters[REIMU_SHOT_SPEED]);
            BulletPool_SetAngle((uint8_t)(boss->frame));
            BulletPool_SetPattern(BULLET_FAN4);
            Boss_AddBullets(tick);
            BulletPool_SetAngle((uint8_t)(120 - (uint8_t)(boss->frame)));
            Boss_AddBullets(tick);
        } else {
            M_Finish(boss);
        }
    } else if (s->mode == BOSS_FALLING) {
        Boss_Fall(boss, tick);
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
    ++boss->frame;
    if (s->mode == 0) {
        if (boss->frame != 100) {
            return;
        }
        boss->frame = 0;
        s->mode = BOSS_SELECTING;
    }
    if (s->mode == BOSS_SELECTING) {
        Boss_NextPattern(boss);
    }
    M_Pattern(boss, tick);
    if (s->mode == BOSS_EXPLODING) {
        return;
    }
    Boss_Hit(boss, tick, 28, 28, 512);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    const uint8_t animation = (uint8_t)(boss->frame / 4);
    const int16_t x =
        (animation & 3) == 1 || ((animation & 3) != 0 && (animation & 1) != 0)
        ? 48
        : 0;
    const int16_t y = (animation & 3) >= 2 ? 48 : 0;
    if (s->mode == BOSS_ENTERING) {
        if ((tick->input->frame & 1) != 0 && boss->frame < 64) {
            return;
        }
        for (uint8_t i = 0; i < 8; i++) {
            Boss_PutCentered(
                tick, extra, x, y, 48, 24,
                Boss_GetOrbitPoint(
                    s->center, (uint8_t)(boss->frame + i * 32),
                    Math16_Wrap(3200 - boss->frame * 32)),
                8);
        }
        return;
    }
    Boss_PutCentered(
        tick, extra, s->hit != 0 ? 192 : 96, 0, 96, 48, s->center, 32);
    if (s->render_mode == 1) {
        for (uint8_t i = 0; i < boss->parameters[REIMU_ORB_COUNT]; i++) {
            Boss_PutCentered(tick, extra, x, y, 48, 24, m_Reimu.orbit[i], 8);
        }
    }
}

const BOSS_OPPONENT g_BossReimu = { M_Init, M_Begin, M_Update, M_Draw };
