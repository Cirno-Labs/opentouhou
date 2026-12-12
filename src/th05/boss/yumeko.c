#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"
#include "th05/midboss.h"
#include "th05/performance.h"
#include "th05/shot_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

// Yumeko, the Stage 5 boss: her gate rises while she slides in, then two
// waves of 20 charged patterns between bouncing flights, each followed by
// a stationary pattern of aimed volleys and swords that speeds up near its
// end, the sword sweep and the final ring. Swords twirl before they fly,
// hit the player within 7 pixels and decay when hit or cleared. Keeps the
// original's quirks: a wave's twentieth flight ends it without a hit test;
// the stationary patterns' first volleys after an early speed-up fire at
// the stale angles of the shared boss bytes, for the first one the byte
// that the Stage 5 midboss leaves, 1 if it last attacked; the laser
// pattern's Lunatic volley window is shorter than Hard's; the sweep never
// resets its side, bullet speed or aim, so its first cycle fires four
// bursts and later ones five, the first silently at the last aim; and a
// timeout of the final ring loses the defeat bonus.

enum {
    YUMEKO_HP = 8300,
    YUMEKO_PHASE_WAVE_1 = 2,
    YUMEKO_PHASE_APPROACH_1 = 3,
    YUMEKO_PHASE_STATIONARY_1 = 4,
    YUMEKO_PHASE_WAVE_2 = 5,
    YUMEKO_PHASE_APPROACH_2 = 6,
    YUMEKO_PHASE_STATIONARY_2 = 7,
    YUMEKO_PHASE_SWEEP = 8,
    YUMEKO_PHASE_FINAL_APPROACH = 9,
    YUMEKO_PHASE_FINAL_RING = 10,
    YUMEKO_STILL = 180,
    YUMEKO_CHARGE = 184,
    YUMEKO_MOVE = 188,
    YUMEKO_GATE = 192,
    YUMEKO_SWORD = 193,
    YUMEKO_SWORD_DECAY = 225,
    YUMEKO_SWORD_END = 229,
    YUMEKO_RED = 48,
    YUMEKO_BLUE = 44,
    YUMEKO_PELLET = 0,
    YUMEKO_BLUE_ARROW = 52,
    YUMEKO_GREEN_ARROW = 68,
    YUMEKO_RED_VECTOR = 84,
    YUMEKO_BLUE_VECTOR = 116,
};

typedef enum {
    YUMEKO_SWORD_FAN,
    YUMEKO_RED_RING,
    YUMEKO_COUNTERROTATING,
    YUMEKO_MIRRORED,
    YUMEKO_AIMED_SWORDS,
    YUMEKO_LASER_SWORDS,
} YUMEKO_PATTERN;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
} YUMEKO_FRAME;

// The two patterns that each wave alternates between.
static const uint8_t m_Waves[2][2] = {
    { YUMEKO_SWORD_FAN, YUMEKO_RED_RING },
    { YUMEKO_COUNTERROTATING, YUMEKO_MIRRORED },
};

static const CLIP m_Playfield = { 32, 16, 415, 383 };

static uint8_t M_Rank(
    const YUMEKO_FRAME *const frame, const uint8_t easy, const uint8_t normal,
    const uint8_t hard, const uint8_t lunatic)
{
    const uint8_t values[4] = { easy, normal, hard, lunatic };
    return values[frame->input->rank];
}

static uint8_t M_Aim(
    const YUMEKO_FRAME *const frame, const MATH16_VECTOR from,
    const uint8_t offset)
{
    const MATH16_VECTOR player = frame->input->player;
    const uint8_t angle = Math16_AngleAbs32(
        Math16_Wrap(player.y - from.y), Math16_Wrap(player.x - from.x));
    return (uint8_t)(angle + offset);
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
    const YUMEKO_FRAME *const frame, const BULLET_TEMPLATE *const template,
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

// Gathers the charge from frame start for 16 frames.
static void M_Gather(const BOSS_STATE *const state, const int16_t start)
{
    const uint16_t frame = (uint16_t)(state->phase_frame - start);
    BulletPool_AddGatherStack(frame, 7, 6);
}

// Starts the charge of a pattern: the sprite and effect 8.
static void M_Charge(BOSS_STATE *const state)
{
    state->sprite = YUMEKO_CHARGE;
    Audio_PlayEffect(AUDIO_EFFECT_GATHER);
}

// Returns to the bouncing flight.
static void M_Finish(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->mode = 0;
}

// The swords.

static int16_t M_SwordSprite(const uint8_t angle)
{
    return (int16_t)(YUMEKO_SWORD + (uint8_t)(angle + 3) / 8);
}

// Adds a sword from the template in the first free slot, with a shrinking
// circle in color 9 at its origin.
static void M_AddSword(BOSS_FIGHT *const fight)
{
    const BOSS_SWORD_TEMPLATE *const template = &fight->swords.template;
    const uint8_t speed = Performance_TuneSpeed(template->speed);
    EffectPool_SetCircleColor(9);
    for (size_t i = 0; i < 63; i++) {
        BOSS_SWORD *const sword = &fight->swords.swords[i];
        if (sword->flag != 0) {
            continue;
        }
        sword->flag = 1;
        sword->current = template->origin;
        EffectPool_AddCircle(template->origin, false);
        sword->velocity = Math16_ToVector(speed, template->angle);
        sword->angle = template->angle;
        sword->sprite = M_SwordSprite(template->angle);
        sword->speed = speed;
        sword->twirl = template->twirl;
        return;
    }
}

// Decays a hit or cleared sword at half its speed through four cels, one
// every fourth frame.
static void M_DecaySword(BOSS_SWORD *const sword)
{
    if (sword->sprite < YUMEKO_SWORD_DECAY) {
        sword->sprite = YUMEKO_SWORD_DECAY;
        sword->velocity.x = (int16_t)(sword->velocity.x / 2);
        sword->velocity.y = (int16_t)(sword->velocity.y / 2);
        sword->decay_frame = 0;
        return;
    }
    sword->decay_frame = Math16_Wrap(sword->decay_frame + 1);
    if (sword->decay_frame % 4 != 0) {
        return;
    }
    sword->sprite++;
    if (sword->sprite >= YUMEKO_SWORD_END) {
        sword->flag = 0;
    }
}

// Twirls the swords, those in odd slots clockwise, then moves them, frees
// those 16 pixels off the playfield and hits the player within 7 pixels.
// A bullet clear decays the flying ones.
static void M_UpdateSwords(const YUMEKO_FRAME *const frame)
{
    const MATH16_VECTOR player = frame->input->player;
    for (size_t slot = 1; slot < 64; slot++) {
        BOSS_SWORD *const sword = &frame->fight->swords.swords[slot - 1];
        if (sword->flag == 0) {
            continue;
        }
        if (g_BulletPool->clear_time != 0 && sword->flag == 1) {
            sword->flag = 2;
            sword->twirl = 0;
        }
        if (sword->twirl > 0) {
            sword->twirl--;
            if (sword->twirl == 0) {
                sword->sprite = M_SwordSprite(sword->angle);
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            } else {
                if ((slot & 1) != 0) {
                    sword->sprite += 2;
                    if (sword->sprite >= YUMEKO_SWORD + 32) {
                        sword->sprite -= 32;
                    }
                } else {
                    sword->sprite -= 2;
                    if (sword->sprite < YUMEKO_SWORD) {
                        sword->sprite += 32;
                    }
                }
                continue;
            }
        }
        sword->previous = sword->current;
        sword->current.x = Math16_Wrap(sword->current.x + sword->velocity.x);
        sword->current.y = Math16_Wrap(sword->current.y + sword->velocity.y);
        const MATH16_VECTOR at = sword->current;
        if (at.x <= -256 || at.x >= 384 * 16 + 256 || at.y <= -256
            || at.y >= 368 * 16 + 256) {
            sword->flag = 0;
            continue;
        }
        if (sword->flag != 2) {
            const uint16_t x = (uint16_t)(at.x - player.x + 112);
            const uint16_t y = (uint16_t)(at.y - player.y + 112);
            if (x <= 224 && y <= 224) {
                *frame->player_hit = true;
                sword->flag = 2;
            }
            continue;
        }
        M_DecaySword(sword);
    }
}

// Sets the sword template's angle and origin and adds a sword.
static void M_Sword(
    BOSS_FIGHT *const fight, const MATH16_VECTOR origin, const uint8_t angle)
{
    fight->swords.template.origin = origin;
    fight->swords.template.angle = angle;
    M_AddSword(fight);
}

// Sets how the next swords twirl and fly.
static void M_SwordMotion(
    BOSS_FIGHT *const fight, const uint16_t twirl, const uint8_t speed)
{
    fight->swords.template.twirl = twirl;
    fight->swords.template.speed = speed;
}

// Adds a sword from a random point near the top, aimed at the player up
// to 15 units off.
static void M_AimedSword(const YUMEKO_FRAME *const frame)
{
    const uint8_t offset = (uint8_t)((Random_RingU16() & 0x1f) - 0x0f);
    const int16_t y = (int16_t)(Random_RingU16() % (96 * 16));
    const int16_t x = (int16_t)(Random_RingU16() % (352 * 16) + 16 * 16);
    const MATH16_VECTOR origin = { x, y };
    M_Sword(frame->fight, origin, M_Aim(frame, origin, offset));
}

// The waves' patterns.

// A fan of swords on a 48-pixel circle, from angle 0x70 down to 0x0c in
// steps of 6, mirrored at random.
static void M_SwordFan(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_YUMEKO *const yumeko = &fight->yumeko;
    BOSS_SWORD_TEMPLATE *const template = &fight->swords.template;
    if (state->phase_frame == 16) {
        state->sprite = YUMEKO_CHARGE;
        M_SwordMotion(fight, 48, 5 * 16);
        template->angle = 0x70;
        yumeko->angle_a = (uint8_t)(Random_RingU16() & 1);
        return;
    }
    if (state->phase_frame <= 32 || state->phase_frame % 2 != 0) {
        return;
    }
    const uint8_t angle = template->angle;
    const uint8_t fired =
        yumeko->angle_a != 0 ? (uint8_t)(0x80 - angle) : angle;
    M_Sword(fight, M_Polar(state->current, 48 * 16, fired), fired);
    template->angle = (uint8_t)(angle - 6);
    if (template->angle <= 0x0c) {
        M_Finish(state);
    }
}

// 16-way rings of red balls every 4 frames, at random angles from random
// points within 32 pixels.
static void M_RedRing(const YUMEKO_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 32) {
        M_Gather(state, 16);
        if (state->phase_frame == 16) {
            template.spawn_type = BULLET_CLOUD_BACKWARDS | BULLET_NO_DECELERATE;
            template.pattern = YUMEKO_RED;
            template.group = BULLET_RING;
            template.speed = 3 * 16 + 12;
            template.spread = 16;
            template = M_Tune(&template);
            M_Charge(state);
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    if (state->phase_frame % 4 == 0) {
        template.angle = (uint8_t)Random_RingU16();
        const int16_t length = (int16_t)(Random_RingU16() % (32 * 16));
        template.origin = M_Polar(state->current, length, template.angle);
        M_Fire(frame, &template, false, false);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    if (state->phase_frame == 80) {
        M_Finish(state);
    }
}

// Fires a spread of the template from the circle of radius around her at
// angle, and the opposite one.
static void M_SpreadPair(
    const YUMEKO_FRAME *const frame, BULLET_TEMPLATE *const template,
    const int16_t radius, const uint8_t at, const uint8_t angle)
{
    const MATH16_VECTOR center = frame->fight->state.current;
    template->origin = M_Polar(center, radius, at);
    template->angle = angle;
    M_Fire(frame, template, true, false);
    template->origin = M_Polar(center, radius, (uint8_t)(at + 0x80));
    template->angle = (uint8_t)(angle + 0x80);
    M_Fire(frame, template, true, false);
}

// Exactly linear 5-way spreads every 8 frames: blue balls from a 48-pixel
// circle and pellets from a mirrored 32-pixel one, turning apart.
static void M_Counterrotating(const YUMEKO_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_YUMEKO *const yumeko = &frame->fight->yumeko;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 16) {
        M_Gather(state, 1);
        if (state->phase_frame == 4) {
            template.spawn_type = BULLET_NO_DECELERATE;
            template.group = BULLET_SPREAD;
            template.special_motion = BULLET_EXACT_LINEAR;
            template.speed = 3 * 16 + 8;
            template.spread = 5;
            template.spread_delta = 2;
            M_Charge(state);
            yumeko->angle_a = 0x60;
            yumeko->angle_b = 0x40;
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    if (state->phase_frame % 8 == 0) {
        const uint8_t a = yumeko->angle_a;
        const uint8_t b = yumeko->angle_b;
        template.pattern = YUMEKO_BLUE;
        M_SpreadPair(frame, &template, 48 * 16, a, (uint8_t)(a + b));
        template.pattern = YUMEKO_PELLET;
        const uint8_t mirrored = (uint8_t)-a;
        M_SpreadPair(
            frame, &template, 32 * 16, mirrored, (uint8_t)(mirrored - b));
        yumeko->angle_a = (uint8_t)(a - 8);
        yumeko->angle_b = (uint8_t)(b - 6);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    BulletPool_SetTemplate(&template);
    if (state->phase_frame == 256) {
        M_Finish(state);
    }
}

// Aimed 5- and 4-way spreads of green arrows every 8 frames from two
// points of a 48-pixel circle, mirrored across her and turning.
static void M_Mirrored(const YUMEKO_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_YUMEKO *const yumeko = &frame->fight->yumeko;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 16) {
        M_Gather(state, 1);
        if (state->phase_frame == 4) {
            template.spawn_type = BULLET_NO_DECELERATE;
            template.group = BULLET_SPREAD_AIMED;
            template.speed = 3 * 16 + 8;
            template.spread_delta = 20;
            template.angle = 0;
            template.pattern = YUMEKO_GREEN_ARROW;
            template = M_Tune(&template);
            M_Charge(state);
            yumeko->angle_a = 0x80;
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    if (state->phase_frame % 8 == 0) {
        const uint8_t a = yumeko->angle_a;
        template.origin = M_Polar(state->current, 48 * 16, a);
        template.spread = 5;
        M_Fire(frame, &template, false, false);
        template.origin = M_Polar(state->current, 48 * 16, (uint8_t)(0x80 - a));
        template.spread = 4;
        M_Fire(frame, &template, false, false);
        yumeko->angle_a = (uint8_t)(a + 8);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    BulletPool_SetTemplate(&template);
    if (state->phase_frame == 192) {
        M_Finish(state);
    }
}

// The stationary patterns.

// Fires pairs of aimed bullets on even frames of each 64-frame cycle below
// the volley window, from 32 pixels left and 16 up and 64 pixels right of
// that, aimed afresh when a cycle starts.
static void M_PairedVolley(
    const YUMEKO_FRAME *const frame, BULLET_TEMPLATE *const template)
{
    BOSS_YUMEKO *const yumeko = &frame->fight->yumeko;
    const int16_t cycle = (int16_t)(frame->fight->state.phase_frame % 64);
    if (cycle >= yumeko->volley_frames || (cycle & 1) != 0) {
        return;
    }
    template->origin.x = Math16_Wrap(template->origin.x - 32 * 16);
    template->origin.y = Math16_Wrap(template->origin.y - 16 * 16);
    if (cycle == 0) {
        const MATH16_VECTOR right = {
            Math16_Wrap(template->origin.x + 64 * 16),
            template->origin.y,
        };
        yumeko->angle_a = M_Aim(frame, template->origin, 0);
        yumeko->angle_b = M_Aim(frame, right, 0);
    }
    template->angle = yumeko->angle_a;
    M_Fire(frame, template, false, false);
    template->origin.x = Math16_Wrap(template->origin.x + 64 * 16);
    template->angle = yumeko->angle_b;
    M_Fire(frame, template, false, false);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Speeds a stationary pattern up once its phase has less than gate HP
// left, with a small explosion and a bullet clear.
static bool M_SpeedUp(BOSS_FIGHT *const fight, const int16_t gate)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->hp - state->end_hp >= gate || fight->yumeko.round != 0) {
        return false;
    }
    fight->yumeko.round = 1;
    Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
    BulletPool_Clear();
    return true;
}

// Paired volleys of red arrows and aimed swords every sword interval.
static void M_AimedSwords(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_YUMEKO *const yumeko = &fight->yumeko;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 32) {
        M_Gather(state, 16);
        if (state->phase_frame == 16) {
            template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
            template.pattern = YUMEKO_RED_VECTOR;
            template.group = BULLET_SINGLE;
            template.speed = 6 * 16;
            template = M_Tune(&template);
            M_Charge(state);
            M_SwordMotion(fight, 32, 4 * 16 + 12);
            yumeko->round = 0;
            yumeko->volley_frames = 32;
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    M_PairedVolley(frame, &template);
    BulletPool_SetTemplate(&template);
    if (state->phase_frame % yumeko->sword_interval == 0) {
        M_AimedSword(frame);
    }
    if (M_SpeedUp(fight, 600)) {
        yumeko->sword_interval = M_Rank(frame, 16, 8, 4, 4);
        yumeko->volley_frames = M_Rank(frame, 40, 48, 52, 52);
    }
}

// Paired volleys of blue arrows, and every laser interval an aimed laser
// from a random point at Y 32 with two aimed swords.
static void M_LaserSwords(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_YUMEKO *const yumeko = &fight->yumeko;
    BULLET_TEMPLATE template = g_BulletPool->template;
    LASER_TEMPLATE laser = g_LaserPool->template;
    if (state->phase_frame < 32) {
        M_Gather(state, 16);
        if (state->phase_frame == 16) {
            template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
            template.pattern = YUMEKO_BLUE_VECTOR;
            template.group = BULLET_SINGLE;
            template.speed = 6 * 16;
            template = M_Tune(&template);
            M_Charge(state);
            laser.speed = 6 * 16 + 4;
            laser.width = 6;
            laser.color = 8;
            laser.active_age = 28;
            LaserPool_SetTemplate(&laser);
            yumeko->round = 0;
            yumeko->volley_frames = 32;
            M_SwordMotion(fight, 32, 4 * 16 + 12);
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    M_PairedVolley(frame, &template);
    BulletPool_SetTemplate(&template);
    if (state->phase_frame % yumeko->laser_interval == 0) {
        laser.origin.y = 32 * 16;
        laser.origin.x = (int16_t)(Random_RingU16() % (256 * 16) + 64 * 16);
        laser.angle = M_Aim(frame, laser.origin, 0);
        LaserPool_SetTemplate(&laser);
        LaserPool_Add();
        M_AimedSword(frame);
        M_AimedSword(frame);
    }
    if (M_SpeedUp(fight, 500)) {
        yumeko->laser_interval = M_Rank(frame, 34, 28, 20, 20);
        yumeko->volley_frames = M_Rank(frame, 40, 48, 52, 48);
    }
}

// Sweeps rows of swords across from alternating sides every 8 frames,
// spaced by rank from a random Y under 32 down to Y 376, then fires five
// bursts of aimed blue arrow spreads that speed up by 8 every 4 frames
// from 16 to 104. The partner's Y keeps the row.
static void M_Sweep(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_YUMEKO *const yumeko = &fight->yumeko;
    int16_t *const row = &fight->partner.current.y;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 32) {
        M_Gather(state, 16);
        if (state->phase_frame == 16) {
            template.spawn_type = BULLET_NO_DECELERATE;
            template.pattern = YUMEKO_BLUE_ARROW;
            template.group = BULLET_SPREAD;
            template.spread = 5;
            template.spread_delta = M_Rank(frame, 24, 16, 12, 10);
            template.speed = 8 * 16;
            M_Charge(state);
            M_SwordMotion(fight, 32, 4 * 16);
            *row = (int16_t)(Random_RingU16() % (32 * 16));
            yumeko->angle_a = M_Rank(frame, 40, 30, 24, 16);
            yumeko->angle_b = 0;
            yumeko->round = 0;
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    if (yumeko->round == 0) {
        if (state->phase_frame % 8 != 0) {
            return;
        }
        const int16_t x = yumeko->angle_b == 0 ? 16 * 16 : (384 - 16) * 16;
        const MATH16_VECTOR origin = { x, *row };
        M_Sword(fight, origin, yumeko->angle_b);
        *row = Math16_Wrap(*row + (yumeko->angle_a << 4));
        yumeko->angle_b = (uint8_t)(yumeko->angle_b + 0x80);
        if (*row >= 376 * 16) {
            *row = (int16_t)(Random_RingU16() % (32 * 16));
            yumeko->round++;
        }
        return;
    }
    if (state->phase_frame % 4 != 0) {
        return;
    }
    if (template.speed > 6 * 16) {
        template.speed = 8;
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        yumeko->round++;
        if (yumeko->round > 5) {
            yumeko->round = 0;
            BulletPool_SetTemplate(&template);
            return;
        }
        template.angle = M_Aim(frame, template.origin, 0);
    }
    template.speed = (uint8_t)(template.speed + 8);
    M_Fire(frame, &template, false, false);
}

// 18-way rings of slowing blue arrows every 16 frames from frame 32, each
// turning twice by a quarter, every odd one mirrored and turning the other
// way, the angle advancing by one per ring.
static void M_FinalRing(const YUMEKO_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_YUMEKO *const yumeko = &frame->fight->yumeko;
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (state->phase_frame < 32) {
        M_Gather(state, 16);
        if (state->phase_frame == 16) {
            template.spawn_type = BULLET_NO_DECELERATE;
            template.pattern = YUMEKO_BLUE_VECTOR;
            template.group = BULLET_RING;
            template.spread = 18;
            template.special_motion = BULLET_TURN;
            template.speed = 2 * 16 + 6;
            template = M_Tune(&template);
            M_Charge(state);
            yumeko->angle_a = 0;
            BulletPool_SetSpecialControl(2);
            yumeko->angle_b = 0;
        }
        BulletPool_SetTemplate(&template);
        return;
    }
    if (state->phase_frame % 16 != 0) {
        return;
    }
    template.angle = yumeko->angle_b;
    if ((yumeko->angle_a & 1) != 0) {
        BulletPool_SetSpecialAngle(0x40);
        template.angle = (uint8_t)(0x80 - template.angle);
    } else {
        BulletPool_SetSpecialAngle((uint8_t)-0x40);
    }
    M_Fire(frame, &template, true, true);
    yumeko->angle_b++;
    yumeko->angle_a++;
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

static void M_RunPattern(const YUMEKO_FRAME *const frame)
{
    switch (frame->fight->yumeko.pattern) {
    case YUMEKO_SWORD_FAN:
        M_SwordFan(frame);
        break;
    case YUMEKO_RED_RING:
        M_RedRing(frame);
        break;
    case YUMEKO_COUNTERROTATING:
        M_Counterrotating(frame);
        break;
    case YUMEKO_MIRRORED:
        M_Mirrored(frame);
        break;
    case YUMEKO_AIMED_SWORDS:
        M_AimedSwords(frame);
        break;
    default:
        M_LaserSwords(frame);
        break;
    }
}

// The phases.

// Flies at 2 pixels a frame in a random direction, bouncing within X
// 48..336 and Y 48..128, for 64 frames.
static bool M_Bounce(BOSS_STATE *const state)
{
    if (state->phase_frame == 1) {
        const uint8_t angle = (uint8_t)Random_RingU16();
        state->velocity = Math16_ToVector(2 * 16, angle);
        state->sprite = YUMEKO_MOVE;
    }
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
    if (state->current.x <= 48 * 16 || state->current.x >= 336 * 16) {
        state->velocity.x = Math16_Wrap(-state->velocity.x);
    }
    if (state->current.y <= 48 * 16 || state->current.y >= 128 * 16) {
        state->velocity.y = Math16_Wrap(-state->velocity.y);
    }
    if (state->phase_frame < 64) {
        return false;
    }
    state->sprite = YUMEKO_STILL;
    return true;
}

// Runs 20 patterns between flights; a hit ends the wave with a bonus, the
// twentieth flight without.
static void M_UpdateWave(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    const bool first = state->phase == YUMEKO_PHASE_WAVE_1;
    bool timed_out = false;
    if (state->mode == 0) {
        if (M_Bounce(state)) {
            state->phase_frame = 0;
            state->mode++;
            state->phase_state++;
            timed_out = state->phase_state >= 20;
            const uint8_t pick = state->phase_state & 1;
            if (!timed_out) {
                fight->yumeko.pattern = m_Waves[first ? 0 : 1][pick];
            }
        }
    } else if (state->mode == 1) {
        M_RunPattern(frame);
    }
    if (!timed_out) {
        if (state->mode == 0
            || !Boss_Hit(fight, frame->input, frame->player_hit)) {
            return;
        }
        Boss_AddBonus(fight, 10);
    }
    if (first) {
        Boss_NextPhase(fight, BOSS_EXPLOSION_CIRCLE, 5700);
    } else {
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 2700);
    }
}

// Flies to X 192 at Y y, taking damage, and starts the next phase there.
static bool M_Approach(const YUMEKO_FRAME *const frame, const int16_t y)
{
    BOSS_FIGHT *const fight = frame->fight;
    Boss_Hit(fight, frame->input, frame->player_hit);
    const MATH16_VECTOR target = { 192 * 16, y };
    if (!Boss_FlyTowards(fight, target)) {
        return false;
    }
    fight->state.phase++;
    fight->state.phase_frame = 0;
    return true;
}

// Reports a stationary phase's end: its HP, with a bonus, or frame 2000.
static bool M_Stationary(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    if (fight->state.phase_frame >= 2000) {
        return true;
    }
    if (!Boss_Hit(fight, frame->input, frame->player_hit)) {
        return false;
    }
    Boss_AddBonus(fight, 10);
    return true;
}

// Raises the gate by a pixel a frame until it is 32 pixels above the
// playfield, sounding when shots hit it.
static void M_RaiseGate(const YUMEKO_FRAME *const frame)
{
    BOSS_STATE *const gate = &frame->fight->partner;
    if (gate->current.y < -32 * 16) {
        return;
    }
    gate->current.y = Math16_Wrap(gate->current.y - 16);
    const MATH16_VECTOR radius = { 24 * 16, 24 * 16 };
    const uint16_t damage = ShotPool_Hit(
        gate->current, radius, false, frame->input->bomb, frame->input->frame);
    if (damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
    }
}

// Fills her HP and, from frame 64, slides her right to X 192 under the
// rising gate.
static void M_UpdateHpFill(const YUMEKO_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->hp = YUMEKO_HP;
        state->end_hp = 7500;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.radius = 64 * 16;
        gather.angle_delta = 2;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
        state->sprite = YUMEKO_STILL;
        state->velocity.x = 4 * 16;
        fight->sprite_left = YUMEKO_STILL;
        fight->sprite_right = YUMEKO_STILL;
        fight->sprite_stay = YUMEKO_STILL;
        fight->yumeko.angle_b = Midboss_Stage5Attacking() ? 1 : 0;
    }
    M_RaiseGate(frame);
    if (state->phase_frame < 64) {
        Boss_HitInvincible(fight, frame->input, frame->player_hit);
        return;
    }
    state->sprite = YUMEKO_MOVE;
    state->current.x = Math16_Wrap(state->current.x + 2 * 16);
    if (state->current.x < 192 * 16) {
        return;
    }
    state->sprite = YUMEKO_STILL;
    state->phase++;
    state->phase_frame = 0;
    Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    Boss_SetBombingBackground(BOSS_BACKGROUND_YUMEKO);
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    const uint8_t sword_intervals[4] = { 20, 10, 6, 6 };
    const uint8_t laser_intervals[4] = { 48, 32, 24, 24 };
    memset(&fight->yumeko, 0, sizeof(fight->yumeko));
    memset(fight->customs, 0, sizeof(fight->customs));
    fight->state.current = (MATH16_VECTOR) { 96 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->partner.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->partner.previous = fight->partner.current;
    fight->state.sprite = YUMEKO_STILL;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
    fight->sprite_left = YUMEKO_STILL;
    fight->sprite_right = YUMEKO_STILL;
    fight->sprite_stay = YUMEKO_STILL;
    fight->yumeko.sword_interval = sword_intervals[rank];
    fight->yumeko.laser_interval = laser_intervals[rank];
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(input->rank <= 3);
    BOSS_STATE *const state = &fight->state;
    BOSS_YUMEKO *const yumeko = &fight->yumeko;
    const YUMEKO_FRAME frame = { fight, input, player_hit };
    *homing = state->current;
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.origin = state->current;
    BulletPool_SetTemplate(&template);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = state->current;
    BulletPool_SetGatherTemplate(&gather);
    fight->swords.template.origin = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    switch (state->phase) {
    case BOSS_PHASE_HP_FILL:
        M_UpdateHpFill(&frame);
        break;
    case BOSS_PHASE_ENTRANCE:
        Boss_HitInvincible(fight, input, player_hit);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->mode = 1;
            state->phase_state = 0;
            yumeko->pattern = YUMEKO_SWORD_FAN;
            yumeko->swords_drawn = true;
        }
        break;
    case YUMEKO_PHASE_WAVE_1:
    case YUMEKO_PHASE_WAVE_2:
        M_UpdateWave(&frame);
        break;
    case YUMEKO_PHASE_APPROACH_1:
    case YUMEKO_PHASE_APPROACH_2:
        if (M_Approach(&frame, 64 * 16)) {
            const bool first = state->phase == YUMEKO_PHASE_STATIONARY_1;
            yumeko->pattern = first ? YUMEKO_AIMED_SWORDS : YUMEKO_LASER_SWORDS;
        }
        break;
    case YUMEKO_PHASE_STATIONARY_1:
    case YUMEKO_PHASE_STATIONARY_2:
        M_RunPattern(&frame);
        if (M_Stationary(&frame)) {
            if (state->phase == YUMEKO_PHASE_STATIONARY_1) {
                Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 4500);
                yumeko->pattern = YUMEKO_COUNTERROTATING;
            } else {
                Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 1200);
            }
            state->mode = 1;
        }
        break;
    case YUMEKO_PHASE_SWEEP:
        M_Sweep(&frame);
        if (M_Stationary(&frame)) {
            Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 0);
        }
        break;
    case YUMEKO_PHASE_FINAL_APPROACH:
        if (M_Approach(&frame, 96 * 16)) {
            state->phase_state = 0;
        }
        break;
    case YUMEKO_PHASE_FINAL_RING:
        M_FinalRing(&frame);
        if (state->phase_frame < 1200) {
            if (!Boss_Hit(fight, input, player_hit)) {
                break;
            }
            state->phase_state = 1;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        state->phase_frame = 0;
        state->phase = BOSS_PHASE_EXPLODE_SMALL;
        yumeko->swords_drawn = false;
        break;
    default:
        Boss_UpdateDefeat(fight, input, 65, homing, slowdown, out);
        return OK;
    }
    M_UpdateSwords(&frame);
    Hud_UpdateHp(state->hp, YUMEKO_HP);
    return OK;
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    if (fight->state.phase == BOSS_PHASE_HP_FILL) {
        *tiles = BOSS_TILES_ALL;
        return OK;
    }
    return Boss_DrawOpaqueBackground(fight, 32, 16, 1, 15, tiles);
}

// Draws the gate clipped to the playfield, as master.lib's clipping put:
// whole inside it, its rows below the playfield's top when it straddles
// the top, and nothing outside.
static RESULT M_DrawGate(
    const BOSS_STATE *const gate, const BFNT_PATTERN_IMAGE patterns[256])
{
    static uint8_t rows[64 * 64 / 8 * 5];
    const int16_t left = Math16_ToPixel(gate->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(gate->current.y) - 16);
    const BFNT_PATTERN_IMAGE image = patterns[YUMEKO_GATE];
    FAIL_IF(
        image.bank == nullptr || image.bank->bytes == nullptr
            || image.image >= image.bank->count,
        "Unregistered gate pattern");
    const int16_t width = (int16_t)image.bank->width;
    const int16_t height = (int16_t)image.bank->height;
    const int16_t bottom = (int16_t)(top + height - 1);
    if (bottom < m_Playfield.top || top > m_Playfield.bottom) {
        return OK;
    }
    FAIL_IF(
        left < m_Playfield.left || left + width - 1 > m_Playfield.right
            || bottom > m_Playfield.bottom,
        "Gate outside its clipped domain");
    if (top >= m_Playfield.top) {
        return Boss_DrawPattern(
            patterns, YUMEKO_GATE, left, top, BOSS_PATTERN_NORMAL);
    }
    const size_t row_bytes = (size_t)width / 8;
    const size_t plane = row_bytes * (size_t)height;
    FAIL_IF(plane * 5 > sizeof(rows), "Gate larger than its clip buffer");
    const size_t skipped = (size_t)(m_Playfield.top - top);
    const size_t kept = (size_t)height - skipped;
    const uint8_t *const source = image.bank->bytes + plane * 5 * image.image;
    for (size_t i = 0; i < 5; i++) {
        memcpy(
            rows + row_bytes * kept * i,
            source + plane * i + row_bytes * skipped, row_bytes * kept);
    }
    BFNT_PATTERN_BANK clipped = *image.bank;
    clipped.height = (uint16_t)kept;
    clipped.count = 1;
    clipped.bytes = rows;
    Draw_PackedPattern(&clipped, 0, left, m_Playfield.top, false);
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
    } else {
        if (state->phase == BOSS_PHASE_HP_FILL) {
            MUST(M_DrawGate(&fight->partner, patterns));
        }
        const uint16_t pattern = (uint16_t)(state->sprite + frame % 16 / 4);
        const BOSS_PATTERN kind =
            state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE;
        MUST(Boss_DrawPattern(patterns, pattern, left, top, kind));
        state->damage = 0;
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

// Draws the swords, unscrolled.
static RESULT M_DrawCustom(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const int16_t color)
{
    if (!fight->yumeko.swords_drawn) {
        return OK;
    }
    for (size_t i = 0; i < 63; i++) {
        const BOSS_SWORD *const sword = &fight->swords.swords[i];
        if (sword->flag == 0) {
            continue;
        }
        const int16_t pattern = sword->sprite;
        FAIL_IF(pattern < 0 || pattern >= 256, "Unowned sword %d", pattern);
        const BFNT_PATTERN_IMAGE image = patterns[pattern];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Unregistered sword pattern %d", pattern);
        int16_t top = Math16_ToPixel(sword->current.y);
        if (top < 0) {
            top += 400;
        } else if (top >= 400) {
            top -= 400;
        }
        const int16_t left = Math16_Wrap(Math16_ToPixel(sword->current.x) + 16);
        Draw_PackedTinyPattern(image.bank, image.image, left, top, 32);
    }
    return OK;
}

// Fills the 176 rows below the backdrop in color.
static void M_FillBackdrop(const uint8_t color)
{
    Draw_BackdropRows(208, 176, color);
}

const BOSS_OPPONENT g_BossYumeko = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
    .draw_custom = M_DrawCustom,
};
