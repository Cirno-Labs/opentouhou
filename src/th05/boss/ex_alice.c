#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

enum {
    EX_ALICE_HP = 26500,
    EX_ALICE_PHASE_WAVE_1 = 2,
    EX_ALICE_PHASE_APPROACH_1 = 3,
    EX_ALICE_PHASE_CHARGE_1 = 4,
    EX_ALICE_PHASE_APPROACH_2 = 5,
    EX_ALICE_PHASE_WAVE_2 = 6,
    EX_ALICE_PHASE_CHARGE_APPROACH_2 = 7,
    EX_ALICE_PHASE_CHARGE_2 = 8,
    EX_ALICE_PHASE_APPROACH_3 = 9,
    EX_ALICE_PHASE_WAVE_3 = 10,
    EX_ALICE_PHASE_CHARGE_APPROACH_3 = 11,
    EX_ALICE_PHASE_CHARGE_3 = 12,
    EX_ALICE_PHASE_APPROACH_4 = 13,
    EX_ALICE_PHASE_WAVE_4 = 14,
    EX_ALICE_PHASE_CHARGE_APPROACH_4 = 15,
    EX_ALICE_PHASE_CHARGE_4 = 16,
    EX_ALICE_PHASE_FINAL = 17,
    EX_ALICE_STILL = 180,
    EX_ALICE_CAST = 181,
    EX_ALICE_RIGHT = 184,
    EX_ALICE_LEFT = 186,
    EX_ALICE_OVERLAY = 196,
    EX_ALICE_OVERLAY_CHARGE = 200,
    EX_ALICE_PELLET = 0,
    EX_ALICE_OUTLINED_BLUE = 46,
    EX_ALICE_RED_BALL = 47,
    EX_ALICE_RED = 48,
    EX_ALICE_DIAMOND = 52,
    EX_ALICE_STAR = 68,
    EX_ALICE_RED_VECTOR = 84,
    EX_ALICE_BLUE_VECTOR = 116,
    EX_ALICE_NO_DECELERATE = BULLET_NO_DECELERATE,
    EX_ALICE_CLOUD = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE,
    EX_ALICE_BACKWARDS = BULLET_CLOUD_BACKWARDS | BULLET_NO_DECELERATE,
    EX_ALICE_WAVE_PATTERNS = 32,
    EX_ALICE_CHARGE_TIMEOUT = 4000,
    EX_ALICE_FINAL_SPIRALS = 8,
    EX_ALICE_FINAL_TIMEOUT = 5000,
    EX_ALICE_BOMB_FRAMES = 39,
    EX_ALICE_FAN_HP = 3400,
};

typedef enum {
    EX_ALICE_RANDOM_FAN,
    EX_ALICE_TURNING_RINGS,
    EX_ALICE_GRAVITY_STACKS,
    EX_ALICE_DIAMOND_RINGS,
    EX_ALICE_BOUNCING_RINGS,
    EX_ALICE_SPEEDUP_FANS,
    EX_ALICE_CROSS_CURVES,
    EX_ALICE_TURNING_CURVES,
    EX_ALICE_FIREWAVE_FANS,
    EX_ALICE_FIXED_LASER_FAN,
    EX_ALICE_SWEEPING_LASERS,
    EX_ALICE_SPIRAL_GATHER,
} EX_ALICE_PATTERN;

typedef enum {
    EX_ALICE_DRAIN_GREEN,
    EX_ALICE_BRIGHTEN,
    EX_ALICE_DIM,
} EX_ALICE_PALETTE_STEP;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
    BOSS_UPDATE *out;
} EX_ALICE_FRAME;

static const uint8_t m_WavePatterns[4][2] = {
    { EX_ALICE_RANDOM_FAN, EX_ALICE_TURNING_RINGS },
    { EX_ALICE_GRAVITY_STACKS, EX_ALICE_DIAMOND_RINGS },
    { EX_ALICE_FIXED_LASER_FAN, EX_ALICE_SPEEDUP_FANS },
    { EX_ALICE_CROSS_CURVES, EX_ALICE_TURNING_CURVES },
};

static const BOSS_EXPLOSION m_WaveExplosions[4] = {
    BOSS_EXPLOSION_CIRCLE,
    BOSS_EXPLOSION_NW_SE,
    BOSS_EXPLOSION_SW_NE,
    BOSS_EXPLOSION_HORIZONTAL,
};

static const int16_t m_WaveEndHp[4] = { 21000, 15100, 9600, 3400 };

static const uint8_t m_ChargePatterns[4] = {
    EX_ALICE_FIREWAVE_FANS,
    EX_ALICE_BOUNCING_RINGS,
    EX_ALICE_SWEEPING_LASERS,
    EX_ALICE_SPIRAL_GATHER,
};

static const BOSS_EXPLOSION m_ChargeExplosions[4] = {
    BOSS_EXPLOSION_NW_SE,
    BOSS_EXPLOSION_SW_NE,
    BOSS_EXPLOSION_HORIZONTAL,
    BOSS_EXPLOSION_VERTICAL,
};

static const int16_t m_ChargeEndHp[4] = { 18100, 12600, 6800, 0 };

static const uint8_t m_OpeningPatterns[3] = {
    EX_ALICE_GRAVITY_STACKS,
    EX_ALICE_FIXED_LASER_FAN,
    EX_ALICE_CROSS_CURVES,
};

static const CLIP m_Playfield = { 32, 16, 415, 383 };

static uint8_t M_Aim(
    const EX_ALICE_FRAME *const frame, const MATH16_VECTOR from,
    const uint8_t offset)
{
    const MATH16_VECTOR player = frame->input->player;
    const uint8_t angle = Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
    return (uint8_t)(angle + offset);
}

static void M_Fire(
    const EX_ALICE_FRAME *const frame, const BULLET_TEMPLATE *const template,
    const bool special, const bool fixed_speed)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(
        frame->input->player, special, fixed_speed, frame->player_hit);
}

static void M_SetSpread(
    BULLET_TEMPLATE *const template, const uint8_t count, const uint8_t delta)
{
    template->spread = count;
    template->spread_delta = delta;
}

static int16_t M_Scatter(const int16_t center, const uint16_t range)
{
    const int16_t offset = (int16_t)(Random_RingU16() % range);
    return Math16_Wrap(offset + center - range / 2);
}

static void M_SetColor0(
    const EX_ALICE_FRAME *const frame, const uint8_t red, const uint8_t green,
    const uint8_t blue)
{
    Palette_SetColor(0, red, green, blue);
    frame->out->palette_changed = true;
}

static void M_AddCurveBullet(
    const EX_ALICE_FRAME *const frame, const uint8_t speed, const bool forward,
    const uint8_t aim, const uint8_t reverse)
{
    CURVE_BULLET_SLOTS *const slots = &frame->fight->curve_bullets;
    slots->template.color = 11;
    slots->template.speed = speed;
    const uint8_t offset = forward ? aim : reverse;
    slots->template.angle = M_Aim(frame, slots->template.origin, offset);
    CurveBullets_Add(slots);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

static bool M_RandomFan(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = EX_ALICE_NO_DECELERATE;
    template.speed = (uint8_t)((Random_RingU16() & 0x1f) + 40);
    template.angle = (uint8_t)((Random_RingU16() & 0x78) - 0x40);
    template.group = BULLET_SPREAD_AIMED;
    template.pattern = EX_ALICE_RED_VECTOR;
    M_SetSpread(&template, 5, 12);
    M_Fire(frame, &template, false, false);
    if (phase_frame % 4 == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return phase_frame == 128;
}

static bool M_TurningRings(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame == 64) {
        alice->shared = (uint8_t)(1 - alice->shared);
    }
    if (phase_frame % 4 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_BACKWARDS;
        template.speed = 64;
        template.angle += (uint8_t)(alice->shared != 0 ? 2 : -2);
        template.group = BULLET_RING;
        template.special_motion = BULLET_TURN_AIMED;
        BulletPool_SetSpecialControl(1);
        if (phase_frame % 8 == 0) {
            M_SetSpread(&template, 12, 10);
            template.pattern = EX_ALICE_RED;
            M_Fire(frame, &template, false, false);
        } else {
            M_SetSpread(&template, 8, 10);
            template.pattern = EX_ALICE_RED_VECTOR;
            M_Fire(frame, &template, true, false);
        }
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    Boss_FlyRandom(frame->fight, Math16_Wrap(phase_frame - 100));
    return phase_frame == 128;
}

static bool M_GravityStacks(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 2 != 0) {
        return false;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = EX_ALICE_NO_DECELERATE;
    template.speed = (uint8_t)((Random_RingU16() & 0x1f) + 12);
    template.angle = (uint8_t)((Random_RingU16() & 0x7f) + 0x80);
    template.group = BULLET_SPREAD;
    template.special_motion = BULLET_GRAVITY;
    BulletPool_SetSpecialControl(1);
    template.pattern = EX_ALICE_OUTLINED_BLUE;
    M_SetSpread(&template, 3, 12);
    M_Fire(frame, &template, true, false);
    if (phase_frame % 4 == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_CLOUD;
        template.origin.x = M_Scatter(template.origin.x, 96 * 16);
        template.origin.y = M_Scatter(template.origin.y, 64 * 16);
        template.pattern = EX_ALICE_PELLET;
        template.group = BULLET_STACK_AIMED;
        template.speed = 48;
        template.stack = 4;
        template.stack_delta = 6;
        template.angle = 0;
        M_Fire(frame, &template, false, false);
    }
    return phase_frame == 128;
}

static bool M_DiamondRings(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame == 64) {
        alice->shared = (uint8_t)(1 - alice->shared);
    }
    if (phase_frame % 8 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_BACKWARDS;
        template.speed = 88;
        template.angle += (uint8_t)(alice->shared != 0 ? 3 : -3);
        template.group = BULLET_RING;
        M_SetSpread(&template, 22, 8);
        template.pattern = EX_ALICE_DIAMOND;
        M_Fire(frame, &template, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return phase_frame == 128;
}

static bool M_BouncingRings(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (phase_frame == 64) {
        template.spread = 8;
        BulletPool_SetTemplate(&template);
    }
    if (phase_frame % 16 != 0) {
        return false;
    }
    template.pattern = EX_ALICE_DIAMOND;
    template.spawn_type = EX_ALICE_BACKWARDS;
    template.speed = 32;
    template.group = BULLET_RING;
    template.special_motion = BULLET_BOUNCE_X_TOP;
    if (phase_frame % 128 == 0 && template.spread < 14) {
        template.spread++;
    }
    BulletPool_SetSpecialControl(1);
    template.angle += 2;
    M_Fire(frame, &template, true, false);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    return false;
}

static bool M_SpeedupFans(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 2 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_CLOUD;
        template.group = BULLET_SPREAD_AIMED;
        template.special_motion = BULLET_ACCELERATE;
        BulletPool_SetSpecialControl(2);
        template.speed = 64;
        M_SetSpread(&template, 7, 9);
        template.pattern = EX_ALICE_STAR;
        template.origin.x = M_Scatter(template.origin.x, 48 * 16);
        template.angle = 0;
        M_Fire(frame, &template, true, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    Boss_FlyRandom(frame->fight, Math16_Wrap(phase_frame - 100));
    return phase_frame == 128;
}

static bool M_CrossCurves(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 16 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.speed = 56;
        template.spawn_type = EX_ALICE_CLOUD;
        template.group = BULLET_SPREAD_AIMED;
        template.pattern = EX_ALICE_RED_BALL;
        template.angle = 0;
        M_SetSpread(&template, 9, 15);
        M_Fire(frame, &template, false, false);
        if (phase_frame % 64 == 0) {
            const bool forward = phase_frame % 128 == 0;
            M_AddCurveBullet(frame, 48, forward, 0x20, (uint8_t)-0x20);
        }
    }
    return phase_frame == 256;
}

static bool M_TurningCurves(const EX_ALICE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 8 == 0) {
        const bool forward = phase_frame % 16 == 0;
        M_AddCurveBullet(frame, 64, forward, 0x40, (uint8_t)-0x40);
    }
    Boss_FlyRandom(frame->fight, phase_frame % 32);
    return phase_frame == 128;
}

static bool M_FirewaveFans(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame == 64) {
        alice->step = 0x40;
        alice->turning_back = false;
        BulletPool_SetPelletColor(7);
    }
    if (phase_frame % 2 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        if (phase_frame % 4 == 0) {
            template.spawn_type = EX_ALICE_NO_DECELERATE;
            template.pattern = EX_ALICE_PELLET;
            template.group = BULLET_SPREAD_AIMED;
            M_SetSpread(&template, 5, 6);
            template.speed = 80;
            template.angle = alice->step;
            M_Fire(frame, &template, false, false);
            template.angle = (uint8_t)-template.angle;
            M_Fire(frame, &template, false, false);
            if (!alice->turning_back) {
                alice->step -= 3;
                alice->turning_back = alice->step <= 0x14;
            } else {
                alice->step += 3;
                alice->turning_back = alice->step < 0x40;
            }
            if (phase_frame % 16 == 0) {
                alice->aim_origin.x = M_Scatter(template.origin.x, 96 * 16);
                alice->aim_origin.y = M_Scatter(template.origin.y, 64 * 16);
                alice->shared = M_Aim(frame, alice->aim_origin, 0);
            }
        }
        template.origin = alice->aim_origin;
        template.spawn_type = EX_ALICE_CLOUD;
        template.angle = alice->shared;
        template.group = BULLET_SINGLE;
        template.speed = 96;
        template.pattern = EX_ALICE_RED_VECTOR;
        M_Fire(frame, &template, false, false);
    }
    if (phase_frame % 128 == 0) {
        Boss_AddFirewave(128, phase_frame % 256 == 0);
        Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    }
    if (phase_frame >= 256) {
        Boss_FlyRandom(frame->fight, (phase_frame & 0x7f) - 96);
    }
    return false;
}

static bool M_FixedLaserFan(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    LASER_TEMPLATE laser = g_LaserPool->template;
    laser.color = 3;
    laser.width = 8;
    laser.active_age = 47;
    laser.shrink_age = 80;
    LaserPool_SetTemplate(&laser);
    const int16_t cycle = phase_frame % 16;
    if (phase_frame < 144 && (cycle == 0 || cycle == 8)) {
        const uint8_t offset = cycle == 0 ? 0x30 : (uint8_t)-0x30;
        laser.angle = M_Aim(frame, laser.origin, offset);
        LaserPool_SetTemplate(&laser);
        LaserPool_AddFixed((uint8_t)alice->laser_slot);
        alice->laser_slot++;
    }
    if (phase_frame < 144 && cycle == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_NO_DECELERATE;
        template.pattern = EX_ALICE_STAR;
        template.group = BULLET_RING;
        template.angle = (uint8_t)Random_RingU16();
        template.speed = 64;
        M_SetSpread(&template, 32, 10);
        M_Fire(frame, &template, false, false);
    }
    alice->laser_slot &= 0x0f;
    for (uint8_t i = 0; i < 16; i++) {
        const LASER *const slot = &g_LaserPool->slots[i];
        if (slot->state == LASER_WAIT_TO_GROW) {
            const uint8_t turn = (i & 1) != 0 ? 1 : (uint8_t)-1;
            LaserPool_SetAngle(i, (uint8_t)(slot->angle + turn));
        }
    }
    if (phase_frame == 208) {
        alice->laser_slot = 0;
        return true;
    }
    return false;
}

static bool M_SweepingLasers(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    LASER_TEMPLATE laser = g_LaserPool->template;
    if (phase_frame == 64) {
        laser.color = 2;
        laser.width = 6;
        laser.angle = 0;
        laser.active_age = 30;
        laser.speed = 88;
        alice->shared = 0;
    }
    if (phase_frame % 4 == 0 && alice->shared <= 1) {
        if (alice->shared == 0) {
            laser.angle += 8;
            if (laser.angle >= 128) {
                alice->shared = 1;
            }
        } else {
            laser.angle -= 8;
            if (laser.angle == 0) {
                alice->shared = 0;
            }
        }
        LaserPool_SetTemplate(&laser);
        LaserPool_Add();
    }
    LaserPool_SetTemplate(&laser);
    if (phase_frame < 256) {
        return false;
    }
    Boss_FlyRandom(frame->fight, (phase_frame & 0x3f) - 32);
    if (phase_frame >= 512 && phase_frame % 16 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = EX_ALICE_NO_DECELERATE;
        template.group = BULLET_RING_AIMED;
        template.angle = 0;
        template.speed = 64;
        M_SetSpread(&template, 32, 10);
        template.pattern = EX_ALICE_STAR;
        M_Fire(frame, &template, false, false);
    }
    return false;
}

static void M_SpiralGather(
    const BULLET_TEMPLATE *const template, const int16_t radius,
    const bool clockwise)
{
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = template->origin;
    gather.radius = radius;
    gather.angle_delta = clockwise ? 2 : (uint8_t)-2;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherOnly();
}

static bool M_Spiral(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.origin.y = Math16_Wrap(template.origin.y + 104 * 16);
    template.origin.x = alice->spiral_x;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center.x = alice->spiral_x;
    BulletPool_SetGatherTemplate(&gather);
    if (phase_frame == 64) {
        CURVE_BULLET_SLOTS *const slots = &frame->fight->curve_bullets;
        slots->template.angle = (uint8_t)-0x3c;
        template.angle = 0x20;
        slots->template.speed = 80;
        template.speed = 48;
        template.spawn_type = EX_ALICE_CLOUD;
        template.group = BULLET_SPREAD;
        M_SetSpread(&template, 3, 8);
        template.pattern = EX_ALICE_RED_BALL;
        alice->shared = 0;
        alice->step = 0;
        alice->turning_back = false;
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
    }
    BulletPool_SetTemplate(&template);
    if (phase_frame < 128) {
        if (phase_frame % 8 == 0) {
            gather = g_BulletPool->gather_template;
            gather.color = 14;
            BulletPool_SetGatherTemplate(&gather);
            M_SpiralGather(&template, 256 * 16, phase_frame % 16 == 0);
        }
        return false;
    }
    if (phase_frame % 2 != 0) {
        return false;
    }
    if (phase_frame % 16 == 0) {
        M_SpiralGather(&template, 128 * 16, phase_frame % 32 == 0);
    }
    template.angle = (uint8_t)(0x80 - template.angle);
    M_Fire(frame, &template, false, true);
    template.angle = (uint8_t)(0x80 - template.angle);
    M_Fire(frame, &template, false, true);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    template.angle -= alice->shared;
    BulletPool_SetTemplate(&template);
    if (phase_frame % 32 != 0) {
        return false;
    }
    alice->shared += alice->step;
    if (!alice->turning_back) {
        alice->step++;
        alice->turning_back = alice->step >= 16;
        return false;
    }
    alice->step--;
    if (alice->step != 0) {
        return false;
    }
    alice->spiral_x = frame->input->player.x;
    return true;
}

static bool M_RunPattern(const EX_ALICE_FRAME *const frame)
{
    switch (frame->fight->ex_alice.pattern) {
    case EX_ALICE_RANDOM_FAN:
        return M_RandomFan(frame);
    case EX_ALICE_TURNING_RINGS:
        return M_TurningRings(frame);
    case EX_ALICE_GRAVITY_STACKS:
        return M_GravityStacks(frame);
    case EX_ALICE_DIAMOND_RINGS:
        return M_DiamondRings(frame);
    case EX_ALICE_BOUNCING_RINGS:
        return M_BouncingRings(frame);
    case EX_ALICE_SPEEDUP_FANS:
        return M_SpeedupFans(frame);
    case EX_ALICE_CROSS_CURVES:
        return M_CrossCurves(frame);
    case EX_ALICE_TURNING_CURVES:
        return M_TurningCurves(frame);
    case EX_ALICE_FIREWAVE_FANS:
        return M_FirewaveFans(frame);
    case EX_ALICE_FIXED_LASER_FAN:
        return M_FixedLaserFan(frame);
    case EX_ALICE_SWEEPING_LASERS:
        return M_SweepingLasers(frame);
    default:
        return M_Spiral(frame);
    }
}

static bool M_Charge(const EX_ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 48), 6, 7);
    if (state->phase_frame == 48) {
        state->sprite = EX_ALICE_CAST;
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
    }
    if (state->phase_frame < 64 || !M_RunPattern(frame)) {
        return false;
    }
    state->phase_frame = 0;
    state->mode = 0;
    return true;
}

static void M_FinalFan(const EX_ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const int16_t phase_frame = state->phase_frame;
    BulletPool_AddGatherStack((uint16_t)(phase_frame - 64), 6, 7);
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (phase_frame == 64) {
        state->sprite = EX_ALICE_CAST;
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        template.pattern = EX_ALICE_BLUE_VECTOR;
        template.group = BULLET_SPREAD;
        template.angle = (uint8_t)Random_RingU16();
        M_SetSpread(&template, 5, 21);
        BulletPool_SetTemplate(&template);
        alice->shared = 0;
        state->velocity.x = 0;
    }
    if (phase_frame < 128) {
        return;
    }
    const uint32_t lost = (uint32_t)(EX_ALICE_FAN_HP - state->hp);
    if (phase_frame % 2 == 0) {
        template.speed = (uint8_t)(lost * 64 / EX_ALICE_FAN_HP + 40);
        M_Fire(frame, &template, false, false);
        template.angle += 0x80;
        M_Fire(frame, &template, false, false);
        template.angle += 0x87;
        BulletPool_SetTemplate(&template);
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    state->current.x =
        Math16_PolarY(192 * 16, state->velocity.x, alice->shared);
    alice->shared += 2;
    state->velocity.x = (int16_t)(lost * 64 * 16 / EX_ALICE_FAN_HP);
}

static bool M_Hit(const EX_ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    if (frame->input->bomb != nullptr) {
        fight->bomb_invincibility = EX_ALICE_BOMB_FRAMES;
    }
    if (fight->bomb_invincibility != 0) {
        return false;
    }
    return Boss_Hit(fight, frame->input, frame->player_hit);
}

static void M_NextPhase(
    BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind, const int16_t end_hp)
{
    Boss_AddSmallExplosion(fight, kind);
    if (!fight->timed_out) {
        BulletPool_ZapToPoints();
        Boss_DropItems(fight);
    }
    fight->timed_out = true;
    fight->state.phase++;
    fight->state.phase_frame = 0;
    fight->state.mode = 0;
    fight->state.phase_state = 0;
    fight->state.hp = fight->state.end_hp;
    fight->state.end_hp = end_hp;
}

static void M_EndWave(BOSS_FIGHT *const fight)
{
    const uint8_t wave = fight->ex_alice.wave;
    ASSERT(wave < 4);
    M_NextPhase(fight, m_WaveExplosions[wave], m_WaveEndHp[wave]);
    fight->ex_alice.pattern = m_ChargePatterns[wave];
}

static void M_EndCharge(BOSS_FIGHT *const fight)
{
    BOSS_EX_ALICE *const alice = &fight->ex_alice;
    ASSERT(alice->wave < 4);
    M_NextPhase(
        fight, m_ChargeExplosions[alice->wave], m_ChargeEndHp[alice->wave]);
    if (alice->wave < 3) {
        alice->pattern = m_OpeningPatterns[alice->wave];
    }
    BulletPool_SetPelletColor(9);
    alice->overlay = EX_ALICE_OVERLAY_CHARGE;
    alice->wave++;
}

static void M_UpdateWave(const EX_ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->mode == 0) {
        if (Boss_FlyRandom(fight, Math16_Wrap(state->phase_frame - 32))) {
            state->phase_frame = 0;
            state->phase_state++;
            state->mode++;
            const uint8_t wave = fight->ex_alice.wave;
            fight->ex_alice.pattern =
                m_WavePatterns[wave][state->phase_state & 1];
            if (state->phase_state >= EX_ALICE_WAVE_PATTERNS) {
                M_EndWave(fight);
                return;
            }
        }
    } else {
        M_Charge(frame);
    }
    if (!M_Hit(frame)) {
        return;
    }
    Boss_AddBonus(fight, 20);
    M_EndWave(fight);
}

static void M_Approach(const EX_ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (Boss_FlyTowards(frame->fight, (MATH16_VECTOR) { 192 * 16, 64 * 16 })) {
        state->phase_frame = 0;
        state->phase++;
        state->mode = 1;
    }
    M_Hit(frame);
}

static void M_UpdateCharge(const EX_ALICE_FRAME *const frame)
{
    M_Charge(frame);
    if (frame->fight->state.phase_frame > EX_ALICE_CHARGE_TIMEOUT) {
        M_EndCharge(frame->fight);
        return;
    }
    if (!M_Hit(frame)) {
        return;
    }
    Boss_AddBonus(frame->fight, 20);
    M_EndCharge(frame->fight);
}

static void M_UpdateLastCharge(const EX_ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (M_Charge(frame)) {
        state->phase_state++;
        if (state->phase_state > EX_ALICE_FINAL_SPIRALS) {
            M_EndCharge(frame->fight);
            return;
        }
    }
    if (!M_Hit(frame)) {
        return;
    }
    Boss_AddBonus(frame->fight, 20);
    M_EndCharge(frame->fight);
}

static void M_TintRed(const EX_ALICE_FRAME *const frame)
{
    const uint8_t *const color = g_Palette->colors[0];
    if (color[0] < 96) {
        M_SetColor0(frame, (uint8_t)(color[0] + 2), color[1], color[2]);
    }
}

static void M_TintWave(const EX_ALICE_FRAME *const frame, const uint8_t wave)
{
    const uint8_t *const color = g_Palette->colors[0];
    uint8_t red = color[0];
    uint8_t green = color[1];
    uint8_t blue = color[2];
    if (wave == 1) {
        if (blue >= 96) {
            return;
        }
        blue += 2;
        red -= 2;
    } else if (wave == 2) {
        if (red >= 48) {
            return;
        }
        red++;
        blue--;
    } else {
        if (green >= 64) {
            return;
        }
        red -= red > 0 ? 1 : 0;
        green++;
        blue -= blue > 0 ? 1 : 0;
    }
    M_SetColor0(frame, red, green, blue);
}

static void M_PulseFinal(const EX_ALICE_FRAME *const frame)
{
    BOSS_EX_ALICE *const alice = &frame->fight->ex_alice;
    const uint8_t *const color = g_Palette->colors[0];
    uint8_t red = color[0];
    uint8_t green = color[1];
    uint8_t blue = color[2];
    if (alice->palette_step == EX_ALICE_DRAIN_GREEN) {
        if (green > 0) {
            green--;
        } else {
            alice->palette_step = EX_ALICE_BRIGHTEN;
        }
    } else if (alice->palette_step == EX_ALICE_BRIGHTEN) {
        red += 2;
        green++;
        blue += 2;
        if (red >= 128) {
            alice->palette_step = EX_ALICE_DIM;
        }
    } else {
        red -= 2;
        green--;
        blue -= 2;
        if (red == 0) {
            alice->palette_step = EX_ALICE_BRIGHTEN;
        }
    }
    M_SetColor0(frame, red, green, blue);
}

static void M_UpdateHpFill(const EX_ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->hp = EX_ALICE_HP;
        state->end_hp = 23800;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.radius = 128 * 16;
        gather.angle_delta = 2;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
        state->sprite = EX_ALICE_STILL;
        fight->sprite_left = EX_ALICE_LEFT;
        fight->sprite_right = EX_ALICE_RIGHT;
        fight->sprite_stay = EX_ALICE_STILL;
        fight->bomb_invincibility = 0;
        Boss_SetFlightBounds(64 * 16, 48 * 16, 320 * 16, 96 * 16);
    }
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    if (state->phase_frame < 192) {
        return;
    }
    state->phase_frame = 0;
    state->phase++;
    Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    M_SetColor0(frame, 0, 0, 0);
    fight->ex_alice.overlay = EX_ALICE_OVERLAY;
    Boss_SetBombingBackground(BOSS_BACKGROUND_EX_ALICE);
}

static void M_UpdateEntrance(const EX_ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    if (state->phase_frame < 64) {
        return;
    }
    state->phase++;
    state->mode = 1;
    state->phase_state = 0;
    state->phase_frame = 0;
    fight->ex_alice.shared = 0;
    fight->ex_alice.pattern = EX_ALICE_RANDOM_FAN;
    fight->ex_alice.wave = 0;
}

static void M_UpdateFinal(const EX_ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    M_PulseFinal(frame);
    M_FinalFan(frame);
    if (state->phase_frame <= EX_ALICE_FINAL_TIMEOUT) {
        if (!M_Hit(frame)) {
            return;
        }
        state->phase_state = 1;
    }
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
    state->phase_frame = 0;
    state->phase = BOSS_PHASE_EXPLODE_SMALL;
    BulletPool_EndZapPoints();
}

static void M_UpdatePhase(
    const EX_ALICE_FRAME *const frame, MATH16_VECTOR *const homing,
    uint8_t *const slowdown)
{
    const uint8_t phase = frame->fight->state.phase;
    switch (phase) {
    case BOSS_PHASE_HP_FILL:
        M_UpdateHpFill(frame);
        break;
    case BOSS_PHASE_ENTRANCE:
        M_UpdateEntrance(frame);
        break;
    case EX_ALICE_PHASE_WAVE_1:
        M_UpdateWave(frame);
        break;
    case EX_ALICE_PHASE_APPROACH_1:
        M_TintRed(frame);
        M_Approach(frame);
        break;
    case EX_ALICE_PHASE_CHARGE_1:
        M_TintRed(frame);
        M_UpdateCharge(frame);
        break;
    case EX_ALICE_PHASE_APPROACH_2:
    case EX_ALICE_PHASE_APPROACH_3:
    case EX_ALICE_PHASE_APPROACH_4:
        M_TintWave(
            frame, (uint8_t)((phase - EX_ALICE_PHASE_APPROACH_2) / 4 + 1));
        M_Approach(frame);
        break;
    case EX_ALICE_PHASE_WAVE_2:
    case EX_ALICE_PHASE_WAVE_3:
    case EX_ALICE_PHASE_WAVE_4:
        M_TintWave(frame, (uint8_t)((phase - EX_ALICE_PHASE_WAVE_2) / 4 + 1));
        M_UpdateWave(frame);
        break;
    case EX_ALICE_PHASE_CHARGE_APPROACH_2:
    case EX_ALICE_PHASE_CHARGE_APPROACH_3:
    case EX_ALICE_PHASE_CHARGE_APPROACH_4:
        M_Approach(frame);
        break;
    case EX_ALICE_PHASE_CHARGE_2:
    case EX_ALICE_PHASE_CHARGE_3:
        M_UpdateCharge(frame);
        break;
    case EX_ALICE_PHASE_CHARGE_4:
        M_UpdateLastCharge(frame);
        break;
    case EX_ALICE_PHASE_FINAL:
        M_UpdateFinal(frame);
        break;
    default:
        Boss_UpdateDefeat(
            frame->fight, frame->input, 200, homing, slowdown, frame->out);
        break;
    }
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    memset(&fight->ex_alice, 0, sizeof(fight->ex_alice));
    memset(fight->customs, 0, sizeof(fight->customs));
    fight->ex_alice.spiral_x = 192 * 16;
    fight->state.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = EX_ALICE_STILL;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    const EX_ALICE_FRAME frame = { fight, input, player_hit, out };
    if (fight->bomb_invincibility != 0) {
        fight->bomb_invincibility--;
    }
    *homing = state->current;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.origin = state->current;
    BulletPool_SetTemplate(&bullet);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = state->current;
    BulletPool_SetGatherTemplate(&gather);
    LASER_TEMPLATE laser = g_LaserPool->template;
    laser.origin = state->current;
    LaserPool_SetTemplate(&laser);
    fight->curve_bullets.template.origin = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    M_UpdatePhase(&frame, homing, slowdown);
    CurveBullets_Update(
        &fight->curve_bullets, input->player, input->frame, player_hit);
    Boss_UpdateFirewaves(input->player, player_hit);
    Hud_UpdateHp(state->hp, EX_ALICE_HP);
    return OK;
}

static void M_DrawHexagram(
    const int16_t radius, int16_t angle, const uint8_t color)
{
    const MATH16_VECTOR center = { 224, 200 };
    const uint16_t pixels = (uint16_t)Math16_ToPixel(radius);
    Draw_Circle(&m_Playfield, center, pixels, color);
    for (size_t i = 0; i < 2; i++) {
        MATH16_VECTOR corners[3] = {};
        const int16_t angles[3] = { angle, angle + 85, angle - 85 };
        for (size_t j = 0; j < 3; j++) {
            const int16_t x = Math16_PolarX(224 * 16, radius, angles[j]);
            const int16_t y = Math16_PolarY(200 * 16, radius, angles[j]);
            corners[j] = (MATH16_VECTOR) {
                Math16_ToPixel(x),
                Math16_ToPixel(y),
            };
        }
        Draw_Line(&m_Playfield, corners[0], corners[1], color);
        Draw_Line(&m_Playfield, corners[1], corners[2], color);
        Draw_Line(&m_Playfield, corners[0], corners[2], color);
        angle += 42;
    }
}

static uint8_t M_NewestColor(const BOSS_STATE *const state)
{
    return state->phase >= 9 && state->phase <= 12 ? 9 : 15;
}

static void M_DrawHexagrams(BOSS_FIGHT *const fight)
{
    BOSS_EX_ALICE *const alice = &fight->ex_alice;
    BOSS_LINE_SET *const set = &alice->hexagram;
    if (alice->hexagram_turn == 0) {
        for (size_t i = 0; i < 19; i++) {
            set->radii[i] = 16;
            set->angles[i] = 0;
        }
        alice->hexagram_turn = 1;
    }
    for (size_t i = 18; i > 0; i--) {
        set->radii[i] = set->radii[i - 1];
        set->angles[i] = set->angles[i - 1];
    }
    set->radii[0] += 5 * 16;
    if (set->radii[0] >= 320 * 16) {
        set->radii[0] = 16;
        alice->hexagram_turn = (uint8_t)(3 - alice->hexagram_turn);
    }
    set->angles[0] += (uint8_t)(alice->hexagram_turn == 1 ? 1 : -1);
    M_DrawHexagram(set->radii[18], set->angles[18], 8);
    M_DrawHexagram(set->radii[9], set->angles[9], 9);
    M_DrawHexagram(set->radii[0], set->angles[0], M_NewestColor(&fight->state));
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    *tiles = BOSS_TILES_NONE;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == BOSS_PHASE_HP_FILL
        || state->phase == BOSS_PHASE_DEPART) {
        *tiles =
            state->phase_frame <= 2 ? BOSS_TILES_ALL : BOSS_TILES_INVALIDATE;
        return OK;
    }
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        *tiles = BOSS_TILES_ALL;
        return OK;
    }
    Draw_BackdropRows(16, 368, 0);
    if (state->phase == BOSS_PHASE_ENTRANCE) {
        return Boss_DrawEntranceMask((uint8_t)(state->phase_frame / 4), 15);
    }
    M_DrawHexagrams(fight);
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
        return Boss_DrawExplosions(patterns, palette_changed);
    }
    const bool flash = fight->bomb_invincibility % 2 != 0;
    const uint16_t pattern = (uint16_t)(state->sprite + (flash ? 8 : 0));
    const BOSS_PATTERN kind =
        state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE;
    MUST(Boss_DrawPattern(patterns, pattern, left, top, kind));
    state->damage = 0;
    if (pattern <= EX_ALICE_CAST && state->phase >= EX_ALICE_PHASE_WAVE_1) {
        const uint16_t overlay =
            (uint16_t)(frame % 16 / 4 + fight->ex_alice.overlay);
        MUST(Boss_DrawPattern(
            patterns, overlay, left, top, BOSS_PATTERN_NORMAL));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

static RESULT M_DrawCustom(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const int16_t color)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->phase < EX_ALICE_PHASE_WAVE_1
        || state->phase >= BOSS_PHASE_EXPLODE_SMALL) {
        return OK;
    }
    const uint8_t first = color >= 0 ? (uint8_t)color : M_NewestColor(state);
    MUST(Boss_DrawFirewaves(patterns, first));
    CurveBullets_Draw(&fight->curve_bullets);
    return OK;
}

const BOSS_OPPONENT g_BossExAlice = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = nullptr,
    .draw_custom = M_DrawCustom,
};
