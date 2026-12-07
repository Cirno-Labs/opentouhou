#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"
#include "th03/player.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    YUMEMI_RING_SPEED = 0,
    YUMEMI_RING_COUNT = 1,
    YUMEMI_AIMED_SPEED = 2,
    YUMEMI_CARDINAL_PERIOD = 3,
    YUMEMI_EXTRA_DURATION = 4,
    YUMEMI_RAIN_PERIOD = 5,
    YUMEMI_UNUSED = 6
};

static struct {
    uint8_t speed;
    uint8_t delta;
    uint8_t angle;
    MATH16_VECTOR origin;
} m_Yumemi;

static const uint8_t m_AimedPatternGroups[5] = { 8, 14, 2, 20, 0 };

static const int m_CardinalOffsetsX[4] = { 0, 0, -512, 512 };
static const int m_CardinalOffsetsY[4] = { -512, 512, 0, 0 };

static void M_Init(void)
{
    memset(&m_Yumemi, 0, sizeof(m_Yumemi));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[YUMEMI_RING_SPEED] = boss->parameters[YUMEMI_RING_COUNT] =
        (uint8_t)(16 + level / 2);
    boss->parameters[YUMEMI_AIMED_SPEED] = (uint8_t)(64 + level);
    boss->parameters[YUMEMI_CARDINAL_PERIOD] = (uint8_t)(18 - level);
    boss->parameters[YUMEMI_EXTRA_DURATION] = (uint8_t)(80 + level * 4);
    boss->parameters[YUMEMI_RAIN_PERIOD] = (uint8_t)(16 - level / 2);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 4) {
        if (boss->frame == 1) {
            s->render_mode = 1;
            m_Yumemi.angle = (uint8_t)(Random_RingU16());
            m_Yumemi.speed = 0;
            s->effect_radius = 256;
            m_Yumemi.delta = (Random_RingU16() & 1) ? 253 : 3;
        }
        if (boss->frame < 4) {
            Boss_AddEffect(tick, m_Yumemi.origin, BOSS_QUAD);
            return;
        }
        if (boss->frame < 32) {
            return;
        }
        if (boss->frame == 32) {
            Boss_AddEffect(tick, m_Yumemi.origin, BOSS_EXPLOSION);
            s->render_mode = 2;
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        }
        if ((boss->frame % 4) == 0) {
            BulletPool_SetType(BULLET_STANDARD);
            BulletPool_SetAngle(m_Yumemi.angle);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetOrigin(other, m_Yumemi.origin);
            const int32_t speed =
                boss->parameters[YUMEMI_RING_SPEED] + m_Yumemi.speed;
            BulletPool_SetSpeed((uint8_t)speed);
            BulletPool_SetCount(boss->parameters[YUMEMI_RING_COUNT]);
            Boss_AddBullets(tick);
            m_Yumemi.angle = (uint8_t)(m_Yumemi.angle + m_Yumemi.delta);
            m_Yumemi.speed = (uint8_t)(m_Yumemi.speed + 8);
        }
        if (boss->frame > 60) {
            s->render_mode = 0;
            M_Finish(boss);
        }
    } else if (s->mode >= 7 && s->mode <= 9) {
        if (boss->frame == 1) {
            s->render_mode = 1;
            s->scratch = Player_GetCenter(other);
            m_Yumemi.angle = Boss_GetAngle(
                (MATH16_VECTOR) { m_Yumemi.origin.x, m_Yumemi.origin.y },
                (MATH16_VECTOR) { s->scratch.x, s->scratch.y });
            s->effect_radius = 256;
            s->render_frame = 32;
        }
        if (boss->frame < 16) {
            if (boss->frame % 4 == 1) {
                Boss_AddEffect(tick, s->scratch, BOSS_QUAD);
            }
            return;
        }
        if (boss->frame < 32) {
            return;
        }
        if (boss->frame == 32) {
            Boss_AddEffect(tick, m_Yumemi.origin, BOSS_EXPLOSION);
            s->render_mode = 2;
        }
        if ((boss->frame % 2) == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            BulletPool_SetOrigin(other, m_Yumemi.origin);
            BulletPool_SetAngle(m_Yumemi.angle);
            const int32_t speed =
                boss->parameters[YUMEMI_AIMED_SPEED] + (Random_RingU16() & 31);
            BulletPool_SetSpeed((uint8_t)speed);
            BulletPool_SetType((uint8_t)(1 + (Random_RingU16() & 1)));
            BulletPool_SetPattern(m_AimedPatternGroups[Random_RingU16() % 5]);
            Boss_AddBullets(tick);
        }
        if (boss->frame > 96) {
            s->render_mode = 0;
            M_Finish(boss);
        }
    } else if (s->mode >= 11 && s->mode <= 14) {
        Boss_MoveSine(boss);
        if ((boss->frame % boss->parameters[YUMEMI_CARDINAL_PERIOD]) == 0) {
            BulletPool_SetPattern(BULLET_RING4);
            BulletPool_SetSpeed(32);
            BulletPool_SetType((uint8_t)(1 + (Random_RingU16() & 1)));
            for (uint16_t i = 0; i < 4; ++i) {
                BulletPool_SetAngle((uint8_t)(Random_RingU16()));
                BulletPool_SetOrigin(
                    other,
                    (MATH16_VECTOR) {
                        Math16_Wrap(s->center.x + m_CardinalOffsetsX[i]),
                        Math16_Wrap(s->center.y + m_CardinalOffsetsY[i]),
                    });
                Boss_AddBullets(tick);
            }
        }
        if (boss->frame >= 96) {
            M_Finish(boss);
        }
    } else if (s->mode >= 15 && s->mode <= 17) {
        if (s->move_phase == 0) {
            if (s->center.x > 896 && s->center.x < 3712) {
                Boss_MoveSine(boss);
                return;
            }
            s->move_phase = 1;
            boss->frame = 0;
            return;
        }
        s->render_frame = 2;
        s->scratch = Player_GetCenter(other);
        if (boss->frame < 32) {
            return;
        }
        Boss_MoveSine(boss);
        Boss_MoveSine(boss);
        if (boss->frame % 16 == 15) {
            s->render_mode = 1;
            Boss_AddEffect(tick, s->scratch, BOSS_QUAD);
            Extra_AddSpecial(
                tick->player, s->scratch, 0, 0, &tick->input->combat.frame);
        } else if (boss->frame > boss->parameters[YUMEMI_EXTRA_DURATION]) {
            s->render_mode = 0;
            M_Finish(boss);
            s->move_phase = 0;
        }
    } else if (s->mode == 5 || s->mode == 6 || s->mode == 10) {
        Boss_MoveSine(boss);
        if ((boss->frame % boss->parameters[YUMEMI_RAIN_PERIOD]) == 0) {
            BulletPool_SetType(BULLET_STANDARD);
            if (boss->frame < 64) {
                BulletPool_SetOrigin(other, m_Yumemi.origin);
                BulletPool_SetAngle(192);
                BulletPool_SetSpeed(96);
                BulletPool_SetPattern(BULLET_FAN5_WIDE);
                Boss_AddBullets(tick);
                BulletPool_SetPattern(BULLET_FAN4_WIDE);
                Boss_AddBullets(tick);
            }
            if (boss->frame >= 32) {
                BulletPool_SetPattern(BULLET_SINGLE);
                BulletPool_SetSpeed(36);
                BulletPool_SetCenterY(0);
                for (uint16_t i = 0; i < 12; ++i) {
                    BulletPool_SetCenterX((int16_t)(Random_RingU16() % 4608));
                    BulletPool_SetAngle(
                        (uint8_t)(32 + (Random_RingU16() & 63)));
                    Boss_AddBullets(tick);
                }
            }
        }
        if (boss->frame >= 96) {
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
    m_Yumemi.origin = (MATH16_VECTOR) {
        Math16_Wrap(s->center.x + 144),
        Math16_Wrap(s->center.y - 384),
    };
    switch (s->mode) {
    case BOSS_ENTERING:
        if (boss->frame == 24 || boss->frame == 72) {
            Audio_ResetEffects();
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        }
        if (boss->frame != 96) {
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
    if (s->effect_radius != 0) {
        s->effect_radius = (uint16_t)(s->effect_radius - 8);
    }
    if (s->render_frame != 0) {
        --s->render_frame;
    }
    Boss_Hit(boss, tick, 28, 28, 512);
}

static int16_t M_Physical(const int16_t q4)
{
    return q4 >= 0 ? q4 / 32 : (int16_t)-((-q4 + 31) / 32);
}

static void M_Trail(
    const BOSS_TICK *tick, const PI_IMAGE *extra, int16_t top, int16_t start,
    int16_t end, int16_t step)
{
    for (int16_t x = start; step > 0 ? x <= end : x >= end; x += step) {
        Boss_Put(tick, extra, 64, 0, 112, 56, x, top, -1, DRAW_OR, 0xffff);
    }
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    const int16_t top = Math16_ToPixel(s->center.y) - 40;
    if (s->mode == BOSS_ENTERING) {
        const uint16_t frame = boss->frame;
        if (frame < 24) {
            M_Trail(
                tick, extra, top, Boss_GetScreenX(tick, -1664),
                Boss_GetScreenX(tick, Math16_Wrap(frame * 128 - 1664)), 8);
        } else if (frame < 48) {
            M_Trail(
                tick, extra, top,
                Boss_GetScreenX(tick, Math16_Wrap((frame - 24) * 128 - 1664)),
                Boss_GetScreenX(tick, 1408), 8);
        } else if (frame < 72) {
            M_Trail(
                tick, extra, top, Boss_GetScreenX(tick, 4352),
                Boss_GetScreenX(tick, Math16_Wrap(4352 - (frame - 48) * 128)),
                -8);
            Boss_Put(
                tick, extra, 64, 0, 112, 56, Boss_GetScreenX(tick, 1408), top,
                -1, DRAW_OR, 0xffff);
        } else if (frame < 96) {
            M_Trail(
                tick, extra, top,
                Boss_GetScreenX(tick, Math16_Wrap(4352 - (frame - 72) * 128)),
                Boss_GetScreenX(tick, 1408), -8);
        }
        return;
    }
    const int16_t left = Boss_GetScreenX(tick, s->center.x) - 56;
    Boss_Put(tick, extra, 64, 0, 112, 56, left, top, -1, DRAW_REPLACE, 0xffff);
    if (s->render_mode != 0) {
        Boss_Put(
            tick, extra, 176, s->render_mode == 2 ? 64 : 0, 64, 32, left + 32,
            top, -1, DRAW_REPLACE, 0xffff);
    } else if (s->hit != 0) {
        Boss_Put(
            tick, extra, 240, 0, 80, 48, left + 16, top, -1, DRAW_REPLACE,
            0xffff);
    }
    if (s->effect_radius != 0 || s->render_frame != 0) {
        const uint8_t other = tick->player ^ 1;
        const CLIP clip = { 16 + other * 320, 8, 303 + other * 320, 191 };
        const MATH16_VECTOR origin = {
            Boss_GetScreenX(tick, m_Yumemi.origin.x),
            8 + M_Physical(m_Yumemi.origin.y),
        };
        if (s->render_frame == 0) {
            Draw_Circle(&clip, origin, s->effect_radius, 10);
        } else {
            const MATH16_VECTOR to = {
                Boss_GetScreenX(tick, s->scratch.x),
                8 + M_Physical(s->scratch.y),
            };
            Draw_Line(&clip, origin, to, 10);
        }
    }
}

const BOSS_OPPONENT g_BossYumemi = { M_Init, M_Begin, M_Update, M_Draw };
