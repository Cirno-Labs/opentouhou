#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

// Louise, the Stage 2 boss: blue spreads and red stacks between bouncing
// flights, mirrored fans, then sweeping lasers and turning rings, then
// aimed pellet fans. Keeps the original's quirks: the red stacks spawn
// without their cloud, as every frame resets the spawn type that only
// their charge frame sets; and the pauses before her fans and her pellets
// take damage towards the end of the phase after them, which then ends on
// its first frame, with its bonus.

enum {
    LOUISE_HP = 4400,
    LOUISE_PHASE_SPREADS = 2,
    LOUISE_PHASE_FANS_PAUSE = 3,
    LOUISE_PHASE_FANS = 4,
    LOUISE_PHASE_LASERS = 5,
    LOUISE_PHASE_PELLETS_PAUSE = 6,
    LOUISE_PHASE_PELLETS = 7,
    LOUISE_STILL = 180,
    LOUISE_CHARGE = 184,
    LOUISE_FIRE = 188,
    LOUISE_BLUE = 44,
    LOUISE_RED = 84,
};

// What a charged pattern does on a frame: nothing yet, its setup on frame
// 32, firing, or its end.
typedef enum {
    LOUISE_CHARGE_WAIT,
    LOUISE_CHARGE_SETUP,
    LOUISE_CHARGE_FIRE,
    LOUISE_CHARGE_END,
} LOUISE_CHARGE_STEP;

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
} LOUISE_FRAME;

// The red stacks' count and speed step at each rank.
static const uint8_t m_RedStack[4][2] = {
    { 10, 5 },
    { 12, 5 },
    { 12, 6 },
    { 14, 6 },
};

static void M_Fire(
    const LOUISE_FRAME *const frame, const BULLET_TEMPLATE *const template,
    const bool special)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(frame->input->player, special, false, frame->player_hit);
}

static BULLET_TEMPLATE M_Tune(const BULLET_TEMPLATE *const template)
{
    BulletPool_SetTemplate(template);
    BulletPool_TuneTemplate();
    return g_BulletPool->template;
}

// Bounces inside X 48..336 and Y 48..96 in a random direction picked on
// frame 1; reports frame end.
static bool M_Bounce(
    BOSS_FIGHT *const fight, const int16_t speed, const int16_t end)
{
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->velocity = Math16_ToVector(speed, (uint8_t)Random_RingU16());
    }
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
    if (state->current.x <= 48 * 16 || state->current.x >= 336 * 16) {
        state->velocity.x = Math16_Wrap(-state->velocity.x);
    }
    if (state->current.y <= 48 * 16 || state->current.y >= 96 * 16) {
        state->velocity.y = Math16_Wrap(-state->velocity.y);
    }
    return state->phase_frame >= end;
}

// Gathers from frame 16, sets up on frame 32 and fires until end.
static LOUISE_CHARGE_STEP M_Charge(BOSS_FIGHT *const fight, const int16_t end)
{
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 16) {
        return LOUISE_CHARGE_WAIT;
    }
    if (state->phase_frame < 32) {
        state->sprite = LOUISE_CHARGE;
        BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 16), 9, 8);
        if (state->phase_frame == 16) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        return LOUISE_CHARGE_WAIT;
    }
    if (state->phase_frame == 32) {
        state->sprite = LOUISE_FIRE;
        return LOUISE_CHARGE_SETUP;
    }
    return state->phase_frame < end ? LOUISE_CHARGE_FIRE : LOUISE_CHARGE_END;
}

static void M_EndCharge(BOSS_FIGHT *const fight)
{
    fight->state.mode = 0;
    fight->state.phase_frame = 0;
    fight->state.sprite = LOUISE_STILL;
}

// Two blue spreads in opposite directions every second frame, turning by 7
// and speeding up by 4 per volley.
static void M_BlueSpreads(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_LOUISE *const louise = &fight->louise;
    const LOUISE_CHARGE_STEP charge = M_Charge(fight, 64);
    if (charge == LOUISE_CHARGE_END) {
        M_EndCharge(fight);
        return;
    }
    if (charge == LOUISE_CHARGE_WAIT) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (charge == LOUISE_CHARGE_SETUP) {
        template.spawn_type = BULLET_NORMAL;
        template.pattern = LOUISE_BLUE;
        template.group = BULLET_SPREAD;
        template.speed = louise->charge_speed;
        template.spread = 5;
        template.spread_delta = 6;
        template.special_motion = BULLET_EXACT_LINEAR;
        louise->clockwise = !louise->clockwise;
        template.angle = louise->clockwise ? 0x20 : 0x60;
        template = M_Tune(&template);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        if (louise->charge_speed < 0x24) {
            louise->charge_speed += 4;
        }
    }
    if (fight->state.phase_frame % 2 == 0) {
        M_Fire(frame, &template, false);
        template.angle = (uint8_t)(template.angle + 0x80);
        M_Fire(frame, &template, false);
        const uint8_t turn = louise->clockwise ? 0x80 + 7 : 0x80 - 7;
        template.angle = (uint8_t)(template.angle + turn);
        template.speed = (uint8_t)(template.speed + 4);
    }
    BulletPool_SetTemplate(&template);
}

// A red stack every second frame, turning by 8 against the blue spreads.
static void M_RedStacks(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BULLET_TEMPLATE template = g_BulletPool->template;
    switch (M_Charge(fight, 96)) {
    case LOUISE_CHARGE_SETUP: {
        const uint8_t rank = frame->input->rank;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.pattern = LOUISE_RED;
        template.group = BULLET_STACK;
        template.speed = 32;
        template.stack = m_RedStack[rank][0];
        template.stack_delta = m_RedStack[rank][1];
        template.angle = 0xc0;
        BulletPool_SetTemplate(&template);
        break;
    }
    case LOUISE_CHARGE_FIRE:
        if (fight->state.phase_frame % 2 != 0) {
            break;
        }
        M_Fire(frame, &template, false);
        template.angle =
            (uint8_t)(template.angle + (fight->louise.clockwise ? -8 : 8));
        BulletPool_SetTemplate(&template);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        break;
    case LOUISE_CHARGE_END:
        M_EndCharge(fight);
        break;
    default:
        break;
    }
}

// Eight groups of four pellets every 32 frames, the group's angle mirrored
// across axis and turned around both times, 8 apart and 5 slower each.
static void M_MirroredFans(const LOUISE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 32 != 0) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_BACKWARDS;
    template.group = BULLET_SINGLE;
    template.pattern = 0;
    template = M_Tune(&template);
    template.speed = 48;
    const bool first = phase_frame % 64 == 0;
    const uint8_t axis = first ? 0x40 : 0xc0;
    template.angle = first ? 0x24 : 0x64;
    for (int i = 0; i < 8; i++) {
        const uint8_t angle = template.angle;
        M_Fire(frame, &template, false);
        template.angle = (uint8_t)(template.angle + 0x80);
        M_Fire(frame, &template, false);
        template.angle = (uint8_t)(axis - template.angle);
        M_Fire(frame, &template, false);
        template.angle = (uint8_t)(template.angle + 0x80);
        M_Fire(frame, &template, false);
        template.speed = (uint8_t)(template.speed - 5);
        template.angle = (uint8_t)(angle + 8);
    }
    BulletPool_SetTemplate(&template);
}

// A shoot-out laser every fourth frame, sweeping by 10 from angle 0xf0
// down to 0x80, or mirrored from 0x90 up to 0x00.
static void M_SweepingLasers(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_LOUISE *const louise = &fight->louise;
    const LOUISE_CHARGE_STEP charge = M_Charge(fight, 128);
    if (charge == LOUISE_CHARGE_END) {
        M_EndCharge(fight);
        return;
    }
    if (charge == LOUISE_CHARGE_WAIT) {
        return;
    }
    LASER_TEMPLATE laser = g_LaserPool->template;
    if (charge == LOUISE_CHARGE_SETUP) {
        laser.origin = fight->state.current;
        laser.width = 6;
        laser.color = 8;
        laser.angle = 0xf0;
        laser.active_age = 30;
        laser.speed = 104;
        louise->clockwise = (Random_RingU16() & 1) != 0;
    }
    if ((laser.angle >= 0xf0 || laser.angle <= 0x80)
        && fight->state.phase_frame % 4 == 0) {
        LASER_TEMPLATE shot = laser;
        if (!louise->clockwise) {
            shot.angle = (uint8_t)(0x80 - laser.angle);
        }
        LaserPool_SetTemplate(&shot);
        LaserPool_Add();
        laser.angle = (uint8_t)(laser.angle + 10);
    }
    LaserPool_SetTemplate(&laser);
}

// One aimed ring stack of red bullets that decelerate and turn once by a
// random eighth of a circle.
static void M_TurningRings(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_LOUISE *const louise = &fight->louise;
    const LOUISE_CHARGE_STEP charge = M_Charge(fight, 64);
    if (charge == LOUISE_CHARGE_END) {
        M_EndCharge(fight);
        return;
    }
    if (charge != LOUISE_CHARGE_SETUP) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
    template.pattern = LOUISE_RED;
    template.group = BULLET_RING_STACK_AIMED;
    template.speed = louise->charge_speed;
    if (louise->charge_speed < 0x20) {
        louise->charge_speed += 4;
    }
    template.spread = 24;
    template.spread_delta = 8;
    template.stack = 5;
    template.stack_delta = 9;
    template.angle = 0;
    template.special_motion = BULLET_TURN;
    BulletPool_SetSpecialControl(1);
    BulletPool_SetSpecialAngle((Random_RingU16() & 1) != 0 ? 0x20 : 0xe0);
    template = M_Tune(&template);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    M_Fire(frame, &template, true);
}

// An aimed fan of 32 pellets every 32 frames, turned alternately by 0x1f
// and -0x1f off the player.
static void M_AimedPellets(const LOUISE_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 32 != 0) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
    template.group = BULLET_SPREAD_AIMED;
    template.pattern = 0;
    template.special_motion = BULLET_EXACT_LINEAR;
    template.speed = 32;
    template.spread = 32;
    template.spread_delta = 2;
    template = M_Tune(&template);
    template.angle = phase_frame % 64 == 0 ? 0x1f : 0xe1;
    M_Fire(frame, &template, true);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

// Counts a pattern after a flight; reports the phase's timeout at limit.
static bool M_CountPattern(BOSS_STATE *const state, const uint8_t limit)
{
    state->phase_frame = 0;
    state->phase_state++;
    return state->phase_state >= limit;
}

// Ends an attack phase that fell to shots with a bonus, or timed out.
static void M_EndPhase(
    BOSS_FIGHT *const fight, const bool timed_out, const BOSS_EXPLOSION kind,
    const int16_t end_hp)
{
    if (!timed_out) {
        Boss_AddBonus(fight, 10);
    }
    Boss_NextPhase(fight, kind, end_hp);
}

static void M_UpdateSpreads(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    bool timed_out = false;
    if (state->mode == 0) {
        if (M_Bounce(fight, 16, 96)) {
            timed_out = M_CountPattern(state, 20);
            state->mode = (uint8_t)((state->phase_state & 1) + 1);
        }
    } else if (state->mode == 1) {
        M_BlueSpreads(frame);
    } else {
        M_RedStacks(frame);
    }
    if (timed_out || Boss_Hit(fight, frame->input, frame->player_hit)) {
        M_EndPhase(fight, timed_out, BOSS_EXPLOSION_NW_SE, 1900);
    }
}

static void M_UpdateFans(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    M_MirroredFans(frame);
    bool timed_out = false;
    if (M_Bounce(fight, 14, 128)) {
        timed_out = M_CountPattern(state, 20);
    }
    if (timed_out || Boss_Hit(fight, frame->input, frame->player_hit)) {
        M_EndPhase(fight, timed_out, BOSS_EXPLOSION_SW_NE, 500);
        fight->louise.rings_next = false;
        fight->louise.charge_speed = 0x14;
    }
}

static void M_UpdateLasers(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    bool timed_out = false;
    if (state->mode == 0) {
        if (M_Bounce(fight, 48, 48)) {
            state->mode = fight->louise.rings_next ? 2 : 1;
            fight->louise.rings_next = !fight->louise.rings_next;
            timed_out = M_CountPattern(state, 20);
        }
    } else if (state->mode == 1) {
        M_SweepingLasers(frame);
    } else {
        M_TurningRings(frame);
    }
    if (timed_out || Boss_Hit(fight, frame->input, frame->player_hit)) {
        M_EndPhase(fight, timed_out, BOSS_EXPLOSION_NW_SE, 0);
    }
}

static void M_UpdatePellets(const LOUISE_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    M_AimedPellets(frame);
    if (M_Bounce(fight, 8, 128) && M_CountPattern(state, 10)) {
        state->phase_state = 0;
    } else if (Boss_Hit(fight, frame->input, frame->player_hit)) {
        state->phase_state = 1;
    } else {
        return;
    }
    state->phase_frame = 0;
    state->phase = BOSS_PHASE_EXPLODE_SMALL;
}

// Waits 64 frames, taking damage, then fires.
static void M_UpdatePause(const LOUISE_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    Boss_Hit(frame->fight, frame->input, frame->player_hit);
    if (state->phase_frame >= 64) {
        state->phase_frame = 0;
        state->phase++;
        state->sprite = LOUISE_FIRE;
    }
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = LOUISE_STILL;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    ASSERT(input->rank <= 3);
    BOSS_STATE *const state = &fight->state;
    const LOUISE_FRAME frame = { fight, input, player_hit };
    *homing = state->current;
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_NORMAL;
    template.origin = state->current;
    BulletPool_SetTemplate(&template);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = state->current;
    BulletPool_SetGatherTemplate(&gather);
    switch (state->phase) {
    case BOSS_PHASE_HP_FILL:
        if (state->phase_frame == 1) {
            state->hp = LOUISE_HP;
            state->end_hp = 3000;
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
            Boss_SetBombingBackground(BOSS_BACKGROUND_LOUISE);
        }
        break;
    case BOSS_PHASE_ENTRANCE:
        Boss_HitInvincible(fight, input, player_hit);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->phase_frame = 0;
            state->mode = 1;
            state->phase_state = 0;
            fight->louise.charge_speed = 0x18;
            fight->louise.clockwise = false;
        }
        break;
    case LOUISE_PHASE_SPREADS:
        M_UpdateSpreads(&frame);
        break;
    case LOUISE_PHASE_FANS_PAUSE:
    case LOUISE_PHASE_PELLETS_PAUSE:
        M_UpdatePause(&frame);
        break;
    case LOUISE_PHASE_FANS:
        M_UpdateFans(&frame);
        break;
    case LOUISE_PHASE_LASERS:
        M_UpdateLasers(&frame);
        break;
    case LOUISE_PHASE_PELLETS:
        M_UpdatePellets(&frame);
        break;
    default:
        Boss_UpdateDefeat(fight, input, 10, homing, slowdown, out);
        break;
    }
    Hud_UpdateHp(state->hp, LOUISE_HP);
    return OK;
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    return Boss_DrawOpaqueBackground(fight, 32, 16, 1, 0, tiles);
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
        const uint16_t pattern = (uint16_t)(state->sprite + frame % 16 / 4);
        MUST(Boss_DrawPattern(
            patterns, pattern, left, top,
            state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

// Fills the 176 rows below the backdrop in color.
static void M_FillBackdrop(const uint8_t color)
{
    Draw_BackdropRows(208, 176, color);
}

const BOSS_OPPONENT g_BossLouise = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
