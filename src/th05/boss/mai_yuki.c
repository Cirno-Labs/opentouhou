#include "th05/audio.h"
#include "th05/bomb.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/shot_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <stddef.h>
#include <string.h>

// Mai and Yuki, the Stage 4 pair. They share 9000 HP, fly together and
// fire their own patterns at once: ten first patterns, five with Mai's
// tracking laser and 21 final ones, skipping ahead when their HP drops
// below 5500 and 2250. The one that falls first, or Mai when the final
// patterns run out, explodes; the survivor talks and fights alone through
// four waves, Yuki with snowballs that only sound when shot, Mai with a
// laser cycle and snowballs that break and fire back.
//
// Keeps the original's quirks: the player touches Mai but never Yuki in
// the pair fight; Yuki's damage keeps only its low byte; after each of
// Mai's patterns Yuki charges for one more frame; a phase's HP gate is
// only tested after its patterns, so a pair that times out its final
// patterns loses Mai without a bonus; the snowballs share the custom slots
// byte for byte with the curve bullets, so Yuki's first snow cross without
// a snow fan before it starts at the last curve bullet's angle, a curve
// bullet still flying at the takeover reads as a free snowball, freezes
// with its trail and gives up its slot to the next snowball, and Yuki's
// snowballs take revenge and HP from bytes no one writes; Yuki's snow fan
// tunes its template on each of its 32 charge frames; Mai's laser cycle
// skips ahead in the frame count that times it out after 5000; and the
// stray node of Reimu's bomb reads the pair flight's directions.

enum {
    MY_PHASE_SETUP = 0,
    MY_PHASE_READY = 1,
    MY_PHASE_COMBAT = 2,
    MY_HP = 4500,
    MY_STILL = 180,
    MY_RIGHT = 181,
    MY_LEFT = 182,
    MY_CHARGE = 183,
    MY_FIRE = 184,
    MY_YUKI = 16,
    MY_CROSS_BLUE = 47,
    MY_SMALL_BLUE = 46,
    MY_OUTLINED_BLUE = 45,
    MY_V_BLUE = 116,
    MY_SMALL_RED = 50,
    MY_BALL_RED = 48,
    MY_VECTOR_RED = 84,
    MY_SNOW = 212,
    MY_SNOW_DAMAGED = 220,
    MY_SNOW_DECAY = 224,
    MY_YUKI_BALL = 216,
    MY_SOLO_FIRE = 192,
    MY_YUKI_FIRE = 208,
    MY_SURVIVOR_HP = 7900,
    MY_CF_ND = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE,
};

// The solo phases after the survivor's HP fill and entrance.
enum {
    SOLO_ENTRANCE = 2,
    SOLO_WAVE_1 = 3,
    SOLO_APPROACH_2 = 4,
    SOLO_WAVE_2 = 5,
    SOLO_APPROACH_3 = 6,
    SOLO_WAVE_3 = 7,
    SOLO_APPROACH_4 = 8,
    SOLO_WAVE_4 = 9,
};

// The pair's patterns and the survivors' solo patterns, in the original's
// order.
typedef enum {
    MAI_CROSSES,
    MAI_TURNING_FAN,
    MAI_SWEEPING_PELLETS,
    MAI_SMALL_FAN,
    MAI_TRACKING_LASER,
    MAI_REVERSING_RINGS,
    MAI_CURVES,
    YUKI_AIMED_FAN,
    YUKI_RANDOM_RINGS,
    YUKI_SMALL_STACKS,
    YUKI_SMALL_FAN,
    YUKI_BALL_STACKS,
    YUKI_PELLETS,
    YUKI_REVERSING_RINGS,
    YUKI_CURVES,
} MY_PATTERN;

typedef enum {
    SOLO_RING_SWEEP,
    SOLO_RANDOM_SPREADS,
    SOLO_RANDOM_RINGS,
    SOLO_SNOW_FAN,
    SOLO_SNOW_CROSS,
    SOLO_VECTOR_STACKS,
    SOLO_WIDENING_FANS,
    SOLO_TURNING_STACKS,
    SOLO_FANS_AND_SNOW,
    SOLO_TURNING_FANS,
    SOLO_REVENGE_SNOW,
    SOLO_LASER_BOUNCE,
} SOLO_PATTERN;

typedef enum {
    LASER_ROTATING_FANS,
    LASER_ROTATING_RINGS,
    LASER_SNOW_RINGS,
} LASER_PATTERN;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
    BULLET_TEMPLATE bullet;
    LASER_TEMPLATE laser;
} MY_FRAME;

typedef bool (*MY_PATTERN_FN)(MY_FRAME *frame);
typedef void (*MY_LASER_FN)(MY_FRAME *frame);

// The pair's pattern banks, picked by the low two bits of the pattern
// count; Mai's final bank holds four of its eight entries.
static const uint8_t m_MaiFirst[4] = {
    MAI_CROSSES,
    MAI_SWEEPING_PELLETS,
    MAI_TURNING_FAN,
    MAI_SMALL_FAN,
};

static const uint8_t m_MaiFinal[4] = {
    MAI_CURVES,
    MAI_SWEEPING_PELLETS,
    MAI_REVERSING_RINGS,
    MAI_REVERSING_RINGS,
};

static const uint8_t m_YukiFirst[4] = {
    YUKI_AIMED_FAN,
    YUKI_SMALL_STACKS,
    YUKI_RANDOM_RINGS,
    YUKI_SMALL_FAN,
};

static const uint8_t m_YukiLaser[4] = {
    YUKI_RANDOM_RINGS,
    YUKI_PELLETS,
    YUKI_BALL_STACKS,
    YUKI_AIMED_FAN,
};

static const uint8_t m_YukiFinal[4] = {
    YUKI_CURVES,
    YUKI_REVERSING_RINGS,
    YUKI_REVERSING_RINGS,
    YUKI_SMALL_STACKS,
};

// The survivors' banks, picked by the parity of the pattern count, or for
// Yuki's last wave by the count modulo 5.
static const uint8_t m_YukiWave1[2] = { SOLO_RING_SWEEP, SOLO_RANDOM_SPREADS };

static const uint8_t m_YukiWave2[2] = { SOLO_RANDOM_RINGS, SOLO_SNOW_FAN };

static const uint8_t m_YukiWave4[5] = {
    SOLO_SNOW_CROSS,    SOLO_VECTOR_STACKS, SOLO_VECTOR_STACKS,
    SOLO_VECTOR_STACKS, SOLO_VECTOR_STACKS,
};

static const uint8_t m_MaiWave1[2] = {
    SOLO_WIDENING_FANS,
    SOLO_TURNING_STACKS,
};

static const uint8_t m_MaiWave3[2] = { SOLO_FANS_AND_SNOW, SOLO_TURNING_FANS };

static const uint8_t m_MaiWave4[2] = { SOLO_REVENGE_SNOW, SOLO_LASER_BOUNCE };

static_assert(sizeof(BOSS_BALL) == sizeof(BOSS_CUSTOM));
static_assert(sizeof(BOSS_BALL_TEMPLATE) == sizeof(BOSS_CUSTOM));
static_assert(sizeof(BOSS_BALL_SLOTS) == sizeof(BOSS_CUSTOM[64]));
static_assert(
    offsetof(BOSS_BALL_TEMPLATE, angle)
    == offsetof(CURVE_BULLET_TEMPLATE, angle));
static_assert(
    offsetof(BOSS_BALL_TEMPLATE, origin)
    == offsetof(CURVE_BULLET_TEMPLATE, origin));
static_assert(
    offsetof(BOSS_BALL_TEMPLATE, sprite)
    == offsetof(CURVE_BULLET_TEMPLATE, color));
static_assert(
    offsetof(BOSS_BALL_TEMPLATE, speed)
    == offsetof(CURVE_BULLET_TEMPLATE, speed));
static_assert(offsetof(BOSS_BALL, flag) == offsetof(CURVE_BULLET_HEAD, state));
static_assert(
    offsetof(BOSS_BALL_SLOTS, balls) == offsetof(CURVE_BULLET_SLOTS, heads));

static void M_Fire(MY_FRAME *const frame, const bool special, const bool fixed)
{
    BulletPool_SetTemplate(&frame->bullet);
    BulletPool_Add(frame->input->player, special, fixed, frame->player_hit);
}

static void M_Tune(MY_FRAME *const frame)
{
    BulletPool_SetTemplate(&frame->bullet);
    BulletPool_TuneTemplate();
    frame->bullet = g_BulletPool->template;
}

// Sets the template's spawn, group, pattern and origin 8 pixels above
// center.
static void M_Aimed(
    MY_FRAME *const frame, const uint8_t spawn, const uint8_t group,
    const uint8_t pattern, const MATH16_VECTOR center)
{
    frame->bullet.spawn_type = spawn;
    frame->bullet.group = group;
    frame->bullet.pattern = pattern;
    frame->bullet.origin.x = center.x;
    frame->bullet.origin.y = Math16_Wrap(center.y - 8 * 16);
}

static uint8_t M_AimFrom(
    const MY_FRAME *const frame, const MATH16_VECTOR from, const uint8_t offset)
{
    const MATH16_VECTOR player = frame->input->player;
    const uint8_t angle = Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
    return (uint8_t)(angle + offset);
}

static uint8_t M_Random(const uint16_t mask)
{
    return (uint8_t)(Random_RingU16() & mask);
}

// Gathers a charge around center, frame frames into it.
static void M_Gather(const MATH16_VECTOR center, const int16_t frame)
{
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = center;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherStack((uint16_t)frame, 9, 8);
}

static int16_t M_Frame(const MY_FRAME *const frame)
{
    return frame->fight->state.phase_frame;
}

// Flies one of the pair a frame of a 48-frame random flight, as
// Boss_FlyRandom does but faster and with its own vertical direction.
static bool M_FlyOne(
    BOSS_STATE *const state, const int16_t frame, uint8_t *const direction)
{
    if (frame == 0) {
        if (state->current.x < 144 * 16) {
            state->angle = (uint8_t)(Random_RingU16() % 96 - 48);
        } else if (state->current.x > 240 * 16) {
            state->angle = (uint8_t)(48 + (Random_RingU16() & 0x60));
        } else {
            state->angle = (uint8_t)Random_RingU16();
        }
        if ((*direction == 1 && state->angle < 128)
            || (*direction == 2 && state->angle >= 128)) {
            state->angle = (uint8_t)-state->angle;
        }
        *direction = 0;
    }
    if (frame < 0) {
        return false;
    }
    state->velocity =
        Math16_ToVector(Math16_Wrap(100 - frame * 2), state->angle);
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
    state->sprite = state->velocity.x < 0 ? MY_LEFT : MY_RIGHT;
    if (state->current.y < 24 * 16) {
        state->current.y = 24 * 16;
        *direction = 2;
    } else if (state->current.y > 128 * 16) {
        state->current.y = 128 * 16;
        *direction = 1;
    }
    if (state->current.x < 32 * 16) {
        state->current.x = 32 * 16;
    } else if (state->current.x > 352 * 16) {
        state->current.x = 352 * 16;
    }
    if (frame >= 48) {
        state->sprite = MY_STILL;
        return true;
    }
    return false;
}

// Flies both, Mai first, and reports Yuki's flight ending. Their
// directions are the word that Reimu's last star trail reads.
static bool M_FlyPair(BOSS_FIGHT *const fight, const int16_t frame)
{
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    M_FlyOne(&fight->state, frame, &my->mai_direction);
    const bool done = M_FlyOne(&fight->partner, frame, &my->yuki_direction);
    const uint16_t directions =
        (uint16_t)(my->mai_direction | my->yuki_direction << 8);
    Bomb_SetStrayNode((MATH16_VECTOR) { 0, (int16_t)directions });
    return done;
}

// Runs an explosion at Yuki by moving Mai there for the call.
static void M_ExplodeYuki(BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind)
{
    const MATH16_VECTOR mai = fight->state.current;
    fight->state.current = fight->partner.current;
    if (kind == BOSS_EXPLOSION_NONE) {
        Boss_AddBigExplosion(fight);
    } else {
        Boss_AddSmallExplosion(fight, kind);
    }
    fight->state.current = mai;
}

// Hits Yuki with the shots within 24 pixels, playing effect on damage,
// and returns the damage.
static uint16_t M_HitYuki(
    const MY_FRAME *const frame, const AUDIO_EFFECT effect)
{
    const uint16_t damage = ShotPool_Hit(
        frame->fight->partner.current, (MATH16_VECTOR) { 24 * 16, 24 * 16 },
        true, frame->input->bomb, frame->input->frame);
    if (damage != 0) {
        Audio_PlayEffect(effect);
    }
    return damage;
}

// Mai's patterns in the pair fight.

static bool M_MaiCrosses(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 6 == 0) {
        const MATH16_VECTOR mai = frame->fight->state.current;
        M_Aimed(frame, MY_CF_ND, BULLET_STACK_AIMED, MY_CROSS_BLUE, mai);
        frame->bullet.angle = (uint8_t)(M_Random(0x3f) - 0x20);
        frame->bullet.stack = 2;
        frame->bullet.stack_delta = 6;
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 16);
        M_Tune(frame);
        M_Fire(frame, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_Frame(frame) == 128;
}

static bool M_MaiTurningFan(MY_FRAME *const frame)
{
    if (M_Frame(frame) == 48) {
        const MATH16_VECTOR mai = frame->fight->state.current;
        M_Aimed(frame, MY_CF_ND, BULLET_SPREAD_AIMED, MY_V_BLUE, mai);
        frame->bullet.special_motion = BULLET_TURN_AIMED;
        frame->bullet.angle = 0;
        frame->bullet.spread = 16;
        frame->bullet.spread_delta = 8;
        frame->bullet.speed = 60;
        M_Tune(frame);
        M_Fire(frame, true, true);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_Frame(frame) == 96;
}

static bool M_MaiSweepingPellets(MY_FRAME *const frame)
{
    BOSS_MAI_YUKI *const my = &frame->fight->mai_yuki;
    if (M_Frame(frame) == 48) {
        my->mai_angle = 0xf0;
    }
    if (M_Frame(frame) % 4 == 0) {
        const MATH16_VECTOR mai = frame->fight->state.current;
        M_Aimed(frame, MY_CF_ND, BULLET_SPREAD, 0, mai);
        frame->bullet.angle = my->mai_angle;
        my->mai_angle += 5;
        frame->bullet.spread = 5;
        frame->bullet.spread_delta = 10;
        frame->bullet.speed = 50;
        M_Tune(frame);
        M_Fire(frame, false, true);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_Frame(frame) == 160;
}

static bool M_MaiSmallFan(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 8 == 0) {
        const MATH16_VECTOR mai = frame->fight->state.current;
        M_Aimed(frame, MY_CF_ND, BULLET_SPREAD, MY_SMALL_BLUE, mai);
        frame->bullet.angle = 0x40;
        frame->bullet.spread = 8;
        frame->bullet.spread_delta = 12;
        frame->bullet.speed = 64;
        M_Tune(frame);
        M_Fire(frame, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_Frame(frame) == 128;
}

// Aims a laser from frame 48, grows it on 80 and turns it a step towards
// the player every fourth frame until 144, then every eighth, up to 160.
static bool M_MaiTrackingLaser(MY_FRAME *const frame)
{
    const int16_t now = M_Frame(frame);
    if (now == 48) {
        frame->laser.origin = frame->fight->state.current;
        frame->laser.angle = M_AimFrom(frame, frame->laser.origin, 0);
        frame->laser.color = 8;
        frame->laser.width = 8;
        LaserPool_SetTemplate(&frame->laser);
        LaserPool_AddManual(0);
    }
    if (now == 80) {
        LaserPool_Grow(0);
    }
    if (now % 4 == 0 && ((now >= 80 && now < 144) || now % 8 == 0)) {
        const uint8_t angle = g_LaserPool->slots[0].angle;
        const int8_t delta =
            (int8_t)(M_AimFrom(frame, frame->laser.origin, 0) - angle);
        if (delta > 0) {
            LaserPool_SetAngle(0, (uint8_t)(angle + 1));
        } else if (delta < 0) {
            LaserPool_SetAngle(0, (uint8_t)(angle - 1));
        }
    }
    if (now == 160) {
        LaserPool_Stop(0);
        return true;
    }
    return false;
}

// Four-bullet rings every fourth frame from frame 48 that turn by step,
// which reverses every 16th frame with a jump of 16..23 back for Mai and
// forward for Yuki.
static void M_ReversingRing(
    MY_FRAME *const frame, const MATH16_VECTOR center, const uint8_t pattern,
    uint8_t *const angle, int8_t *const step, const bool mai)
{
    M_Aimed(frame, BULLET_NO_DECELERATE, BULLET_RING, pattern, center);
    frame->bullet.angle = *angle;
    *angle = (uint8_t)(*angle + *step);
    frame->bullet.spread = 4;
    frame->bullet.speed = 38;
    M_Tune(frame);
    M_Fire(frame, false, false);
    if (M_Frame(frame) % 16 == 0) {
        const uint8_t jump = (uint8_t)(M_Random(7) + 16);
        *angle = mai ? (uint8_t)(*angle - jump) : (uint8_t)(*angle + jump);
        *step = (int8_t)-*step;
    }
}

static bool M_MaiReversingRings(MY_FRAME *const frame)
{
    BOSS_MAI_YUKI *const my = &frame->fight->mai_yuki;
    if (M_Frame(frame) == 48) {
        my->mai_angle = 0x20;
        my->mai_step = -4;
    }
    if (M_Frame(frame) % 4 == 0) {
        M_ReversingRing(
            frame, frame->fight->state.current, MY_SMALL_BLUE, &my->mai_angle,
            &my->mai_step, true);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_Frame(frame) == 256;
}

// A curve bullet on frames 48 and 96, aimed a quarter turn away from the
// other one.
static void M_Curve(
    MY_FRAME *const frame, const MATH16_VECTOR center, const uint8_t color,
    const bool left)
{
    if (M_Frame(frame) != 48 && M_Frame(frame) != 96) {
        return;
    }
    CURVE_BULLET_TEMPLATE *const template =
        &frame->fight->curve_bullets.template;
    template->origin = center;
    template->color = color;
    template->speed = 32;
    template->angle = M_AimFrom(frame, center, left ? 0x40 : 0xc0);
    CurveBullets_Add(&frame->fight->curve_bullets);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

static bool M_MaiCurves(MY_FRAME *const frame)
{
    const BOSS_FIGHT *const fight = frame->fight;
    const bool left = fight->state.current.x < fight->partner.current.x;
    M_Curve(frame, fight->state.current, 9, left);
    return M_Frame(frame) == 128;
}

// Yuki's patterns in the pair fight, which never end on their own.

static bool M_YukiAimedFan(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 16 == 0) {
        const MATH16_VECTOR yuki = frame->fight->partner.current;
        M_Aimed(
            frame, BULLET_NO_DECELERATE, BULLET_SPREAD_AIMED, MY_SMALL_RED,
            yuki);
        frame->bullet.angle = (uint8_t)(M_Random(0x3f) - 0x20);
        frame->bullet.spread = 7;
        frame->bullet.spread_delta = 5;
        frame->bullet.special_motion = BULLET_EXACT_LINEAR;
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 16);
        M_Tune(frame);
        M_Fire(frame, true, false);
    }
    return false;
}

static bool M_YukiRandomRings(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 16 == 0) {
        const MATH16_VECTOR yuki = frame->fight->partner.current;
        M_Aimed(frame, BULLET_NO_DECELERATE, BULLET_RING, MY_SMALL_RED, yuki);
        frame->bullet.angle = (uint8_t)Random_RingU16();
        frame->bullet.spread = 32;
        frame->bullet.speed = 40;
        M_Tune(frame);
        M_Fire(frame, false, false);
    }
    return false;
}

static void M_YukiStack(
    MY_FRAME *const frame, const uint8_t pattern, const uint8_t delta)
{
    const MATH16_VECTOR yuki = frame->fight->partner.current;
    M_Aimed(frame, BULLET_NO_DECELERATE, BULLET_STACK_AIMED, pattern, yuki);
    frame->bullet.angle = 0;
    frame->bullet.stack = 8;
    frame->bullet.stack_delta = delta;
    frame->bullet.speed = 32;
    M_Tune(frame);
    M_Fire(frame, false, false);
}

static bool M_YukiSmallStacks(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 16 == 0) {
        M_YukiStack(frame, MY_SMALL_RED, 4);
    }
    return false;
}

static bool M_YukiSmallFan(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 8 == 0) {
        const MATH16_VECTOR yuki = frame->fight->partner.current;
        M_Aimed(frame, MY_CF_ND, BULLET_SPREAD, MY_SMALL_RED, yuki);
        frame->bullet.angle = 0x40;
        frame->bullet.spread = 8;
        frame->bullet.spread_delta = 12;
        frame->bullet.speed = 64;
        M_Tune(frame);
        M_Fire(frame, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return false;
}

static bool M_YukiBallStacks(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 8 == 0) {
        M_YukiStack(frame, MY_BALL_RED, 6);
    }
    return false;
}

static bool M_YukiPellets(MY_FRAME *const frame)
{
    if (M_Frame(frame) % 2 == 0) {
        const MATH16_VECTOR yuki = frame->fight->partner.current;
        M_Aimed(frame, BULLET_NO_DECELERATE, BULLET_SPREAD, 0, yuki);
        frame->bullet.angle = (uint8_t)Random_RingU16();
        frame->bullet.spread = 2;
        frame->bullet.spread_delta = 2;
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 24);
        M_Tune(frame);
        M_Fire(frame, false, false);
    }
    return false;
}

static bool M_YukiReversingRings(MY_FRAME *const frame)
{
    BOSS_MAI_YUKI *const my = &frame->fight->mai_yuki;
    if (M_Frame(frame) == 48) {
        my->yuki_angle = 0;
        my->yuki_step = 4;
    }
    if (M_Frame(frame) % 4 == 0) {
        M_ReversingRing(
            frame, frame->fight->partner.current, MY_SMALL_RED, &my->yuki_angle,
            &my->yuki_step, false);
    }
    return false;
}

static bool M_YukiCurves(MY_FRAME *const frame)
{
    const BOSS_FIGHT *const fight = frame->fight;
    const bool left = fight->state.current.x >= fight->partner.current.x;
    M_Curve(frame, fight->partner.current, 11, left);
    return false;
}

static const MY_PATTERN_FN m_PairPatterns[] = {
    [MAI_CROSSES] = M_MaiCrosses,
    [MAI_TURNING_FAN] = M_MaiTurningFan,
    [MAI_SWEEPING_PELLETS] = M_MaiSweepingPellets,
    [MAI_SMALL_FAN] = M_MaiSmallFan,
    [MAI_TRACKING_LASER] = M_MaiTrackingLaser,
    [MAI_REVERSING_RINGS] = M_MaiReversingRings,
    [MAI_CURVES] = M_MaiCurves,
    [YUKI_AIMED_FAN] = M_YukiAimedFan,
    [YUKI_RANDOM_RINGS] = M_YukiRandomRings,
    [YUKI_SMALL_STACKS] = M_YukiSmallStacks,
    [YUKI_SMALL_FAN] = M_YukiSmallFan,
    [YUKI_BALL_STACKS] = M_YukiBallStacks,
    [YUKI_PELLETS] = M_YukiPellets,
    [YUKI_REVERSING_RINGS] = M_YukiReversingRings,
    [YUKI_CURVES] = M_YukiCurves,
};

// Charges each for 48 frames, Mai sounding on frame 32, then runs their
// patterns until Mai's ends.
static void M_UpdatePatterns(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const mai = &fight->state;
    BOSS_STATE *const yuki = &fight->partner;
    if (mai->phase_frame < 48) {
        M_Gather(mai->current, Math16_Wrap(mai->phase_frame - 24));
        mai->sprite = MY_CHARGE;
        if (mai->phase_frame == 32) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
    } else if (!m_PairPatterns[fight->mai_yuki.mai_pattern](frame)) {
        mai->sprite = MY_FIRE;
    } else {
        mai->phase_frame = 0;
        mai->mode = 0;
        mai->sprite = MY_STILL;
        yuki->sprite = MY_STILL;
    }
    if (mai->phase_frame < 48) {
        M_Gather(yuki->current, Math16_Wrap(mai->phase_frame - 24));
        yuki->sprite = MY_CHARGE;
    } else if (!m_PairPatterns[fight->mai_yuki.yuki_pattern](frame)) {
        yuki->sprite = MY_FIRE;
    }
}

// Picks the next patterns after a flight; reports the final patterns
// running out.
static bool M_NextPatterns(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const uint8_t count = state->phase_state;
    if (count < 10) {
        my->mai_pattern = m_MaiFirst[count & 3];
        my->yuki_pattern = m_YukiFirst[count & 3];
    } else if (count < 15) {
        my->mai_pattern = MAI_TRACKING_LASER;
        my->yuki_pattern = m_YukiLaser[count & 3];
    } else if (count < 36) {
        my->mai_pattern = m_MaiFinal[count & 3];
        my->yuki_pattern = m_YukiFinal[count & 3];
    } else {
        state->phase_state = 0;
        return true;
    }
    return false;
}

// Flies both between patterns, 16 frames after Mai's last one, or 64 for
// the HP gates' patterns 9 and 14, which clear the bullets and explode on
// frame 16. Returns 1 when Mai falls to the final patterns running out.
static uint8_t M_Reposition(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    int16_t flight = Math16_Wrap(state->phase_frame - 16);
    if (state->phase_state == 9 || state->phase_state == 14) {
        flight = Math16_Wrap(state->phase_frame - 64);
        if (state->phase_frame == 16) {
            BulletPool_Clear();
            Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
            M_ExplodeYuki(fight, BOSS_EXPLOSION_SW_NE);
        }
    }
    if (!M_FlyPair(fight, flight)) {
        return 0;
    }
    state->phase_frame = 0;
    state->mode++;
    state->phase_state++;
    return M_NextPatterns(fight) ? 1 : 0;
}

// Returns 1 when Mai falls, 2 when Yuki does, 0 otherwise.
static uint8_t M_HitPair(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    if (Boss_Hit(fight, frame->input, frame->player_hit)) {
        return 1;
    }
    BOSS_STATE *const yuki = &fight->partner;
    yuki->damage = (uint8_t)M_HitYuki(frame, AUDIO_EFFECT_HIT);
    yuki->hp = Math16_Wrap(yuki->hp - yuki->damage);
    return yuki->hp <= yuki->end_hp ? 2 : 0;
}

static void M_UpdateCombat(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    uint8_t fallen = 0;
    if (state->mode == 0) {
        fallen = M_Reposition(fight);
    } else if (state->mode == 1) {
        M_UpdatePatterns(frame);
    }
    if (fallen == 0) {
        const int16_t hp = Math16_Wrap(state->hp + fight->partner.hp);
        if (hp < 5500 && state->phase_state < 9) {
            state->mode = 0;
            state->phase_frame = 0;
            state->phase_state = 9;
        } else if (hp < 2250 && state->phase_state < 14) {
            state->mode = 0;
            state->phase_frame = 0;
            state->phase_state = 14;
        }
        fallen = M_HitPair(frame);
        if (fallen == 0) {
            return;
        }
        state->phase_state = 1;
    }
    fight->partner.phase_state = (uint8_t)(fallen - 1);
    state->phase = BOSS_PHASE_EXPLODE_SMALL;
    state->phase_frame = 0;
    if (g_LaserPool->slots[0].state != LASER_FREE) {
        LaserPool_Stop(0);
    }
}

// The fallen one explodes small on frame 16 and big on 32.
static void M_ExplodeSmall(BOSS_FIGHT *const fight, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    const bool mai = fight->partner.phase_state == 0;
    if (state->phase_frame == 16) {
        if (mai) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        } else {
            M_ExplodeYuki(fight, BOSS_EXPLOSION_VERTICAL);
        }
        return;
    }
    if (state->phase_frame != 32) {
        return;
    }
    if (mai) {
        Boss_AddBigExplosion(fight);
        state->sprite = 4;
        fight->partner.sprite = MY_STILL;
    } else {
        M_ExplodeYuki(fight, BOSS_EXPLOSION_NONE);
        fight->partner.sprite = 4;
        state->sprite = MY_STILL;
    }
    state->phase++;
    BulletPool_SetZap(state->phase_state);
    state->phase_frame = 0;
    Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
    out->invincibility = 255;
}

static void M_ExplodeBig(MY_FRAME *const frame, uint8_t *const slowdown)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 12) {
        const uint16_t now = frame->input->frame;
        EffectPool_SetShakeOffset((MATH16_VECTOR) {
            now % 2 == 0 ? -4 : 4,
            now % 4 <= 1 ? -4 : 4,
        });
    }
    Boss_SetBombingBackground(BOSS_BACKGROUND_TILES_ALL);
    *slowdown = 2;
    if (state->phase_frame % 8 != 0) {
        return;
    }
    if (fight->partner.phase_state == 0) {
        state->sprite++;
    } else {
        fight->partner.sprite++;
    }
    if (state->phase_frame >= 64) {
        state->phase++;
        state->phase_frame = 0;
    }
}

// Hands the fight to the survivor on the first frame, Mai taking Yuki's
// place when Yuki survives, and stops the frame for her dialogue; reports
// whether it did.
static bool M_HandOver(BOSS_FIGHT *const fight, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    Palette_SetToneQuiet(60);
    out->palette_changed = true;
    if (state->phase_frame != 1) {
        return false;
    }
    if (fight->partner.phase_state == 0) {
        fight->mai_yuki.survivor = BOSS_SURVIVOR_YUKI;
        state->current = fight->partner.current;
    } else {
        fight->mai_yuki.survivor = BOSS_SURVIVOR_MAI;
    }
    out->survivor = fight->mai_yuki.survivor;
    fight->mai_yuki.talking = true;
    return true;
}

// Ends a pair frame with the curve bullets and the pair's HP bar.
static void M_EndPairFrame(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    CurveBullets_Update(
        &fight->curve_bullets, frame->input->player, frame->input->frame,
        frame->player_hit);
    Hud_UpdateHp(Math16_Wrap(fight->state.hp + fight->partner.hp), 9000);
}

static void M_UpdatePair(
    MY_FRAME *const frame, uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_STATE *const yuki = &fight->partner;
    switch (state->phase) {
    case MY_PHASE_SETUP:
        if (state->phase_frame == 1) {
            state->hp = MY_HP;
            state->end_hp = 0;
            yuki->hp = MY_HP;
            yuki->end_hp = 0;
            GATHER_TEMPLATE gather = g_BulletPool->gather_template;
            gather.radius = 64 * 16;
            gather.angle_delta = 2;
            gather.ring_points = 8;
            BulletPool_SetGatherTemplate(&gather);
        }
        Boss_HitInvincible(fight, frame->input, frame->player_hit);
        M_HitYuki(frame, AUDIO_EFFECT_INVINCIBLE_HIT);
        if (state->phase_frame >= 128) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Boss_SetBombingBackground(BOSS_BACKGROUND_MAI_YUKI);
        }
        break;
    case MY_PHASE_READY:
        Boss_HitInvincible(fight, frame->input, frame->player_hit);
        M_HitYuki(frame, AUDIO_EFFECT_INVINCIBLE_HIT);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->mode = 1;
            state->phase_state = 0;
            fight->mai_yuki.mai_pattern = MAI_CROSSES;
            fight->mai_yuki.yuki_pattern = YUKI_AIMED_FAN;
            fight->mai_yuki.custom = BOSS_CUSTOM_CURVE_BULLETS;
        }
        break;
    case MY_PHASE_COMBAT:
        M_UpdateCombat(frame);
        break;
    case BOSS_PHASE_EXPLODE_SMALL:
        M_ExplodeSmall(fight, out);
        break;
    case BOSS_PHASE_EXPLODE_BIG:
        M_ExplodeBig(frame, slowdown);
        break;
    default:
        if (M_HandOver(fight, out)) {
            return;
        }
        break;
    }
    M_EndPairFrame(frame);
}

// Finishes the handover frame after the survivor's dialogue: her phases
// start over with her own HP.
static void M_EndHandOver(MY_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    frame->fight->mai_yuki.talking = false;
    state->phase = MY_PHASE_SETUP;
    state->phase_frame = 0;
    state->hp = MY_SURVIVOR_HP;
    M_EndPairFrame(frame);
}

// The snowballs.

static void M_AddBall(BOSS_FIGHT *const fight)
{
    const BOSS_BALL_TEMPLATE *const template = &fight->balls.template;
    const uint8_t speed = Performance_TuneSpeed(template->speed);
    for (size_t i = 0; i < 63; i++) {
        BOSS_BALL *const ball = &fight->balls.balls[i];
        if (ball->flag != 0) {
            continue;
        }
        ball->flag = 1;
        ball->current = template->origin;
        ball->velocity = Math16_ToVector(speed, template->angle);
        ball->angle = template->angle;
        ball->speed = template->speed;
        ball->sprite = template->sprite;
        ball->hp = template->hp;
        ball->damaged = 0;
        ball->revenge = template->revenge;
        return;
    }
}

static void M_ResetBalls(BOSS_FIGHT *const fight)
{
    for (size_t i = 0; i < 63; i++) {
        fight->balls.balls[i].flag = 0;
    }
}

// Breaks a snowball: it slows to a quarter, adds 550 points and, with
// revenge above Y 240, fires the bullet template from where it broke.
static void M_BreakBall(MY_FRAME *const frame, BOSS_BALL *const ball)
{
    ball->flag++;
    ball->age = 0;
    ball->sprite = MY_SNOW_DECAY;
    ball->velocity.x = (int16_t)(ball->velocity.x / 4);
    ball->velocity.y = (int16_t)(ball->velocity.y / 4);
    Score_Add(550);
    if (ball->revenge != 0 && ball->current.y <= 240 * 16) {
        frame->bullet.origin = ball->current;
        M_Fire(frame, false, false);
    }
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Moves the snowballs, frees those 16 pixels off the playfield, hits the
// player within 8 pixels and lets shots damage the snow; broken ones decay
// through four cels, one every fourth frame.
static void M_UpdateBalls(MY_FRAME *const frame)
{
    const BOSS_INPUT *const input = frame->input;
    for (size_t i = 0; i < 63; i++) {
        BOSS_BALL *const ball = &frame->fight->balls.balls[i];
        if (ball->flag == 0) {
            continue;
        }
        ball->age++;
        ball->previous = ball->current;
        ball->current.x = Math16_Wrap(ball->current.x + ball->velocity.x);
        ball->current.y = Math16_Wrap(ball->current.y + ball->velocity.y);
        const MATH16_VECTOR at = ball->current;
        if (at.x <= -256 || at.x >= 384 * 16 + 256 || at.y <= -256
            || at.y >= 368 * 16 + 256) {
            ball->flag = 0;
            continue;
        }
        if (ball->flag == 2) {
            if ((ball->age & 3) == 0) {
                ball->sprite++;
                if (ball->sprite >= MY_SNOW_DECAY + 4) {
                    ball->flag = 0;
                }
            }
            continue;
        }
        const uint16_t x = (uint16_t)(at.x - input->player.x + 128);
        const uint16_t y = (uint16_t)(at.y - input->player.y + 128);
        if (x <= 256 && y <= 256) {
            *frame->player_hit = true;
        }
        const uint16_t damage = ShotPool_Hit(
            at, (MATH16_VECTOR) { 128, 128 }, false, input->bomb, input->frame);
        if (damage == 0) {
            continue;
        }
        if (ball->sprite != MY_SNOW) {
            Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
            continue;
        }
        ball->damaged = 1;
        ball->hp = Math16_Wrap(ball->hp - damage);
        Audio_PlayEffect(AUDIO_EFFECT_HIT);
        if (ball->hp < 0) {
            M_BreakBall(frame, ball);
        }
    }
}

// Adds a snowball, then turns the template by delta.
static void M_AddBallTurn(BOSS_FIGHT *const fight, const uint8_t delta)
{
    M_AddBall(fight);
    fight->balls.template.angle =
        (uint8_t)(fight->balls.template.angle + delta);
}

// Moves a survivor by a random flight while repeating patterns.
static void M_Pursue(
    BOSS_FIGHT *const fight, const int16_t frame, const int16_t offset)
{
    if (fight->state.phase_state >= 2 && frame >= 64) {
        Boss_FlyRandom(fight, Math16_Wrap(frame % 64 - offset));
    }
}

static bool M_Finish(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->mode = 0;
    return true;
}

// Yuki's solo patterns.

static bool M_SoloRingSweep(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now == 48) {
        my->yuki_angle = (uint8_t)Random_RingU16();
        my->yuki_step = 1;
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_RING;
        frame->bullet.special_motion = BULLET_EXACT_LINEAR;
        frame->bullet.pattern = MY_SMALL_RED;
        frame->bullet.spread = (uint8_t)(frame->input->rank + 5);
        frame->bullet.speed = 3 * 16 + 6;
        fight->state.sprite = MY_YUKI_FIRE;
        M_Tune(frame);
        return false;
    }
    if (now < 48) {
        return false;
    }
    if (now % 2 == 0) {
        frame->bullet.angle = my->yuki_angle;
        my->yuki_angle = (uint8_t)(my->yuki_angle + my->yuki_step);
        M_Fire(frame, true, false);
        if (now % 16 == 0) {
            my->yuki_angle = (uint8_t)(my->yuki_angle + my->yuki_step * 12);
        }
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    if (now == 160) {
        my->yuki_step = (int8_t)-my->yuki_step;
    }
    if (now == 256) {
        return M_Finish(&fight->state);
    }
    M_Pursue(fight, now, 0);
    return false;
}

static bool M_SoloRandomSpreads(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const int16_t now = M_Frame(frame);
    if (now == 8) {
        frame->bullet.angle = 0x80;
        frame->bullet.spawn_type = MY_CF_ND;
        frame->bullet.group = BULLET_SPREAD;
        fight->state.sprite = MY_YUKI_FIRE;
        frame->bullet.pattern = MY_BALL_RED;
        return false;
    }
    if (now < 8) {
        return false;
    }
    if (now % 2 == 0) {
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 8);
        frame->bullet.spread = M_Random(7);
        frame->bullet.spread_delta = 6;
        M_Tune(frame);
        M_Fire(frame, false, false);
        frame->bullet.angle += 6;
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    if (now == 256) {
        return M_Finish(&fight->state);
    }
    M_Pursue(fight, now, 0);
    return false;
}

static bool M_SoloRandomRings(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const int16_t now = M_Frame(frame);
    if (now == 8) {
        frame->bullet.spawn_type = MY_CF_ND;
        frame->bullet.group = BULLET_RING;
        frame->bullet.pattern = 0;
        frame->bullet.spread = 24;
        M_Tune(frame);
        fight->state.sprite = MY_YUKI_FIRE;
        return false;
    }
    if (now < 8) {
        return false;
    }
    if (now % 16 == 0) {
        frame->bullet.angle = (uint8_t)Random_RingU16();
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 32);
        M_Fire(frame, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (now == 160) {
        return M_Finish(&fight->state);
    }
    M_Pursue(fight, now, 32);
    return false;
}

static bool M_SoloSnowFan(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_BALL_TEMPLATE *const balls = &fight->balls.template;
    const int16_t now = M_Frame(frame);
    if (now < 32) {
        M_Gather(fight->state.current, Math16_Wrap(now - 16));
        frame->bullet.spawn_type = MY_CF_ND;
        frame->bullet.group = BULLET_SPREAD_AIMED;
        frame->bullet.pattern = MY_BALL_RED;
        frame->bullet.spread = 5;
        frame->bullet.spread_delta = 12;
        frame->bullet.angle = 0;
        M_Tune(frame);
        fight->state.sprite = MY_YUKI_FIRE;
        balls->speed = 4 * 16;
        return false;
    }
    if (now % 32 == 0) {
        frame->bullet.speed = (uint8_t)(M_Random(0x1f) + 16);
        M_Fire(frame, false, false);
        balls->angle = M_AimFrom(frame, balls->origin, 0);
        M_AddBallTurn(fight, (uint8_t)-12);
        M_AddBallTurn(fight, (uint8_t)-12);
        M_AddBallTurn(fight, 36);
        M_AddBallTurn(fight, 12);
        M_AddBall(fight);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (now == 160) {
        return M_Finish(&fight->state);
    }
    M_Pursue(fight, now, 32);
    return false;
}

static bool M_SoloSnowCross(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now < 32) {
        M_Gather(fight->state.current, Math16_Wrap(now - 16));
        fight->state.sprite = MY_YUKI_FIRE;
        fight->balls.template.speed = 2 * 16;
        return false;
    }
    if (now == 32) {
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (now % 4 == 0) {
        for (int i = 0; i < 4; i++) {
            M_AddBallTurn(fight, 0x40);
        }
        fight->balls.template.angle =
            (uint8_t)(fight->balls.template.angle + my->snow_step);
    }
    if (now == 64) {
        M_Finish(&fight->state);
        my->snow_step = (int8_t)-my->snow_step;
        return true;
    }
    return false;
}

static bool M_SoloVectorStacks(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now == 24) {
        frame->bullet.spawn_type = MY_CF_ND;
        frame->bullet.group = BULLET_STACK;
        frame->bullet.pattern = MY_VECTOR_RED;
        frame->bullet.stack = 8;
        frame->bullet.stack_delta = 6;
        frame->bullet.angle = 0x10;
        frame->bullet.speed = 2 * 16;
        M_Tune(frame);
        fight->state.sprite = MY_YUKI_FIRE;
        return false;
    }
    if (now < 24) {
        return false;
    }
    if (now % 2 == 0) {
        frame->bullet.angle = my->yuki_angle;
        M_Fire(frame, false, false);
        my->yuki_angle = (uint8_t)(my->yuki_angle + my->yuki_step);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    if (now == 64) {
        my->yuki_step = (int8_t)-my->yuki_step;
        my->yuki_angle = (uint8_t)my->yuki_step < 0x7f ? 0x10 : 0x70;
        return M_Finish(&fight->state);
    }
    if (fight->state.phase_state > 2) {
        Boss_FlyRandom(fight, Math16_Wrap(now % 64 - 25));
    }
    return false;
}

// Accelerating random bullets every fourth frame, under random flights
// from frame 128.
static void M_SoloSpeedup(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const int16_t now = M_Frame(frame);
    if (now == 8) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_RANDOM;
        frame->bullet.special_motion = BULLET_ACCELERATE;
        BulletPool_SetSpecialControl(1);
        frame->bullet.pattern = MY_VECTOR_RED;
        frame->bullet.spread = (uint8_t)(frame->input->rank * 2 + 4);
        fight->state.sprite = MY_YUKI_FIRE;
        frame->bullet.speed = 2 * 16;
        return;
    }
    if (now < 8) {
        return;
    }
    if (now % 4 == 0) {
        M_Fire(frame, true, false);
    }
    if (now >= 128) {
        const int16_t offset = now < 320 ? 32 : 0;
        Boss_FlyRandom(fight, Math16_Wrap(now % 64 - offset));
    }
}

// Mai's solo patterns.

// Eight two-bullet spreads every 16 frames, each wider and faster.
static void M_WideningFans(MY_FRAME *const frame)
{
    frame->bullet.spread_delta = 12;
    frame->bullet.speed = 3 * 16;
    for (int i = 0; i < 8; i++) {
        M_Fire(frame, false, false);
        frame->bullet.spread_delta += 8;
        frame->bullet.speed += 6;
    }
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Ends a pattern at end, or pursues from the third on.
static bool M_EndOrPursue(
    BOSS_FIGHT *const fight, const int16_t now, const int16_t end)
{
    if (now == end) {
        return M_Finish(&fight->state);
    }
    M_Pursue(fight, now, 0);
    return false;
}

static bool M_SoloWideningFans(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const int16_t now = M_Frame(frame);
    if (now == 32) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_SPREAD;
        frame->bullet.pattern = MY_SMALL_BLUE;
        frame->bullet.spread = 2;
        frame->bullet.angle = 0x40;
        fight->state.sprite = MY_SOLO_FIRE;
        return false;
    }
    if (now < 32) {
        return false;
    }
    if (now % 16 == 0) {
        M_WideningFans(frame);
    }
    return M_EndOrPursue(fight, now, 160);
}

static bool M_SoloTurningStacks(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now == 32) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_STACK;
        BulletPool_SetSpecialControl(1);
        frame->bullet.special_motion = BULLET_TURN;
        frame->bullet.pattern = MY_V_BLUE;
        frame->bullet.stack = (uint8_t)(frame->input->rank + 4);
        frame->bullet.stack_delta = 16;
        frame->bullet.speed = 2 * 16;
        fight->state.sprite = MY_SOLO_FIRE;
        my->mai_angle = 0x60;
        return false;
    }
    if (now < 32) {
        return false;
    }
    if (now % 16 == 0) {
        if (now % 32 == 0) {
            frame->bullet.angle = my->mai_angle;
            BulletPool_SetSpecialAngle(0xc0);
        } else {
            frame->bullet.angle = (uint8_t)(0x80 - my->mai_angle);
            BulletPool_SetSpecialAngle(0x40);
        }
        M_Fire(frame, true, true);
        my->mai_angle += 9;
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_EndOrPursue(fight, now, 192);
}

// Sets the snowball template for Mai's breakable snow.
static void M_Snow(
    BOSS_FIGHT *const fight, const uint8_t speed, const int16_t hp)
{
    BOSS_BALL_TEMPLATE *const template = &fight->balls.template;
    template->speed = speed;
    template->hp = hp;
    template->revenge = 1;
    template->sprite = MY_SNOW;
}

static bool M_SoloFansAndSnow(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_BALL_TEMPLATE *const balls = &fight->balls.template;
    const int16_t now = M_Frame(frame);
    if (now == 32) {
        fight->state.sprite = MY_SOLO_FIRE;
        M_Snow(fight, 3 * 16, 24);
        return false;
    }
    if (now < 32) {
        return false;
    }
    if (now % 16 == 0) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_SPREAD;
        frame->bullet.pattern = MY_OUTLINED_BLUE;
        frame->bullet.spread = 2;
        frame->bullet.angle = 0x40;
        M_WideningFans(frame);
        frame->bullet.group = BULLET_RANDOM;
        frame->bullet.pattern = 0;
        frame->bullet.spread = 3;
        frame->bullet.speed = 2 * 16;
        if (now % 32 == 0) {
            balls->angle = M_AimFrom(frame, balls->origin, 0x20);
            M_AddBallTurn(fight, (uint8_t)-0x20);
            M_AddBallTurn(fight, (uint8_t)-0x20);
            M_AddBall(fight);
        }
    }
    return M_EndOrPursue(fight, now, 224);
}

static bool M_SoloTurningFans(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    const int16_t now = M_Frame(frame);
    if (now == 32) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_SPREAD_STACK;
        BulletPool_SetSpecialControl(1);
        frame->bullet.special_motion = BULLET_TURN;
        frame->bullet.pattern = MY_V_BLUE;
        frame->bullet.spread = 2;
        frame->bullet.spread_delta = 8;
        frame->bullet.stack = 2;
        frame->bullet.stack_delta = 8;
        frame->bullet.speed = 3 * 16;
        fight->state.sprite = MY_SOLO_FIRE;
        BulletPool_SetSpecialAngle((uint8_t)-0x4a);
        return false;
    }
    if (now < 32) {
        return false;
    }
    if (now % 16 == 0) {
        frame->bullet.angle = 0x80;
        M_Fire(frame, true, true);
        BulletPool_SetSpecialAngle((uint8_t)-g_BulletPool->special_angle);
        frame->bullet.angle = 0;
        M_Fire(frame, true, true);
        const uint8_t turn = g_BulletPool->special_angle;
        BulletPool_SetSpecialAngle((uint8_t)(-turn + 8));
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return M_EndOrPursue(fight, now, 192);
}

static bool M_SoloRevengeSnow(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now == 32) {
        fight->state.sprite = MY_SOLO_FIRE;
        M_Snow(fight, 28, 6);
        fight->balls.template.angle = 0x80;
        return false;
    }
    if (now < 32) {
        return false;
    }
    if (now > 128) {
        my->snow_step = (int8_t)-my->snow_step;
        my->snow_angle = (uint8_t)my->snow_step < 0x7f ? 0 : 0x80;
        return M_Finish(&fight->state);
    }
    frame->bullet.spawn_type = BULLET_NO_DECELERATE;
    frame->bullet.group = BULLET_RANDOM_SPEED;
    frame->bullet.pattern = MY_SMALL_BLUE;
    frame->bullet.spread = 8;
    frame->bullet.speed = 24;
    if (now % 4 == 0) {
        fight->balls.template.angle = my->snow_angle;
        M_AddBall(fight);
        my->snow_angle = (uint8_t)(my->snow_angle + my->snow_step);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return false;
}

static bool M_SoloLaserBounce(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    const int16_t now = M_Frame(frame);
    if (now == 16) {
        fight->state.sprite = MY_SOLO_FIRE;
        const int delta = (Random_RingU16() & 0x0f) + 0x10;
        frame->laser.active_age = 32;
        frame->laser.shrink_age = 90;
        frame->laser.angle = (uint8_t)(64 - delta - delta / 2);
        for (uint8_t slot = 0; slot < 4; slot++) {
            if (slot != 0) {
                frame->laser.angle = (uint8_t)(frame->laser.angle + delta);
            }
            LaserPool_SetTemplate(&frame->laser);
            LaserPool_AddFixed(slot);
        }
        my->bounce_angle = 0xf8;
        return false;
    }
    if (now <= 32) {
        return false;
    }
    if (now > 128) {
        return M_Finish(&fight->state);
    }
    if (now % 8 == 0) {
        frame->bullet.spawn_type = BULLET_NO_DECELERATE;
        frame->bullet.group = BULLET_STACK;
        frame->bullet.pattern = MY_V_BLUE;
        frame->bullet.stack = 8;
        frame->bullet.stack_delta = 6;
        frame->bullet.speed = 24;
        frame->bullet.special_motion = BULLET_BOUNCE_X_TOP;
        BulletPool_SetSpecialControl(1);
        frame->bullet.angle = my->bounce_angle;
        M_Fire(frame, true, false);
        frame->bullet.angle = (uint8_t)(0x80 - my->bounce_angle);
        M_Fire(frame, true, false);
        my->bounce_angle += 8;
        if (my->bounce_angle > 0x30) {
            my->bounce_angle = 0xf8;
        }
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    frame->bullet.spawn_type = BULLET_NO_DECELERATE;
    frame->bullet.group = BULLET_RANDOM_SPEED;
    frame->bullet.pattern = MY_SMALL_BLUE;
    frame->bullet.spread = 6;
    frame->bullet.speed = 24;
    return false;
}

static const MY_PATTERN_FN m_SoloPatterns[] = {
    [SOLO_RING_SWEEP] = M_SoloRingSweep,
    [SOLO_RANDOM_SPREADS] = M_SoloRandomSpreads,
    [SOLO_RANDOM_RINGS] = M_SoloRandomRings,
    [SOLO_SNOW_FAN] = M_SoloSnowFan,
    [SOLO_SNOW_CROSS] = M_SoloSnowCross,
    [SOLO_VECTOR_STACKS] = M_SoloVectorStacks,
    [SOLO_WIDENING_FANS] = M_SoloWideningFans,
    [SOLO_TURNING_STACKS] = M_SoloTurningStacks,
    [SOLO_FANS_AND_SNOW] = M_SoloFansAndSnow,
    [SOLO_TURNING_FANS] = M_SoloTurningFans,
    [SOLO_REVENGE_SNOW] = M_SoloRevengeSnow,
    [SOLO_LASER_BOUNCE] = M_SoloLaserBounce,
};

// The patterns that Mai's laser cycle fires from its second turn on,
// each from its own frame 0 to 128 of the 256.

// Sets a cloud template for a laser cycle pattern.
static void M_CycleTemplate(
    MY_FRAME *const frame, const uint8_t group, const uint8_t spread)
{
    frame->bullet.spawn_type = MY_CF_ND;
    frame->bullet.group = group;
    frame->bullet.special_motion = BULLET_TURN;
    frame->bullet.pattern = MY_V_BLUE;
    frame->bullet.spread = spread;
    frame->bullet.speed = 3 * 16;
    frame->bullet.angle = 0;
}

static void M_LaserFans(MY_FRAME *const frame, const int16_t cycle)
{
    if (cycle == 0) {
        M_CycleTemplate(frame, BULLET_SPREAD, 3);
        frame->bullet.spread_delta = 12;
        M_Tune(frame);
    }
    if (cycle <= 128 && cycle % 4 == 0) {
        M_Fire(frame, false, false);
        frame->bullet.angle += 6;
    }
}

static void M_LaserRings(MY_FRAME *const frame, const int16_t cycle)
{
    if (cycle == 0) {
        M_CycleTemplate(frame, BULLET_RING, 24);
        M_Tune(frame);
    }
    if (cycle <= 128 && cycle % 16 == 0) {
        M_Fire(frame, false, false);
        frame->bullet.angle++;
    }
}

static void M_LaserSnow(MY_FRAME *const frame, const int16_t cycle)
{
    BOSS_FIGHT *const fight = frame->fight;
    if (cycle == 0) {
        M_Snow(fight, 3 * 16, 24);
        fight->balls.template.angle = 0x80;
        frame->bullet.spawn_type = MY_CF_ND;
        frame->bullet.group = BULLET_RANDOM;
        frame->bullet.pattern = 0;
        frame->bullet.spread = 4;
        frame->bullet.speed = 2 * 16;
        M_Tune(frame);
    }
    if (cycle <= 128 && cycle % 16 == 0) {
        fight->balls.template.angle += 0x10;
        M_AddBallTurn(fight, (uint8_t)-0x10);
        M_AddBallTurn(fight, (uint8_t)-0x10);
        M_AddBallTurn(fight, 4);
    }
}

// rank + 5 lasers around Mai that turn ever faster, slow, grow, flip
// direction and shrink every 256 frames, under a pattern from frame 288
// and random flights from 544.
static void M_LaserCycle(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    if (state->phase_frame == 32) {
        frame->laser.color = 8;
        frame->laser.width = 8;
        const uint8_t offset = (uint8_t)Random_RingU16();
        my->laser_count = (uint8_t)(frame->input->rank + 5);
        for (int i = 0; i < my->laser_count; i++) {
            const int spoke = (i << 8) / my->laser_count;
            frame->laser.angle = (uint8_t)(spoke + offset);
            LaserPool_SetTemplate(&frame->laser);
            LaserPool_AddManual((uint8_t)i);
        }
        my->laser_fraction = 0;
        my->laser_speed = 1;
        my->laser_pattern = LASER_ROTATING_FANS;
        my->laser_direction = 1;
        my->laser_patterns = 0;
        return;
    }
    if (state->phase_frame < 32) {
        return;
    }
    const int16_t cycle = (int16_t)((state->phase_frame - 32) % 256);
    for (int i = 0; i < my->laser_count; i++) {
        LaserPool_SetOrigin((uint8_t)i, state->current);
    }
    for (int i = 0; i < my->laser_count; i++) {
        if (cycle == 160) {
            LaserPool_Grow((uint8_t)i);
        } else if (cycle == 212) {
            LaserPool_Rewind((uint8_t)i);
        }
    }
    if (cycle == 180) {
        my->laser_direction = (int8_t)-my->laser_direction;
    }
    const int16_t odd = (int16_t)(frame->input->frame % 2);
    if (cycle <= 112) {
        my->laser_speed = Math16_Wrap(my->laser_speed + odd);
        if (my->laser_speed > 0x80) {
            my->laser_speed = 0x80;
        }
    } else if (cycle <= 192) {
        my->laser_speed = Math16_Wrap(my->laser_speed - 2);
        if (my->laser_speed < 0) {
            my->laser_speed = 0;
        }
    } else {
        my->laser_speed = Math16_Wrap(my->laser_speed + odd);
        if (cycle > 212 && M_Random(0x1f) == 0) {
            state->phase_frame = Math16_Wrap(state->phase_frame + 255 - cycle);
        }
    }
    if (cycle == 0) {
        my->laser_pattern = (uint8_t)(my->laser_patterns % 3);
        my->laser_patterns++;
    }
    if (state->phase_frame >= 288) {
        const int16_t own = (int16_t)((state->phase_frame - 32) % 256);
        if (my->laser_pattern == LASER_ROTATING_FANS) {
            M_LaserFans(frame, own);
        } else if (my->laser_pattern == LASER_ROTATING_RINGS) {
            M_LaserRings(frame, own);
        } else {
            M_LaserSnow(frame, own);
        }
        if (state->phase_frame >= 544 && cycle <= 96) {
            Boss_FlyRandom(fight, (int16_t)(cycle - 32));
        }
    }
    my->laser_fraction = Math16_Wrap(my->laser_fraction + my->laser_speed);
    if (my->laser_fraction >= 16) {
        const int turn = my->laser_fraction / 16 * my->laser_direction;
        my->laser_fraction %= 16;
        for (int i = 0; i < my->laser_count; i++) {
            const uint8_t angle = g_LaserPool->slots[i].angle;
            LaserPool_SetAngle((uint8_t)i, (uint8_t)(angle + turn));
        }
    }
}

// The survivor's shared phases.

// A survivor's HP, its end in the first wave, sprites, snowball and
// defeat bonus.
typedef struct {
    int16_t hp;
    int16_t end_hp;
    uint8_t still;
    uint8_t ready;
    uint8_t attack;
    int16_t ball;
    uint16_t bonus;
} SOLO_SHAPE;

// clang-format off
static const SOLO_SHAPE m_Mai = { 7800, 5800, MY_STILL, 204, 188, MY_SNOW, 70 };

static const SOLO_SHAPE m_Yuki = {
    7900, 4600, 196, 204, 204, MY_YUKI_BALL, 50
};

static const SOLO_SHAPE *M_Shape(const BOSS_FIGHT *const fight)
{
    return fight->mai_yuki.survivor == BOSS_SURVIVOR_MAI ? &m_Mai : &m_Yuki;
}

// Fills the survivor's HP over 64 frames, waits 64 more, then flies to the
// center and reports arriving there with her attack sprites.
static bool M_SoloEntrance(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    const SOLO_SHAPE *const shape = M_Shape(fight);
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    if (state->phase == MY_PHASE_SETUP) {
        if (state->phase_frame == 1) {
            state->hp = shape->hp;
            state->end_hp = shape->end_hp;
            GATHER_TEMPLATE gather = g_BulletPool->gather_template;
            gather.radius = 64 * 16;
            gather.angle_delta = 2;
            gather.ring_points = 8;
            BulletPool_SetGatherTemplate(&gather);
            state->sprite = shape->still;
            fight->sprite_left = (uint8_t)(shape->still + 2);
            fight->sprite_right = (uint8_t)(shape->still + 1);
            fight->sprite_stay = shape->still;
            fight->balls.template.sprite = shape->ball;
        }
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Boss_SetBombingBackground(BOSS_BACKGROUND_MAI_YUKI);
        }
        return false;
    }
    if (state->phase == MY_PHASE_READY) {
        if (state->phase_frame >= 64) {
            state->sprite = shape->ready;
            state->phase++;
            state->phase_frame = 0;
            fight->mai_yuki.custom = BOSS_CUSTOM_BALLS;
        }
        return false;
    }
    if (!Boss_FlyTowards(fight, (MATH16_VECTOR) { 192 * 16, 96 * 16 })) {
        return false;
    }
    state->sprite = shape->attack;
    state->phase++;
    state->phase_frame = 0;
    state->mode = 1;
    state->phase_state = 0;
    fight->sprite_left = (uint8_t)(shape->attack + 2);
    fight->sprite_right = (uint8_t)(shape->attack + 1);
    fight->sprite_stay = shape->attack;
    return true;
}

// Runs a wave: a solo pattern, then a reposition that counts it and picks
// the next from bank by the count's parity, until limit. Returns whether
// the wave ends, by count or by HP, adding the bonus on the latter.
static bool M_SoloWave(
    MY_FRAME *const frame, const bool reposition, const uint8_t limit,
    const uint8_t bank[2])
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->mode == 0) {
        if (reposition) {
            state->phase_frame = 0;
            state->mode++;
            state->phase_state++;
            if (state->phase_state >= limit) {
                return true;
            }
            fight->mai_yuki.solo_pattern = bank[state->phase_state & 1];
        }
    } else if (state->mode == 1) {
        m_SoloPatterns[fight->mai_yuki.solo_pattern](frame);
    }
    if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
        return false;
    }
    Boss_AddBonus(fight, 10);
    return true;
}

// Flies to x, y while shots hit; reports arriving.
static bool M_SoloApproach(MY_FRAME *const frame, const int16_t y)
{
    Boss_Hit(frame->fight, frame->input, frame->player_hit);
    return Boss_FlyTowards(frame->fight, (MATH16_VECTOR) { 192 * 16, y });
}

// Explodes the survivor and clears her snowballs; bonus says whether she
// fell to shots.
static void M_SoloDefeat(BOSS_FIGHT *const fight, const bool bonus)
{
    BOSS_STATE *const state = &fight->state;
    state->phase_state = bonus ? 1 : 0;
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
    state->phase_frame = 0;
    state->phase = BOSS_PHASE_EXPLODE_SMALL;
    M_ResetBalls(fight);
    fight->mai_yuki.custom = BOSS_CUSTOM_NONE;
}

static void M_UpdateYuki(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    if (state->phase <= SOLO_ENTRANCE) {
        if (M_SoloEntrance(frame)) {
            fight->partner.current.x = state->current.x;
            fight->partner.current.y = Math16_Wrap(state->current.y + 256);
            EffectPool_AddCircle(state->current, true);
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
            my->solo_pattern = SOLO_RING_SWEEP;
        }
        return;
    }
    bool reposition = false;
    switch (state->phase) {
    case SOLO_WAVE_1:
        if (state->mode == 0) {
            reposition = Boss_FlyTowards(fight, fight->partner.current);
            if (reposition) {
                fight->partner.current.x = state->current.x;
                fight->partner.current.y = 96 * 16;
            }
        }
        if (M_SoloWave(frame, reposition, 12, m_YukiWave1)) {
            Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 3200);
        }
        break;
    case SOLO_APPROACH_2:
        if (M_SoloApproach(frame, 96 * 16)) {
            state->phase++;
            state->phase_frame = 0;
            my->solo_pattern = SOLO_RANDOM_RINGS;
            state->mode = 1;
        }
        break;
    case SOLO_WAVE_2:
        if (state->mode == 0) {
            const MATH16_VECTOR target = { state->current.x, 96 * 16 };
            reposition = Boss_FlyTowards(fight, target);
        }
        if (M_SoloWave(frame, reposition, 24, m_YukiWave2)) {
            Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 1200);
        }
        break;
    case SOLO_APPROACH_3:
        if (M_SoloApproach(frame, 96 * 16)) {
            state->phase++;
            state->phase_frame = 0;
        }
        break;
    case SOLO_WAVE_3:
        M_SoloSpeedup(frame);
        if (state->phase_frame < 2000) {
            if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 0);
        break;
    case SOLO_APPROACH_4:
        if (M_SoloApproach(frame, 96 * 16)) {
            state->phase++;
            state->phase_frame = 0;
            my->solo_pattern = SOLO_SNOW_CROSS;
            state->mode = 1;
            my->yuki_step = 8;
            my->yuki_angle = 0x10;
            my->snow_step = -8;
        }
        break;
    case SOLO_WAVE_4:
        if (state->mode == 0 && state->phase_frame >= 8) {
            state->phase_frame = 0;
            state->mode++;
            state->phase_state++;
            if (state->phase_state >= 36) {
                M_SoloDefeat(fight, false);
                return;
            }
            my->solo_pattern = m_YukiWave4[state->phase_state % 5];
        } else if (state->mode == 1) {
            m_SoloPatterns[my->solo_pattern](frame);
        }
        if (Boss_Hit(fight, frame->input, frame->player_hit)) {
            M_SoloDefeat(fight, true);
            return;
        }
        break;
    default:
        break;
    }
}

static void M_UpdateMai(MY_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_MAI_YUKI *const my = &fight->mai_yuki;
    if (state->phase <= SOLO_ENTRANCE) {
        if (M_SoloEntrance(frame)) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
            EffectPool_AddCircle(state->current, true);
            my->solo_pattern = SOLO_WIDENING_FANS;
        }
        return;
    }
    bool reposition = false;
    switch (state->phase) {
    case SOLO_WAVE_1:
    case SOLO_WAVE_3:
        if (state->mode == 0) {
            reposition =
                Boss_FlyRandom(fight, Math16_Wrap(state->phase_frame - 32));
        }
        const bool first = state->phase == SOLO_WAVE_1;
        if (M_SoloWave(
                frame, reposition, 36, first ? m_MaiWave1 : m_MaiWave3)) {
            Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, first ? 2800 : 0);
        }
        break;
    case SOLO_APPROACH_2:
        if (M_SoloApproach(frame, 128 * 16)) {
            state->phase++;
            state->phase_frame = 0;
        }
        break;
    case SOLO_WAVE_2:
        M_LaserCycle(frame);
        if (state->phase_frame < 5000) {
            if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        for (uint8_t i = 0; i < 10; i++) {
            LaserPool_Stop(i);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 1200);
        break;
    case SOLO_APPROACH_3:
    case SOLO_APPROACH_4:
        if (M_SoloApproach(frame, 96 * 16)) {
            state->phase++;
            state->phase_frame = 0;
            my->snow_angle = 0x80;
            my->snow_step = -4;
        }
        break;
    case SOLO_WAVE_4:
        if (state->mode == 0) {
            const int16_t flight = Math16_Wrap(state->phase_frame - 4);
            if (Boss_FlyRandom(fight, flight)) {
                state->phase_frame = 0;
                state->mode++;
                state->phase_state++;
                if (state->phase_state >= 20) {
                    M_SoloDefeat(fight, false);
                    return;
                }
                my->solo_pattern = m_MaiWave4[state->phase_state & 1];
            }
        } else if (state->mode == 1) {
            m_SoloPatterns[my->solo_pattern](frame);
        }
        if (Boss_Hit(fight, frame->input, frame->player_hit)) {
            M_SoloDefeat(fight, true);
            return;
        }
        break;
    default:
        break;
    }
}

static void M_UpdateSolo(
    MY_FRAME *const frame, MATH16_VECTOR *const homing, uint8_t *const slowdown,
    BOSS_UPDATE *const out)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    const bool mai = fight->mai_yuki.survivor == BOSS_SURVIVOR_MAI;
    *homing = state->current;
    frame->bullet.origin = state->current;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = state->current;
    BulletPool_SetGatherTemplate(&gather);
    if (mai) {
        frame->laser.origin = state->current;
    }
    fight->balls.template.origin = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    if (state->phase >= BOSS_PHASE_EXPLODE_SMALL) {
        const uint16_t bonus = M_Shape(fight)->bonus;
        Boss_UpdateDefeat(fight, frame->input, bonus, homing, slowdown, out);
        return;
    }
    if (mai) {
        M_UpdateMai(frame);
    } else {
        M_UpdateYuki(frame);
    }
    M_UpdateBalls(frame);
    Hud_UpdateHp(state->hp, M_Shape(fight)->hp);
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    memset(&fight->mai_yuki, 0, sizeof(fight->mai_yuki));
    memset(fight->customs, 0, sizeof(fight->customs));
    fight->state.current = (MATH16_VECTOR) { 96 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->partner.current = (MATH16_VECTOR) { 288 * 16, 64 * 16 };
    fight->partner.previous = fight->partner.current;
    fight->state.sprite = MY_STILL;
    fight->partner.sprite = MY_STILL;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
    fight->sprite_left = MY_LEFT;
    fight->sprite_right = MY_RIGHT;
    fight->sprite_stay = MY_STILL;
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(input->rank <= 3);
    MY_FRAME frame = {
        .fight = fight,
        .input = input,
        .player_hit = player_hit,
        .bullet = g_BulletPool->template,
        .laser = g_LaserPool->template,
    };
    if (fight->mai_yuki.talking) {
        M_EndHandOver(&frame);
    } else if (fight->mai_yuki.survivor != BOSS_SURVIVOR_NONE) {
        M_UpdateSolo(&frame, homing, slowdown, out);
    } else {
        const BOSS_STATE *const mai = &fight->state;
        const bool lower = mai->current.y > fight->partner.current.y;
        *homing = lower ? mai->current : fight->partner.current;
        fight->state.phase_frame = Math16_Wrap(fight->state.phase_frame + 1);
        M_UpdatePair(&frame, slowdown, out);
    }
    BulletPool_SetTemplate(&frame.bullet);
    LaserPool_SetTemplate(&frame.laser);
    return OK;
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    return Boss_DrawOpaqueBackground(fight, 96, 72, 1, 9, tiles);
}

// Draws one of the pair, animating the fire sprite and flashing white on
// damage.
static RESULT M_DrawOne(
    const BFNT_PATTERN_IMAGE patterns[256], const int16_t left,
    const int16_t top, uint16_t pattern, const uint8_t damage,
    const uint16_t frame)
{
    if (pattern == MY_FIRE || pattern == MY_FIRE + MY_YUKI) {
        pattern += frame % 8 / 2;
    }
    const BOSS_PATTERN kind =
        damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE;
    return Boss_DrawPattern(patterns, pattern, left, top, kind);
}

static RESULT M_DrawSurvivor(
    const BOSS_STATE *const state, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame)
{
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase == BOSS_PHASE_EXPLODE_BIG) {
        return Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE);
    }
    uint16_t pattern = state->sprite;
    if (pattern == MY_YUKI_FIRE || pattern == MY_SOLO_FIRE) {
        pattern += frame % 8 / 2;
    }
    const BOSS_PATTERN kind =
        state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE;
    return Boss_DrawPattern(patterns, pattern, left, top, kind);
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const mai = &fight->state;
    BOSS_STATE *const yuki = &fight->partner;
    if (fight->mai_yuki.survivor != BOSS_SURVIVOR_NONE) {
        MUST(M_DrawSurvivor(mai, patterns, frame));
        return Boss_DrawExplosions(patterns, palette_changed);
    }
    const int16_t mai_left = Math16_ToPixel(mai->current.x);
    const int16_t mai_top = Math16_Wrap(Math16_ToPixel(mai->current.y) - 16);
    const int16_t yuki_left = Math16_ToPixel(yuki->current.x);
    const int16_t yuki_top = Math16_Wrap(Math16_ToPixel(yuki->current.y) - 16);
    const bool mai_fell = yuki->phase_state == 0;
    const uint16_t yuki_sprite = (uint16_t)(yuki->sprite + MY_YUKI);
    if (mai->phase == BOSS_PHASE_EXPLODE_BIG) {
        if (mai_fell) {
            MUST(Boss_DrawPattern(
                patterns, mai->sprite, mai_left, mai_top, BOSS_PATTERN_LARGE));
            MUST(M_DrawOne(
                patterns, yuki_left, yuki_top, yuki_sprite, yuki->damage,
                frame));
        } else {
            MUST(Boss_DrawPattern(
                patterns, yuki->sprite, yuki_left, yuki_top,
                BOSS_PATTERN_LARGE));
            MUST(M_DrawOne(
                patterns, mai_left, mai_top, mai->sprite, mai->damage, frame));
        }
    } else {
        const bool both = mai->phase <= BOSS_PHASE_EXPLODE_SMALL;
        if (both || !mai_fell) {
            MUST(M_DrawOne(
                patterns, mai_left, mai_top, mai->sprite, mai->damage, frame));
        }
        if (both || mai_fell) {
            MUST(M_DrawOne(
                patterns, yuki_left, yuki_top, yuki_sprite, yuki->damage,
                frame));
        }
    }
    MUST(Boss_DrawExplosions(patterns, palette_changed));
    mai->damage = 0;
    yuki->damage = 0;
    return OK;
}

// Draws the live snowballs, unscrolled, damaged snow in its white cels.
static RESULT M_DrawBalls(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256])
{
    for (size_t i = 0; i < 63; i++) {
        BOSS_BALL *const ball = &fight->balls.balls[i];
        if (ball->flag == 0) {
            continue;
        }
        int16_t pattern = ball->sprite;
        if (pattern < MY_SNOW_DAMAGED) {
            pattern = (int16_t)(pattern + (ball->age & 3));
            if (ball->damaged != 0) {
                pattern += 8;
            }
            ball->damaged = 0;
        }
        FAIL_IF(pattern < 0 || pattern >= 256, "Unowned ball %d", pattern);
        const BFNT_PATTERN_IMAGE image = patterns[pattern];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Unregistered ball pattern %d", pattern);
        int16_t top = Math16_ToPixel(ball->current.y);
        if (top < 0) {
            top += 400;
        } else if (top >= 400) {
            top -= 400;
        }
        const int16_t left = Math16_Wrap(Math16_ToPixel(ball->current.x) + 16);
        Draw_PackedTinyPattern(image.bank, image.image, left, top, 32);
    }
    return OK;
}

static RESULT M_DrawCustom(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const int16_t color)
{
    if (fight->mai_yuki.custom == BOSS_CUSTOM_CURVE_BULLETS) {
        CurveBullets_Draw(&fight->curve_bullets);
    } else if (fight->mai_yuki.custom == BOSS_CUSTOM_BALLS) {
        return M_DrawBalls(fight, patterns);
    }
    return OK;
}

// Fills the 56 rows above and below the 256-pixel backdrop and the 64
// columns on its sides in color.
static void M_FillBackdrop(const uint8_t color)
{
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BackdropRows(16, 56, color);
    Draw_BackdropRows(328, 56, color);
    Draw_BoxFill(&screen, 32, 72, 95, 327, color);
    Draw_BoxFill(&screen, 352, 72, 415, 327, color);
}

const BOSS_OPPONENT g_BossMaiYuki = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
    .draw_custom = M_DrawCustom,
};
