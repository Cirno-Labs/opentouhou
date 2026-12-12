#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/hud.h"
#include "th05/laser_pool.h"

#include "pc98/zun/random.h"

// Sara, the Stage 1 boss: blue curves and red stacks between random
// flights, then spinning rings, then a corridor of two lasers. Keeps the
// original's quirks: phase 3's first pattern cannot repeat phase 2's last,
// as both share the previous pattern; phase 2's fly delay ends at 4 and
// phase 3's pattern length at 200, past the limits that their steps test;
// and the left laser stops turning at angle 0x4a on frame 210, long before
// the corridor times out.

enum {
    SARA_HP = 4650,
    SARA_PHASE_WAVES = 2,
    SARA_PHASE_RINGS = 3,
    SARA_PHASE_CORRIDOR = 4,
    SARA_STAY = 180,
    SARA_RIGHT = 184,
    SARA_LEFT = 186,
    SARA_SPIN = 188,
    SARA_BLUE = 44,
    SARA_RED = 48,
};

typedef struct {
    BOSS_FIGHT *fight;
    const BOSS_INPUT *input;
    bool *player_hit;
} SARA_FRAME;

static BULLET_TEMPLATE M_Template(const uint8_t spawn, const uint8_t pattern)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = spawn;
    template.pattern = pattern;
    return template;
}

static void M_Fire(
    const SARA_FRAME *const frame, const BULLET_TEMPLATE *const template,
    const bool special, const bool tune)
{
    BulletPool_SetTemplate(template);
    if (tune) {
        BulletPool_TuneTemplate();
    }
    BulletPool_Add(frame->input->player, special, false, frame->player_hit);
}

static void M_BlueCurve(const SARA_FRAME *const frame, const bool clockwise)
{
    BOSS_SARA *const sara = &frame->fight->sara;
    if (frame->fight->state.phase_frame % 2 != 0) {
        return;
    }
    uint8_t *const angle =
        clockwise ? &sara->clockwise : &sara->counterclockwise;
    BULLET_TEMPLATE template = M_Template(BULLET_CLOUD_FORWARDS, SARA_BLUE);
    template.group = BULLET_SINGLE;
    template.angle = *angle;
    template.speed = 24;
    M_Fire(frame, &template, false, true);
    *angle = (uint8_t)(*angle + (clockwise ? 10 : -10));
}

static void M_AimedSpreadStack(const SARA_FRAME *const frame)
{
    if (frame->fight->state.phase_frame != 32) {
        return;
    }
    BULLET_TEMPLATE template =
        M_Template(BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE, SARA_RED);
    template.group = BULLET_SPREAD_STACK_AIMED;
    template.angle = 0;
    template.spread = 5;
    template.spread_delta = 16;
    template.stack = 5;
    template.stack_delta = 7;
    template.speed = 16;
    M_Fire(frame, &template, false, true);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

static void M_RedStacks(const SARA_FRAME *const frame)
{
    BOSS_STATE *const state = &frame->fight->state;
    BOSS_SARA *const sara = &frame->fight->sara;
    if (state->phase_frame % 8 != 0) {
        return;
    }
    BULLET_TEMPLATE template =
        M_Template(BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE, SARA_RED);
    template.group = BULLET_STACK;
    template.angle = (uint8_t)(state->angle + sara->stack_angle - 128);
    template.stack = 8;
    template.stack_delta = 6;
    template.speed = 16;
    M_Fire(frame, &template, false, true);
    sara->stack_angle = (uint8_t)(sara->stack_angle - 8);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
}

static void M_PelletArcs(const SARA_FRAME *const frame)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    if (phase_frame % 8 != 0) {
        return;
    }
    const uint16_t range = (uint16_t)(phase_frame * 2);
    BULLET_TEMPLATE template = M_Template(BULLET_NO_DECELERATE, 0);
    template.group = BULLET_SPREAD;
    template.angle = (uint8_t)(Random_RingU16() % range - phase_frame + 64);
    template.spread = 3;
    template.spread_delta = 3;
    template.special_motion = BULLET_EXACT_LINEAR;
    template.speed = (uint8_t)(16 + (Random_RingU16() & 31));
    M_Fire(frame, &template, true, true);
    template = M_Template(BULLET_CLOUD_BACKWARDS, SARA_BLUE);
    template.group = BULLET_SINGLE;
    template.angle = (uint8_t)(Random_RingU16() % range - phase_frame + 64);
    template.speed = (uint8_t)(24 + (Random_RingU16() & 31));
    M_Fire(frame, &template, false, true);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

static void M_RedRings(const SARA_FRAME *const frame)
{
    if (frame->fight->state.phase_frame % 16 != 0) {
        return;
    }
    BULLET_TEMPLATE template = M_Template(BULLET_CLOUD_FORWARDS, SARA_RED);
    template.group = BULLET_RING;
    template.angle = (uint8_t)Random_RingU16();
    template.speed = 32;
    template.spread = 12;
    M_Fire(frame, &template, false, true);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
}

static void M_Spirals(const SARA_FRAME *const frame, const bool clockwise)
{
    const int16_t phase_frame = frame->fight->state.phase_frame;
    BOSS_SARA *const sara = &frame->fight->sara;
    if (phase_frame % 8 != 0) {
        return;
    }
    uint8_t *const angle =
        clockwise ? &sara->clockwise : &sara->counterclockwise;
    BULLET_TEMPLATE template = M_Template(BULLET_NORMAL, SARA_BLUE);
    template.group = BULLET_RING;
    template.spread = 3;
    template.angle = *angle;
    template.speed = sara->ring_speed;
    if (phase_frame % 16 == 0) {
        template.speed /= 2;
    }
    M_Fire(frame, &template, false, true);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    *angle = (uint8_t)(*angle + (clockwise ? 6 : -6));
    sara->ring_speed = (uint8_t)(sara->ring_speed + 4);
}

static void M_RunPattern(const SARA_FRAME *const frame)
{
    switch (frame->fight->sara.pattern) {
    case 0:
        M_BlueCurve(frame, false);
        break;
    case 1:
        M_BlueCurve(frame, true);
        break;
    case 2:
        M_AimedSpreadStack(frame);
        break;
    case 3:
        M_RedStacks(frame);
        break;
    case 4:
        M_PelletArcs(frame);
        break;
    case 5:
        M_RedRings(frame);
        break;
    case 6:
        M_Spirals(frame, true);
        break;
    default:
        M_Spirals(frame, false);
        break;
    }
}

// Flies after the delay, then picks a pattern other than the previous one.
// Reports the phase's timeout after limit patterns.
static bool M_FlyAndSelect(
    BOSS_FIGHT *const fight, const int16_t delay, const uint8_t limit,
    const uint8_t table)
{
    BOSS_STATE *const state = &fight->state;
    if (!Boss_FlyRandom(fight, (int16_t)(state->phase_frame - delay))) {
        return false;
    }
    state->phase_frame = 0;
    state->phase_state++;
    if (state->phase_state >= limit) {
        return true;
    }
    do {
        state->mode = (uint8_t)(1 + Random_RingU16() % 4);
    } while (state->mode == fight->sara.previous_pattern);
    fight->sara.previous_pattern = state->mode;
    fight->sara.pattern = (uint8_t)(table * 4 + state->mode - 1);
    return false;
}

static void M_WavePattern(const SARA_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 16) {
        BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 1), 9, 8);
        if (state->phase_frame == 1) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            fight->sara.counterclockwise = 128;
            fight->sara.clockwise = 0;
            fight->sara.stack_angle = 8;
        }
        return;
    }
    if (Boss_FlyRandom(fight, (int16_t)(state->phase_frame - 16))) {
        state->phase_frame = 0;
        state->mode = 0;
    }
    M_RunPattern(frame);
}

static void M_RingPattern(const SARA_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 32) {
        BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 16), 9, 8);
        if (state->phase_frame == 16) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            state->sprite = SARA_SPIN;
            fight->sara.clockwise = 64 - 8;
            fight->sara.counterclockwise = 64 + 8;
            fight->sara.ring_speed = 24;
        }
        return;
    }
    const int16_t phase_frame = state->phase_frame;
    int16_t every = 0;
    if (phase_frame < 64) {
        every = 1;
    } else if (phase_frame < 96) {
        every = 2;
    } else if (phase_frame < 128) {
        every = 4;
    } else if (phase_frame < 160) {
        every = 8;
    }
    if (every != 0 && phase_frame % every == 0) {
        state->sprite++;
    }
    if (state->sprite >= SARA_SPIN + 4) {
        state->sprite = SARA_SPIN;
    }
    M_RunPattern(frame);
    if (state->phase_frame >= fight->sara.wait) {
        state->phase_frame = 0;
        state->mode = 0;
        state->sprite = SARA_STAY;
    }
}

static void M_Corridor(const SARA_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    BOSS_SARA *const sara = &fight->sara;
    if (state->phase_frame == 1) {
        state->sprite = SARA_SPIN;
    }
    if (state->phase_frame == 32) {
        LASER_TEMPLATE laser = g_LaserPool->template;
        laser.origin = state->current;
        laser.angle = 256 - 64 + 32;
        laser.color = 8;
        laser.width = 8;
        LaserPool_SetTemplate(&laser);
        LaserPool_AddManual(0);
        laser.angle = 256 - 64 - 32;
        LaserPool_SetTemplate(&laser);
        LaserPool_AddManual(1);
        sara->spread_angle = 0;
        sara->ball_count = 1;
        sara->laser_interval = 1;
        return;
    }
    if (state->phase_frame <= 32) {
        return;
    }
    if (state->phase_frame == 64) {
        LaserPool_Grow(0);
        LaserPool_Grow(1);
    }
    const uint8_t left = g_LaserPool->slots[1].angle;
    if (state->phase_frame % sara->laser_interval == 0 && left > 64 + 10) {
        const uint8_t right = g_LaserPool->slots[0].angle;
        LaserPool_SetAngle(0, (uint8_t)(right + 1));
        LaserPool_SetAngle(1, (uint8_t)(left - 1));
        const uint8_t turned = (uint8_t)(left - 1);
        if (turned == 128 || turned == 96 || turned == 88 || turned == 80) {
            sara->laser_interval++;
        }
    }
    if (frame->input->frame % 16 == 0) {
        BULLET_TEMPLATE template = M_Template(BULLET_NO_DECELERATE, 0);
        template.angle = sara->spread_angle;
        template.group = BULLET_SPREAD;
        template.special_motion = BULLET_EXACT_LINEAR;
        template.spread = (uint8_t)(5 + frame->input->rank);
        template.spread_delta = 1;
        template.speed = 32;
        M_Fire(frame, &template, true, false);
        template = g_BulletPool->template;
        template.group = BULLET_RANDOM_SPEED;
        template.speed = 16;
        template.spread = sara->ball_count;
        template.pattern = SARA_BLUE;
        M_Fire(frame, &template, false, false);
        sara->spread_angle = (uint8_t)(sara->spread_angle + 14);
    }
    if (state->phase_frame % 64 == 0 && sara->ball_count < 8) {
        sara->ball_count++;
    }
}

static void M_UpdateHpFill(const SARA_FRAME *const frame)
{
    BOSS_FIGHT *const fight = frame->fight;
    BOSS_STATE *const state = &fight->state;
    if (state->phase_frame == 1) {
        state->hp = SARA_HP;
        state->end_hp = 2550;
    }
    Boss_HitInvincible(fight, frame->input, frame->player_hit);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    if (state->phase_frame >= 224) {
        if (state->phase_frame == 224) {
            gather.center = state->current;
            gather.radius = 320 * 16;
            gather.ring_points = 32;
            gather.angle_delta = 3;
            gather.color = 9;
            BulletPool_SetGatherTemplate(&gather);
        }
        if ((state->phase_frame & 7) == 0) {
            BulletPool_AddGatherOnly();
        }
        if (state->phase_frame == 224) {
            gather.color = 8;
            BulletPool_SetGatherTemplate(&gather);
        }
    }
    if (state->phase_frame >= 256) {
        gather.radius = 64 * 16;
        gather.angle_delta = 2;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
        state->phase++;
        state->phase_frame = 0;
        Audio_PlayEffect(AUDIO_EFFECT_BOMB);
        Boss_SetBombingBackground(BOSS_BACKGROUND_SARA);
    }
}

static void M_StartStage(
    BOSS_FIGHT *const fight, [[maybe_unused]] const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 192 * 16, 64 * 16 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = SARA_STAY;
    fight->hit_radius = (MATH16_VECTOR) { 24 * 16, 24 * 16 };
    fight->sprite_left = SARA_LEFT;
    fight->sprite_right = SARA_RIGHT;
    fight->sprite_stay = SARA_STAY;
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    const SARA_FRAME frame = { fight, input, player_hit };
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
        M_UpdateHpFill(&frame);
        break;
    case BOSS_PHASE_ENTRANCE:
        Boss_HitInvincible(fight, input, player_hit);
        if (state->phase_frame >= 32) {
            state->phase++;
            state->phase_frame = 0;
            state->mode = 0;
            state->phase_state = 0;
            fight->sara.previous_pattern = 255;
            fight->sara.wait = 64;
            Boss_SetBombingBackground(BOSS_BACKGROUND_SARA);
        }
        break;
    case SARA_PHASE_WAVES: {
        bool timed_out = false;
        if (state->mode == 0) {
            timed_out = M_FlyAndSelect(fight, fight->sara.wait, 32, 0);
        } else {
            M_WavePattern(&frame);
            if (state->phase_frame == 0 && fight->sara.wait > 12) {
                fight->sara.wait -= 12;
            }
        }
        if (timed_out || Boss_Hit(fight, input, player_hit)) {
            if (!timed_out) {
                Boss_AddBonus(fight, 5);
            }
            Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 450);
            fight->sara.wait = 80;
        }
        break;
    }
    case SARA_PHASE_RINGS: {
        bool timed_out = false;
        if (state->mode == 0) {
            timed_out = M_FlyAndSelect(fight, 16, 24, 1);
        } else {
            M_RingPattern(&frame);
            if (state->phase_frame == 0 && fight->sara.wait < 180) {
                fight->sara.wait += 24;
            }
        }
        if (timed_out || Boss_Hit(fight, input, player_hit)) {
            if (!timed_out) {
                Boss_AddBonus(fight, 5);
            }
            Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 0);
        }
        break;
    }
    case SARA_PHASE_CORRIDOR:
        M_Corridor(&frame);
        if (state->phase_frame >= 1300) {
            state->phase_state = 0;
        } else if (Boss_Hit(fight, input, player_hit)) {
            state->phase_state = 1;
        } else {
            break;
        }
        LaserPool_Stop(0);
        LaserPool_Stop(1);
        state->phase_frame = 0;
        state->phase = BOSS_PHASE_EXPLODE_SMALL;
        break;
    default:
        Boss_UpdateDefeat(fight, input, 10, homing, slowdown, out);
        break;
    }
    Hud_UpdateHp(state->hp, SARA_HP);
    return OK;
}

static RESULT M_DrawBackground(
    BOSS_FIGHT *const fight,
    [[maybe_unused]] const BFNT_PATTERN_IMAGE patterns[256],
    [[maybe_unused]] const uint16_t frame, BOSS_TILES *const tiles)
{
    return Boss_DrawTransitionBackground(fight, 64, 16, 0, tiles);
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
        if (pattern == SARA_RIGHT || pattern == SARA_LEFT) {
            pattern += frame % 8 / 4;
        } else if (pattern == SARA_STAY) {
            pattern += frame % 16 / 4;
        }
        MUST(Boss_DrawPattern(
            patterns, pattern, left, top,
            state->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

// Fills the playfield around the backdrop in color 0 whatever the color:
// the rows below it and the columns beside it, as the original clears the
// GRCG's tiles first.
static void M_FillBackdrop([[maybe_unused]] const uint8_t color)
{
    const CLIP screen = { 0, 0, 639, 399 };
    Draw_BackdropRows(208, 176, 0);
    Draw_BoxFill(&screen, 32, 16, 63, 207, 0);
    Draw_BoxFill(&screen, 384, 16, 415, 207, 0);
}

const BOSS_OPPONENT g_BossSara = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
