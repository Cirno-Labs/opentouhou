#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/player.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static const int16_t m_BitHp[4] = { 220, 400, 280, 450 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };

static int8_t M_Turn(const int32_t value)
{
    const uint8_t byte = (uint8_t)value;
    return byte < 128 ? (int8_t)byte : (int8_t)(byte - 256);
}

static void M_Move(BOSS_STATE *const state)
{
    state->previous = state->current;
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
}

static RESULT M_Aim(
    const MATH16_VECTOR from, const MATH16_VECTOR to, uint8_t *const angle)
{
    return Math16_AngleAbs16(
        Math16_Wrap(to.y - from.y), Math16_Wrap(to.x - from.x), angle);
}

static void M_Tune(BULLET_TEMPLATE *const value)
{
    BulletPool_SetTemplate(value);
    BulletPool_TuneTemplate();
    *value = g_BulletPool->template;
}

static RESULT M_Fire(
    BULLET_TEMPLATE *const value, const BOSS_INPUT *const input,
    const bool special, const bool fixed, const bool tune,
    bool *const player_hit)
{
    BulletPool_SetTemplate(value);
    if (tune) {
        BulletPool_TuneTemplate();
    }
    MUST(BulletPool_Add(input->player, special, fixed, player_hit));
    *value = g_BulletPool->template;
    return OK;
}

static void M_InitBits(BOSS_FIGHT *const fight)
{
    uint8_t angle = (uint8_t)Random_RingU16();
    for (size_t i = 0; i < 4; i++) {
        BOSS_BIT *const bit = &fight->bits[i];
        bit->flag = 1;
        bit->angle_speed = M_Turn(fight->marisa.angle_speed);
        bit->angle = angle;
        angle += 64;
        bit->pattern = 136 + i;
        bit->distance = 0;
        bit->hp = m_BitHp[i];
        bit->moveout_speed = 32;
    }
}

static void M_UpdateBits(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    BOSS_MARISA *const marisa = &fight->marisa;
    marisa->alive = 0;
    for (size_t i = 0; i < 4; i++) {
        BOSS_BIT *const bit = &fight->bits[i];
        if (bit->flag == 0) {
            continue;
        }
        if (bit->flag >= 128) {
            bit->flag++;
            bit->pattern = (bit->flag - 128) / 4 + 4;
            if (bit->pattern >= 12) {
                bit->flag = 0;
            }
            continue;
        }
        bit->angle += bit->angle_speed;
        bit->distance = Math16_Wrap(bit->distance + bit->moveout_speed);
        bit->center.x =
            Math16_PolarX(fight->state.current.x, bit->distance, bit->angle);
        bit->center.y =
            Math16_PolarY(fight->state.current.y, bit->distance, bit->angle);
        if (bit->flag == 1 && bit->distance >= 1024) {
            bit->flag++;
            bit->moveout_speed = 0;
        } else if (bit->flag == 2 && bit->distance >= 64) {
            bit->flag++;
        }
        bit->damage = Math16_Wrap(ShotPool_Hit(
            bit->center, (MATH16_VECTOR) { 192, 192 }, false, input->bombing,
            input->frame));
        bit->hp = Math16_Wrap(bit->hp - bit->damage);
        if (bit->hp <= 0) {
            bit->pattern = 4;
            bit->flag = 128;
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            Score_Add(5120);
            SparkPool_AddRandom(bit->center, 64, 8);
            continue;
        }
        const int16_t left = Math16_Wrap(bit->center.x - 192);
        const int16_t top = Math16_Wrap(bit->center.y - 192);
        if ((uint16_t)(input->player.x - left) < 384
            && (uint16_t)(input->player.y - top) < 384) {
            *player_hit = true;
        }
        if (bit->center.y < homing->y) {
            *homing = bit->center;
        }
        marisa->center_x[marisa->alive] =
            Math16_Wrap(Math16_ToPixel(bit->center.x) + 32);
        marisa->center_y[marisa->alive] =
            Math16_Wrap(Math16_ToPixel(bit->center.y) + 16);
        marisa->alive++;
    }
}

static RESULT M_FireBits(
    BOSS_FIGHT *const fight, BULLET_TEMPLATE *const value,
    const BOSS_INPUT *const input, bool *const player_hit)
{
    BulletPool_SetTemplate(value);
    for (size_t i = 0; i < 4; i++) {
        const BOSS_BIT *const bit = &fight->bits[i];
        if (bit->flag == 0 || bit->flag >= 128) {
            continue;
        }
        if (fight->marisa.fire == BOSS_BIT_FIRE_SPREAD) {
            if (fight->marisa.alive <= 2) {
                value->count = 5;
            }
            value->angle =
                (uint8_t)(bit->angle + (bit->angle_speed >= 0 ? -64 : 64));
        } else {
            FAIL_IF(
                fight->marisa.fire != BOSS_BIT_FIRE_SINGLE,
                "Unknown Marisa bit firing operation");
        }
        value->origin = bit->center;
        MUST(M_Fire(value, input, false, false, false, player_hit));
    }
    return OK;
}

static uint8_t M_Entry(BOSS_STATE *const state)
{
    if (state->mode >= 1 && state->mode <= 6) {
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        if (state->phase_frame == 32) {
            gather.center.x = Math16_Wrap(state->current.x - 320);
            gather.center.y = Math16_Wrap(state->current.y - 128);
            gather.ring_points = 16;
            gather.angle_delta = 254;
            gather.color = 3;
            gather.radius = 4096;
            BulletPool_SetGatherTemplate(&gather);
            BulletPool_AddGatherOnly();
        } else if (state->phase_frame == 34 || state->phase_frame == 36) {
            if (state->phase_frame == 34) {
                gather.color = 2;
                BulletPool_SetGatherTemplate(&gather);
            }
            BulletPool_AddGatherOnly();
        }
    }
    if (state->phase_frame == 16) {
        state->sprite = 130;
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
    } else if (state->phase_frame == 30) {
        EffectPool_AddCircle(
            (MATH16_VECTOR) {
                Math16_Wrap(state->current.x - 320),
                Math16_Wrap(state->current.y - 128),
            },
            false);
    } else if (state->phase_frame >= 44 && state->phase_frame < 64) {
        state->sprite = (uint8_t)((state->phase_frame - 32) / 4 + 128);
    } else if (state->phase_frame == 64) {
        state->sprite = 130;
        Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        return 2;
    }
    return state->phase_frame < 64 ? 0 : 1;
}

static void M_MoveRandomly(BOSS_STATE *const state)
{
    if (((uint16_t)state->phase_frame & 31) == 1) {
        state->velocity.x = state->current.x <= 1792 //
            ? 32
            : state->current.x >= 4352 //
                ? -32
                : (Random_RingU16() & 1) != 0 //
                    ? 16
                    : -16;
        if (state->current.y <= 1280) {
            state->velocity.y = 16;
        } else if (state->current.y >= 2304) {
            state->velocity.y = -16;
        } else {
            const uint8_t direction = Random_RingU16() & 3;
            state->velocity.y = direction == 0 //
                ? 16
                : direction == 1 //
                    ? -16
                    : direction == 2 //
                        ? 24
                        : -24;
        }
    }
    M_Move(state);
}

static RESULT M_Divide(
    const int16_t numerator, const int16_t divisor, int16_t *const out)
{
    FAIL_IF(divisor == 0, "Marisa flystep divides by zero");
    const int32_t value = (int32_t)numerator / divisor;
    FAIL_IF(
        value < INT16_MIN || value > INT16_MAX,
        "Marisa flystep division overflows");
    *out = (int16_t)value;
    return OK;
}

static RESULT M_FlyStep(
    BOSS_FIGHT *const fight, const int16_t duration, bool *const done)
{
    BOSS_STATE *const state = &fight->state;
    uint8_t *const tick = &fight->extra[13];
    *done = false;
    if (*tick == 0) {
        const int16_t divisor = Math16_Wrap(duration / 2 - 6);
        MUST(M_Divide(
            Math16_Wrap(3072 - state->current.x), divisor, &state->velocity.x));
        MUST(M_Divide(
            Math16_Wrap(1792 - state->current.y), divisor, &state->velocity.y));
    }
    (*tick)++;
    if (*tick >= Math16_Wrap(duration - 12)) {
        state->velocity.x /= 2;
        state->velocity.y /= 2;
    }
    if (*tick >= duration) {
        *done = true;
    } else {
        M_Move(state);
    }
    return OK;
}

static bool M_Hit(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    BOSS_STATE *const state = &fight->state;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    fight->hit_radius = (MATH16_VECTOR) { 384, 384 };
    const uint16_t damage = ShotPool_Hit(
        state->current, fight->hit_radius, true, input->bombing, input->frame);
    if (damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_HIT);
    }
    state->damage = (uint8_t)damage;
    state->hp =
        Math16_Wrap(state->hp - state->damage / (fight->marisa.alive + 1));
    return state->hp <= state->end_hp;
}

static void M_Finish(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->mode = 255;
    state->sprite = 129;
}

static void M_Reverse(BOSS_FIGHT *const fight, const size_t step)
{
    for (size_t i = 0; i < 4; i += step) {
        fight->bits[i].angle_speed = M_Turn(-fight->bits[i].angle_speed);
    }
}

static RESULT M_Stack(
    BULLET_TEMPLATE *const value, const BOSS_INPUT *const input,
    const bool aimed, bool *const player_hit)
{
    value->spawn_type = BULLET_CLOUD_FORWARDS;
    value->pattern = 57;
    value->group = aimed ? BULLET_STACK_AIMED : BULLET_STACK;
    value->count = 16;
    value->delta = 5;
    value->speed = 16;
    return M_Fire(value, input, false, true, true, player_hit);
}

static void M_SetupPattern(
    BOSS_FIGHT *const fight, BULLET_TEMPLATE *const value)
{
    BOSS_STATE *const state = &fight->state;
    switch (state->mode) {
    case 1:
        value->spawn_type = BULLET_PELLET;
        value->speed = 56;
        value->group = BULLET_SPREAD;
        value->count = 3;
        value->delta = 8;
        M_Tune(value);
        fight->marisa.fire = BOSS_BIT_FIRE_SPREAD;
        fight->extra[15] = (uint8_t)state->phase_frame;
        break;
    case 2:
        value->spawn_type = BULLET_PELLET;
        value->speed = 16;
        value->group = BULLET_SINGLE;
        M_Tune(value);
        fight->marisa.fire = BOSS_BIT_FIRE_SINGLE;
        for (size_t i = 0; i < 4; i++) {
            fight->bits[i].angle_speed = M_Turn(fight->bits[i].angle_speed * 2);
        }
        fight->extra[15] = (uint8_t)state->phase_frame;
        break;
    case 3:
        value->spawn_type = BULLET_PELLET;
        fight->marisa.fire = BOSS_BIT_FIRE_SPREAD;
        fight->extra[15] = 0;
        break;
    case 4:
        value->spawn_type = BULLET_CLOUD_BACKWARDS;
        value->pattern = 57;
        value->speed = 50;
        value->group = BULLET_RING_AIMED;
        value->angle = 0;
        M_Tune(value);
        fight->marisa.fire = BOSS_BIT_FIRE_SINGLE;
        break;
    case 5:
        value->spawn_type = BULLET_SPRITE;
        value->pattern = 56;
        value->speed = 92;
        value->group = BULLET_SINGLE;
        value->special_motion = BULLET_TURN_TO_ANGLE;
        M_Tune(value);
        fight->marisa.fire = BOSS_BIT_FIRE_SINGLE;
        fight->extra[15] = 0;
        break;
    case 6:
        value->spawn_type = BULLET_SPRITE;
        value->pattern = 56;
        value->group = BULLET_SINGLE;
        value->special_motion = BULLET_MOTION_NONE;
        value->angle = 192;
        value->speed = 96;
        fight->marisa.fire = BOSS_BIT_FIRE_SINGLE;
        fight->extra[15] = 0;
        break;
    case 10:
        value->spawn_type = BULLET_CLOUD_FORWARDS;
        value->pattern = 57;
        value->group = BULLET_SPREAD;
        value->angle = 128;
        value->delta = 8;
        M_Tune(value);
        break;
    case 11:
        value->spawn_type = BULLET_PELLET;
        value->count = 32;
        value->group = BULLET_RING;
        value->speed = 56;
        M_Tune(value);
        fight->extra[15] = (Random_RingU16() & 1) != 0 ? 255 : 1;
        break;
    }
}

static RESULT M_Pattern(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MARISA *const marisa = &fight->marisa;
    const uint8_t mode = state->mode;
    const uint8_t entry = M_Entry(state);
    bool done;
    if (mode == 7) {
        if (entry == 2) {
            fight->extra[14] = 32;
            fight->extra[15] = Random_RingU16() & 1;
        }
        if (M_Entry(state) != 1) {
            return OK;
        }
    } else if (mode == 0) {
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        switch (state->phase_frame) {
        case 32:
            gather.center = state->current;
            gather.ring_points = 32;
            gather.angle_delta = 254;
            gather.color = 9;
            gather.radius = 4096;
            BulletPool_SetGatherTemplate(&gather);
            BulletPool_AddGatherOnly();
            break;
        case 34:
            gather.color = 8;
            BulletPool_SetGatherTemplate(&gather);
            [[fallthrough]];
        case 36:
            BulletPool_AddGatherOnly();
            break;
        case 64:
            M_InitBits(fight);
            marisa->angle_speed = (uint8_t)-marisa->angle_speed;
            break;
        case 96:
            M_Finish(state);
            break;
        }
        return OK;
    } else if (entry == 2) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        M_SetupPattern(fight, &value);
        BulletPool_SetTemplate(&value);
        return OK;
    } else if (entry != 1) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    switch (mode) {
    case 1:
        if (state->phase_frame % 4 == 0) {
            if (marisa->alive != 0) {
                MUST(M_FireBits(fight, &value, input, player_hit));
                fight->extra[15] = (uint8_t)state->phase_frame;
            } else {
                MUST(M_FlyStep(fight, 160 - fight->extra[15], &done));
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 76;
                value.speed = 52;
                value.group = BULLET_SPREAD;
                value.count = 3;
                value.delta = 6;
                value.angle += 6;
                M_Tune(&value);
                for (size_t i = 0; i < 4; i++) {
                    MUST(
                        M_Fire(&value, input, false, false, false, player_hit));
                    if (i < 3) {
                        value.angle += 64;
                    }
                }
            }
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
        if (state->phase_frame >= 160) {
            M_Reverse(fight, 1);
            M_Finish(state);
        }
        break;
    case 2:
        if (state->phase_frame % 4 == 0) {
            MUST(M_Aim(state->current, input->player, &value.angle));
            BulletPool_SetTemplate(&value);
            if (marisa->alive != 0) {
                MUST(M_FireBits(fight, &value, input, player_hit));
                fight->extra[15] = (uint8_t)state->phase_frame;
            } else {
                MUST(M_FlyStep(fight, 160 - fight->extra[15], &done));
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 56;
                value.group = BULLET_SPREAD_AIMED;
                value.count = 3;
                value.delta = 12;
                value.angle = 0;
                MUST(M_Fire(&value, input, false, false, true, player_hit));
            }
            value.speed += 4;
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
        if (state->phase_frame >= 160) {
            for (size_t i = 0; i < 4; i++) {
                fight->bits[i].angle_speed /= 2;
            }
            M_Finish(state);
        }
        break;
    case 3:
        if (marisa->alive != 0) {
            if (state->phase_frame <= 192) {
                for (size_t i = 0; i < 4; i++) {
                    fight->bits[i].distance =
                        Math16_Wrap(fight->bits[i].distance + 24);
                }
            } else if (state->phase_frame <= 256) {
                if (state->phase_frame % 4 != 0) {
                    break;
                }
                if (state->phase_frame % 32 == 0) {
                    value.speed = 32;
                    value.group = BULLET_RING_AIMED;
                    value.count = 16;
                    MUST(M_Fire(&value, input, false, false, true, player_hit));
                }
                value.group = BULLET_SPREAD;
                value.count = 3;
                value.delta = 6;
                M_Tune(&value);
                value.speed = 64;
                BulletPool_SetTemplate(&value);
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
                MUST(M_FireBits(fight, &value, input, player_hit));
            } else if (state->phase_frame <= 384) {
                for (size_t i = 0; i < 4; i++) {
                    fight->bits[i].distance =
                        Math16_Wrap(fight->bits[i].distance - 24);
                }
            } else {
                M_Reverse(fight, 2);
                M_Finish(state);
            }
            break;
        }
        MUST(M_FlyStep(fight, 96, &done));
        if (fight->extra[15] == 0) {
            fight->extra[15] = 1;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 57;
            value.group = BULLET_SPREAD;
            value.angle = 128;
            value.delta = 8;
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        }
        if (state->phase_frame % 2 != 0) {
            break;
        }
        value.count = (uint8_t)((Random_RingU16() & 3) + 1);
        value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
        value.angle += (fight->extra[15] & 1) != 0 ? -8 : 8;
        value.origin.x = Math16_Wrap(value.origin.x - 96);
        MUST(M_Fire(&value, input, false, false, false, player_hit));
        value.count = (uint8_t)((Random_RingU16() & 3) + 1);
        value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
        value.origin.x = Math16_Wrap(value.origin.x + 192);
        MUST(M_Fire(&value, input, false, false, false, player_hit));
        if (value.angle != 0 && value.angle < 128) {
            break;
        }
        fight->extra[15]++;
        if (fight->extra[15] < 4) {
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        } else {
            M_Finish(state);
        }
        break;
    case 4:
        if (marisa->alive != 0) {
            if (state->phase_frame % 32 == 0) {
                value.count = (uint8_t)(24 - 2 * marisa->alive);
                if (marisa->variant == 2) {
                    value.count = 28;
                }
                MUST(M_FireBits(fight, &value, input, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
            if (state->phase_frame >= 160) {
                M_Reverse(fight, 2);
                M_Finish(state);
            }
            break;
        }
        MUST(M_FlyStep(fight, 64, &done));
        if (done) {
            M_Finish(state);
            break;
        }
        if (state->phase_frame % 16 != 0) {
            break;
        }
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.pattern = 61;
        value.group = BULLET_SINGLE_AIMED;
        value.special_motion = BULLET_MOTION_NONE;
        M_Tune(&value);
        for (size_t i = 0; i < 32; i++) {
            value.origin.x =
                Math16_Wrap(state->current.x - 832 + Random_RingU16() % 1024);
            value.origin.y =
                Math16_Wrap(state->current.y - 640 + Random_RingU16() % 1024);
            int16_t speed = (int16_t)(Random_RingU16() % 96 + 16);
            value.speed = (uint8_t)speed;
            if (speed >= 64) {
                value.angle = 0;
            } else {
                speed = 64 - speed;
                value.angle = (uint8_t)(Random_RingU16() % speed - speed / 2);
            }
            MUST(M_Fire(&value, input, true, false, false, player_hit));
        }
        Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        break;
    case 5:
        if (marisa->alive != 0) {
            if (state->phase_frame <= 224 && state->phase_frame % 4 == 0) {
                if (state->phase_frame <= 128 && state->phase_frame > 96) {
                    for (size_t i = 0; i < 4; i++) {
                        BulletPool_SetSpecialAngle((i & 1) != 0 ? 80 : 48);
                        value.angle = (uint8_t)(144 + 32 * i);
                        MUST(M_Fire(
                            &value, input, true, true, false, player_hit));
                    }
                } else {
                    BulletPool_SetSpecialAngle(
                        state->phase_frame <= 96 //
                            ? 64
                            : state->phase_frame <= 160 //
                                ? 112
                                : state->phase_frame <= 192 //
                                    ? 16
                                    : 64);
                    value.angle = 16;
                    for (size_t i = 0; i < 4; i++) {
                        MUST(M_Fire(
                            &value, input, true, true, false, player_hit));
                        value.angle += 32;
                    }
                }
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else {
            MUST(M_FlyStep(fight, 128, &done));
            if (fight->extra[15] == 0) {
                value.angle = (uint8_t)(128 - (Random_RingU16() & 31));
                fight->extra[15] = 1;
            }
            if (state->phase_frame % 8 == 0) {
                MUST(M_Stack(&value, input, false, player_hit));
                value.angle -= 8;
                BulletPool_SetTemplate(&value);
                Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            }
            if (value.angle > 128 && value.angle <= 224) {
                M_Finish(state);
                break;
            }
        }
        if (state->phase_frame >= 256) {
            M_Finish(state);
        }
        break;
    case 6:
        if (marisa->alive != 0) {
            if (state->phase_frame <= 128) {
                if (input->frame % 4 == 0) {
                    MUST(M_FireBits(fight, &value, input, player_hit));
                    Audio_PlayEffect(AUDIO_EFFECT_BLAST);
                }
            } else if (state->phase_frame <= 192) {
                if (input->frame % 4 != 0) {
                    break;
                }
                value.origin.x = 0;
                value.origin.y = (int16_t)(Random_RingU16() % 3072);
                value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
                value.angle = (uint8_t)(48 - (Random_RingU16() & 31));
                MUST(M_Fire(&value, input, true, false, false, player_hit));
                value.origin.x = 6144;
                value.origin.y = (int16_t)(Random_RingU16() % 3072);
                value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
                value.angle = (uint8_t)((Random_RingU16() & 31) + 80);
                MUST(M_Fire(&value, input, true, false, false, player_hit));
                value.origin.x = (int16_t)(Random_RingU16() % 6144);
                value.origin.y = 0;
                value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
                value.angle = (uint8_t)((Random_RingU16() & 31) + 48);
                MUST(M_Fire(&value, input, true, false, false, player_hit));
            } else if (state->phase_frame >= 256) {
                M_Finish(state);
            }
        } else {
            MUST(M_FlyStep(fight, 160, &done));
            if (fight->extra[15] == 0) {
                value.angle = Random_RingU16() & 31;
                fight->extra[15] = 1;
            }
            if (state->phase_frame % 8 == 0) {
                MUST(M_Stack(&value, input, false, player_hit));
                value.angle += 8;
                BulletPool_SetTemplate(&value);
                Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            }
            if (state->phase_frame >= 192) {
                M_Finish(state);
            }
        }
        break;
    case 7:
        if (marisa->alive != 0) {
            if (state->phase_frame % 4 == 0) {
                marisa->fire = BOSS_BIT_FIRE_SINGLE;
                value.spawn_type = BULLET_PELLET;
                value.speed = 32;
                value.group = BULLET_SINGLE;
                value.angle = (uint8_t)(input->frame * 8);
                if (fight->extra[15] != 0) {
                    value.angle = (uint8_t)-value.angle;
                }
                M_Tune(&value);
                MUST(M_FireBits(fight, &value, input, player_hit));
                if (state->phase_frame % 8 == 0) {
                    marisa->fire = BOSS_BIT_FIRE_SPREAD;
                    value.spawn_type = BULLET_CLOUD_FORWARDS;
                    value.pattern = 57;
                    value.speed = fight->extra[14];
                    fight->extra[14] += 2;
                    value.group = BULLET_SINGLE;
                    value.angle = 0;
                    M_Tune(&value);
                    MUST(M_FireBits(fight, &value, input, player_hit));
                }
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
            if (state->phase_frame >= 160) {
                M_Reverse(fight, 1);
                M_Finish(state);
            }
        } else {
            MUST(M_FlyStep(fight, 72, &done));
            if (done) {
                M_Finish(state);
                break;
            }
            if (state->phase_frame % 8 == 0) {
                value.angle = 0;
                MUST(M_Stack(&value, input, true, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            }
        }
        break;
    case 10:
        if (state->phase_frame % 2 == 0) {
            value.count = (uint8_t)((Random_RingU16() & 3) + 1);
            value.speed = (uint8_t)((Random_RingU16() & 31) + 32);
            value.angle -= 8;
            value.origin.x = Math16_Wrap(value.origin.x - 96);
            MUST(M_Fire(&value, input, false, false, false, player_hit));
            value.count = (uint8_t)((Random_RingU16() & 3) + 1);
            value.speed = (uint8_t)((Random_RingU16() & 31) + 32);
            value.origin.x = Math16_Wrap(value.origin.x + 192);
            MUST(M_Fire(&value, input, false, false, false, player_hit));
        }
        if (value.angle == 0) {
            M_Finish(state);
        }
        break;
    case 11:
        if (state->phase_frame % 8 == 0) {
            MUST(M_Fire(&value, input, false, false, false, player_hit));
            value.angle += fight->extra[15];
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
        if (state->phase_frame >= 128) {
            M_Finish(state);
        }
        break;
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_SelectPattern(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MARISA *const marisa = &fight->marisa;
    state->phase_state++;
    fight->extra[13] = 0;
    if (marisa->previous_alive == 0 && marisa->alive == 0) {
        marisa->bitless_cycle++;
        if (marisa->bitless_cycle >= 2) {
            state->mode = 0;
            marisa->bitless_cycle = 0;
        } else {
            state->mode = (uint8_t)((Random_RingU16() & 1) + 10);
        }
    } else {
        const uint8_t cursor = g_Random->cursor;
        uint8_t candidate;
        do {
            candidate = (uint8_t)(Random_RingU16() % 7 + 1);
            FAIL_IF(
                candidate == marisa->previous_mode
                    && g_Random->cursor == cursor,
                "Nonterminating Marisa mode selection");
        } while (candidate == marisa->previous_mode);
        state->mode = candidate;
        marisa->previous_mode = candidate;
        marisa->previous_alive = marisa->alive;
    }
    state->phase_frame = 0;
    return OK;
}

static void M_Pulse(BOSS_FIGHT *const fight, bool *const palette_changed)
{
    uint8_t blue = g_Palette->colors[0][2];
    if (fight->marisa.palette_direction == 0) {
        blue += 2;
        if (blue >= 192) {
            fight->marisa.palette_direction = 1;
        }
    } else {
        blue -= 2;
        if (blue <= 38) {
            fight->marisa.palette_direction = 0;
        }
    }
    Palette_SetColor(0, g_Palette->colors[0][0], g_Palette->colors[0][1], blue);
    *palette_changed = true;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight->state.previous = fight->state.current;
    fight->state.hp = 6000;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 384, 384 };
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MARISA *const marisa = &fight->marisa;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin.x = Math16_Wrap(state->current.x - 320);
    value.origin.y = Math16_Wrap(state->current.y - 128);
    BulletPool_SetTemplate(&value);
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            state->hp = 6000;
            marisa->angle_speed = 2;
        }
        Boss_HitInvincible(fight, input);
        if (state->phase_frame > 96) {
            state->phase++;
            Palette_SetColor(0, 0, 0, 7);
            out->palette_changed = true;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Boss_SetBombingBackground(BOSS_BACKGROUND_OPPONENT);
            Background_SetMaskColor(15);
            marisa->palette_direction = 0;
        }
        break;
    case 1:
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 128) {
            state->phase++;
            state->velocity.x = 0;
            state->phase_state = 0;
            state->mode = 10;
            state->phase_frame = 0;
            state->sprite = 129;
            marisa->bitless_cycle = 1;
            marisa->variant = 0;
            marisa->previous_mode = 10;
            marisa->previous_alive = 0;
            fight->extra[13] = 0;
        }
        break;
    case 2: {
        bool complete = false;
        if (state->mode == 255) {
            M_MoveRandomly(state);
            if (state->phase_frame >= 64) {
                MUST(M_SelectPattern(fight));
                if (state->phase_state >= 52) {
                    state->phase_state = 0;
                    complete = true;
                }
            }
        } else if (state->mode <= 7 || state->mode == 10 || state->mode == 11) {
            MUST(M_Pattern(fight, input, player_hit));
        }
        if (!complete && M_Hit(fight, input)) {
            state->phase_state = 1;
            complete = true;
        }
        if (complete) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
            state->phase++;
            state->phase_frame = 0;
        }
        if (input->frame % 4 == 0) {
            M_Pulse(fight, &out->palette_changed);
        }
        if ((state->hp <= 4500 && marisa->variant == 0)
            || (state->hp <= 2500 && marisa->variant == 1)
            || (state->hp <= 1000 && marisa->variant == 2)) {
            Boss_DropItems(fight);
            if (g_BulletPool->clear_time < 20) {
                BulletPool_Clear();
            }
            Boss_AddBonus(fight, 10);
            Boss_AddSmallExplosion(fight, (BOSS_EXPLOSION)marisa->variant);
            marisa->variant++;
        }
        break;
    }
    case 3:
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_SW_NE);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 40);
            }
            state->sprite = 4;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Palette_SetColor(0, 0, g_Palette->colors[0][1], 0);
            out->palette_changed = true;
            Player_SetInvincibility(255);
        }
        break;
    default:
        Boss_UpdateDefeat(fight, input, homing, slowdown, out);
        return OK;
    }
    *homing = state->current;
    M_UpdateBits(fight, input, homing, player_hit);
    Hud_UpdateHp(state->hp, 6000);
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const BOSS_MARISA *const marisa = &fight->marisa;
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase < 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top,
            state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL));
        state->damage = 0;
        for (size_t i = 1; i < marisa->alive; i++) {
            FAIL_IF(i >= 4, "Marisa packed center count exceeds four bits");
            Draw_Line(
                &m_Playfield,
                (MATH16_VECTOR) {
                    marisa->center_x[i - 1],
                    marisa->center_y[i - 1],
                },
                (MATH16_VECTOR) { marisa->center_x[i], marisa->center_y[i] },
                9);
        }
        if (marisa->alive >= 3) {
            Draw_Line(
                &m_Playfield,
                (MATH16_VECTOR) {
                    marisa->center_x[marisa->alive - 1],
                    marisa->center_y[marisa->alive - 1],
                },
                (MATH16_VECTOR) { marisa->center_x[0], marisa->center_y[0] },
                9);
        }
        for (size_t i = 0; i < 4; i++) {
            BOSS_BIT *const bit = &fight->bits[i];
            if (bit->flag == 0 || bit->center.x <= -256 || bit->center.x >= 6144
                || bit->center.y <= -256 || bit->center.y >= 5888) {
                continue;
            }
            MUST(Boss_DrawPattern(
                patterns, (uint16_t)bit->pattern,
                Math16_Wrap(Math16_ToPixel(bit->center.x) + 16),
                Math16_ToPixel(bit->center.y),
                bit->damage != 0 //
                    ? BOSS_PATTERN_WHITE_ROLL
                    : BOSS_PATTERN_ROLL));
            bit->damage = 0;
        }
    } else if (state->phase == 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

const BOSS_OPPONENT g_BossMarisa = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = Boss_DrawOpponentBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = Boss_FillOpponentBackdrop,
};
