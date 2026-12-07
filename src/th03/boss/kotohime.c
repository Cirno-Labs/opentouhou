#include "th03/audio.h"
#include "th03/boss.h"
#include "th03/bullet_pool.h"

#include "pc98/zun/random.h"

enum {
    KOTOHIME_RANDOM_SPEED = 0,
    KOTOHIME_RING_COUNT = 1,
    KOTOHIME_CLOUD_SPEED = 2,
    KOTOHIME_AIMED_SPEED = 3,
    KOTOHIME_FAN_SPEED = 4,
    KOTOHIME_FAN_PERIOD = 5,
    KOTOHIME_RAYS = 6
};

static const int m_FanOffsetsX[5] = { -768, -384, 0, 384, 768 };
static const int m_FanOffsetsY[5] = { 0, 192, 384, 192, 0 };

static void M_Emit(BOSS_FIGHT *boss, const BOSS_TICK *tick, bool randomize)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    BulletPool_SetType(BULLET_STANDARD);
    for (uint16_t i = 0; i < boss->parameters[KOTOHIME_RING_COUNT]; ++i) {
        if (randomize) {
            BulletPool_SetAngle((uint8_t)(Random_RingU16()));
        }
        const int32_t spread = i * 256 / boss->parameters[KOTOHIME_RING_COUNT];
        BulletPool_SetOrigin(
            other,
            Boss_GetOrbitPoint(
                s->center, (uint8_t)(spread + s->move_phase),
                Math16_Wrap(s->effect_radius)));
        Boss_AddBullets(tick);
    }
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t half = tick->level / 2;
    boss->parameters[KOTOHIME_RANDOM_SPEED] = (uint8_t)(16 + half);
    boss->parameters[KOTOHIME_RING_COUNT] = (uint8_t)(6 + tick->level / 3);
    boss->parameters[KOTOHIME_CLOUD_SPEED] = (uint8_t)(16 + half);
    boss->parameters[KOTOHIME_AIMED_SPEED] = (uint8_t)(32 + half);
    boss->parameters[KOTOHIME_FAN_SPEED] = (uint8_t)(24 + half);
    boss->parameters[KOTOHIME_FAN_PERIOD] = (uint8_t)(32 - half);
    boss->parameters[KOTOHIME_RAYS] = (uint8_t)(8 + half);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 12 && s->mode <= 14) {
        Boss_MoveSine(boss);
        if (boss->frame % boss->parameters[KOTOHIME_FAN_PERIOD] == 1) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            BulletPool_SetType(BULLET_PELLET);
            BulletPool_SetAngle((uint8_t)(boss->frame));
            BulletPool_SetSpeed(boss->parameters[KOTOHIME_FAN_SPEED]);
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(4);
            for (uint16_t i = 0; i < 5; ++i) {
                BulletPool_SetOrigin(
                    other,
                    (MATH16_VECTOR) {
                        Math16_Wrap((int32_t)(s->center.x) + m_FanOffsetsX[i]),
                        Math16_Wrap((int32_t)(s->center.y) + m_FanOffsetsY[i]),
                    });
                Boss_AddBullets(tick);
            }
        }
        if (boss->frame >= 96) {
            s->mode = BOSS_SELECTING;
            boss->frame = 0;
        }
        return;
    }
    const bool random = s->mode >= 2 && s->mode <= 6;
    const bool aimed = s->mode >= 7 && s->mode <= 9;
    const bool radial =
        s->mode == 10 || s->mode == 11 || (s->mode >= 15 && s->mode <= 17);
    if (!random && !aimed && !radial) {
        return;
    }
    if (boss->frame == 1) {
        s->render_mode = 1;
        s->effect_radius = 0;
        s->render_frame = 0;
        if (aimed) {
            s->move_phase = 0;
        }
    }
    s->move_phase = (uint8_t)(s->move_phase + (random ? 4 : aimed ? -2 : -4));
    if (Math16_Wrap(s->effect_radius) <= 1024) {
        Boss_MoveSine(boss);
        s->effect_radius = (uint16_t)(s->effect_radius + 32);
        return;
    }
    s->render_mode = 2;
    if (!random) {
        s->effect_radius = (uint16_t)(s->effect_radius + 8);
    }
    s->move_phase = (uint8_t)(s->move_phase + (random || aimed ? 2 : -2));
    ++s->render_frame;
    if (s->render_frame <= 64) {
        return;
    }

    if (random) {
        BulletPool_SetPattern(BULLET_RING16);
        BulletPool_SetSpeed(boss->parameters[KOTOHIME_RANDOM_SPEED]);
        M_Emit(boss, tick, true);
    } else if (aimed) {
        BulletPool_SetPattern(BULLET_FAN2_AIMED);
        BulletPool_SetAngle(0);
        BulletPool_SetSpeed(boss->parameters[KOTOHIME_AIMED_SPEED]);
        M_Emit(boss, tick, false);
        BulletPool_SetPattern(BULLET_FAN5_MEDIUM_AIMED);
        BulletPool_SetAngle(0);
        BulletPool_SetSpeed(boss->parameters[KOTOHIME_CLOUD_SPEED]);
        M_Emit(boss, tick, false);
    } else {
        BulletPool_SetPattern(BULLET_SINGLE);
        BulletPool_SetType(BULLET_STANDARD);
        for (uint16_t i = 0; i < boss->parameters[KOTOHIME_RING_COUNT]; ++i) {
            const int32_t spread =
                i * 256 / boss->parameters[KOTOHIME_RING_COUNT];
            const uint8_t angle = (uint8_t)(s->move_phase + spread);
            BulletPool_SetOrigin(
                other,
                Boss_GetOrbitPoint(
                    s->center, angle, Math16_Wrap(s->effect_radius)));
            for (uint16_t j = 0; j < boss->parameters[KOTOHIME_RAYS]; ++j) {
                const int32_t ray = j * 128 / boss->parameters[KOTOHIME_RAYS];
                BulletPool_SetAngle((uint8_t)(64 + angle + ray));
                BulletPool_SetSpeed(
                    (uint8_t)(16 + j * 48 / boss->parameters[KOTOHIME_RAYS]));
                Boss_AddBullets(tick);
            }
        }
    }
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    s->render_mode = 0;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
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
    Boss_Hit(boss, tick, 32, 24, 512);
}

static void M_Ring(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra,
    uint8_t count, uint8_t phase, int16_t radius, uint8_t mode)
{
    for (uint8_t i = 0; i < count; i++) {
        Boss_PutCentered(
            tick, extra, 16, mode == 2 && boss->frame % 4 < 2 ? 80 : 16, 32, 16,
            Boss_GetOrbitPoint(
                boss->state.center, (uint8_t)(i * 256 / count + phase), radius),
            0);
    }
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    BOSS_STATE *s = &boss->state;
    if (s->mode == BOSS_ENTERING) {
        if ((tick->input->frame & 1) != 0 && boss->frame < 64) {
            return;
        }
        M_Ring(
            boss, tick, extra, 8, (uint8_t)(s->move_phase + 2),
            Math16_Wrap((200 - boss->frame * 2) * 16), 1);
        s->move_phase += 2;
        s->effect_radius = (uint16_t)((200 - boss->frame * 2) * 16);
        s->render_mode = 0;
        return;
    }
    Boss_PutCentered(
        tick, extra, s->hit != 0 ? 192 : 64, 0, 128, 48, s->center, 32);
    if (s->render_mode != 0) {
        M_Ring(
            boss, tick, extra, boss->parameters[KOTOHIME_RING_COUNT],
            s->move_phase, Math16_Wrap(s->effect_radius), s->render_mode);
    }
}

const BOSS_OPPONENT g_BossKotohime = { nullptr, M_Begin, M_Update, M_Draw };
