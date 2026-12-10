#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/player.h"
#include "th04/shot_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static const uint8_t m_Parameters[4][7] = {
    { 4, 16, 1, 23, 8, 18, 6 },
    { 6, 12, 2, 23, 9, 16, 8 },
    { 8, 8, 3, 24, 9, 14, 9 },
    { 12, 6, 4, 24, 10, 10, 10 },
};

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

static int8_t M_Turn(const int32_t value)
{
    const uint8_t byte = (uint8_t)value;
    return byte < 128 ? (int8_t)byte : (int8_t)(byte - 256);
}

static void M_AddMoving(BOSS_FIGHT *const fight)
{
    const BOSS_ORB *const value = &fight->reimu.scratch;
    for (size_t i = 0; i < 32; i++) {
        BOSS_ORB *const orb = &fight->orbs[i];
        if (orb->flag != 0) {
            continue;
        }
        orb->flag = 2;
        orb->center = value->center;
        orb->origin = value->origin;
        orb->unknown = value->unknown;
        orb->move_speed = value->move_speed;
        orb->angle = value->angle;
        orb->distance = 0;
        orb->velocity = Math16_ToVector(value->move_speed, value->angle);
        return;
    }
}

static RESULT M_AddSpinning(
    BOSS_FIGHT *const fight, const uint8_t offset, const int16_t count)
{
    const BOSS_ORB *const value = &fight->reimu.scratch;
    int16_t spawned = 0;
    for (size_t i = 0; i < 32; i++) {
        BOSS_ORB *const orb = &fight->orbs[i];
        if (orb->flag != 0) {
            continue;
        }
        orb->flag = 1;
        orb->spin_time = value->spin_time;
        orb->center = value->center;
        orb->origin = value->origin;
        orb->unknown = value->unknown;
        orb->move_speed = value->move_speed;
        FAIL_IF(count == 0, "Reimu spinning orbs divide by zero");
        orb->angle = (uint8_t)(spawned * 256 / count + offset);
        orb->distance = 0;
        orb->angle_speed = value->angle_speed;
        if (++spawned >= count) {
            return OK;
        }
    }
    return OK;
}

static void M_UpdateOrbs(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    for (size_t i = 0; i < 32; i++) {
        BOSS_ORB *const orb = &fight->orbs[i];
        if (orb->flag == 0) {
            continue;
        }
        if (orb->flag == 1) {
            orb->center.x =
                Math16_PolarX(orb->origin.x, orb->distance, orb->angle);
            orb->center.y =
                Math16_PolarY(orb->origin.y, orb->distance, orb->angle);
            if (orb->distance < 1024) {
                orb->distance = Math16_Wrap(orb->distance + 64);
            }
            orb->spin_time--;
            orb->angle += orb->angle_speed;
            if (orb->spin_time == 0) {
                orb->angle += orb->angle_speed >= 0 ? 64 : -64;
                orb->velocity = Math16_ToVector(orb->move_speed, orb->angle);
                orb->flag++;
            }
        } else if (orb->flag == 2) {
            orb->spin_time++;
            orb->center.x = Math16_Wrap(orb->center.x + orb->velocity.x);
            if (orb->center.x < 0 || orb->center.x > 6144) {
                orb->velocity.x = Math16_Wrap(-orb->velocity.x);
            }
            orb->center.y = Math16_Wrap(orb->center.y + orb->velocity.y);
            if (orb->center.y >= 5888) {
                orb->flag = 0;
            }
            orb->velocity.y = Math16_Wrap(orb->velocity.y + 1);
        }
        ShotPool_Hit(
            orb->center, (MATH16_VECTOR) { 192, 192 }, false, input->bombing,
            input->frame);
        const int16_t left = Math16_Wrap(orb->center.x - 192);
        const int16_t top = Math16_Wrap(orb->center.y - 192);
        if ((uint16_t)(input->player.x - left) < 384
            && (uint16_t)(input->player.y - top) < 384) {
            *player_hit = true;
        }
    }
}

static void M_Pulse(BOSS_FIGHT *const fight, bool *const palette_changed)
{
    uint8_t red = g_Palette->colors[0][0];
    if (fight->reimu.pulse_direction == 0) {
        red++;
        if (red >= 240) {
            fight->reimu.pulse_direction = 1;
        }
    } else {
        red--;
        if (red <= 64) {
            fight->reimu.pulse_direction = 0;
        }
    }
    Palette_SetColor(0, red, g_Palette->colors[0][1], g_Palette->colors[0][2]);
    *palette_changed = true;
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

static uint8_t M_Gather(BOSS_STATE *const state)
{
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    switch (state->phase_frame) {
    case 14:
        gather.center.x = Math16_Wrap(state->current.x + 64);
        gather.center.y = Math16_Wrap(state->current.y - 448);
        gather.ring_points = 16;
        gather.radius = 4096;
        gather.color = 9;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherOnly();
        state->sprite = 129;
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        EffectPool_SetCircleColor(15);
        break;
    case 16:
        gather.color = 8;
        BulletPool_SetGatherTemplate(&gather);
        [[fallthrough]];
    case 18:
        BulletPool_AddGatherOnly();
        break;
    case 22:
        state->sprite = 130;
        break;
    case 26:
        state->sprite = 131;
        break;
    case 30:
        state->sprite = 132;
        EffectPool_AddCircle(gather.center, false);
        break;
    case 34:
        state->sprite = 133;
        break;
    case 38:
        state->sprite = 134;
        break;
    case 42:
        state->sprite = 135;
        break;
    case 46:
        state->sprite = 129;
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        return 2;
    }
    return state->phase_frame < 46 ? 0 : 1;
}

static void M_EndPattern(BOSS_STATE *const state)
{
    state->sprite = 128;
    state->phase_frame = 0;
    state->mode = 255;
}

static void M_RandomOrigin(
    BULLET_TEMPLATE *const value, const BOSS_STATE *const state)
{
    value->origin.x =
        Math16_Wrap(state->current.x - 512 + Random_RingU16() % 1024);
    value->origin.y =
        Math16_Wrap(state->current.y - 512 + Random_RingU16() % 1024);
}

static void M_MoveAcross(BOSS_FIGHT *const fight, const bool reverse)
{
    BOSS_STATE *const state = &fight->state;
    const uint8_t pattern = state->phase_state % 3;
    if (state->phase_frame == 1) {
        fight->reimu.trail_visible = 1;
        state->velocity.x = pattern == 1 ? 64 : -64;
        state->velocity.y = pattern == 0 ? 16 : pattern == 1 ? 0 : -16;
        if (reverse) {
            state->velocity.x = Math16_Wrap(-state->velocity.x);
            state->velocity.y = Math16_Wrap(-state->velocity.y);
        }
    }
    M_Move(state);
    if (state->phase_frame == (pattern == 1 ? 64 : 32)) {
        state->phase_state++;
        state->mode = state->phase_state % 2;
        state->phase_frame = 0;
        fight->reimu.trail_visible = 0;
    }
}

static RESULT M_Spread(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    if (state->mode == 255) {
        M_MoveAcross(fight, false);
        return OK;
    }
    if (state->mode > 1) {
        return OK;
    }
    const uint8_t entry = M_Gather(state);
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->mode == 0) {
        if (entry == 2) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 92;
            value.speed = 96;
            BulletPool_SetTemplate(&value);
            MUST(M_Aim(state->current, input->player, &state->angle));
            value.group = BULLET_SPREAD;
            value.count = 6;
            value.delta = fight->extra[5];
            M_Tune(&value);
            fight->reimu.angle_delta = input->player.x < 3072 ? -2 : 2;
        }
        if (entry == 1) {
            if (state->phase_frame % 4 == 0) {
                value.angle = state->angle;
                MUST(M_Fire(&value, input, false, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                if (state->phase_frame >= 64) {
                    state->angle += fight->reimu.angle_delta;
                }
            }
            if (state->phase_frame >= 112) {
                M_EndPattern(state);
            }
        }
    } else {
        if (entry == 2) {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 57;
            value.speed = 85;
            value.angle = 0;
            value.special_motion = BULLET_TURN_AIMED;
            BulletPool_SetSpecialControl(fight->extra[2]);
            value.group = BULLET_SPREAD_AIMED;
            value.count = 9;
            value.delta = 6;
            MUST(M_Fire(&value, input, true, true, true, player_hit));
        }
        if (entry == 1 && state->phase_frame >= 128) {
            M_EndPattern(state);
        }
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_OrbClouds(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ORB *const orb = &fight->reimu.scratch;
    if (state->mode <= 2) {
        if (state->phase_frame == 32) {
            state->sprite = 136;
            orb->spin_time = 64;
            orb->move_speed = 56;
            orb->origin = state->current;
            MUST(M_AddSpinning(
                fight, (uint8_t)Random_RingU16(), fight->extra[0]));
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        if (state->phase_frame >= 96) {
            state->phase_frame = 0;
            state->mode = 255;
            orb->angle_speed = M_Turn(-orb->angle_speed);
        }
    } else if (state->mode == 3) {
        if (M_Gather(state) != 1) {
            return OK;
        }
        BULLET_TEMPLATE value = g_BulletPool->template;
        if (state->phase_frame % 32 == 0) {
            M_RandomOrigin(&value, state);
            value.angle = (uint8_t)Random_RingU16();
            value.spawn_type = BULLET_CLOUD_BACKWARDS;
            value.pattern = 57;
            value.speed = 16;
            value.angle = 0;
            value.special_motion = BULLET_ACCELERATE;
            BulletPool_SetSpecialControl(1);
            value.group = BULLET_RING;
            value.count = 16;
            MUST(M_Fire(&value, input, true, true, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        if (state->phase_frame % 32 == 16) {
            M_RandomOrigin(&value, state);
            value.angle = (uint8_t)Random_RingU16();
            value.spawn_type = BULLET_PELLET;
            value.speed = 24;
            value.group = BULLET_STACK;
            value.count = 4;
            value.delta = 8;
            M_Tune(&value);
            value.angle = (uint8_t)Random_RingU16();
            for (size_t i = 0; i < 12; i++) {
                MUST(M_Fire(&value, input, false, false, false, player_hit));
                value.angle += 21;
            }
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        if (state->phase_frame >= 288) {
            M_EndPattern(state);
        }
        BulletPool_SetTemplate(&value);
    } else if (state->mode == 255) {
        state->phase_state++;
        fight->extra[10] = fight->extra[10] <= 2
            ? (Random_RingU16() & 1) != 0 //
                ? (uint8_t)(fight->extra[10] + 1)
                : 3
            : 0;
        state->mode = fight->extra[10];
        state->phase_frame = 0;
    }
    return OK;
}

static RESULT M_PelletCloud(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    if (M_Gather(state) != 1) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->phase_frame % 4 == 0) {
        value.spawn_type = BULLET_PELLET;
        value.speed = 128;
        value.angle = (uint8_t)((Random_RingU16() & 7) - 68);
        value.group = BULLET_SPREAD;
        value.count = fight->extra[3];
        value.delta = fight->extra[4];
        MUST(M_Fire(&value, input, false, true, false, player_hit));
        if (state->phase_frame % 16 == 0) {
            M_RandomOrigin(&value, state);
            value.group = BULLET_STACK_AIMED;
            value.count = input->rank + 3;
            value.delta = 16;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed = 32;
            value.angle = 0;
            value.pattern = 61;
            MUST(M_Fire(&value, input, false, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    }
    if (state->phase_frame >= 192) {
        M_EndPattern(state);
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_RandomAimed(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    const uint8_t entry = M_Gather(state);
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (entry == 2) {
        value.spawn_type = BULLET_PELLET;
        value.speed = 54;
        BulletPool_SetTemplate(&value);
        MUST(M_Aim(state->current, input->player, &value.angle));
        value.group = BULLET_RANDOM_SPEED;
        value.count = 3;
        M_Tune(&value);
    }
    if (entry == 1) {
        if (state->phase_frame < 96) {
            if (state->phase_frame % 2 == 0) {
                MUST(M_Fire(&value, input, false, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (state->phase_frame <= 128) {
            if (state->phase_frame % 16 == 0) {
                value.spawn_type = BULLET_CLOUD_BACKWARDS;
                value.pattern = 57;
                value.group = BULLET_RING;
                value.count = 32;
                value.angle = (uint8_t)Random_RingU16();
                value.speed = 48;
                value.special_motion = BULLET_ACCELERATE;
                BulletPool_SetSpecialControl(1);
                MUST(M_Fire(&value, input, true, false, true, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            }
        } else {
            M_EndPattern(state);
        }
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_OrbStream(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ORB *const orb = &fight->reimu.scratch;
    if (state->mode == 0) {
        if (state->phase_frame == 32) {
            state->sprite = 136;
            orb->angle = 0;
            orb->move_speed = 56;
            orb->center = state->current;
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        if (state->phase_frame >= 32) {
            FAIL_IF(fight->extra[1] == 0, "Reimu orb stream divides by zero");
            if (state->phase_frame % fight->extra[1] == 0) {
                orb->angle -= orb->angle_speed;
                M_AddMoving(fight);
            }
        }
        if (state->phase_frame >= 180) {
            state->phase_frame = 0;
            state->mode = 255;
            orb->angle_speed = M_Turn(-orb->angle_speed);
        }
    } else if (state->mode == 1) {
        const uint8_t entry = M_Gather(state);
        BULLET_TEMPLATE value = g_BulletPool->template;
        if (entry == 2) {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 57;
            value.angle = 192;
            value.special_motion = BULLET_MOTION_NONE;
            value.delta = 8;
            fight->reimu.pattern8_angle =
                fight->reimu.pattern8_angle != 120 ? 120 : 136;
        }
        if (entry == 1) {
            if (state->phase_frame % 4 == 0) {
                value.speed = (uint8_t)((Random_RingU16() & 31) + 16);
                value.group = BULLET_SPREAD;
                value.count = (uint8_t)((Random_RingU16() & 3) + 2);
                M_Tune(&value);
                M_RandomOrigin(&value, state);
                value.angle += fight->reimu.pattern8_angle;
                MUST(M_Fire(&value, input, true, false, false, player_hit));
                value.angle += 128;
                MUST(M_Fire(&value, input, true, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
            if (state->phase_frame >= 224) {
                M_EndPattern(state);
            }
        }
        BulletPool_SetTemplate(&value);
    } else if (state->mode == 255) {
        state->phase_state++;
        state->mode = state->phase_state & 1;
        state->phase_frame = 0;
    }
    return OK;
}

static RESULT M_StackFan(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    const uint8_t entry = M_Gather(state);
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (entry == 2) {
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.group = BULLET_STACK_AIMED;
        value.count = fight->extra[6];
        value.delta = 12;
        value.special_motion = BULLET_MOTION_NONE;
        value.angle = 0;
        value.pattern = 57;
    }
    if (entry == 1) {
        if (state->phase_frame % 32 == 16) {
            value.angle = 32;
            for (size_t i = 0; i < 5; i++) {
                MUST(M_Fire(&value, input, true, true, false, player_hit));
                value.angle -= 16;
            }
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        }
        if (state->phase_frame >= 128) {
            M_EndPattern(state);
        }
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_StackOctet(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin = state->current;
    if (state->phase_frame == 32) {
        state->sprite = 136;
        state->angle = 0;
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.pattern = 57;
        value.angle = 192;
        value.special_motion = BULLET_MOTION_NONE;
        value.delta = 8;
    }
    if (state->phase_frame >= 32 && state->phase_frame % 16 == 0) {
        M_RandomOrigin(&value, state);
        value.angle = (uint8_t)Random_RingU16();
        value.spawn_type = BULLET_PELLET;
        value.speed = 24;
        value.group = BULLET_STACK;
        value.count = 4;
        value.delta = 10;
        M_Tune(&value);
        value.angle = (uint8_t)Random_RingU16();
        for (size_t i = 0; i < 8; i++) {
            MUST(M_Fire(&value, input, false, false, false, player_hit));
            value.angle += 32;
        }
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 384, 384 };
    memcpy(fight->extra, m_Parameters[rank], sizeof(m_Parameters[rank]));
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ORB *const orb = &fight->reimu.scratch;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin.x = Math16_Wrap(state->current.x + 64);
    value.origin.y = Math16_Wrap(state->current.y - 448);
    BulletPool_SetTemplate(&value);
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            fight->reimu.trail_visible = 0;
        }
        Boss_HitInvincible(fight, input);
        if (state->phase_frame > 96) {
            state->phase++;
            Palette_SetColor(0, 128, 0, 224);
            out->palette_changed = true;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Boss_SetBombingBackground(BOSS_BACKGROUND_OPPONENT);
            Background_SetMaskColor(15);
        }
        break;
    case 1:
        M_Pulse(fight, &out->palette_changed);
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 128) {
            state->velocity.x = 0;
            state->end_hp = 9100;
            Boss_NextPhase(fight, BOSS_EXPLOSION_NONE, 7900);
        }
        break;
    case 2:
        MUST(M_Spread(fight, input, player_hit));
        M_Pulse(fight, &out->palette_changed);
        if (state->phase_state < 9) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_CIRCLE, 6300);
        state->sprite = 129;
        fight->reimu.trail_visible = 0;
        break;
    case 3:
    case 7:
    case 10: {
        const uint8_t phase = state->phase;
        state->velocity.x = state->current.x < 3072 //
            ? 32
            : state->current.x > 3072 //
                ? -32
                : 0;
        state->velocity.y = state->current.y < 1536 //
            ? 16
            : state->current.y > 1536 //
                ? -16
                : 0;
        M_Move(state);
        if (phase == 10) {
            Palette_SetColor(
                0, (uint8_t)(g_Palette->colors[0][0] + 3),
                g_Palette->colors[0][1],
                (uint8_t)(g_Palette->colors[0][2] - 2));
            out->palette_changed = true;
        } else {
            M_Pulse(fight, &out->palette_changed);
        }
        Boss_Hit(fight, input);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->phase_state = 0;
            state->mode = 0;
            state->sprite = 129;
            orb->angle_speed = phase == 7 ? 18 : 4;
            if (phase == 3) {
                fight->reimu.orb_pattern = 140;
                fight->extra[10] = 0;
            } else if (phase == 7) {
                fight->reimu.orb_pattern = 144;
            }
        }
        break;
    }
    case 4:
        MUST(M_OrbClouds(fight, input, player_hit));
        M_Pulse(fight, &out->palette_changed);
        if (state->phase_state < 18) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 4500);
        state->velocity.x = 0;
        break;
    case 5:
        state->velocity.y = state->current.y < 2048 //
            ? 16
            : state->current.y > 2048 //
                ? -16
                : 0;
        M_Move(state);
        M_Pulse(fight, &out->palette_changed);
        Boss_Hit(fight, input);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->phase_state = 0;
            state->mode = 0;
            state->sprite = 129;
            orb->angle_speed = 4;
        }
        break;
    case 6:
        if (state->mode == 0) {
            MUST(M_PelletCloud(fight, input, player_hit));
        } else if (state->mode == 1) {
            MUST(M_RandomAimed(fight, input, player_hit));
        } else if (state->mode == 255) {
            M_MoveAcross(fight, true);
        }
        M_Pulse(fight, &out->palette_changed);
        if (state->phase_state < 11) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 2700);
        state->sprite = 129;
        fight->reimu.trail_visible = 0;
        break;
    case 8:
        MUST(M_OrbStream(fight, input, player_hit));
        M_Pulse(fight, &out->palette_changed);
        if (state->phase_state < 10) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 900);
        state->velocity.x = 0;
        orb->angle_speed = 3;
        break;
    case 9:
        if (state->mode == 0) {
            MUST(M_PelletCloud(fight, input, player_hit));
        } else if (state->mode == 1) {
            MUST(M_StackFan(fight, input, player_hit));
        } else if (state->mode == 255) {
            M_MoveAcross(fight, false);
        }
        M_Pulse(fight, &out->palette_changed);
        if (state->phase_state < 12) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_VERTICAL, 0);
        state->velocity.x = 0;
        orb->angle_speed = 3;
        Palette_SetColor(
            0, 60, g_Palette->colors[0][1], g_Palette->colors[0][2]);
        break;
    case 11:
        MUST(M_StackOctet(fight, input, player_hit));
        if (Boss_Hit(fight, input) || state->phase_frame >= 1000) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
            state->phase++;
            state->phase_state = state->phase_frame < 1000 ? 1 : 0;
            state->phase_frame = 0;
        }
        break;
    case 12:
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
    M_UpdateOrbs(fight, input, player_hit);
    Hud_UpdateHp(state->hp, 9100);
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase < 254) {
        if (fight->reimu.trail_visible != 0) {
            MUST(Boss_DrawPattern(
                patterns, state->sprite, Math16_ToPixel(state->previous.x),
                Math16_Wrap(Math16_ToPixel(state->previous.y) - 16),
                BOSS_PATTERN_TRAIL));
        }
        const uint16_t pattern =
            state->sprite == 136 ? 136 + frame % 16 / 4 : state->sprite;
        MUST(Boss_DrawPattern(
            patterns, pattern, left, top,
            state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL));
        state->damage = 0;
        for (size_t i = 0; i < 32; i++) {
            const BOSS_ORB *const orb = &fight->orbs[i];
            if (orb->flag == 0 || orb->center.y <= -256) {
                continue;
            }
            MUST(Boss_DrawPattern(
                patterns, fight->reimu.orb_pattern + ((frame + i) & 7) / 2,
                Math16_Wrap(Math16_ToPixel(orb->center.x) + 16),
                Math16_ToPixel(orb->center.y), BOSS_PATTERN_ROLL));
        }
    } else if (state->phase == 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

const BOSS_OPPONENT g_BossReimu = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = Boss_DrawOpponentBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = Boss_FillOpponentBackdrop,
};
