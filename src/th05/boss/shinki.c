#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"
#include "th05/performance.h"
#include "th05/session.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// Shinki, the Stage 6 boss: two waves of up to 16 patterns between random
// flights, the six lasers that become her wings, two wing phases of orb
// rain and spread walls with curve bullets, the purple wings, aimed orbs
// with mirrored spreads, the Devil's four columns and lasers, and the final
// rings. Orbs start as a shrinking white cloud, hit the player within 8
// pixels and decay when they do or when bullets clear. Her background
// zooms lines into a corridor for the first waves, spins them at her wings'
// sides with falling and then rising particles, and ends on the second
// backdrop with rising smoke; the first wing phases turn color 0 blue, the
// later ones red. Keeps the original's quirks: the wing lasers take the
// laser template's width and color that Stage 5 leaves; the purple wings'
// charge sound never plays; the final rings' orbs keep the template speed
// that an earlier phase left; while the player bombs, the third and fourth
// wing phases lose 1 HP a frame instead of the damage and cannot end by
// HP; the Devil uses the wave as its lasers' turning flag, so a fall to
// shots before the lasers turn restarts the Devil's phase end as if it came
// from the third wing phase; the final phase keeps the 16-frame flash's
// frames, so its timeout falls 3000 frames after the flash began and loses
// the defeat bonus; the float and the Devil's laser delay are never reset.
// The curve bullets share the orbs' slots, so a curve bullet head moves as
// a cloud and the curve template's color and speed become the orb
// template's sprite and speed.

enum {
    SHINKI_HP = 22800,
    SHINKI_PHASE_EARLY_1 = 2,
    SHINKI_PHASE_EARLY_2 = 3,
    SHINKI_PHASE_APPROACH = 4,
    SHINKI_PHASE_WING_PREPARATION = 5,
    SHINKI_PHASE_WING_RAIN = 6,
    SHINKI_PHASE_SPREAD_WALLS = 7,
    SHINKI_PHASE_PURPLE = 8,
    SHINKI_PHASE_AIMED_ORBS = 9,
    SHINKI_PHASE_DEVIL = 10,
    SHINKI_PHASE_FLASH = 11,
    SHINKI_PHASE_FINAL = 12,
    SHINKI_PATTERN_START = 32,
    SHINKI_STILL = 180,
    SHINKI_CAST = 181,
    SHINKI_RIGHT = 182,
    SHINKI_LEFT = 183,
    SHINKI_WINGS_WHITE = 184,
    SHINKI_WINGS_PURPLE = 192,
    SHINKI_ORB_BLUE = 200,
    SHINKI_ORB_PURPLE = 201,
    SHINKI_ORB_DECAY = 204,
    SHINKI_ORB_END = 208,
    SHINKI_PARTICLE = 172,
    SHINKI_PELLET = 0,
    SHINKI_BLUE = 44,
    SHINKI_OUTLINED_BLUE = 45,
    SHINKI_RED = 48,
    SHINKI_BLUE_ARROW = 52,
    SHINKI_RED_VECTOR = 84,
    SHINKI_BLUE_VECTOR = 116,
    SHINKI_CLOUD = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE,
    SHINKI_WING_TIMEOUT = 3000,
    SHINKI_INACTIVE = -999 * 16,
    SHINKI_PARTICLES_UNSET = 255,
};

typedef enum {
    SHINKI_CURVED_RINGS,
    SHINKI_DUAL_SPEED_RINGS,
    SHINKI_RANDOM_KUNAI,
    SHINKI_DENSE_STACKS,
    SHINKI_WING_RAIN,
    SHINKI_SPREAD_WALLS,
    SHINKI_AIMED_ORBS,
    SHINKI_DEVIL,
} SHINKI_PATTERN;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
    BOSS_UPDATE *out;
} SHINKI_FRAME;

// The two patterns that each early wave alternates between.
static const uint8_t m_EarlyPatterns[2][2] = {
    { SHINKI_CURVED_RINGS, SHINKI_DUAL_SPEED_RINGS },
    { SHINKI_RANDOM_KUNAI, SHINKI_DENSE_STACKS },
};

// The wing hitbox's half width for Reimu, Marisa, Mima and Yuuka.
static const int16_t m_WingRadii[CHARACTER_COUNT] = {
    50 * 16,
    35 * 16,
    45 * 16,
    50 * 16,
};

static const CLIP m_Playfield = { 32, 16, 415, 383 };

static uint8_t M_Rank(
    const SHINKI_FRAME *const frame, const uint8_t easy, const uint8_t normal,
    const uint8_t hard, const uint8_t lunatic)
{
    const uint8_t values[4] = { easy, normal, hard, lunatic };
    return values[frame->input->rank];
}

static uint8_t M_Aim(const SHINKI_FRAME *const frame, const MATH16_VECTOR from)
{
    const MATH16_VECTOR player = frame->input->player;
    return Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
}

static MATH16_VECTOR M_Polar(
    const MATH16_VECTOR center, const int16_t length, const uint8_t angle)
{
    return (MATH16_VECTOR) {
        Math16_PolarX(center.x, length, angle),
        Math16_PolarY(center.y, length, angle),
    };
}

static void M_Fire(
    const SHINKI_FRAME *const frame, const BULLET_TEMPLATE *const template,
    const bool special, const bool fixed_speed)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(
        frame->input->player, special, fixed_speed, frame->player_hit);
}

static BULLET_TEMPLATE M_Tune(const BULLET_TEMPLATE *const template)
{
    BulletPool_SetTemplate(template);
    BulletPool_TuneTemplate();
    return g_BulletPool->template;
}

// A random speed of minimum plus up to range - 1, range a power of two.
static uint8_t M_RandomSpeed(const uint8_t minimum, const uint8_t range)
{
    return (uint8_t)(minimum + (Random_RingU16() & (range - 1)));
}

// A random X across the 256-pixel wings.
static int16_t M_WingX(const BOSS_STATE *const state)
{
    const uint16_t offset = Random_RingU16() % (256 * 16);
    return Math16_Wrap(offset + state->current.x - 128 * 16);
}

// A random Y in the top two thirds of the 96-pixel wings.
static int16_t M_WingY(const BOSS_STATE *const state)
{
    const uint16_t offset = Random_RingU16() % (96 * 16 / 3 * 2);
    return Math16_Wrap(state->current.y - offset + 16 * 16);
}

static void M_SetTone(const SHINKI_FRAME *const frame, const int16_t tone)
{
    Palette_SetToneQuiet(tone);
    frame->out->palette_changed = true;
}

// The orbs.

// Adds an orb from the template as a 48-pixel cloud in the first free
// slot, at the speed tuned for performance.
static void M_AddOrb(BOSS_FIGHT *const fight)
{
    const BOSS_ORB_TEMPLATE *const template = &fight->orbs.template;
    const uint8_t speed = Performance_TuneSpeed(template->speed);
    for (size_t i = 0; i < 63; i++) {
        BOSS_ORB *const orb = &fight->orbs.orbs[i];
        if (orb->flag != 0) {
            continue;
        }
        orb->flag = 1;
        orb->current = template->origin;
        orb->velocity = Math16_ToVector(speed, template->angle);
        orb->sprite = template->sprite;
        orb->cloud_radius = 48 * 16;
        return;
    }
}

// Shrinks the clouds by 2 pixels a frame until they are smaller than an
// orb, then moves the orbs, frees those that leave the playfield by half
// their size, and hits the player within 8 pixels. Hit or cleared orbs
// decay at half their speed through four cels, one every fourth frame.
static void M_UpdateOrbs(const SHINKI_FRAME *const frame)
{
    const MATH16_VECTOR player = frame->input->player;
    const bool clearing =
        g_BulletPool->clear_time != 0 || g_BulletPool->zap != 0;
    for (size_t i = 0; i < 63; i++) {
        BOSS_ORB *const orb = &frame->fight->orbs.orbs[i];
        if (orb->flag == 0) {
            continue;
        }
        if (orb->flag == 1) {
            orb->cloud_radius = Math16_Wrap(orb->cloud_radius - 2 * 16);
            if (orb->cloud_radius >= 16 * 16) {
                continue;
            }
            orb->flag++;
        }
        if (clearing) {
            orb->flag = 3;
        }
        orb->age++;
        orb->previous = orb->current;
        orb->current.x = Math16_Wrap(orb->current.x + orb->velocity.x);
        orb->current.y = Math16_Wrap(orb->current.y + orb->velocity.y);
        const MATH16_VECTOR at = orb->current;
        if (at.x <= -16 * 16 || at.x >= 400 * 16 || at.y <= -16 * 16
            || at.y >= 384 * 16) {
            orb->flag = 0;
        } else if (orb->flag != 3) {
            const uint16_t x = (uint16_t)(at.x - player.x + 128);
            const uint16_t y = (uint16_t)(at.y - player.y + 128);
            if (x <= 256 && y <= 256) {
                *frame->player_hit = true;
                orb->flag = 3;
            }
        } else if (orb->sprite < SHINKI_ORB_DECAY) {
            orb->sprite = SHINKI_ORB_DECAY;
            orb->velocity.x = (int16_t)(orb->velocity.x / 2);
            orb->velocity.y = (int16_t)(orb->velocity.y / 2);
            orb->decay_frame = 0;
        } else {
            orb->decay_frame = Math16_Wrap(orb->decay_frame + 1);
            if (orb->decay_frame % 4 == 0) {
                orb->sprite++;
                if (orb->sprite >= SHINKI_ORB_END) {
                    orb->flag = 0;
                }
            }
        }
    }
}

// The first two waves' patterns.

// Fires 16-way rings every 4 frames for 28 frames, each faster than the
// last and turned two steps further to a random side.
static bool M_CurvedRings(const SHINKI_FRAME *const frame)
{
    BOSS_SHINKI *const shinki = &frame->fight->shinki;
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    if (phase_frame == SHINKI_PATTERN_START) {
        bullet.spawn_type = SHINKI_CLOUD;
        bullet.pattern = SHINKI_OUTLINED_BLUE;
        bullet.speed = 2 * 16;
        bullet.group = BULLET_RING;
        bullet.special_motion = BULLET_EXACT_LINEAR;
        bullet.angle = (uint8_t)Random_RingU16();
        bullet.spread = 16;
        shinki->ring_turn = (Random_RingU16() & 1) != 0 ? 2 : (uint8_t)-2;
        bullet = M_Tune(&bullet);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (phase_frame % 4 == 0) {
        M_Fire(frame, &bullet, true, false);
        bullet.speed = (uint8_t)(bullet.speed + 8);
        bullet.angle = (uint8_t)(bullet.angle + shinki->ring_turn);
    }
    BulletPool_SetTemplate(&bullet);
    return phase_frame == SHINKI_PATTERN_START + 28;
}

// Fires a slow and a fast 16-way ring from a random point within 32
// pixels of her, at the rank's interval for 64 frames.
static bool M_DualSpeedRings(const SHINKI_FRAME *const frame)
{
    BOSS_SHINKI *const shinki = &frame->fight->shinki;
    const BOSS_STATE *const state = &frame->fight->state;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    if (state->phase_frame == SHINKI_PATTERN_START) {
        bullet.spawn_type = SHINKI_CLOUD;
        bullet.pattern = SHINKI_BLUE;
        bullet.group = BULLET_RING;
        bullet.angle = (uint8_t)Random_RingU16();
        bullet.spread = 16;
        shinki->interval = M_Rank(frame, 16, 12, 8, 4);
    }
    if (state->phase_frame % shinki->interval == 0) {
        const int16_t length = (int16_t)(Random_RingU16() % (32 * 16));
        bullet.origin = M_Polar(state->current, length, bullet.angle);
        bullet.speed = 2 * 16;
        M_Fire(frame, &bullet, false, false);
        bullet.speed = 4 * 16;
        bullet.angle = (uint8_t)(bullet.angle + 8);
        M_Fire(frame, &bullet, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    BulletPool_SetTemplate(&bullet);
    return state->phase_frame == SHINKI_PATTERN_START + 64;
}

// Fires random blue arrows and vectors from 16 pixels left and right of
// her every other frame while she flies.
static bool M_RandomKunai(const SHINKI_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    if (phase_frame == SHINKI_PATTERN_START) {
        bullet.spawn_type = SHINKI_CLOUD;
        bullet.speed = 28;
        bullet.group = BULLET_RANDOM_SPEED;
        bullet.spread = 3;
        bullet = M_Tune(&bullet);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (phase_frame % 2 == 0) {
        bullet.pattern = SHINKI_BLUE_ARROW;
        bullet.origin.x = Math16_Wrap(bullet.origin.x - 16 * 16);
        M_Fire(frame, &bullet, false, false);
        bullet.pattern = SHINKI_BLUE_VECTOR;
        bullet.origin.x = Math16_Wrap(bullet.origin.x + 32 * 16);
        M_Fire(frame, &bullet, false, false);
    }
    BulletPool_SetTemplate(&bullet);
    return Boss_FlyRandom(
        frame->fight, (int16_t)(phase_frame - SHINKI_PATTERN_START - 32));
}

// Fires aimed 2-way stacks of blue balls every 4 frames while she flies.
static bool M_DenseStacks(const SHINKI_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    if (phase_frame == SHINKI_PATTERN_START) {
        bullet.spawn_type = SHINKI_CLOUD;
        bullet.pattern = SHINKI_BLUE;
        bullet.group = BULLET_SPREAD_STACK_AIMED;
        bullet.angle = 0;
        bullet.spread = 2;
        bullet.spread_delta = 4;
        bullet.stack = M_Rank(frame, 5, 6, 6, 7);
        bullet.stack_delta = M_Rank(frame, 12, 12, 13, 13);
        bullet.speed = 2 * 16;
    }
    if (phase_frame % 4 == 0) {
        M_Fire(frame, &bullet, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    BulletPool_SetTemplate(&bullet);
    return Boss_FlyRandom(
        frame->fight, (int16_t)(phase_frame - SHINKI_PATTERN_START - 32));
}

static bool M_RunEarlyPattern(const SHINKI_FRAME *const frame)
{
    switch (frame->fight->shinki.pattern) {
    case SHINKI_CURVED_RINGS:
        return M_CurvedRings(frame);
    case SHINKI_DUAL_SPEED_RINGS:
        return M_DualSpeedRings(frame);
    case SHINKI_RANDOM_KUNAI:
        return M_RandomKunai(frame);
    default:
        return M_DenseStacks(frame);
    }
}

// Charges for 32 frames, setting a red ring template that nothing fires,
// then runs the pattern until it ends.
static void M_ChargeAndRun(const SHINKI_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (state->phase_frame >= SHINKI_PATTERN_START) {
        if (M_RunEarlyPattern(frame)) {
            state->sprite = SHINKI_STILL;
            state->phase_frame = 0;
            state->mode = 0;
        }
        return;
    }
    BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 16), 7, 6);
    if (state->phase_frame != 2) {
        return;
    }
    state->sprite = SHINKI_CAST;
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.spawn_type = BULLET_CLOUD_BACKWARDS | BULLET_NO_DECELERATE;
    bullet.pattern = SHINKI_RED;
    bullet.group = BULLET_RING;
    bullet.speed = 60;
    bullet.spread = 16;
    M_Tune(&bullet);
    Audio_PlayEffect(AUDIO_EFFECT_GATHER);
}

// Runs up to 16 patterns between random flights; a hit ends the wave with
// a bonus, the sixteenth flight without a hit test.
static void M_UpdateEarly(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_SHINKI *const shinki = &fight->shinki;
    bool timed_out = false;
    if (state->mode == 0) {
        const int16_t fly =
            (int16_t)(state->phase_frame - SHINKI_PATTERN_START);
        if (Boss_FlyRandom(fight, fly)) {
            state->phase_frame = 0;
            state->phase_state++;
            state->mode++;
            const uint8_t pick = state->phase_state & 1;
            shinki->pattern = m_EarlyPatterns[shinki->wave][pick];
            timed_out = state->phase_state >= 16;
        }
    } else if (state->mode == 1) {
        M_ChargeAndRun(frame);
    }
    if (!timed_out) {
        if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
            return;
        }
        Boss_AddBonus(fight, 10);
    }
    if (shinki->wave == 0) {
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 18400);
        state->mode = 1;
        shinki->pattern = SHINKI_RANDOM_KUNAI;
    } else {
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 14600);
    }
    shinki->wave++;
}

// The wings.

// Sweeps six lasers out of her into her wings, flashing the palette, then
// spreads 50 blue balls from the wings and shows them, flashing for eight
// frames. Reports the end, after which the lasers stop.
static bool M_WingPreparation(const SHINKI_FRAME *const frame)
{
    static const uint8_t angles[6] = { 0x50, 0x48, 0x40, 0x40, 0x38, 0x30 };
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_SHINKI *const shinki = &frame->fight->shinki;
    if (state->phase_frame == 16) {
        LASER_TEMPLATE laser = g_LaserPool->template;
        for (uint8_t i = 0; i < 6; i++) {
            laser.angle = angles[i];
            LaserPool_SetTemplate(&laser);
            LaserPool_AddManual(i);
        }
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        state->sprite = SHINKI_CAST;
        shinki->wing_frame = 0;
        shinki->wing_tone = 100;
    }
    if (state->phase_frame <= 16) {
        return false;
    }
    const bool odd = (frame->input->frame & 1) != 0;
    if (g_LaserPool->slots[2].angle < 0x80) {
        if (odd) {
            for (uint8_t i = 0; i < 6; i++) {
                const int8_t step = i < 3 ? 1 : -1;
                const uint8_t angle = g_LaserPool->slots[i].angle;
                LaserPool_SetAngle(i, (uint8_t)(angle + step));
            }
            M_SetTone(frame, shinki->wing_tone);
            shinki->wing_tone++;
        }
        return false;
    }
    if (shinki->wing_frame == 0) {
        BULLET_TEMPLATE bullet = g_BulletPool->template;
        bullet.spawn_type = SHINKI_CLOUD;
        bullet.pattern = SHINKI_BLUE;
        bullet.group = BULLET_SINGLE;
        bullet = M_Tune(&bullet);
        for (int i = 0; i < 50; i++) {
            bullet.origin.x = M_WingX(state);
            bullet.origin.y = M_WingY(state);
            bullet.angle = (uint8_t)(0x10 + Random_RingU16() % 0x60);
            bullet.speed = M_RandomSpeed(24, 64);
            M_Fire(frame, &bullet, false, false);
        }
        state->sprite = SHINKI_WINGS_WHITE;
        for (uint8_t i = 0; i < 6; i++) {
            LaserPool_Grow(i);
        }
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        EffectPool_StartShake(8);
    } else {
        M_SetTone(frame, odd ? 150 : 100);
        if (shinki->wing_frame >= 8) {
            M_SetTone(frame, 100);
            for (uint8_t i = 0; i < 6; i++) {
                LaserPool_Stop(i);
            }
            return true;
        }
    }
    shinki->wing_frame++;
    return false;
}

// Drops blue orbs from random points near the top every 8 frames and fires
// aimed 5-way spreads from random points of the wings every 24, from frame
// 129 on.
static void M_WingRain(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase_frame <= 128) {
        return;
    }
    if (state->phase_frame % 8 == 0) {
        BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
        orb->origin.x = (int16_t)(Random_RingU16() % (384 * 16));
        orb->origin.y = (int16_t)(32 * 16 + Random_RingU16() % (64 * 16));
        orb->angle = 0x40;
        orb->speed = M_RandomSpeed(3 * 16, 32);
        orb->sprite = SHINKI_ORB_BLUE;
        M_AddOrb(fight);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    if (state->phase_frame % 24 != 0) {
        return;
    }
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.origin.x = M_WingX(state);
    const uint16_t drop = Random_RingU16() % (64 * 16);
    bullet.origin.y = Math16_Wrap(state->current.y - drop);
    bullet.spawn_type = SHINKI_CLOUD;
    bullet.pattern = SHINKI_BLUE;
    bullet.group = BULLET_SPREAD_AIMED;
    bullet.spread = 5;
    bullet.spread_delta = M_Rank(frame, 0x10, 0x0c, 0x0a, 0x08);
    bullet.angle = 0;
    bullet.speed = 3 * 16;
    bullet = M_Tune(&bullet);
    M_Fire(frame, &bullet, false, false);
}

// Fires two 6-way spreads every 8 frames of a cycle of the rank's length,
// walls to the left and right, and a curve bullet right, down or left at
// the start of each cycle, from frame 128 on.
static void M_SpreadWalls(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const int16_t phase_frame = fight->state.phase_frame;
    if (phase_frame < 128) {
        return;
    }
    if (phase_frame == 128) {
        shinki->interval = M_Rank(frame, 128, 48, 32, 24);
    }
    const int16_t cycle = (int16_t)(phase_frame % shinki->interval);
    if ((cycle & 7) != 0) {
        return;
    }
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.pattern = SHINKI_OUTLINED_BLUE;
    bullet.spawn_type = SHINKI_CLOUD;
    bullet.group = BULLET_SPREAD;
    bullet.speed = M_RandomSpeed(3 * 16, 32);
    bullet.spread = 6;
    bullet.spread_delta = 8;
    bullet.angle = 0x68;
    M_Fire(frame, &bullet, false, false);
    bullet.angle = 0x18;
    M_Fire(frame, &bullet, false, false);
    if (cycle != 0) {
        return;
    }
    CURVE_BULLET_TEMPLATE *const curve = &fight->curve_bullets.template;
    curve->color = 11;
    curve->speed = 4 * 16;
    curve->angle = (uint8_t)(Random_RingU16() % 3 * 0x40);
    CurveBullets_Add(&fight->curve_bullets);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Shakes her for frames 160..191, then turns the wings purple and spreads
// 16 purple orbs from them. Reports the end at frame 200.
static bool M_TurnPurple(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 160) {
        return false;
    }
    if (state->phase_frame < 192) {
        const int16_t step = (state->phase_frame & 1) != 0 ? 32 : -32;
        state->current.y = Math16_Wrap(state->current.y + step);
    } else if (state->phase_frame == 192) {
        BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
        orb->sprite = SHINKI_ORB_PURPLE;
        for (int i = 0; i < 16; i++) {
            orb->origin.x = M_WingX(state);
            orb->origin.y = M_WingY(state);
            orb->angle = (uint8_t)(0x20 + Random_RingU16() % 0x40);
            orb->speed = M_RandomSpeed(2 * 16, 64);
            M_AddOrb(fight);
        }
        state->sprite = SHINKI_WINGS_PURPLE;
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        EffectPool_StartShake(8);
    }
    return state->phase_frame == 200;
}

// Fires an aimed purple orb at the rank's interval, and every 4 frames
// mirrored 3-way red spreads from both wing tips whose angle swings back
// and forth, from frame 129 on.
static void M_AimedOrbs(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const int16_t phase_frame = fight->state.phase_frame;
    if (phase_frame <= 128) {
        return;
    }
    if (phase_frame == 129) {
        shinki->interval = M_Rank(frame, 96, 32, 28, 24);
    }
    const int16_t cycle = (int16_t)(phase_frame % 0x80);
    if (phase_frame % shinki->interval == 0) {
        BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
        orb->angle = M_Aim(frame, orb->origin);
        orb->speed = 4 * 16;
        orb->sprite = SHINKI_ORB_PURPLE;
        M_AddOrb(fight);
    }
    if (phase_frame % 4 != 0) {
        return;
    }
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.origin.x = Math16_Wrap(bullet.origin.x - 128 * 16);
    bullet.group = BULLET_SPREAD;
    bullet.special_motion = BULLET_EXACT_LINEAR;
    bullet.spread = 3;
    bullet.spread_delta = 2;
    bullet.spawn_type = SHINKI_CLOUD;
    bullet.speed = 40;
    bullet.pattern = SHINKI_RED_VECTOR;
    if (cycle < 0x40) {
        bullet.angle = (uint8_t)(cycle * 3);
    } else {
        bullet.angle = (uint8_t)(0x40 - cycle * 3);
    }
    M_Fire(frame, &bullet, true, false);
    bullet.angle = (uint8_t)(0x80 - bullet.angle);
    bullet.origin.x = Math16_Wrap(bullet.origin.x + 256 * 16);
    M_Fire(frame, &bullet, true, false);
    BulletPool_SetTemplate(&bullet);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

// The Devil.

// Fires one spread from each of the four 64-pixel columns of the wings,
// right to left, from 96 pixels right of her.
static void M_FireColumns(
    const SHINKI_FRAME *const frame, BULLET_TEMPLATE *const bullet,
    const uint8_t angles[4])
{
    for (int i = 0; i < 4; i++) {
        bullet->angle = angles[i];
        M_Fire(frame, bullet, false, true);
        if (i < 3) {
            bullet->origin.x = Math16_Wrap(bullet->origin.x - 64 * 16);
        }
    }
}

// Spawns the four column lasers, right to left, once her HP falls to 5600
// or at frame 1800.
static void M_AddDevilLasers(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    LASER_TEMPLATE laser = g_LaserPool->template;
    laser.width = 6;
    laser.angle = 0x40;
    laser.color = 14;
    laser.origin.x = Math16_Wrap(laser.origin.x + 96 * 16);
    for (uint8_t slot = 0; slot < 4; slot++) {
        LaserPool_SetTemplate(&laser);
        LaserPool_AddManual(slot);
        laser.origin.x = Math16_Wrap(laser.origin.x - 64 * 16);
    }
    laser.origin.x = Math16_Wrap(laser.origin.x + 64 * 16);
    LaserPool_SetTemplate(&laser);
    fight->shinki.laser_delay++;
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
}

// Fires the red spreads every 4 frames from frame 192: first single
// bullets that open outwards, then 3-way spreads that swing, with pellets
// back up and aimed purple orbs at the rank's interval.
static void M_DevilSpreads(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const int16_t phase_frame = fight->state.phase_frame;
    if (phase_frame == 192) {
        shinki->spread_inner = 0x20;
        shinki->spread_outer = 0x00;
        shinki->interval = M_Rank(frame, 64, 40, 32, 28);
        shinki->spreads_full = false;
        shinki->spreads_back = false;
        shinki->wave = 0;
        shinki->laser_inner = 0x40;
        shinki->laser_outer = 0x40;
        shinki->lasers_back = false;
    }
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.spawn_type = SHINKI_CLOUD;
    bullet.pattern = SHINKI_RED_VECTOR;
    bullet.group = BULLET_SPREAD;
    if (shinki->spread_outer == 0x40 && !shinki->spreads_full) {
        shinki->spreads_full = true;
    }
    bullet.spread = shinki->spreads_full ? 3 : 1;
    bullet.spread_delta = 0x30;
    bullet.speed = 7 * 16;
    bullet.origin.x = Math16_Wrap(bullet.origin.x + 96 * 16);
    const uint8_t outer = shinki->spread_outer;
    const uint8_t inner = shinki->spread_inner;
    const uint8_t down[4] = {
        outer,
        inner,
        (uint8_t)(0x80 - inner),
        (uint8_t)(0x80 - outer),
    };
    M_FireColumns(frame, &bullet, down);
    if (!shinki->spreads_full) {
        shinki->spread_outer = (uint8_t)(outer + 4);
        shinki->spread_inner = (uint8_t)(inner + 2);
    } else {
        bullet.pattern = SHINKI_PELLET;
        bullet.spawn_type = BULLET_NO_DECELERATE;
        bullet.spread = 3;
        bullet.spread_delta = 0x30;
        bullet.origin.x = Math16_Wrap(bullet.origin.x + 3 * 64 * 16);
        const uint8_t up[4] = {
            (uint8_t)(0x80 + outer),
            (uint8_t)(0x80 + inner),
            (uint8_t)-inner,
            (uint8_t)-outer,
        };
        M_FireColumns(frame, &bullet, up);
        if (!shinki->spreads_back) {
            shinki->spread_outer = (uint8_t)(outer - 2);
            shinki->spread_inner = (uint8_t)(inner - 1);
            shinki->spreads_back = shinki->spread_outer == 0x30;
        } else {
            shinki->spread_outer = (uint8_t)(outer + 2);
            shinki->spread_inner = (uint8_t)(inner + 1);
            shinki->spreads_back = shinki->spread_outer != 0x40;
        }
    }
    BulletPool_SetTemplate(&bullet);
    if (shinki->spreads_full && phase_frame % shinki->interval == 0) {
        BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
        orb->origin.x = M_WingX(&fight->state);
        orb->origin.y = M_WingY(&fight->state);
        orb->angle = M_Aim(frame, orb->origin);
        orb->speed = 60;
        orb->sprite = SHINKI_ORB_PURPLE;
        M_AddOrb(fight);
    }
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Grows the lasers 64 frames after they spawn, waits for the outer spread
// to swing back to 0x30, then turns them every 8 frames between 0x38 and
// 0x41. Once her HP falls to 3800 or at frame 2500, the first turn
// shortens the orb interval.
static void M_DevilLasers(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const BOSS_STATE *const state = &fight->state;
    if (shinki->laser_delay == 0) {
        return;
    }
    if (shinki->laser_delay < 64) {
        shinki->laser_delay++;
        return;
    }
    if (shinki->laser_delay == 64) {
        for (uint8_t slot = 0; slot < 4; slot++) {
            LaserPool_Grow(slot);
        }
        shinki->laser_delay++;
        return;
    }
    if (shinki->wave == 0) {
        if (shinki->spread_outer == 0x30) {
            shinki->wave++;
        }
        return;
    }
    if (state->phase_frame % 8 != 0) {
        return;
    }
    LaserPool_SetAngle(0, shinki->laser_outer);
    LaserPool_SetAngle(1, shinki->laser_inner);
    LaserPool_SetAngle(2, (uint8_t)(0x80 - shinki->laser_inner));
    LaserPool_SetAngle(3, (uint8_t)(0x80 - shinki->laser_outer));
    if (!shinki->lasers_back) {
        shinki->laser_outer++;
        shinki->laser_inner--;
        shinki->lasers_back = shinki->laser_inner == 0x38;
    } else {
        shinki->laser_outer--;
        shinki->laser_inner++;
        shinki->lasers_back = shinki->laser_inner != 0x41;
    }
    if (state->hp > 3800 && state->phase_frame < 2500) {
        return;
    }
    const int16_t delay = shinki->laser_delay;
    shinki->laser_delay = Math16_Wrap(delay + 1);
    if (delay == 65) {
        shinki->interval = M_Rank(frame, 52, 20, 16, 12);
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
    }
}

static void M_Devil(const SHINKI_FRAME *const frame)
{
    const BOSS_STATE *const state = &frame->fight->state;
    if (state->phase_frame < 192) {
        return;
    }
    if ((state->hp <= 5600 || state->phase_frame >= 1800)
        && frame->fight->shinki.laser_delay == 0) {
        M_AddDevilLasers(frame);
    }
    if (state->phase_frame % 4 == 0) {
        M_DevilSpreads(frame);
    }
    M_DevilLasers(frame);
}

static void M_RunWingPattern(const SHINKI_FRAME *const frame)
{
    switch (frame->fight->shinki.pattern) {
    case SHINKI_WING_RAIN:
        M_WingRain(frame);
        break;
    case SHINKI_SPREAD_WALLS:
        M_SpreadWalls(frame);
        break;
    case SHINKI_AIMED_ORBS:
        M_AimedOrbs(frame);
        break;
    default:
        M_Devil(frame);
        break;
    }
}

// The final phase.

// Adds an orb 64 pixels out at the template's angle.
static void M_AddOrbAround(BOSS_FIGHT *const fight)
{
    BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
    orb->origin = M_Polar(fight->state.current, 64 * 16, orb->angle);
    M_AddOrb(fight);
}

// Fires a 12-way ring of pattern at angle, 2 pixels a frame.
static void M_FinalRing(
    const SHINKI_FRAME *const frame, const uint8_t angle, const uint8_t pattern)
{
    BULLET_TEMPLATE bullet = g_BulletPool->template;
    bullet.spawn_type = SHINKI_CLOUD;
    bullet.group = BULLET_RING;
    bullet.angle = angle;
    bullet.pattern = pattern;
    bullet.speed = 2 * 16;
    bullet.spread = 12;
    M_Fire(frame, &bullet, false, false);
}

// From frame 128, adds opposed orbs every 8 frames, turning 8 steps each
// time, at the speed that an earlier phase left. From frame 256 fires red
// 12-way rings in the first half of every 256 frames, and from 512 pellet
// rings in the second; from 720 flies every 128 frames.
static void M_FinalRings(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const int16_t phase_frame = fight->state.phase_frame;
    BOSS_ORB_TEMPLATE *const orb = &fight->orbs.template;
    if (phase_frame < 128) {
        return;
    }
    if (phase_frame == 128) {
        orb->angle = 0;
        shinki->red_angle = 0;
        shinki->pellet_angle = 0;
    }
    const bool volley = phase_frame % 8 == 0;
    if (volley) {
        orb->sprite = SHINKI_ORB_BLUE;
        M_AddOrbAround(fight);
        orb->angle = (uint8_t)(orb->angle + 0x80);
        M_AddOrbAround(fight);
        orb->angle = (uint8_t)(orb->angle - 0x78);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    const bool red = phase_frame % 256 < 128;
    if (volley && phase_frame >= 256 && red) {
        M_FinalRing(frame, shinki->red_angle, SHINKI_RED_VECTOR);
        shinki->red_angle = (uint8_t)(shinki->red_angle - 2);
    } else if (volley && phase_frame >= 512) {
        M_FinalRing(frame, shinki->pellet_angle, SHINKI_PELLET);
        shinki->pellet_angle = (uint8_t)(shinki->pellet_angle + 4);
    }
    if (phase_frame >= 720) {
        const int16_t fly = (int16_t)((phase_frame - 720) % 128 - 96);
        Boss_FlyRandom(fight, fly);
    }
}

// Floats up and down every fourth frame, a sixteenth of a pixel faster
// each time, turning at a pixel a frame.
static void M_Float(const SHINKI_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_SHINKI *const shinki = &frame->fight->shinki;
    if (frame->input->frame % 4 != 0) {
        return;
    }
    if (!shinki->float_up) {
        state->velocity.y = Math16_Wrap(state->velocity.y + 1);
        shinki->float_up = state->velocity.y >= 16;
    } else {
        state->velocity.y = Math16_Wrap(state->velocity.y - 1);
        shinki->float_up = state->velocity.y > -16;
    }
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
}

// Brightens color 0's blue up to 0x80, a step every 16 frames.
static void M_TurnBlue(const SHINKI_FRAME *const frame)
{
    const uint8_t *const color = g_Palette->colors[0];
    if (color[2] >= 0x80) {
        return;
    }
    if (frame->input->frame % 16 == 0) {
        Palette_SetColor(0, color[0], color[1], (uint8_t)(color[2] + 1));
    }
    frame->out->palette_changed = true;
}

// Darkens color 0's blue a step every 8 frames; once it is gone and red is
// set, brightens red up to 0x80, a step every 16 frames.
static void M_TurnRed(const SHINKI_FRAME *const frame, const bool red)
{
    const uint8_t *const color = g_Palette->colors[0];
    if (color[2] > 0) {
        if (frame->input->frame % 8 == 0) {
            Palette_SetColor(0, color[0], color[1], (uint8_t)(color[2] - 1));
        }
        frame->out->palette_changed = true;
    } else if (red && color[0] < 0x80) {
        if (frame->input->frame % 16 == 0) {
            Palette_SetColor(0, (uint8_t)(color[0] + 1), color[1], color[2]);
        }
        frame->out->palette_changed = true;
    }
}

// Runs the wing rain and spread walls; a hit or frame 3000 ends each.
static void M_UpdateWings(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_SHINKI *const shinki = &fight->shinki;
    M_TurnBlue(frame);
    M_Float(frame);
    M_RunWingPattern(frame);
    if (state->phase_frame < SHINKI_WING_TIMEOUT) {
        if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
            return;
        }
        Boss_AddBonus(fight, 25);
    }
    if (shinki->wave == 0) {
        Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 11600);
        shinki->pattern = SHINKI_SPREAD_WALLS;
        shinki->wave++;
    } else {
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 8600);
    }
}

// Runs the aimed orbs and the Devil; a hit or frame 3000 ends each, and a
// bomb takes 1 HP a frame instead of the damage.
static void M_UpdateLateWings(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_SHINKI *const shinki = &fight->shinki;
    M_TurnRed(frame, true);
    M_Float(frame);
    M_RunWingPattern(frame);
    if (state->phase_frame < SHINKI_WING_TIMEOUT) {
        bool done = Boss_Hit(fight, frame->input, frame->player_hit);
        if (frame->input->bomb != nullptr) {
            state->hp = Math16_Wrap(state->hp + state->damage - 1);
            done = false;
        }
        if (!done) {
            return;
        }
        Boss_AddBonus(fight, 25);
    }
    if (shinki->wave == 0) {
        Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 2800);
        shinki->pattern = SHINKI_DEVIL;
        shinki->wave++;
        return;
    }
    Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 0);
    EffectPool_StartShake(16);
    for (uint8_t slot = 0; slot < 4; slot++) {
        LaserPool_Stop(slot);
    }
}

// Fills her HP, invincible, for 192 frames.
static void M_UpdateHpFill(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->hp = SHINKI_HP;
        state->end_hp = 20600;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.radius = 64 * 16;
        gather.angle_delta = 2;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
        state->sprite = SHINKI_STILL;
        state->velocity.y = 0;
        fight->sprite_left = SHINKI_LEFT;
        fight->sprite_right = SHINKI_RIGHT;
        fight->sprite_stay = SHINKI_STILL;
    }
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    if (state->phase_frame < 128 + 64) {
        return;
    }
    state->phase_frame = 0;
    state->phase++;
    Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    Boss_SetBombingBackground(BOSS_BACKGROUND_SHINKI);
}

// Shows the entrance masks for 64 frames, turning color 0 black halfway.
static void M_UpdateEntrance(const SHINKI_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    if (state->phase_frame == 4 * 8) {
        Palette_SetColor(0, 0, 0, 0);
        frame->out->palette_changed = true;
    }
    if (state->phase_frame < 4 * 16) {
        return;
    }
    state->phase++;
    state->mode = 1;
    state->phase_frame = 0;
    fight->shinki.pattern = SHINKI_CURVED_RINGS;
    fight->shinki.wave = 0;
}

static void M_UpdatePhase(
    const SHINKI_FRAME *const frame, MATH16_VECTOR *const homing,
    uint8_t *const slowdown)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_SHINKI *const shinki = &fight->shinki;
    const BOSS_INPUT *const input = frame->input;
    bool *const player_hit = frame->player_hit;
    switch (state->phase) {
    case BOSS_PHASE_HP_FILL:
        M_UpdateHpFill(frame);
        break;
    case BOSS_PHASE_ENTRANCE:
        M_UpdateEntrance(frame);
        break;
    case SHINKI_PHASE_EARLY_1:
    case SHINKI_PHASE_EARLY_2:
        M_UpdateEarly(frame);
        break;
    case SHINKI_PHASE_APPROACH:
        Boss_Hit(fight, input, player_hit);
        if (Boss_FlyTowards(fight, (MATH16_VECTOR) { 192 * 16, 80 * 16 })) {
            state->phase++;
            state->phase_frame = 0;
        }
        break;
    case SHINKI_PHASE_WING_PREPARATION:
        Boss_Hit(fight, input, player_hit);
        if (M_WingPreparation(frame)) {
            state->phase++;
            state->phase_frame = 0;
            state->velocity.y = 0;
            shinki->orbs_drawn = true;
            fight->hit_radius.x = m_WingRadii[g_Session->character];
            shinki->pattern = SHINKI_WING_RAIN;
            shinki->wave = 0;
        }
        break;
    case SHINKI_PHASE_WING_RAIN:
    case SHINKI_PHASE_SPREAD_WALLS:
        M_UpdateWings(frame);
        break;
    case SHINKI_PHASE_PURPLE:
        M_TurnRed(frame, false);
        Boss_Hit(fight, input, player_hit);
        if (M_TurnPurple(frame)) {
            state->phase++;
            state->phase_frame = 0;
            shinki->pattern = SHINKI_AIMED_ORBS;
            shinki->wave = 0;
        }
        break;
    case SHINKI_PHASE_AIMED_ORBS:
    case SHINKI_PHASE_DEVIL:
        M_UpdateLateWings(frame);
        break;
    case SHINKI_PHASE_FLASH:
        Boss_Hit(fight, input, player_hit);
        M_SetTone(frame, state->phase_frame % 2 == 0 ? 150 : 100);
        if (state->phase_frame > 16) {
            const uint8_t green = g_Palette->colors[0][1];
            state->phase++;
            state->sprite = SHINKI_STILL;
            fight->hit_radius.x = 24 * 16;
            Palette_SetColor(0, 0x60, green, 0);
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
        }
        break;
    case SHINKI_PHASE_FINAL:
        M_FinalRings(frame);
        if (state->phase_frame < SHINKI_WING_TIMEOUT) {
            if (!Boss_Hit(fight, input, player_hit)) {
                break;
            }
            state->phase_state = 1;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        state->phase_frame = 0;
        state->phase = BOSS_PHASE_EXPLODE_SMALL;
        break;
    default:
        Boss_UpdateDefeat(fight, input, 65, homing, slowdown, frame->out);
        break;
    }
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    memset(&fight->shinki, 0, sizeof(fight->shinki));
    memset(fight->customs, 0, sizeof(fight->customs));
    fight->shinki.particle_count = SHINKI_PARTICLES_UNSET;
    fight->state.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = SHINKI_STILL;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(input->rank <= 3);
    BOSS_STATE *const state = &fight->state;
    const SHINKI_FRAME frame = { fight, input, player_hit, out };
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
    fight->orbs.template.origin = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    M_UpdatePhase(&frame, homing, slowdown);
    M_UpdateOrbs(&frame);
    CurveBullets_Update(
        &fight->curve_bullets, input->player, input->frame, player_hit);
    Hud_UpdateHp(state->hp, SHINKI_HP);
    return OK;
}

// The background.

// Draws a particle's 16 by 16 cel as a one-bit pattern in color.
static RESULT M_DrawParticle(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const uint8_t color)
{
    const BFNT_PATTERN_IMAGE *const image = &patterns[pattern];
    FAIL_IF(
        image->bank == nullptr || image->bank->bytes == nullptr
            || image->image >= image->bank->count || image->bank->width != 16
            || image->bank->height != 16,
        "Invalid Shinki particle pattern %u", pattern);
    uint8_t bytes[160] = {};
    memcpy(bytes, image->bank->bytes + image->image * sizeof(bytes), 32);
    const BFNT_PATTERN_BANK mono = {
        .width = 16,
        .height = 16,
        .count = 1,
        .bytes = bytes,
    };
    Draw_PackedPatternMask(&mono, 0, left, top, 0, color, true);
    return OK;
}

// Moves the active particles and draws those inside the playfield, aging
// them; the others return to their origin at age 0.
static RESULT M_DrawParticles(
    BOSS_SHINKI *const shinki, const BFNT_PATTERN_IMAGE patterns[256],
    const uint8_t color)
{
    for (size_t i = 0; i < 64; i++) {
        BOSS_PARTICLE *const particle = &shinki->particles[i];
        if (particle->position.x == SHINKI_INACTIVE) {
            continue;
        }
        particle->position.x =
            Math16_Wrap(particle->position.x + particle->velocity.x);
        particle->position.y =
            Math16_Wrap(particle->position.y + particle->velocity.y);
        int16_t pattern = particle->sprite;
        if (pattern == 0) {
            pattern = (int16_t)(particle->age / 8);
            if (pattern >= 4) {
                pattern = 3;
            }
            pattern += SHINKI_PARTICLE;
        }
        const int16_t left =
            Math16_Wrap(32 + Math16_ToPixel(particle->position.x) - 8);
        const int16_t top =
            Math16_Wrap(16 + Math16_ToPixel(particle->position.y) - 8);
        if (left <= 16 || left >= 416 || top <= 0 || top >= 384) {
            particle->position = particle->origin;
            particle->age = 0;
            continue;
        }
        MUST(M_DrawParticle(patterns, (uint16_t)pattern, left, top, color));
        particle->age = Math16_Wrap(particle->age + 1);
    }
    return OK;
}

static void M_DrawLine(
    const BOSS_LINE_SET *const set, const size_t line, const uint8_t color)
{
    const MATH16_VECTOR center = set->centers[line];
    const int16_t radius = set->radii[line];
    const uint8_t angle = set->angles[line];
    const MATH16_VECTOR from = M_Polar(center, radius, angle);
    const MATH16_VECTOR to = M_Polar(center, radius, (uint8_t)(angle + 0x80));
    const MATH16_VECTOR screen_from = {
        Math16_Wrap(32 + Math16_ToPixel(from.x)),
        Math16_Wrap(16 + Math16_ToPixel(from.y)),
    };
    const MATH16_VECTOR screen_to = {
        Math16_Wrap(32 + Math16_ToPixel(to.x)),
        Math16_Wrap(16 + Math16_ToPixel(to.y)),
    };
    Draw_Line(&m_Playfield, screen_from, screen_to, color);
}

// Draws the particles in color 8, then of each line set its lines 18 and
// 12 in color 8, 6 in color 9 and the newest in white.
static RESULT M_DrawParticlesAndLines(
    BOSS_SHINKI *const shinki, const BFNT_PATTERN_IMAGE patterns[256])
{
    MUST(M_DrawParticles(shinki, patterns, 8));
    const BOSS_LINE_SET *const sets = shinki->line_sets;
    M_DrawLine(&sets[0], 18, 8);
    M_DrawLine(&sets[0], 12, 8);
    M_DrawLine(&sets[1], 18, 8);
    M_DrawLine(&sets[1], 12, 8);
    M_DrawLine(&sets[0], 6, 9);
    M_DrawLine(&sets[1], 6, 9);
    M_DrawLine(&sets[0], 0, 15);
    M_DrawLine(&sets[1], 0, 15);
    return OK;
}

// Moves lines 0..17 of a set to 1..18.
static void M_ShiftLines(BOSS_LINE_SET *const set)
{
    for (size_t i = 18; i > 0; i--) {
        set->centers[i] = set->centers[i - 1];
        set->angles[i] = set->angles[i - 1];
        set->radii[i] = set->radii[i - 1];
    }
}

// Sets up the corridor once: both line sets at the center, and every
// particle inactive. Then starts a particle from the center every fourth
// frame, at a random angle and 2 to 6 pixels a frame, and in phase 3 spins
// the newest lines, turning every second zoom-out.
static void M_UpdateCorridor(BOSS_FIGHT *const fight)
{
    BOSS_SHINKI *const shinki = &fight->shinki;
    const MATH16_VECTOR center = { 192 * 16, 184 * 16 };
    if (shinki->particle_count == SHINKI_PARTICLES_UNSET) {
        uint8_t angle = 0x40;
        for (size_t i = 0; i < 2; i++) {
            BOSS_LINE_SET *const set = &shinki->line_sets[i];
            for (size_t line = 0; line < 20; line++) {
                set->centers[line] = center;
                set->radii[line] = 16;
                set->angles[line] = angle;
            }
            angle = (uint8_t)(angle - 0x80);
        }
        for (size_t i = 0; i < 64; i++) {
            shinki->particles[i].position.x = SHINKI_INACTIVE;
            shinki->particles[i].sprite = 0;
        }
        shinki->particle_count = 0;
    }
    if (shinki->particle_count < 64 && fight->state.phase_frame % 4 == 0) {
        BOSS_PARTICLE *const particle =
            &shinki->particles[shinki->particle_count];
        particle->position = center;
        particle->origin = center;
        particle->angle = (uint8_t)Random_RingU16();
        particle->age = 0;
        const int16_t speed = (int16_t)(32 + (Random_RingU16() & 63));
        particle->velocity = Math16_ToVector(speed, particle->angle);
        shinki->particle_count++;
    }
    if (fight->state.phase == SHINKI_PHASE_EARLY_2) {
        const int8_t spin = shinki->zoom_outs % 4 < 2 ? 2 : -2;
        shinki->line_sets[0].angles[0] += (uint8_t)spin;
        shinki->line_sets[1].angles[0] += (uint8_t)spin;
    }
}

// The corridor: lines that zoom out from the center and particles that
// fly out of it.
static RESULT M_DrawCorridor(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256])
{
    BOSS_SHINKI *const shinki = &fight->shinki;
    M_UpdateCorridor(fight);
    for (size_t i = 0; i < 2; i++) {
        BOSS_LINE_SET *const set = &shinki->line_sets[i];
        M_ShiftLines(set);
        set->radii[0] = Math16_Wrap(set->radii[0] + 4 * 16);
        const int16_t length = (int16_t)(set->radii[0] * 3 / 4);
        const uint8_t angle = (uint8_t)(set->angles[0] - 0x40);
        set->centers[0] =
            M_Polar((MATH16_VECTOR) { 192 * 16, 184 * 16 }, length, angle);
        if (set->radii[0] >= 224 * 16) {
            shinki->zoom_outs++;
            set->radii[0] = 0;
        }
    }
    return M_DrawParticlesAndLines(shinki, patterns);
}

// Moves the newest line of both sets by their velocity, shrinks it to 96
// pixels and sways it 64 pixels sideways in mirrored directions, turning
// it. While falling, the velocity drops a sixteenth of a pixel every
// fourth frame down to -14 pixels; otherwise it rises on odd frames up to
// 14.
static void M_SwayLines(
    BOSS_SHINKI *const shinki, const bool falling, const uint16_t frame)
{
    int16_t delta = 4;
    for (size_t i = 0; i < 2; i++) {
        BOSS_LINE_SET *const set = &shinki->line_sets[i];
        M_ShiftLines(set);
        set->centers[0].y = Math16_Wrap(set->centers[0].y + set->velocity_y);
        if (falling) {
            if (set->velocity_y > -14 * 16 && frame % 4 == 0) {
                set->velocity_y--;
            }
        } else if (set->velocity_y < 14 * 16) {
            set->velocity_y = (int16_t)(set->velocity_y + frame % 2);
        }
        if (set->radii[0] > 96 * 16) {
            set->radii[0] = (int16_t)(set->radii[0] - 2);
        }
        if (shinki->line_frame % 512 < 256) {
            set->centers[0].x = Math16_Wrap(set->centers[0].x + delta);
        } else {
            set->centers[0].x = Math16_Wrap(set->centers[0].x - delta);
        }
        set->angles[0] = (uint8_t)(set->angles[0] + delta / 2);
        delta = (int16_t)-delta;
    }
    shinki->line_frame++;
}

// Moves every line of both sets down by delta.
static void M_PushLines(BOSS_SHINKI *const shinki, const int16_t delta)
{
    for (size_t i = 0; i < 2; i++) {
        for (size_t line = 0; line < 19; line++) {
            MATH16_VECTOR *const center = &shinki->line_sets[i].centers[line];
            center->y = Math16_Wrap(center->y + delta);
        }
    }
}

// The wings' first background: lines at both sides of her that rise to Y
// 80 and stack there, and particles that fall from random points.
static RESULT M_DrawFalling(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame)
{
    BOSS_SHINKI *const shinki = &fight->shinki;
    if (!shinki->lines_started) {
        int16_t x = 64 * 16;
        for (size_t i = 0; i < 2; i++) {
            BOSS_LINE_SET *const set = &shinki->line_sets[i];
            for (size_t line = 0; line < 19; line++) {
                set->centers[line] = (MATH16_VECTOR) { x, (184 + 32) * 16 };
                set->radii[line] = 256 * 16;
                set->angles[line] = 0x40;
            }
            set->velocity_y = 0;
            x = (int16_t)(x + 256 * 16);
        }
        for (size_t i = 0; i < 64; i++) {
            BOSS_PARTICLE *const particle = &shinki->particles[i];
            particle->position.x = (int16_t)(Random_RingU16() % (384 * 16));
            particle->position.y = (int16_t)(Random_RingU16() % (384 * 16));
            particle->origin.x = particle->position.x;
            particle->origin.y = -16;
            particle->velocity = (MATH16_VECTOR) {};
            particle->sprite =
                (uint8_t)(SHINKI_PARTICLE + (Random_RingU16() & 3));
        }
        shinki->lines_started = true;
    } else {
        for (size_t i = 0; i < 64; i++) {
            BOSS_PARTICLE *const particle = &shinki->particles[i];
            if (particle->velocity.y < 10 * 16) {
                particle->velocity.y =
                    (int16_t)(particle->velocity.y + frame % 2);
            }
        }
    }
    M_SwayLines(shinki, true, frame);
    const int16_t y = shinki->line_sets[0].centers[0].y;
    if (y < 80 * 16) {
        M_PushLines(shinki, (int16_t)(80 * 16 - y));
    }
    return M_DrawParticlesAndLines(shinki, patterns);
}

// The later wings' background: the lines fall back between Y 80 and 304,
// and the particles rise, restarting at the bottom once the first one
// does.
static RESULT M_DrawRising(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame)
{
    BOSS_SHINKI *const shinki = &fight->shinki;
    if (!shinki->particles_rising && shinki->particles[0].velocity.y < 0) {
        for (size_t i = 0; i < 64; i++) {
            shinki->particles[i].origin.y = (368 + 1) * 16;
        }
        shinki->particles_rising = true;
    }
    for (size_t i = 0; i < 64; i++) {
        BOSS_PARTICLE *const particle = &shinki->particles[i];
        if (particle->velocity.y > -10 * 16) {
            particle->velocity.y = (int16_t)(particle->velocity.y - frame % 2);
        }
    }
    M_SwayLines(shinki, false, frame);
    const int16_t y = shinki->line_sets[0].centers[0].y;
    if (y < 80 * 16) {
        M_PushLines(shinki, (int16_t)(80 * 16 - y));
    } else if (y > (368 - 64) * 16) {
        M_PushLines(shinki, (int16_t)((368 - 64) * 16 - y));
    }
    return M_DrawParticlesAndLines(shinki, patterns);
}

// The final background: the second backdrop at the bottom, black above,
// and smoke particles in color 6 that rise from its top edge and fade.
static RESULT M_DrawSmoke(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256])
{
    BOSS_SHINKI *const shinki = &fight->shinki;
    Boss_DrawSecondBackdrop(32, 384 - 128);
    Draw_BackdropRows(16, 240, 0);
    if (!shinki->smoke_started) {
        for (size_t i = 0; i < 64; i++) {
            shinki->particles[i].origin.y = (384 - 128 - 16) * 16;
            shinki->particles[i].velocity.y = -16;
        }
        shinki->smoke_started = true;
    }
    for (size_t i = 0; i < 64; i++) {
        BOSS_PARTICLE *const particle = &shinki->particles[i];
        int cel = 3 - particle->position.y / (64 * 16);
        if (cel < 0) {
            cel = 0;
        }
        particle->sprite = (uint8_t)(SHINKI_PARTICLE + cel);
    }
    return M_DrawParticles(shinki, patterns, 6);
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, BOSS_TILES *const tiles)
{
    *tiles = BOSS_TILES_NONE;
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == BOSS_PHASE_HP_FILL) {
        Boss_DrawBackdrop(32, 120, 1);
        return OK;
    }
    if (state->phase == BOSS_PHASE_ENTRANCE) {
        const uint8_t cel = (uint8_t)(state->phase_frame / 4);
        if (cel < 8) {
            Boss_DrawBackdrop(32, 120, 1);
        } else {
            Draw_BackdropRows(16, 368, 0);
        }
        return Boss_DrawEntranceMask(cel, 15);
    }
    if (state->phase < SHINKI_PHASE_APPROACH) {
        Draw_BackdropRows(16, 368, 0);
        return M_DrawCorridor(fight, patterns);
    }
    if (state->phase < SHINKI_PHASE_PURPLE) {
        Draw_BackdropRows(16, 368, 0);
        return M_DrawFalling(fight, patterns, frame);
    }
    if (state->phase < SHINKI_PHASE_FINAL) {
        Draw_BackdropRows(16, 368, 0);
        return M_DrawRising(fight, patterns, frame);
    }
    return M_DrawSmoke(fight, patterns);
}

// The foreground.

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    int16_t left = Math16_ToPixel(state->current.x);
    int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    } else if (state->sprite < SHINKI_WINGS_WHITE) {
        const BOSS_PATTERN kind =
            state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE;
        MUST(Boss_DrawPattern(patterns, state->sprite, left, top, kind));
        state->damage = 0;
    } else {
        left = Math16_Wrap(left - (256 - 64) / 2);
        top = Math16_Wrap(top - 16);
        const uint16_t first = state->sprite + (state->damage != 0 ? 4 : 0);
        for (uint16_t i = 0; i < 4; i++) {
            const int16_t part = Math16_Wrap(left + i * 64);
            MUST(Boss_DrawPattern(
                patterns, first + i, part, top, BOSS_PATTERN_NORMAL));
        }
        state->damage = 0;
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

// Draws the orbs, their clouds as white discs, then the curve bullets.
static RESULT M_DrawCustom(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const int16_t color)
{
    if (!fight->shinki.orbs_drawn) {
        return OK;
    }
    for (size_t i = 0; i < 63; i++) {
        const BOSS_ORB *const orb = &fight->orbs.orbs[i];
        if (orb->flag == 0) {
            continue;
        }
        const int16_t x = Math16_ToPixel(orb->current.x);
        const int16_t y = Math16_ToPixel(orb->current.y);
        if (orb->flag == 1) {
            const MATH16_VECTOR center = {
                Math16_Wrap(x + 32),
                Math16_Wrap(y + 16),
            };
            const uint16_t radius = (uint16_t)(orb->cloud_radius / 16);
            Draw_CircleFill(center, radius, 15);
            continue;
        }
        if (y < 0) {
            continue;
        }
        const int16_t pattern = orb->sprite;
        FAIL_IF(pattern < 0 || pattern >= 256, "Unowned orb %d", pattern);
        const BFNT_PATTERN_IMAGE image = patterns[pattern];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Unregistered orb pattern %d", pattern);
        const int16_t left = Math16_Wrap(x + 32 - 16);
        Draw_PackedTinyPattern(image.bank, image.image, left, y, 32);
    }
    CurveBullets_Draw(&fight->curve_bullets);
    return OK;
}

// Fills the rows above and below the backdrop in color.
static void M_FillBackdrop(const uint8_t color)
{
    Draw_BackdropRows(16, 104, color);
    Draw_BackdropRows(312, 72, color);
}

const BOSS_OPPONENT g_BossShinki = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
    .draw_custom = M_DrawCustom,
};
