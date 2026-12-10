#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/player.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static const CLIP m_Screen = { 0, 0, 639, 399 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };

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

static int M_Entry(BOSS_STATE *const state)
{
    BulletPool_AddGatherStack((uint16_t)(state->phase_frame - 70), 7, 6);
    if (state->phase_frame < 16) {
        return 1;
    }
    if (state->phase_frame == 16) {
        const int16_t x = (int16_t)(Random_RingU16() % 5120 + 512);
        const int16_t y = (int16_t)(Random_RingU16() % 1536 + 1024);
        state->velocity.x = Math16_Wrap(x - state->current.x) / 64;
        state->velocity.y = Math16_Wrap(y - state->current.y) / 64;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.radius = 1536;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
    }
    if (state->phase_frame < 70) {
        M_Move(state);
        return 0;
    }
    if (state->phase_frame == 70) {
        EffectPool_AddCircle(state->current, false);
        EffectPool_SetCircleColor(15);
        return 0;
    }
    return state->phase_frame < 86 ? 1 : 2;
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

static RESULT M_Rings(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (state->phase_frame == 86) {
        state->phase_state = (uint8_t)(Random_RingU16() & 1);
        state->angle = state->phase_state == 0 ? 0 : 128;
        state->phase_state = state->phase_state == 0 ? 11 : 245;
    }
    if (input->frame % 2 == 0) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin = state->current;
        value.group = BULLET_RING;
        value.count = 2;
        value.angle = state->angle;
        value.speed = 30;
        MUST(M_Fire(&value, input, false, false, false, player_hit));
        value.angle += 5;
        value.speed = 20;
        MUST(M_Fire(&value, input, false, false, false, player_hit));
        state->angle += state->phase_state;
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    return OK;
}

static RESULT M_Clouds(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (state->phase_frame == 86) {
        state->angle = Math16_AngleAbs32(
            Math16_Wrap(input->player.y - state->current.y),
            Math16_Wrap(input->player.x - state->current.x));
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.speed = 16;
        BulletPool_SetTemplate(&value);
    }
    if (input->frame % 4 == 0) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.pattern = 52;
        value.origin = state->current;
        value.group = BULLET_SPREAD;
        value.count = 3;
        value.delta = 12;
        value.special_motion = BULLET_MOTION_NONE;
        value.angle = (uint8_t)(state->angle - 32);
        MUST(M_Fire(&value, input, true, false, true, player_hit));
        value.angle += 64;
        MUST(M_Fire(&value, input, true, false, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        value.speed += 6;
        BulletPool_SetTemplate(&value);
    }
    return OK;
}

static RESULT M_Ring16(
    const BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (input->frame % 8 == 0) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_SPRITE;
        value.pattern = 52;
        value.origin = state->current;
        value.group = BULLET_RING_AIMED;
        value.count = 16;
        value.speed = 32;
        value.angle = 0;
        MUST(M_Fire(&value, input, false, false, true, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    return OK;
}

static RESULT M_SideRings(
    const BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (input->frame % 8 == 0) {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin.x = Math16_Wrap(state->current.x - 512);
        value.origin.y = state->current.y;
        value.group = BULLET_RING;
        value.count = 8;
        value.speed = 30;
        value.angle += 8;
        MUST(M_Fire(&value, input, false, false, true, player_hit));
        value.origin.x = Math16_Wrap(value.origin.x + 1024);
        MUST(M_Fire(&value, input, false, false, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    return OK;
}

static RESULT M_Attack(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (state->mode < 1 || state->mode > 4 || M_Entry(state) != 2) {
        return OK;
    }
    switch (state->mode) {
    case 1:
        MUST(M_Rings(state, input, player_hit));
        break;
    case 2:
        MUST(M_Clouds(state, input, player_hit));
        break;
    case 3:
        MUST(M_Ring16(state, input, player_hit));
        break;
    case 4:
        MUST(M_SideRings(state, input, player_hit));
        break;
    }
    if (state->phase_frame >= 118) {
        state->mode = 0;
    }
    return OK;
}

static RESULT M_Bounce(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (state->phase_frame == 1) {
        state->velocity.x = state->current.x < 3072 ? 16 : -16;
        state->angle = 0;
    }
    state->velocity.y = Math16_PolarY(0, 16, state->angle);
    if (state->current.y >= 1536) {
        state->velocity.y = -16;
    }
    if (state->current.y <= 768) {
        state->velocity.y = 16;
    }
    state->angle += 2;
    M_Move(state);
    if (state->current.x <= 512 || state->current.x >= 5632) {
        state->velocity.x = Math16_Wrap(-state->velocity.x);
    }
    if (input->frame % 4 != 0 || (input->rank == 0 && input->frame % 8 == 0)) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.pattern = 52;
    value.origin.x = Math16_Wrap(state->current.x - 512);
    value.origin.y = state->current.y;
    value.group = BULLET_RANDOM;
    value.count = state->hp <= 700 ? (input->rank < 3 ? 2 : 4) : 1;
    value.speed = 32;
    value.spawn_type =
        (Random_RingU16() & 1) == 0 ? BULLET_PELLET : BULLET_CLOUD_FORWARDS;
    value.angle = (uint8_t)Random_RingU16();
    MUST(M_Fire(&value, input, false, false, true, player_hit));
    value.origin.x = Math16_Wrap(value.origin.x + 1024);
    value.spawn_type =
        (Random_RingU16() & 1) == 0 ? BULLET_PELLET : BULLET_CLOUD_FORWARDS;
    value.angle = (uint8_t)Random_RingU16();
    MUST(M_Fire(&value, input, false, false, false, player_hit));
    return OK;
}

static RESULT M_MultiBurst(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    const int16_t frame = state->phase_frame;
    if (frame == 96 || frame == 160 || frame == 224 || frame == 288) {
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.center = g_BulletPool->template.origin;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherOnly();
    }
    if (frame == 112 || frame == 160 || frame == 240 || frame == 304) {
        EffectPool_AddCircle(g_BulletPool->template.origin, false);
        EffectPool_SetCircleColor(15);
    }
    if (input->frame % 4 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_PELLET;
    value.group = BULLET_SINGLE;
    state->angle -= 7;
    value.speed = 32;
    value.angle = state->angle;
    MUST(M_Fire(&value, input, false, true, true, player_hit));
    if (frame < 128) {
        return OK;
    }
    if (frame >= 320) {
        for (size_t i = 0; i < 3; i++) {
            value.angle += 64;
            MUST(M_Fire(&value, input, false, true, false, player_hit));
        }
        value.speed += 16;
        value.spawn_type = BULLET_SPRITE;
        value.pattern = 52;
        value.angle = (uint8_t)(-value.angle - 32);
        MUST(M_Fire(&value, input, false, true, false, player_hit));
        value.angle += 128;
    } else {
        const size_t count = frame < 192 ? 0 : frame < 256 ? 1 : 2;
        for (size_t i = 0; i < count; i++) {
            value.angle += 64;
            MUST(M_Fire(&value, input, false, true, false, player_hit));
        }
        value.angle += 64;
    }
    MUST(M_Fire(&value, input, false, true, false, player_hit));
    return OK;
}

static void M_FillHit(
    const BOSS_STATE *const state, const BOSS_INPUT *const input)
{
    if (ShotPool_Hit(
            state->current, (MATH16_VECTOR) { 256, 256 }, true, input->bombing,
            input->frame)
        != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
    }
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 640 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 384, 256 };
    Palette_SetColor(0, 255, 255, g_Palette->colors[0][2]);
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = state->current;
    BulletPool_SetGatherTemplate(&gather);
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            state->hp = 3050;
            state->end_hp = 1950;
            Palette_SetColor(0, 0, 0, 96);
            out->palette_changed = true;
        }
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame == 192) {
            state->sprite += 2;
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            gather = g_BulletPool->gather_template;
            gather.center.x = Math16_Wrap(state->current.x + 128);
            gather.center.y = Math16_Wrap(state->current.y - 640);
            gather.radius = 5120;
            gather.ring_points = 32;
            gather.angle_delta = 3;
            gather.color = 7;
            BulletPool_SetGatherTemplate(&gather);
        } else if (state->phase_frame > 320) {
            if (state->phase_frame == 336) {
                gather = g_BulletPool->gather_template;
                gather.color = 6;
                BulletPool_SetGatherTemplate(&gather);
            }
            if ((state->phase_frame & 7) == 0) {
                BulletPool_AddGatherOnly();
            }
            if (state->phase_frame >= 352) {
                state->phase++;
                state->phase_frame = 0;
                Audio_PlayEffect(AUDIO_EFFECT_BOMB);
                fight->extra[15] = 0;
                fight->extra[14] = 255;
                Boss_SetBombingBackground(BOSS_BACKGROUND_ORANGE);
                Background_SetMaskColor(0);
            }
        }
        M_FillHit(state, input);
        break;
    case 1:
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame >= 32) {
            gather = g_BulletPool->gather_template;
            gather.radius = 1024;
            gather.angle_delta = 2;
            gather.ring_points = 8;
            BulletPool_SetGatherTemplate(&gather);
            state->phase = 2;
            state->phase_frame = 0;
            state->mode = 0;
            state->sprite += 2;
            BULLET_TEMPLATE value = g_BulletPool->template;
            value.spawn_type = BULLET_PELLET;
            value.origin = state->current;
            value.group = BULLET_RING;
            value.count = 16;
            value.speed = 64;
            value.angle = 0;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            value = g_BulletPool->template;
            for (size_t i = 0; i < 3; i++) {
                MUST(M_Fire(&value, input, false, false, false, player_hit));
                value.speed -= 16;
                BulletPool_SetTemplate(&value);
            }
            Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
        }
        M_FillHit(state, input);
        break;
    case 2:
        if (state->mode == 0) {
            state->phase_frame = 0;
            const uint8_t cursor = g_Random->cursor;
            do {
                state->mode = (uint8_t)((Random_RingU16() & 3) + 1);
                FAIL_IF(
                    state->mode == fight->extra[14]
                        && g_Random->cursor == cursor,
                    "Nonterminating Orange mode selection");
            } while (state->mode == fight->extra[14]);
            fight->extra[14] = state->mode;
            fight->extra[15]++;
            if (fight->extra[15] >= 16) {
                goto next_second;
            }
        } else {
            MUST(M_Attack(state, input, player_hit));
        }
        if (!Boss_Hit(fight, input)) {
            break;
        }
        Boss_AddBonus(fight, 5);
    next_second:
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 450);
        Palette_SetColor(0, 112, g_Palette->colors[0][1], 112);
        out->palette_changed = true;
        break;
    case 3:
        if (state->mode == 0 && state->phase_frame > 128) {
            state->phase_frame = 0;
            state->mode = 1;
        } else if (state->mode == 1) {
            MUST(M_Bounce(state, input, player_hit));
        }
        if (state->phase_frame <= 1500) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 5);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_NW_SE, 0);
        state->sprite += 4;
        Palette_SetColor(0, 144, g_Palette->colors[0][1], 32);
        out->palette_changed = true;
        gather = g_BulletPool->gather_template;
        gather.color = 9;
        BulletPool_SetGatherTemplate(&gather);
        break;
    case 4: {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.origin.x = Math16_Wrap(state->current.x + 128);
        value.origin.y = Math16_Wrap(state->current.y - 256);
        BulletPool_SetTemplate(&value);
        if (state->mode == 0) {
            if (state->phase_frame == 96) {
                gather = g_BulletPool->gather_template;
                gather.center = g_BulletPool->template.origin;
                BulletPool_SetGatherTemplate(&gather);
                BulletPool_AddGatherOnly();
            }
            if (state->phase_frame == 112) {
                EffectPool_AddCircle(g_BulletPool->template.origin, false);
                EffectPool_SetCircleColor(15);
            }
            if (state->phase_frame > 128) {
                state->phase_frame = 0;
                state->mode = 1;
            }
            M_Center(state);
        } else if (state->mode == 1) {
            MUST(M_MultiBurst(state, input, player_hit));
        }
        if (state->phase_frame <= 600 && !Boss_Hit(fight, input)) {
            break;
        }
        state->phase_state = state->phase_frame <= 600;
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
        state->phase++;
        state->phase_frame = 0;
        state->mode = 0;
        SparkPool_AddCircle(state->current, 128, 48);
        break;
    }
    case 5:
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
                Boss_AddBonus(fight, 10);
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
    Hud_UpdateHp(state->hp, 3050);
    return OK;
}

static RESULT M_DrawBackground(BOSS_FIGHT *const fight, BOSS_TILES *const tiles)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->phase == 0) {
        *tiles = state->phase_frame >= 192 || state->phase_frame <= 2
            ? BOSS_TILES_ALL
            : BOSS_TILES_INVALIDATE;
    } else if (state->phase == 1) {
        Boss_DrawBackdrop(32, 136, 1);
        MUST(Boss_DrawEntrance(state->phase_frame >> 1));
    } else if (state->phase < 254) {
        Boss_DrawBackdrop(32, 136, 1);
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
    int16_t left = Math16_ToPixel(state->current.x);
    int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 16);
    if (state->phase < 2) {
        left = Math16_Wrap(left + 16);
        top = Math16_Wrap(top + 8);
        MUST(Boss_DrawPattern(
            patterns, state->sprite + frame % 8 / 4, left, top,
            BOSS_PATTERN_NORMAL));
        if (state->phase == 0 && state->phase_frame >= 192) {
            const uint16_t radius = (uint16_t)((352 - state->phase_frame) * 2);
            const MATH16_VECTOR center = {
                Math16_Wrap(left + 24),
                Math16_Wrap(top + 8),
            };
            Draw_Circle(&m_Playfield, center, radius, 15);
            Draw_Circle(&m_Playfield, center, (uint16_t)(radius + 6), 9);
            Draw_Circle(&m_Playfield, center, (uint16_t)(radius + 12), 9);
        }
    } else if (state->phase < 254) {
        top = Math16_Wrap(top - 8);
        MUST(Boss_DrawPattern(
            patterns, state->sprite + frame % 16 / 4, left, top,
            state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL));
    } else if (state->phase == 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

static void M_FillBackdrop(const uint8_t color)
{
    Draw_BoxFill(&m_Screen, 32, 16, 415, 135, color);
    Draw_BoxFill(&m_Screen, 32, 264, 415, 383, 0);
}

const BOSS_OPPONENT g_BossOrange = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
