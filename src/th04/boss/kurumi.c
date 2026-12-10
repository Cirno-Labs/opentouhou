#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/player.h"
#include "th04/spark_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static const CLIP m_Screen = { 0, 0, 639, 399 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };
static const uint8_t m_StackPeriods[] = { 255, 128, 32, 8 };

static void M_Move(BOSS_STATE *const state)
{
    state->previous = state->current;
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
}

static void M_Center(BOSS_STATE *const state)
{
    if (state->current.x < 3056) {
        state->velocity.x = 24;
    } else if (state->current.x > 3088) {
        state->velocity.x = -24;
    }
    if (state->current.y < 1264) {
        state->velocity.y = 12;
    } else if (state->current.y > 1296) {
        state->velocity.y = -12;
    }
    M_Move(state);
}

static void M_Orbit(BOSS_STATE *const state, const bool reverse)
{
    state->current.x = Math16_PolarX(3072, 1024, state->angle);
    state->current.y = Math16_PolarY(1456, 320, state->angle);
    state->angle += reverse ? -1 : 1;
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

static void M_AddRay(
    BOSS_FIGHT *const fight, const int16_t distance, const uint8_t angle)
{
    for (size_t i = 0; i < 6; i++) {
        BOSS_RAY *const ray = &fight->rays[i];
        if (ray->flag != 0) {
            continue;
        }
        ray->flag = 1;
        ray->target.x = Math16_Wrap(fight->state.current.x + distance);
        ray->target.y = Math16_Wrap(fight->state.current.y - 160);
        ray->origin = ray->target;
        ray->velocity = Math16_ToVector(256, angle);
        Audio_PlayEffect(AUDIO_EFFECT_LASER);
        break;
    }
}

static bool M_Inside(const MATH16_VECTOR point)
{
    return point.x < 6144 && point.y < 5888 && point.x > 0 && point.y > 0;
}

static RESULT M_UpdateRays(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit, bool *const all_free)
{
    size_t free_count = 0;
    for (size_t i = 0; i < 6; i++) {
        BOSS_RAY *const ray = &fight->rays[i];
        if (ray->flag == 0) {
            free_count++;
        }
        if (ray->flag == 1) {
            if (M_Inside(ray->target)) {
                ray->target.x = Math16_Wrap(ray->target.x + ray->velocity.x);
                ray->target.y = Math16_Wrap(ray->target.y + ray->velocity.y);
            } else {
                BULLET_TEMPLATE value = g_BulletPool->template;
                value.origin.x = Math16_Wrap(ray->target.x - ray->velocity.x);
                value.origin.y = Math16_Wrap(ray->target.y - ray->velocity.y);
                value.special_motion = BULLET_ACCELERATE;
                BulletPool_SetTemplate(&value);
                BulletPool_SetSpecialControl(1);
                value.speed = 32;
                for (size_t bullet = 0; bullet < 3; bullet++) {
                    MUST(M_Fire(&value, input, false, true, false, player_hit));
                    value.speed += 6;
                    BulletPool_SetTemplate(&value);
                }
                ray->flag++;
                Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
                EffectPool_SetCircleColor(9);
                EffectPool_AddCircle(g_BulletPool->template.origin, true);
            }
        } else if (ray->flag == 2) {
            if (M_Inside(ray->origin)) {
                ray->origin.x = Math16_Wrap(ray->origin.x + ray->velocity.x);
                ray->origin.y = Math16_Wrap(ray->origin.y + ray->velocity.y);
            } else {
                ray->flag = 0;
            }
        }
    }
    *all_free = free_count == 6;
    return OK;
}

static RESULT M_RayPhase(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    const bool patterned, bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    const bool left = state->mode == 1;
    const bool right = state->mode == 2;
    const int16_t frame = state->phase_frame;
    if (frame == 16) {
        state->sprite = left ? 8 : right ? 9 : 10;
        return OK;
    }
    if (frame == 48) {
        if (left || (!right && patterned)) {
            EffectPool_AddCircle(
                (MATH16_VECTOR) {
                    Math16_Wrap(state->current.x - 192),
                    Math16_Wrap(state->current.y - 160),
                },
                false);
        }
        if (!left) {
            EffectPool_AddCircle(
                (MATH16_VECTOR) {
                    Math16_Wrap(state->current.x + 192),
                    Math16_Wrap(state->current.y - 160),
                },
                false);
        }
        if (!left && !right && !patterned) {
            EffectPool_AddCircle(
                (MATH16_VECTOR) {
                    Math16_Wrap(state->current.x - 192),
                    Math16_Wrap(state->current.y - 160),
                },
                false);
        }
        EffectPool_SetCircleColor(15);
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        return OK;
    }
    if (frame == 64) {
        state->sprite = 0;
        if (patterned) {
            if (!right) {
                M_AddRay(fight, -192, 24);
            }
            if (!left) {
                M_AddRay(fight, 192, 104);
            }
        } else if (left) {
            M_AddRay(fight, -192, (uint8_t)(24 - (Random_RingU16() & 15)));
        } else {
            const uint8_t angle = (uint8_t)((Random_RingU16() & 15) + 104);
            M_AddRay(fight, 192, angle);
            if (!right) {
                M_AddRay(fight, -192, (uint8_t)(128 - angle));
            }
        }
        return OK;
    }
    if (frame <= 64) {
        return OK;
    }
    if (patterned && (frame == 80 || frame == 96)) {
        const uint8_t angle = frame == 80 ? 16 : 8;
        if (!right) {
            M_AddRay(fight, -192, angle);
        }
        if (!left) {
            M_AddRay(fight, 192, (uint8_t)(128 - angle));
        }
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.pattern = 55;
    value.angle = 0;
    value.group = BULLET_RING_AIMED;
    value.count =
        patterned ? (left || right ? 12 : 6) : (left || right ? 16 : 8);
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    bool all_free;
    MUST(M_UpdateRays(fight, input, player_hit, &all_free));
    if (all_free) {
        state->phase_frame = 0;
        state->mode = 0;
    }
    return OK;
}

static RESULT M_Turning(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    M_Orbit(state, true);
    state->sprite = state->angle > 128 ? 4 : 6;
    if (input->frame % 57 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.pattern = 55;
    value.origin = state->current;
    value.group = BULLET_RING_AIMED;
    value.count = 16;
    value.special_motion = BULLET_TURN;
    value.speed = 48;
    value.angle = (uint8_t)Random_RingU16();
    BulletPool_SetTemplate(&value);
    BulletPool_SetSpecialControl(1);
    BulletPool_SetSpecialAngle((fight->kurumi_turn_toggle & 1) != 0 ? 64 : 192);
    MUST(M_Fire(&value, input, true, false, true, player_hit));
    BulletPool_SetSpecialAngle((uint8_t)(g_BulletPool->special_angle + 128));
    value.speed = 32;
    value.angle = (uint8_t)Random_RingU16();
    MUST(M_Fire(&value, input, true, false, false, player_hit));
    fight->kurumi_turn_toggle++;
    return OK;
}

static void M_StackAngles(BOSS_FIGHT *const fight)
{
    fight->extra[15] = (uint8_t)(-32 - (Random_RingU16() & 15));
    fight->extra[14] = (uint8_t)((Random_RingU16() & 15) + 160);
    fight->extra[13] = 0;
}

static RESULT M_Stacks(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->phase_frame < 16) {
        return OK;
    }
    if (state->phase_frame == 16) {
        M_StackAngles(fight);
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.pattern = 76;
        BulletPool_SetTemplate(&value);
    }
    if (state->phase_frame % 8 == 0) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.speed = 16;
        BulletPool_SetTemplate(&value);
        fight->extra[15] += 16;
        fight->extra[14] -= 16;
        fight->extra[13]++;
        if (fight->extra[13] > 10) {
            M_StackAngles(fight);
        }
        Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_CLOUD_FORWARDS;
    value.group = BULLET_SINGLE;
    value.origin.y = Math16_Wrap(state->current.y - 160);
    value.origin.x = Math16_Wrap(state->current.x + 192);
    value.angle = fight->extra[15];
    MUST(M_Fire(&value, input, false, true, false, player_hit));
    value.origin.x = Math16_Wrap(value.origin.x - 384);
    value.angle = fight->extra[14];
    MUST(M_Fire(&value, input, false, true, false, player_hit));
    value.speed += 10;
    BulletPool_SetTemplate(&value);
    FAIL_IF(fight->extra[0] == 0, "Kurumi stack period divides by zero");
    if (state->phase_frame % fight->extra[0] != 0) {
        return OK;
    }
    value.group = BULLET_SPREAD_AIMED;
    value.count = 5;
    value.delta = 9;
    value.angle = 0;
    value.spawn_type = BULLET_PELLET;
    value.speed = (uint8_t)((Random_RingU16() & 15) + 32);
    value.special_motion = BULLET_MOTION_NONE;
    MUST(M_Fire(&value, input, true, false, true, player_hit));
    return OK;
}

static RESULT M_OrbitRings(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input, const bool late,
    bool *const player_hit, bool *const next_phase)
{
    BOSS_STATE *const state = &fight->state;
    *next_phase = false;
    M_Orbit(state, false);
    if (state->phase_frame < 96) {
        return OK;
    }
    state->phase_frame = 0;
    state->mode =
        (uint8_t)((late ? Random_RingU16() % 3 : Random_RingU16() & 3) + 1);
    state->phase_state++;
    if (state->phase_state > 10) {
        *next_phase = true;
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_PELLET;
    value.origin = state->current;
    value.pattern = 55;
    value.group = BULLET_RING;
    value.count = 22;
    value.angle = (uint8_t)Random_RingU16();
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    value = g_BulletPool->template;
    value.speed = 16;
    const size_t count = state->phase_state > 5 ? 5 : state->phase_state;
    for (size_t i = 0; i < count; i++) {
        MUST(M_Fire(&value, input, false, true, false, player_hit));
        value.speed += 8;
        value.angle += late ? 3 : -3;
        BulletPool_SetTemplate(&value);
    }
    return OK;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1296 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 0;
    fight->hit_radius = (MATH16_VECTOR) { 384, 384 };
    fight->extra[0] = m_StackPeriods[rank];
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    bool all_free;
    bool next_phase;
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            state->hp = 4800;
            state->end_hp = 4800;
            Palette_SetColor(0, 96, 0, 0);
            out->palette_changed = true;
            for (size_t i = 0; i < 6; i++) {
                fight->rays[i].flag = 0;
            }
            GATHER_TEMPLATE gather = g_BulletPool->gather_template;
            gather.center = state->current;
            gather.ring_points = 32;
            gather.radius = 5120;
            gather.angle_delta = 253;
            gather.color = 15;
            BulletPool_SetGatherTemplate(&gather);
        } else if (state->phase_frame >= 288) {
            if (state->phase_frame == 296) {
                GATHER_TEMPLATE gather = g_BulletPool->gather_template;
                gather.color = 9;
                BulletPool_SetGatherTemplate(&gather);
            }
            if ((state->phase_frame & 7) == 0) {
                BulletPool_AddGatherOnly();
            }
            if (state->phase_frame >= 320) {
                state->phase++;
                state->phase_frame = 0;
                Audio_PlayEffect(AUDIO_EFFECT_BOMB);
                fight->kurumi_unknown = 0;
                Boss_SetBombingBackground(BOSS_BACKGROUND_KURUMI);
                Background_SetMaskColor(0);
            }
        } else if (state->phase_frame == 128) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        Boss_HitInvincible(fight, input);
        break;
    case 1:
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 32) {
            Boss_NextPhase(fight, BOSS_EXPLOSION_NONE, 3300);
            state->mode = 3;
            state->angle = 192;
            Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
        }
        break;
    case 2:
        next_phase = false;
        if (state->mode == 0) {
            MUST(M_OrbitRings(fight, input, false, player_hit, &next_phase));
        } else if (state->mode <= 4) {
            MUST(M_RayPhase(fight, input, false, player_hit));
        }
        if (!next_phase) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 2050);
        BulletPool_SetSpecialAngle(64);
        break;
    case 3:
        MUST(M_UpdateRays(fight, input, player_hit, &all_free));
        if (state->mode == 0 && state->phase_frame >= 128) {
            state->phase_frame = 0;
            state->mode = 1;
        } else if (state->mode == 1) {
            MUST(M_Turning(fight, input, player_hit));
        }
        if (state->phase_frame <= 2000) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_SW_NE, 550);
        break;
    case 4:
        next_phase = false;
        if (state->mode == 0) {
            MUST(M_OrbitRings(fight, input, true, player_hit, &next_phase));
        } else if (state->mode <= 3) {
            MUST(M_RayPhase(fight, input, true, player_hit));
        }
        if (!next_phase) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 10);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 0);
        break;
    case 5:
        MUST(M_UpdateRays(fight, input, player_hit, &all_free));
        if (state->mode == 0) {
            if (state->phase_frame == 144) {
                EffectPool_AddCircle(state->current, false);
                EffectPool_SetCircleColor(15);
            }
            if (state->phase_frame > 64) {
                state->phase_frame = 0;
                state->mode = 1;
                state->sprite = 12;
                state->angle = 128;
            }
            M_Center(state);
        } else if (state->mode == 1) {
            MUST(M_Stacks(fight, input, player_hit));
        }
        if (!Boss_Hit(fight, input) && state->phase_frame < 700) {
            break;
        }
        state->phase++;
        SparkPool_AddCircle(state->current, 128, 48);
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        state->phase_state = state->phase_frame < 600;
        state->phase_frame = 0;
        break;
    case 6:
        MUST(M_UpdateRays(fight, input, player_hit, &all_free));
        M_Center(state);
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_CIRCLE);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 20);
            }
            state->sprite = 4;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Palette_SetColor(
                0, 0, g_Palette->colors[0][1], g_Palette->colors[0][2]);
            out->palette_changed = true;
            Player_SetInvincibility(255);
        }
        break;
    default:
        Boss_UpdateDefeat(fight, input, homing, slowdown, out);
        return OK;
    }
    *homing = state->current;
    Hud_UpdateHp(state->hp, 4800);
    return OK;
}

static RESULT M_DrawBackground(BOSS_FIGHT *const fight, BOSS_TILES *const tiles)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == 0) {
        *tiles = BOSS_TILES_ALL;
    } else if (state->phase == 1) {
        Boss_DrawBackdrop(32, 96, 0);
        MUST(Boss_DrawEntrance(state->phase_frame >> 1));
    } else if (state->phase < 254) {
        Boss_DrawBackdrop(32, 96, 0);
    } else {
        *tiles = state->phase == 254 || state->phase_frame <= 2
            ? BOSS_TILES_ALL
            : BOSS_TILES_INVALIDATE;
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
    if (state->phase < 2) {
        MUST(Boss_DrawPattern(
            patterns, 146 + state->sprite + frame % 16 / 4, left, top,
            BOSS_PATTERN_NORMAL));
        if (state->phase == 0 && state->phase_frame > 128) {
            const uint16_t radius = (uint16_t)((320 - state->phase_frame) * 2);
            const MATH16_VECTOR center = {
                Math16_Wrap(left + 32),
                Math16_Wrap(top + 24),
            };
            Draw_Circle(&m_Playfield, center, radius, 7);
            Draw_Circle(&m_Playfield, center, (uint16_t)(radius + 6), 6);
            Draw_Circle(&m_Playfield, center, (uint16_t)(radius + 12), 6);
        }
    } else if (state->phase < 254) {
        uint16_t pattern = state->sprite + 146;
        if (state->sprite == 0 || state->sprite == 12) {
            pattern += frame % 16 / 4;
        }
        if (state->sprite == 4 || state->sprite == 6) {
            pattern += frame % 8 / 4;
        }
        MUST(Boss_DrawPattern(
            patterns, pattern, left, top,
            state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL));
        for (size_t i = 0; i < 6; i++) {
            const BOSS_RAY *const ray = &fight->rays[i];
            if (ray->flag != 0) {
                const MATH16_VECTOR target = {
                    Math16_Wrap(ray->target.x / 16 + 32),
                    Math16_Wrap(ray->target.y / 16 + 16),
                };
                const MATH16_VECTOR origin = {
                    Math16_Wrap(ray->origin.x / 16 + 32),
                    Math16_Wrap(ray->origin.y / 16 + 16),
                };
                Draw_Line(&m_Playfield, target, origin, 9);
            }
        }
    } else if (state->phase == 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

static void M_FillBackdrop(const uint8_t color)
{
    Draw_BoxFill(&m_Screen, 32, 208, 415, 399, color);
    Draw_BoxFill(&m_Screen, 32, 16, 415, 95, color);
}

const BOSS_OPPONENT g_BossKurumi = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
