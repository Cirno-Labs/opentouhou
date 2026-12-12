#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"
#include "th05/score.h"
#include "th05/shot_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

// Alice, the Stage 3 boss: four waves of charged patterns between random
// flights while her two puppets fly and fire on their own, the first three
// waves each followed by the puppets' beam, then the puppets' rings under
// her final spread. Keeps the original's quirks: the damage that she takes
// before her first wave and between waves carries into the next one, which
// then ends on its first hit test, with its bonus; every puppet that falls
// costs her 300 HP; and when she falls, her puppets skip their explosion
// and fly back in from the top while she explodes small, costing her 300 HP
// each once more.

enum {
    ALICE_HP = 9600,
    ALICE_PHASE_OPENING = 2,
    ALICE_PHASE_WAVE_1 = 3,
    ALICE_PHASE_BEAM_APPROACH_1 = 4,
    ALICE_PHASE_BEAM_1 = 5,
    ALICE_PHASE_WAVE_2 = 6,
    ALICE_PHASE_BEAM_APPROACH_2 = 7,
    ALICE_PHASE_BEAM_2 = 8,
    ALICE_PHASE_WAVE_3 = 9,
    ALICE_PHASE_BEAM_APPROACH_3 = 10,
    ALICE_PHASE_BEAM_3 = 11,
    ALICE_PHASE_WAVE_4 = 12,
    ALICE_PHASE_RINGS_APPROACH = 13,
    ALICE_PHASE_FINAL_SPREAD = 14,
    ALICE_STAY = 180,
    ALICE_FIRE = 182,
    ALICE_CHARGE = 184,
    ALICE_RIGHT = 186,
    ALICE_LEFT = 188,
    ALICE_BLUE = 44,
    ALICE_RED = 48,
    PUPPET_HP = 500,
    PUPPET_IDLE = 190,
    PUPPET_MOVE = 192,
    PUPPET_FIRE = 194,
    PUPPET_EXPLOSION = 4,
};

// The beam's phases, as the puppets draw them.
typedef enum {
    ALICE_BEAM_NONE,
    ALICE_BEAM_CIRCLES,
    ALICE_BEAM_CONTRACTING,
    ALICE_BEAM_SPRITES,
} ALICE_BEAM;

typedef enum {
    ALICE_OPENING,
    ALICE_RING_STACK,
    ALICE_SPREAD_STACK,
    ALICE_PAIRED_STACKS,
    ALICE_LASER_FAN,
    ALICE_ROTATING_RING,
} ALICE_PATTERN;

typedef enum {
    PUPPET_INITIAL,
    PUPPET_SPREAD,
    PUPPET_AIMED_BURSTS,
    PUPPET_RING_BURSTS,
    PUPPET_HOLD,
    PUPPET_RINGS,
    PUPPET_RECOVER,
} PUPPET_PATTERN;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
} ALICE_FRAME;

// The three patterns that each wave picks from.
static const uint8_t m_Waves[4][3] = {
    { ALICE_OPENING, ALICE_RING_STACK, ALICE_SPREAD_STACK },
    { ALICE_RING_STACK, ALICE_SPREAD_STACK, ALICE_PAIRED_STACKS },
    { ALICE_SPREAD_STACK, ALICE_LASER_FAN, ALICE_PAIRED_STACKS },
    { ALICE_LASER_FAN, ALICE_PAIRED_STACKS, ALICE_ROTATING_RING },
};

// The patterns that a puppet picks after one ends.
static const uint8_t m_PuppetPatterns[4] = {
    PUPPET_INITIAL,
    PUPPET_SPREAD,
    PUPPET_AIMED_BURSTS,
    PUPPET_RING_BURSTS,
};

static const CLIP m_Playfield = { 32, 16, 415, 383 };

static void M_Fire(
    const ALICE_FRAME *const frame, const BULLET_TEMPLATE *const template)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(frame->input->player, false, false, frame->player_hit);
}

static BULLET_TEMPLATE M_Tune(const BULLET_TEMPLATE *const template)
{
    BulletPool_SetTemplate(template);
    BulletPool_TuneTemplate();
    return g_BulletPool->template;
}

// Gathers the charge from frame 40 until frame 64.
static void M_Gather(BOSS_STATE *const state)
{
    const uint16_t frame = (uint16_t)(state->phase_frame - 40);
    BulletPool_AddGatherStack(frame, 9, 8);
    state->sprite = ALICE_CHARGE;
    if (state->phase_frame == 40) {
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
    }
}

// Returns to the random flight on frame 96.
static void M_Finish(BOSS_STATE *const state)
{
    if (state->phase_frame == 96) {
        state->phase_frame = 0;
        state->mode = 0;
    }
}

// 32 bullets of random speeds around her, blue and pellets in turn.
static void M_Opening(const ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (state->phase_frame < 64) {
        M_Gather(state);
        return;
    }
    if (state->phase_frame != 64) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_FORWARDS;
    template.group = BULLET_RANDOM_SPEED;
    template.spread = 2;
    template = M_Tune(&template);
    for (int i = 0; i < 32; i++) {
        template.pattern = (i & 1) != 0 ? ALICE_BLUE : 0;
        template.speed = (uint8_t)((Random_RingU16() & 0x3f) + 12);
        const uint16_t x = Random_RingU16() % 768;
        template.origin.x = Math16_Wrap(x + state->current.x - 384);
        const uint16_t y = Random_RingU16() % 768;
        template.origin.y = Math16_Wrap(y + state->current.y - 512);
        M_Fire(frame, &template);
    }
    state->sprite = ALICE_FIRE;
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

// One aimed volley of stacks on frame 64.
static void M_Stack(
    const ALICE_FRAME *const frame, const BULLET_TEMPLATE *const volley)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (state->phase_frame < 64) {
        M_Gather(state);
        return;
    }
    if (state->phase_frame == 64) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.group = volley->group;
        template.pattern = volley->pattern;
        template.spread = volley->spread;
        template.spread_delta = volley->spread_delta;
        template.stack = volley->stack;
        template.stack_delta = volley->stack_delta;
        template.speed = 24;
        template.angle = 0;
        template = M_Tune(&template);
        M_Fire(frame, &template);
        state->sprite = ALICE_STAY;
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        return;
    }
    M_Finish(state);
}

// Three aimed lasers 16 apart and 20 blue bullets of random speeds.
static void M_LaserFan(const ALICE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    if (state->phase_frame < 64) {
        M_Gather(state);
        return;
    }
    if (state->phase_frame != 64) {
        M_Finish(state);
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    LASER_TEMPLATE laser = g_LaserPool->template;
    const MATH16_VECTOR player = frame->input->player;
    laser.color = 6;
    laser.width = 8;
    laser.origin = template.origin;
    laser.active_age = 40;
    laser.speed = 5 * 16;
    laser.angle = Math16_AngleAbs32(
        Math16_Wrap(player.y - laser.origin.y),
        Math16_Wrap(player.x - laser.origin.x));
    LaserPool_SetTemplate(&laser);
    LaserPool_Add();
    laser.angle = (uint8_t)(laser.angle + 16);
    LaserPool_SetTemplate(&laser);
    LaserPool_Add();
    laser.angle = (uint8_t)(laser.angle - 32);
    LaserPool_SetTemplate(&laser);
    LaserPool_Add();
    template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
    template.group = BULLET_RANDOM_SPEED;
    template.pattern = ALICE_BLUE;
    template.spread = 20;
    template.spread_delta = 8;
    template.speed = 24;
    template.angle = 0;
    template = M_Tune(&template);
    M_Fire(frame, &template);
    state->sprite = ALICE_STAY;
}

// Two aimed stacks every fourth frame, mirrored and turning by 5.
static void M_PairedStacks(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 64) {
        M_Gather(state);
        fight->alice.charge_angle = 8;
        return;
    }
    if (state->phase_frame % 4 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.group = BULLET_STACK_AIMED;
        template.pattern = ALICE_BLUE;
        template.stack = 8;
        template.stack_delta = 7;
        template.speed = 24;
        template = M_Tune(&template);
        template.angle = fight->alice.charge_angle;
        M_Fire(frame, &template);
        template.angle = (uint8_t)-template.angle;
        M_Fire(frame, &template);
        fight->alice.charge_angle += 5;
        state->sprite = ALICE_STAY;
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    M_Finish(state);
}

// A ring of 20 red bullets every fourth frame, turning by 2.
static void M_RotatingRing(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 64) {
        M_Gather(state);
        fight->alice.charge_angle = 0;
        return;
    }
    if (state->phase_frame % 4 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.group = BULLET_RING;
        template.pattern = ALICE_RED;
        template.spread = 20;
        template.spread_delta = 7;
        template.speed = 40;
        template = M_Tune(&template);
        template.angle = fight->alice.charge_angle;
        M_Fire(frame, &template);
        fight->alice.charge_angle += 2;
        state->sprite = ALICE_STAY;
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    M_Finish(state);
}

static void M_RunPattern(const ALICE_FRAME *const frame)
{
    static const BULLET_TEMPLATE ring_stack = {
        .group = BULLET_RING_STACK_AIMED,
        .pattern = ALICE_RED,
        .spread = 28,
        .spread_delta = 8,
        .stack = 4,
        .stack_delta = 8,
    };
    static const BULLET_TEMPLATE spread_stack = {
        .group = BULLET_SPREAD_STACK_AIMED,
        .pattern = ALICE_BLUE,
        .spread = 7,
        .spread_delta = 8,
        .stack = 5,
        .stack_delta = 7,
    };
    switch (frame->fight->alice.pattern) {
    case ALICE_OPENING:
        M_Opening(frame);
        M_Finish(&frame->fight->state);
        break;
    case ALICE_RING_STACK:
        M_Stack(frame, &ring_stack);
        break;
    case ALICE_SPREAD_STACK:
        M_Stack(frame, &spread_stack);
        break;
    case ALICE_PAIRED_STACKS:
        M_PairedStacks(frame);
        break;
    case ALICE_LASER_FAN:
        M_LaserFan(frame);
        break;
    default:
        M_RotatingRing(frame);
        break;
    }
}

// A downward spread of 13 red bullets every 32 frames.
static void M_FinalSpread(const ALICE_FRAME *const frame)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_NO_DECELERATE;
    template.group = BULLET_SPREAD;
    template.angle = 0x40;
    template.pattern = 84;
    BulletPool_SetTemplate(&template);
    if (frame->fight->state.phase_frame % 32 != 0) {
        return;
    }
    template.speed = 32;
    template.spread = 13;
    template.spread_delta = 10;
    template = M_Tune(&template);
    M_Fire(frame, &template);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Fires one puppet volley of pellets from the puppet.
static void M_FirePuppet(
    const ALICE_FRAME *const frame, const BOSS_PUPPET *const puppet,
    const uint8_t group, const uint8_t speed, const uint8_t spread,
    const uint8_t spread_delta)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.pattern = 0;
    template.origin = puppet->current;
    template.spawn_type = BULLET_NO_DECELERATE;
    template.speed = speed;
    template.group = group;
    template.spread = spread;
    template.spread_delta = spread_delta;
    template.angle = 0;
    template = M_Tune(&template);
    M_Fire(frame, &template);
}

// Runs a puppet's pattern from its frame 32, with a shrinking circle on
// frame 16; reports its end.
static bool M_RunPuppetPattern(
    const ALICE_FRAME *const frame, BOSS_PUPPET *const puppet)
{
    const uint16_t at = puppet->pattern_frame;
    switch (puppet->pattern) {
    case PUPPET_HOLD:
        return false;
    case PUPPET_RECOVER:
        return at >= 96;
    default:
        break;
    }
    if (at == 16) {
        EffectPool_AddCircle(puppet->current, false);
    }
    if (at < 32) {
        return false;
    }
    switch (puppet->pattern) {
    case PUPPET_INITIAL:
        if (at < 64 && frame->input->frame % 2 != 0) {
            BULLET_TEMPLATE template = g_BulletPool->template;
            template.pattern = 0;
            template.spawn_type = BULLET_NO_DECELERATE;
            template.speed = 32;
            template.group = BULLET_SINGLE;
            template.origin = puppet->current;
            template.angle = (uint8_t)Random_RingU16();
            template = M_Tune(&template);
            M_Fire(frame, &template);
            puppet->sprite = PUPPET_FIRE;
            return false;
        }
        break;
    case PUPPET_SPREAD:
        puppet->sprite = PUPPET_FIRE;
        if (at == 32) {
            BULLET_TEMPLATE template = g_BulletPool->template;
            template.stack = 5;
            template.stack_delta = 5;
            BulletPool_SetTemplate(&template);
            M_FirePuppet(frame, puppet, BULLET_SPREAD_STACK_AIMED, 24, 3, 18);
            return false;
        }
        break;
    case PUPPET_AIMED_BURSTS:
    case PUPPET_RING_BURSTS:
        puppet->sprite = PUPPET_FIRE;
        if (at < 64 && at % 8 == 0) {
            if (puppet->pattern == PUPPET_AIMED_BURSTS) {
                M_FirePuppet(frame, puppet, BULLET_SPREAD_AIMED, 32, 5, 16);
            } else {
                M_FirePuppet(frame, puppet, BULLET_RING_AIMED, 32, 12, 8);
            }
            return false;
        }
        break;
    default:
        puppet->sprite = PUPPET_FIRE;
        if (frame->input->frame % 32 == 0) {
            M_FirePuppet(frame, puppet, BULLET_SPREAD_AIMED, 24, 7, 12);
        }
        return false;
    }
    if (at < 96) {
        return false;
    }
    puppet->sprite = PUPPET_IDLE;
    return true;
}

// Moves a coordinate a 32nd of the way to its target, a quarter when that
// rounds to zero, and then onto it.
static void M_Settle(int16_t *const position, const int16_t target)
{
    const int16_t distance = Math16_Wrap(target - *position);
    if (distance / 32 != 0) {
        *position = Math16_Wrap(*position + distance / 32);
    } else if (distance / 4 != 0) {
        *position = Math16_Wrap(*position + distance / 4);
    } else {
        *position = target;
    }
}

static bool M_Settled(const BOSS_PUPPET *const puppet)
{
    return puppet->current.x == puppet->target.x
        && puppet->current.y == puppet->target.y;
}

// Moves or runs a live puppet, then hits the player and takes damage
// unless the beam fires.
static void M_UpdateLivePuppet(
    const ALICE_FRAME *const frame, BOSS_PUPPET *const puppet)
{
    const BOSS_INPUT *const input = frame->input;
    if (!M_Settled(puppet)) {
        M_Settle(&puppet->current.x, puppet->target.x);
        M_Settle(&puppet->current.y, puppet->target.y);
        puppet->sprite = PUPPET_MOVE;
    } else {
        puppet->sprite = PUPPET_IDLE;
        if (M_RunPuppetPattern(frame, puppet)) {
            puppet->target.x = (int16_t)(Random_RingU16() % 5120 + 512);
            puppet->target.y = (int16_t)(Random_RingU16() % 2560 + 256);
            puppet->pattern = m_PuppetPatterns[Random_RingU16() & 3];
            puppet->pattern_frame = 0;
        } else {
            puppet->pattern_frame++;
        }
    }
    const uint16_t x = (uint16_t)(puppet->current.x - input->player.x + 192);
    const uint16_t y = (uint16_t)(puppet->current.y - input->player.y + 192);
    if (x < 384 && y < 384) {
        *frame->player_hit = true;
    }
    if (frame->fight->alice.beam_phase == ALICE_BEAM_SPRITES) {
        puppet->damage = 0;
        return;
    }
    const MATH16_VECTOR radius = { 20 * 16, 20 * 16 };
    puppet->damage = (int16_t)ShotPool_Hit(
        puppet->current, radius, false, input->bomb, input->frame);
    if (puppet->damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_HIT);
    }
    puppet->hp = Math16_Wrap(puppet->hp - puppet->damage);
    if (puppet->hp < 0) {
        puppet->flag++;
        puppet->sprite = PUPPET_EXPLOSION;
        puppet->damage = 0;
        Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
        Score_Add(100);
    }
}

// Explodes a fallen puppet for eight cels of four frames, then brings it
// back from the top at the cost of 300 of Alice's HP.
static void M_UpdateFallenPuppet(
    BOSS_FIGHT *const fight, BOSS_PUPPET *const puppet)
{
    if (puppet->flag % 4 == 0) {
        puppet->sprite++;
        if (puppet->sprite >= 12) {
            puppet->flag = 0;
            puppet->current = (MATH16_VECTOR) { 192 * 16, -256 * 16 };
            puppet->target = (MATH16_VECTOR) { 192 * 16, -16 * 16 };
            puppet->hp = PUPPET_HP;
            puppet->sprite = PUPPET_MOVE;
            puppet->pattern = PUPPET_RECOVER;
            fight->state.hp = Math16_Wrap(fight->state.hp - 300);
        }
    }
    puppet->flag++;
}

static void M_UpdatePuppets(const ALICE_FRAME *const frame)
{
    for (size_t i = 0; i < 2; i++) {
        BOSS_PUPPET *const puppet = &frame->fight->alice.puppets[i];
        if (puppet->flag == 1) {
            M_UpdateLivePuppet(frame, puppet);
        } else if (puppet->flag != 0) {
            M_UpdateFallenPuppet(frame->fight, puppet);
        }
    }
}

// Spirals both puppets in towards X 96 and 288 at Y 96.
static void M_EnterPuppets(BOSS_ALICE *const alice)
{
    static const int16_t centers[2] = { 96 * 16, 288 * 16 };
    static const int8_t turns[2] = { -2, 2 };
    for (size_t i = 0; i < 2; i++) {
        BOSS_PUPPET *const puppet = &alice->puppets[i];
        puppet->current.x =
            Math16_PolarX(centers[i], puppet->radius, puppet->angle);
        puppet->current.y =
            Math16_PolarY(96 * 16, puppet->radius, puppet->angle);
        puppet->angle = (uint8_t)(puppet->angle + turns[i]);
        puppet->radius = Math16_Wrap(puppet->radius - 2 * 16);
    }
    alice->puppets[0].target = alice->puppets[0].current;
    alice->puppets[1].target = alice->puppets[1].current;
}

static void M_StartPuppets(BOSS_ALICE *const alice)
{
    static const uint8_t angles[2] = { 0x60, 0x20 };
    for (size_t i = 0; i < 2; i++) {
        BOSS_PUPPET *const puppet = &alice->puppets[i];
        puppet->flag = 1;
        puppet->sprite = PUPPET_IDLE;
        puppet->radius = 256 * 16;
        puppet->angle = angles[i];
        puppet->hp = PUPPET_HP;
        puppet->current.x = -999 * 16;
        puppet->pattern = PUPPET_INITIAL;
    }
}

// Sends both puppets to X left and right at Y top and gives them a pattern.
static void M_PlacePuppets(
    BOSS_ALICE *const alice, const int16_t left, const int16_t right,
    const int16_t top, const PUPPET_PATTERN pattern)
{
    alice->puppets[0].target = (MATH16_VECTOR) { left * 16, top * 16 };
    alice->puppets[1].target = (MATH16_VECTOR) { right * 16, top * 16 };
    alice->puppets[0].pattern = (uint8_t)pattern;
    alice->puppets[1].pattern = (uint8_t)pattern;
}

// Charges both settled puppets, then fires the beam from the left one
// to the right one: it reflects the shots that it hits and hits the
// player 128 pixels right of the left puppet and from 4 above it to 3
// below, while Alice fires aimed stacks every 16 frames of the window.
static void M_Beam(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_ALICE *const alice = &fight->alice;
    BOSS_PUPPET *const left = &alice->puppets[0];
    BOSS_PUPPET *const right = &alice->puppets[1];
    if (!M_Settled(left) || !M_Settled(right)) {
        return;
    }
    alice->beam_frame++;
    const uint16_t at = alice->beam_frame;
    if (at < 16) {
        return;
    }
    if (at == 16) {
        alice->beam_phase = ALICE_BEAM_CIRCLES;
        left->radius = right->radius = 64;
        alice->beam_sprite = 196;
        alice->burst_window += 32;
        return;
    }
    if (at < 32) {
        return;
    }
    if (at < 64) {
        alice->beam_phase = ALICE_BEAM_CONTRACTING;
        left->radius = right->radius = (int16_t)((64 - at) * 2);
        return;
    }
    if (at < 80) {
        if (at == 64) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        alice->beam_phase = ALICE_BEAM_SPRITES;
        if (at == 71 || at == 79) {
            alice->beam_sprite += 2;
        }
        return;
    }
    const BOSS_INPUT *const input = frame->input;
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
    template.pattern = 0;
    template.speed = 24;
    template.group = BULLET_SINGLE;
    M_Tune(&template);
    const int16_t beam_x = Math16_Wrap(left->current.x + 1024);
    const MATH16_VECTOR center = { beam_x, left->current.y };
    const MATH16_VECTOR radius = { 56 * 16, 8 * 16 };
    const uint16_t damage = ShotPool_HitReflect(
        center, radius, input->player, input->frame, frame->player_hit);
    if (damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    const uint16_t x = (uint16_t)(input->player.x - left->current.x);
    const uint16_t y = (uint16_t)(left->current.y - input->player.y + 64);
    if (x < 128 * 16 && y < 8 * 16) {
        *frame->player_hit = true;
    }
    const BOSS_STATE *const state = &fight->state;
    const uint16_t window = (uint16_t)(state->phase_frame % 256);
    if (state->phase_frame % 16 != 0 || window >= alice->burst_window) {
        return;
    }
    template = g_BulletPool->template;
    template.pattern = ALICE_BLUE;
    template.group = BULLET_STACK_AIMED;
    template.angle = 0;
    template.origin.x = state->current.x;
    template.origin.y = Math16_Wrap(state->current.y - 8 * 16);
    template.stack = 8;
    template.stack_delta = 6;
    template.speed = 32;
    template = M_Tune(&template);
    M_Fire(frame, &template);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Ends a phase with a small explosion and a clear, and starts the next.
static void M_EndPhase(BOSS_FIGHT *const fight)
{
    BulletPool_Clear();
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
    fight->state.phase++;
    fight->state.phase_frame = 0;
}

// Flies at random between 24 charged patterns from the wave's three, and
// ends at the wave's HP with a bonus or after the last flight.
static void M_UpdateWave(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_ALICE *const alice = &fight->alice;
    bool timed_out = false;
    if (state->mode == 0) {
        if (Boss_FlyRandom(fight, Math16_Wrap(state->phase_frame - 8))) {
            state->mode = 1;
            state->phase_frame = 0;
            state->phase_state++;
            timed_out = state->phase_state >= 24;
            if (!timed_out) {
                const uint16_t pick = Random_RingU16() % 3;
                alice->pattern = m_Waves[alice->wave][pick];
            }
        }
    } else {
        M_RunPattern(frame);
    }
    if (!timed_out) {
        if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
            return;
        }
        Boss_AddBonus(fight, 7);
        Boss_DropItems(fight);
    }
    alice->wave++;
    BulletPool_Clear();
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
    state->phase++;
    state->phase_frame = 0;
    state->phase_state = 0;
    state->mode = 0;
    state->hp = state->end_hp;
    if (state->phase < ALICE_PHASE_WAVE_4) {
        state->end_hp = Math16_Wrap(state->end_hp - 2200);
    } else {
        state->end_hp = 0;
    }
    alice->beam_frame = 0;
}

// Flies to X 192 at Y 64, taking damage, and starts the next phase there.
static void M_Approach(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const MATH16_VECTOR target = { 192 * 16, 64 * 16 };
    if (Boss_FlyTowards(fight, target)) {
        fight->state.phase_frame = 0;
        fight->state.phase++;
    }
    Boss_Hit(fight, frame->input, frame->player_hit);
}

// Places the puppets at Y 128 with full HP.
static void M_HoldPuppets(
    BOSS_ALICE *const alice, const int16_t left, const int16_t right,
    const PUPPET_PATTERN pattern)
{
    M_PlacePuppets(alice, left, right, 128, pattern);
    alice->puppets[0].hp = PUPPET_HP;
    alice->puppets[1].hp = PUPPET_HP;
}

// Fires the beam for 600 frames, then sends the puppets apart.
static void M_UpdateBeam(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_ALICE *const alice = &fight->alice;
    M_HoldPuppets(alice, 128, 256, PUPPET_HOLD);
    M_Beam(frame);
    Boss_Hit(fight, frame->input, frame->player_hit);
    if (fight->state.phase_frame < 600) {
        return;
    }
    Boss_AddBonus(fight, 5);
    M_EndPhase(fight);
    alice->beam_phase = ALICE_BEAM_NONE;
    M_PlacePuppets(alice, 320, 64, 96, PUPPET_SPREAD);
    alice->puppets[0].pattern_frame = 0;
    alice->puppets[1].pattern_frame = 0;
}

static void M_UpdateFinal(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    M_PlacePuppets(&fight->alice, 64, 320, 128, PUPPET_RINGS);
    M_FinalSpread(frame);
    if (state->phase_frame < 1000) {
        if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
            return;
        }
        state->phase_state = 1;
    }
    state->phase_frame = 0;
    state->phase = BOSS_PHASE_EXPLODE_SMALL;
    fight->alice.puppets[0].flag = 2;
    fight->alice.puppets[1].flag = 2;
}

static void M_UpdateOpening(const ALICE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_ALICE *const alice = &fight->alice;
    M_Opening(frame);
    Boss_Hit(fight, frame->input, frame->player_hit);
    if (state->phase_frame == 128) {
        M_StartPuppets(alice);
        return;
    }
    if (state->phase_frame < 128) {
        return;
    }
    M_EnterPuppets(alice);
    if (alice->puppets[0].radius == 0) {
        state->phase++;
        state->mode = 0;
        state->phase_frame = 0;
        state->phase_state = 0;
        alice->wave = 0;
        alice->burst_window = 160;
    }
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    memset(&fight->alice, 0, sizeof(fight->alice));
    fight->state.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = ALICE_STAY;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
    fight->sprite_left = ALICE_LEFT;
    fight->sprite_right = ALICE_RIGHT;
    fight->sprite_stay = ALICE_STAY;
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(input->rank <= 3);
    BOSS_STATE *const state = &fight->state;
    BOSS_ALICE *const alice = &fight->alice;
    const ALICE_FRAME frame = { fight, input, player_hit };
    *homing = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_NORMAL;
    template.origin.x = state->current.x;
    template.origin.y = Math16_Wrap(state->current.y - 8 * 16);
    BulletPool_SetTemplate(&template);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = template.origin;
    BulletPool_SetGatherTemplate(&gather);
    switch (state->phase) {
    case BOSS_PHASE_HP_FILL:
        if (state->phase_frame == 1) {
            state->hp = ALICE_HP;
            state->end_hp = 7400;
            gather.radius = 64 * 16;
            gather.angle_delta = 2;
            gather.ring_points = 8;
            BulletPool_SetGatherTemplate(&gather);
        }
        Boss_HitInvincible(fight, input, player_hit);
        if (state->phase_frame >= 128) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Boss_SetBombingBackground(BOSS_BACKGROUND_ALICE);
        }
        break;
    case BOSS_PHASE_ENTRANCE:
        Boss_HitInvincible(fight, input, player_hit);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->mode = 1;
            state->phase_state = 0;
            alice->beam_phase = ALICE_BEAM_NONE;
        }
        break;
    case ALICE_PHASE_OPENING:
        M_UpdateOpening(&frame);
        break;
    case ALICE_PHASE_WAVE_1:
    case ALICE_PHASE_WAVE_2:
    case ALICE_PHASE_WAVE_3:
    case ALICE_PHASE_WAVE_4:
        M_UpdateWave(&frame);
        break;
    case ALICE_PHASE_BEAM_APPROACH_1:
    case ALICE_PHASE_BEAM_APPROACH_2:
    case ALICE_PHASE_BEAM_APPROACH_3:
        M_HoldPuppets(alice, 128, 256, PUPPET_HOLD);
        M_Approach(&frame);
        break;
    case ALICE_PHASE_BEAM_1:
    case ALICE_PHASE_BEAM_2:
    case ALICE_PHASE_BEAM_3:
        M_UpdateBeam(&frame);
        break;
    case ALICE_PHASE_RINGS_APPROACH:
        M_HoldPuppets(alice, 64, 320, PUPPET_RINGS);
        M_Approach(&frame);
        break;
    case ALICE_PHASE_FINAL_SPREAD:
        M_UpdateFinal(&frame);
        break;
    default:
        Boss_UpdateDefeat(fight, input, 10, homing, slowdown, out);
        break;
    }
    Hud_UpdateHp(state->hp, ALICE_HP);
    if (state->phase >= ALICE_PHASE_WAVE_1
        && state->phase < BOSS_PHASE_EXPLODE_BIG) {
        M_UpdatePuppets(&frame);
    }
    return OK;
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    return Boss_DrawOpaqueBackground(fight, 32, 221, 1, 15, tiles);
}

// Draws the puppets bobbing by up to 8 pixels, their charge circles and
// the line or the sprites of the beam between them.
static RESULT M_DrawPuppets(
    const BOSS_ALICE *const alice, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame)
{
    int16_t centers[2] = { 0, 0 };
    int16_t top = 0;
    for (size_t i = 0; i < 2; i++) {
        const BOSS_PUPPET *const puppet = &alice->puppets[i];
        if (puppet->flag == 0) {
            continue;
        }
        const int16_t left = Math16_ToPixel(puppet->current.x) + 32 - 16;
        if (left <= 0 || left >= 384 + 32) {
            continue;
        }
        const int16_t y = Math16_ToPixel(puppet->current.y);
        if (y <= -16 || y >= 368 + 16) {
            continue;
        }
        const uint16_t phase = frame % 16;
        const uint16_t bob = (frame & 0x1f) < 16 ? phase : 16 - phase;
        uint16_t pattern = (uint16_t)puppet->sprite;
        if (puppet->flag == 1) {
            pattern = (uint16_t)(pattern + frame % 2);
        }
        const BOSS_PATTERN kind =
            puppet->damage == 0 ? BOSS_PATTERN_ROLL : BOSS_PATTERN_WHITE;
        const int16_t bobbed = (int16_t)(y + bob / 2);
        MUST(Boss_DrawPattern(patterns, pattern, left, bobbed, kind));
        top = (int16_t)(y + 16);
        const MATH16_VECTOR center = { (int16_t)(left + 16), top };
        const uint16_t radius = (uint16_t)puppet->radius;
        if (alice->beam_phase == ALICE_BEAM_CIRCLES) {
            if (frame % 2 != 0) {
                Draw_Circle(&m_Playfield, center, radius, 15);
            }
        } else if (alice->beam_phase == ALICE_BEAM_CONTRACTING) {
            Draw_CircleFill(center, radius, 15);
        }
        centers[i] = center.x;
    }
    if (alice->beam_phase == ALICE_BEAM_CONTRACTING) {
        Draw_BoxFill(&m_Playfield, centers[0], top, centers[1], top, 9);
    } else if (alice->beam_phase == ALICE_BEAM_SPRITES) {
        MUST(Boss_DrawPattern(
            patterns, alice->beam_sprite, centers[0], top,
            BOSS_PATTERN_NORMAL));
        MUST(Boss_DrawPattern(
            patterns, (uint16_t)(alice->beam_sprite + 1), centers[0] + 64, top,
            BOSS_PATTERN_NORMAL));
    }
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    const BOSS_STATE *const state = &fight->state;
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    } else {
        uint16_t pattern = state->sprite;
        if (pattern == ALICE_STAY) {
            pattern += frame % 16 / 4;
        } else if (pattern == ALICE_CHARGE) {
            pattern += frame % 2;
        } else {
            pattern += frame % 8 / 4;
        }
        MUST(Boss_DrawPattern(
            patterns, pattern, left, top,
            state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE));
        MUST(M_DrawPuppets(&fight->alice, patterns, frame));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

// Fills the 205 rows above the backdrop in color.
static void M_FillBackdrop(const uint8_t color)
{
    Draw_BackdropRows(16, 205, color);
}

const BOSS_OPPONENT g_BossAlice = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
