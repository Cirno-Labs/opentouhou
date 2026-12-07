#include "th03/boss.h"
#include "th03/bullet_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

enum {
    CHIYURI_ROTATING_SPEED = 0,
    CHIYURI_ROTATING_PERIOD = 1,
    CHIYURI_CLOUD_SPEED = 2,
    CHIYURI_CLOUD_PERIOD = 3,
    CHIYURI_TRAIL_SPEED = 4,
    CHIYURI_AXIS_SPEED = 5,
    CHIYURI_AXIS_COUNT = 6
};

static uint8_t m_Angles[2];

static const int m_CrossBulletOffsetsX[4] = { 896, 0, -896, 0 };
static const int m_CrossBulletOffsetsY[4] = { 0, 896, 0, -896 };

static const int m_ConvergenceOffsetsX[4] = { -896, 896, 0, 0 };
static const int m_ConvergenceOffsetsY[4] = { 0, 0, -896, 896 };

// clang-format off
static const MATH16_VECTOR m_SelectingPositions[5] = {
    { 768, 1792 },
    { 1536, 1536 },
    { 2304, 1280 },
    { 3072, 1536 },
    { 3840, 1792 },
};
// clang-format on

static void M_Init(void)
{
    memset(&m_Angles, 0, sizeof(m_Angles));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
    s->render_mode = 32;
}

static void M_Axis(const BOSS_TICK *tick, int x, int y)
{
    Boss_AddEffect(
        tick, (MATH16_VECTOR) { Math16_Wrap(x), Math16_Wrap(y) }, BOSS_QUAD);
}

static void M_Gray(const BOSS_TICK *tick, uint16_t level)
{
    const uint8_t other = tick->player ^ 1;
    Palette_SetColor(other, (uint8_t)level, (uint8_t)level, (uint8_t)level);
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[CHIYURI_ROTATING_SPEED] = (uint8_t)(48 + level);
    boss->parameters[CHIYURI_ROTATING_PERIOD] = (uint8_t)(6 - level / 4);
    boss->parameters[CHIYURI_CLOUD_SPEED] = (uint8_t)(52 + level);
    boss->parameters[CHIYURI_CLOUD_PERIOD] = (uint8_t)(32 - level);
    boss->parameters[CHIYURI_TRAIL_SPEED] = (uint8_t)(56 + level * 2);
    boss->parameters[CHIYURI_AXIS_SPEED] = (uint8_t)(16 + level);
    boss->parameters[CHIYURI_AXIS_COUNT] = (uint8_t)(12 + level / 2);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 5) {
        if (boss->frame % boss->parameters[CHIYURI_ROTATING_PERIOD] != 1) {
            return;
        }
        if (boss->frame == 1) {
            m_Angles[0] = 224;
            m_Angles[1] = 0;
            M_Axis(tick, s->center.x - 896, s->center.y);
            M_Axis(tick, s->center.x + 896, s->center.y);
            M_Axis(tick, s->center.x, s->center.y - 896);
            M_Axis(tick, s->center.x, s->center.y + 896);
        } else if (boss->frame >= 128) {
            M_Finish(boss);
        }
        BulletPool_SetType(BULLET_PELLET);
        BulletPool_SetPattern(BULLET_SINGLE);
        BulletPool_SetSpeed(boss->parameters[CHIYURI_ROTATING_SPEED]);
        if (m_Angles[1] == 0) {
            m_Angles[0] = (uint8_t)(m_Angles[0] + 8);
            if (m_Angles[0] == 32) {
                m_Angles[0] = 36;
                m_Angles[1] = 1;
            }
        } else {
            m_Angles[0] = (uint8_t)(m_Angles[0] - 8);
            if (m_Angles[0] == 228) {
                m_Angles[0] = 224;
                m_Angles[1] = 0;
            }
        }
        BulletPool_SetAngle(m_Angles[0]);
        for (uint16_t i = 0; i < 4; ++i) {
            BulletPool_SetOrigin(
                other,
                (MATH16_VECTOR) {
                    Math16_Wrap(s->center.x + m_CrossBulletOffsetsX[i]),
                    Math16_Wrap(s->center.y + m_CrossBulletOffsetsY[i]),
                });
            if (i != 0) {
                BulletPool_AdvanceAngle(64);
            }
            Boss_AddBullets(tick);
        }
    } else if (s->mode >= 6 && s->mode <= 9) {
        if (boss->frame % boss->parameters[CHIYURI_CLOUD_PERIOD] != 1) {
            return;
        }
        M_Axis(tick, s->center.x, s->center.y);
        if (boss->frame >= 128) {
            M_Finish(boss);
        }
        BulletPool_SetOrigin(other, s->center);
        BulletPool_SetAngle((uint8_t)(Random_RingU16()));
        BulletPool_SetType(BULLET_STANDARD);
        BulletPool_SetPattern(BULLET_RING32);
        BulletPool_SetSpeed(boss->parameters[CHIYURI_CLOUD_SPEED]);
        Boss_AddBullets(tick);
        if (tick->level >= 8) {
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetPattern(BULLET_RING8);
            BulletPool_SetSpeed(
                (uint8_t)(boss->parameters[CHIYURI_CLOUD_SPEED] / 4));
            BulletPool_SetCenterX(Math16_Wrap(s->center.x + 896));
            Boss_AddBullets(tick);
            BulletPool_SetCenterX(Math16_Wrap(s->center.x - 896));
            Boss_AddBullets(tick);
            BulletPool_SetCenterX(s->center.x);
            BulletPool_SetCenterY(Math16_Wrap(s->center.y + 896));
            Boss_AddBullets(tick);
            BulletPool_SetCenterY(Math16_Wrap(s->center.y - 896));
            Boss_AddBullets(tick);
        }
    } else if (s->mode >= 10 && s->mode <= 13) {
        if ((boss->frame % 8) == 0) {
            M_Axis(tick, s->center.x, s->center.y);
        }
        if (boss->frame == 48) {
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetAngle((uint8_t)(Random_RingU16()));
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(48);
            BulletPool_SetSpeed(boss->parameters[CHIYURI_TRAIL_SPEED]);
            BulletPool_SetTrail(true);
            Boss_AddBullets(tick);
            BulletPool_SetTrail(false);
            M_Finish(boss);
        }
    } else if (s->mode >= 14 && s->mode <= 17) {
        const uint8_t count = boss->parameters[CHIYURI_AXIS_COUNT];
        if (boss->frame == 32) {
            M_Axis(tick, s->center.x - 896, s->center.y);
            M_Axis(tick, s->center.x + 896, s->center.y);
            BulletPool_SetCenterY(s->center.y);
            BulletPool_SetPattern(BULLET_SINGLE);
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetSpeed(boss->parameters[CHIYURI_AXIS_SPEED]);
            for (uint16_t pass = 0; pass < 2; ++pass) {
                for (uint16_t i = 0; i < count; ++i) {
                    BulletPool_SetCenterX(Math16_Wrap(
                        s->center.x - 896 + (i * 112 / count) * 16));
                    BulletPool_SetAngle((uint8_t)(96 - i * 64 / count));
                    Boss_AddBullets(tick);
                    BulletPool_ReverseAngle();
                    Boss_AddBullets(tick);
                    BulletPool_AdvanceSpeed((pass != 0 ? -2 : 2));
                }
            }
        } else if (boss->frame == 64) {
            M_Axis(tick, s->center.x, s->center.y - 896);
            M_Axis(tick, s->center.x, s->center.y + 896);
            BulletPool_SetCenterX(s->center.x);
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetPattern(BULLET_MIRROR);
            BulletPool_SetSpeed(boss->parameters[CHIYURI_AXIS_SPEED]);
            for (uint16_t pass = 0; pass < 2; ++pass) {
                for (uint16_t i = 0; i < count; ++i) {
                    BulletPool_SetCenterY(Math16_Wrap(
                        s->center.y - 896 + (i * 112 / count) * 16));
                    BulletPool_SetAngle((uint8_t)(i * 64 / count - 32));
                    Boss_AddBullets(tick);
                    BulletPool_AdvanceSpeed((pass != 0 ? -2 : 2));
                }
            }
            M_Finish(boss);
        }
    }
}

static void M_Update(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode != BOSS_FALLING) {
        boss->target = (MATH16_VECTOR) {
            s->center.x,
            Math16_Wrap((int32_t)(s->center.y) + 2048),
        };
    }
    BulletPool_SetAnimated(false);
    BulletPool_SetPlayer((uint8_t)(other));
    ++boss->frame;
    switch (s->mode) {
    case BOSS_ENTERING:
        if (boss->frame == 96) {
            boss->frame = 0;
            s->mode = BOSS_SELECTING;
            M_Gray(tick, 255);
            s->move_phase = s->render_mode = 16;
            break;
        }
        if (boss->frame == 80) {
            for (uint16_t i = 0; i < 4; ++i) {
                Boss_AddEffect(
                    tick,
                    (MATH16_VECTOR) {
                        Math16_Wrap(s->center.x + m_ConvergenceOffsetsX[i]),
                        Math16_Wrap(s->center.y + m_ConvergenceOffsetsY[i]),
                    },
                    BOSS_CONVERGENCE);
            }
            break;
        }
        BulletPool_SetAnimated(true);
        return;
    case BOSS_SELECTING:
        if (s->render_mode == 16) {
            s->center = m_SelectingPositions[Random_RingU16() % 5];
            s->move_phase = 16;
        }
        if (boss->frame >= 48) {
            boss->frame = 0;
            s->mode = (uint8_t)(2 + (Random_RingU16() & 15));
            ++s->pattern;
            if (s->pattern > s->count) {
                s->mode = BOSS_FALLING;
            }
        }
        break;
    case BOSS_FALLING:
        Boss_Fall(boss, tick);
        Boss_Restore(tick, other);
        break;
    case BOSS_EXPLODING:
        BulletPool_SetAnimated(true);
        return;
    default:
        M_Pattern(boss, tick);
        break;
    }
    BulletPool_SetAnimated(true);
    const int32_t step = !(tick->input->combat.frame.result_frame % 4);
    s->render_frame = (uint8_t)((s->render_frame + step) & 3);
    if (s->move_phase != 0) {
        --s->move_phase;
        if (s->move_phase != 0) {
            M_Gray(tick, 16 * s->move_phase);
        }
    }
    if (s->render_mode != 0) {
        --s->render_mode;
    }
    Boss_Hit(boss, tick, 32, 24, 512);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    BOSS_STATE *s = &boss->state;
    if (s->mode == BOSS_ENTERING) {
        if ((tick->input->frame & 1) != 0 && boss->frame < 64) {
            return;
        }
        const int32_t start = boss->frame < 32 //
            ? 256
            : boss->frame < 64 //
                ? 512
                : 768;
        const int16_t radius = Math16_Wrap(start - boss->frame * 8);
        const int32_t turn = boss->frame >= 32 && boss->frame < 64 ? -4 : 4;
        const uint8_t phase = (uint8_t)(s->move_phase + turn);
        for (uint8_t i = 0; i < 16; i++) {
            Boss_PutCentered(
                tick, extra, 192 + s->render_frame * 32, 48, 32, 16,
                Boss_GetOrbitPoint(
                    s->center, (uint8_t)(phase + i * 16),
                    Math16_Wrap(radius * 16)),
                0);
        }
        s->effect_radius = (uint16_t)radius;
        s->move_phase = phase;
        return;
    }
    const int16_t left = Boss_GetScreenX(tick, s->center.x) - 64;
    const int16_t top = Math16_ToPixel(s->center.y) - 48;
    if (s->render_mode != 0) {
        const uint8_t f = s->render_mode;
        const int16_t color = f >= 24 //
            ? 6
            : f >= 20 //
                ? 5
                : f >= 12 //
                    ? 2
                    : f >= 8 //
                        ? 5
                        : f >= 4 //
                            ? 6
                            : 15;
        Boss_Put(
            tick, extra, 64, 0, 128, 64, left, top, color, DRAW_REPLACE,
            0xffff);
        return;
    }
    Boss_Put(tick, extra, 64, 0, 128, 64, left, top, -1, DRAW_REPLACE, 0xffff);
    if (s->hit != 0) {
        Boss_Put(
            tick, extra, 0, 48, 48, 40, left + 48, top + 32, -1, DRAW_REPLACE,
            0xffff);
    } else if (s->render_frame != 0) {
        Boss_Put(
            tick, extra, 160 + s->render_frame * 32, 0, 32, 24, left + 48,
            top + 32, -1, DRAW_REPLACE, 0xffff);
    }
}

const BOSS_OPPONENT g_BossChiyuri = { M_Init, M_Begin, M_Update, M_Draw };
