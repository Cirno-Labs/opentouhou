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

static uint8_t M_Aim(const MATH16_VECTOR from, const MATH16_VECTOR to)
{
    return Math16_AngleAbs32(
        Math16_Wrap(to.y - from.y), Math16_Wrap(to.x - from.x));
}

static void M_Move(BOSS_STATE *const state)
{
    state->previous = state->current;
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
}

static RESULT M_Fire(
    BULLET_TEMPLATE *const value, const BOSS_INPUT *const input,
    const bool fixed, const bool tune, bool *const player_hit)
{
    BulletPool_SetTemplate(value);
    if (tune) {
        BulletPool_TuneTemplate();
    }
    MUST(BulletPool_Add(input->player, false, fixed, player_hit));
    *value = g_BulletPool->template;
    return OK;
}

static void M_InitScythe(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    BOSS_ELLY *const elly = &fight->elly;
    elly->scythe_speed = 8;
    elly->scythe_angle = M_Aim(fight->state.current, input->player);
    elly->scythe_mode = 1;
    elly->scythe_frame = 0;
    elly->scythe_flag = 0;
    elly->scythe_turn = 0;
}

static void M_UpdateScythe(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_ELLY *const elly = &fight->elly;
    BOSS_STATE *const state = &fight->state;
    if (elly->scythe_flag == 2) {
        elly->scythe_flag = 0;
    }
    switch (elly->scythe_mode) {
    case 1:
        if (elly->scythe_frame < 64 && (elly->scythe_frame & 7) == 0) {
            state->sprite = (uint8_t)((elly->scythe_frame >> 3) + 134);
        }
        if (elly->scythe_frame == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            goto advance_frame;
        }
        if (elly->scythe_frame == 56) {
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            elly->scythe_flag = 1;
            elly->current = state->current;
            goto advance_frame;
        }
        if (elly->scythe_frame < 64) {
            goto advance_frame;
        }
        state->sprite = 141;
        elly->scythe_mode = 2;
        [[fallthrough]];
    case 2:
        if (elly->scythe_frame < 80) {
            const uint8_t delta = (uint8_t)(M_Aim(elly->current, input->player)
                                            - elly->scythe_angle);
            if (delta < 128 && delta >= 16) {
                elly->scythe_turn = 1;
                elly->scythe_speed += input->frame % 2;
            } else if (delta >= 128 && delta <= 240) {
                elly->scythe_turn = -1;
                elly->scythe_speed += input->frame % 2;
            } else {
                elly->scythe_speed++;
                elly->scythe_turn = 0;
            }
            elly->scythe_angle += elly->scythe_turn;
        } else {
            elly->scythe_speed += input->frame % 2;
        }
        if (elly->current.x <= 1024) {
            elly->scythe_mode = 3;
        } else if (elly->current.x >= 5120) {
            elly->scythe_mode = 4;
        } else if (elly->current.y >= 4864) {
            elly->scythe_mode = 5;
        } else if (elly->current.y <= 512) {
            elly->scythe_mode = 6;
        }
        goto advance_frame;
    case 3:
    case 4:
    case 5:
    case 6:
        elly->scythe_speed -= 4;
        elly->scythe_angle += elly->scythe_turn;
        if (elly->scythe_mode == 4) {
            elly->scythe_angle +=
                elly->scythe_turn != 0 ? elly->scythe_turn : 1;
        }
        if (elly->scythe_speed <= 4) {
            elly->scythe_mode = 7;
        }
        break;
    case 7:
        elly->scythe_angle = M_Aim(elly->current, state->current);
        elly->scythe_speed += 8;
        if (Math16_Wrap(state->current.x - 256) < elly->current.x
            && Math16_Wrap(state->current.x + 256) > elly->current.x
            && Math16_Wrap(state->current.y - 256) < elly->current.y
            && Math16_Wrap(state->current.y + 256) > elly->current.y) {
            elly->scythe_mode = 8;
            elly->scythe_flag = 2;
            elly->scythe_frame = 0;
        }
        break;
    case 8:
        if (elly->scythe_frame < 32 && (elly->scythe_frame & 7) == 0) {
            state->sprite = (uint8_t)(((31 - elly->scythe_frame) >> 2) + 134);
        }
        if (elly->scythe_frame >= 32) {
            state->sprite = 134;
            elly->scythe_mode = 0;
        }
    advance_frame:
        elly->scythe_frame++;
        break;
    }
    if (elly->scythe_flag != 1) {
        return;
    }
    elly->velocity = Math16_ToVector(elly->scythe_speed, elly->scythe_angle);
    const uint16_t damage = ShotPool_Hit(
        elly->current, (MATH16_VECTOR) { 512, 512 }, false, input->bombing,
        input->frame);
    elly->velocity.y = Math16_Wrap(elly->velocity.y - (damage >> 1));
    elly->previous = elly->current;
    elly->current.x = Math16_Wrap(elly->current.x + elly->velocity.x);
    elly->current.y = Math16_Wrap(elly->current.y + elly->velocity.y);
    if (Math16_Wrap(elly->current.x - 384) < input->player.x
        && Math16_Wrap(elly->current.x + 384) > input->player.x
        && Math16_Wrap(elly->current.y - 384) < input->player.y
        && Math16_Wrap(elly->current.y + 384) > input->player.y) {
        *player_hit = true;
    }
}

static void M_Orbit(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t frame = fight->elly.orbit_frame;
    if (frame < 128) {
        state->previous.x = Math16_Wrap(state->previous.x + 8);
        state->angle = 96;
    } else if (frame < 256) {
        state->angle--;
    } else if (frame < 384) {
        state->previous.x = Math16_Wrap(state->previous.x - 8);
    } else if (frame < 512) {
        state->previous.x = Math16_Wrap(state->previous.x + 8);
        state->angle = 32;
    } else if (frame < 640) {
        state->angle++;
    } else if (frame < 768) {
        state->previous.x = Math16_Wrap(state->previous.x - 8);
    } else {
        state->previous.x = Math16_Wrap(state->previous.x + 8);
        state->angle = 96;
        fight->elly.orbit_frame = 0;
    }
    state->current.x = Math16_PolarX(3072, state->previous.x, state->angle);
    state->current.y = Math16_PolarY(1536, state->previous.x, state->angle);
}

static void M_AdvanceOrbit(BOSS_FIGHT *const fight)
{
    M_Orbit(fight);
    fight->elly.orbit_frame = Math16_Wrap(fight->elly.orbit_frame + 1);
}

static uint8_t M_Gather(const BOSS_STATE *const state)
{
    if (state->phase_frame > 32) {
        return 0;
    }
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    switch (state->phase_frame) {
    case 1:
        gather.center = state->current;
        gather.ring_points = 8;
        gather.radius = 3072;
        gather.color = 15;
        break;
    case 16:
        EffectPool_AddCircle(state->current, false);
        EffectPool_SetCircleColor(15);
        [[fallthrough]];
    case 8:
        gather.color = 7;
        break;
    case 32:
        return 2;
    default:
        return 1;
    }
    gather.angle_delta = 254;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherOnly();
    gather = g_BulletPool->gather_template;
    gather.angle_delta = 2;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherOnly();
    return 1;
}

static RESULT M_Burst(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    state->mode = 255;
    state->phase_frame = 0;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.angle = 0;
    value.spawn_type = BULLET_CLOUD_BACKWARDS;
    value.pattern = 57;
    value.speed = 32;
    value.group = BULLET_RING_AIMED;
    value.count = 48;
    return M_Fire(&value, input, true, true, player_hit);
}

static RESULT M_OrbitPattern(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ELLY *const elly = &fight->elly;
    const uint8_t mode = state->mode;
    M_AdvanceOrbit(fight);
    if (mode >= 4) {
        M_AdvanceOrbit(fight);
    }
    if (state->phase_frame == 16) {
        M_InitScythe(fight, input);
        BULLET_TEMPLATE value = g_BulletPool->template;
        if (mode == 0) {
            value.angle = 192;
            BulletPool_SetTemplate(&value);
        } else if (mode == 4) {
            value.angle = 64;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed = 64;
            value.group = BULLET_SINGLE_AIMED;
            value.pattern = 55;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
        } else if (mode == 6) {
            value.angle = 0;
            value.spawn_type = BULLET_PELLET;
            value.speed = 32;
            value.group = BULLET_RING_AIMED;
            value.count = 16;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
        }
    }
    if (state->phase_frame <= 16) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    switch (mode) {
    case 0:
        if (input->frame % 16 == 0) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 92;
            value.speed = 48;
            value.group = BULLET_SPREAD;
            value.count = 5;
            value.delta = 16;
            MUST(M_Fire(&value, input, false, true, player_hit));
            value.angle -= 16;
            BulletPool_SetTemplate(&value);
        }
        break;
    case 2:
        if (state->phase_frame % 16 == 0) {
            value.angle = 0;
            value.spawn_type = BULLET_PELLET;
            value.speed = 32;
            value.group = BULLET_RING_AIMED;
            value.count = 8;
            MUST(M_Fire(&value, input, false, false, player_hit));
        }
        break;
    case 4:
        if (input->frame % 8 == 0) {
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.angle = (uint8_t)-value.angle;
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.angle = (uint8_t)(-value.angle - 3);
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        break;
    case 6:
        if (state->phase_frame % 16 == 0) {
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        break;
    case 8:
        if (state->phase_frame % 16 == 0) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 76;
            value.speed = 56;
            value.group = BULLET_RING_AIMED;
            value.count = 16;
            value.angle = 0;
            MUST(M_Fire(&value, input, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        if (state->hp <= 200) {
            value.spawn_type = BULLET_PELLET;
            value.speed = 32;
            value.group = BULLET_RANDOM;
            value.count = 2;
            MUST(M_Fire(&value, input, false, true, player_hit));
        }
        break;
    }
    if (elly->scythe_mode == 0) {
        state->mode = 255;
        state->phase_frame = 0;
    }
    return OK;
}

static RESULT M_GatherPattern(
    BOSS_STATE *const state, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    const uint8_t mode = state->mode;
    const uint8_t gather = M_Gather(state);
    if (gather == 1) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (gather == 2) {
        if (mode != 7) {
            value.angle = (uint8_t)(M_Aim(state->current, input->player)
                                    + (mode == 5 ? 64 : -64));
            BulletPool_SetTemplate(&value);
            return OK;
        }
        value.spawn_type = BULLET_PELLET;
        value.speed = 32;
        value.group = BULLET_RING;
        value.count = 16;
        value.angle = (uint8_t)Random_RingU16();
        value.origin.x = Math16_Wrap(value.origin.x - 512);
        MUST(M_Fire(&value, input, false, true, player_hit));
        value.angle = (uint8_t)Random_RingU16();
        value.origin.x = Math16_Wrap(value.origin.x + 1024);
        MUST(M_Fire(&value, input, false, false, player_hit));
        value.angle = (uint8_t)Random_RingU16();
        value.origin.x = Math16_Wrap(value.origin.x - 512);
        value.origin.y = Math16_Wrap(value.origin.y - 512);
        MUST(M_Fire(&value, input, false, false, player_hit));
        value.angle = (uint8_t)Random_RingU16();
        value.origin.y = Math16_Wrap(value.origin.y + 1024);
        MUST(M_Fire(&value, input, false, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    const int16_t frame = state->phase_frame;
    if (mode == 7) {
        return frame >= 80 ? M_Burst(state, input, player_hit) : OK;
    }
    if (frame % 4 == 0) {
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    if (mode == 1) {
        if (frame == 72) {
            value.angle += 64;
            BulletPool_SetTemplate(&value);
            return OK;
        }
        if (frame >= 144) {
            return M_Burst(state, input, player_hit);
        }
        if (frame % 2 != 0) {
            return OK;
        }
        value.spawn_type = BULLET_PELLET;
        value.speed = 64;
        value.group = BULLET_SPREAD;
        value.count = 2;
        value.delta = 12;
        MUST(M_Fire(&value, input, false, true, player_hit));
        value.angle += frame < 72 ? 4 : -2;
        BulletPool_SetTemplate(&value);
        return OK;
    }
    if (frame >= 80) {
        if (mode == 5 && frame == 80) {
            value.angle += 64;
            BulletPool_SetTemplate(&value);
            return OK;
        }
        return M_Burst(state, input, player_hit);
    }
    if (frame % 4 != 0) {
        return OK;
    }
    value.spawn_type = BULLET_CLOUD_FORWARDS;
    value.speed = (uint8_t)(frame / 8 + 44);
    value.group = BULLET_SPREAD;
    value.count = 4;
    value.delta = 12;
    value.pattern = 52;
    MUST(M_Fire(&value, input, false, true, player_hit));
    value.angle += mode == 5 ? -11 : 11;
    BulletPool_SetTemplate(&value);
    return OK;
}

static bool M_SelectPattern(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ELLY *const elly = &fight->elly;
    if (state->phase_frame < 32) {
        M_AdvanceOrbit(fight);
        return false;
    }
    state->phase_state++;
    switch (elly->pattern_group) {
    case 0:
        state->mode = state->phase_state % 2;
        if (state->phase_state >= 8) {
            goto group_done;
        }
        break;
    case 1:
        state->mode = state->phase_state % 4;
        if (state->phase_state >= 16) {
            goto group_done;
        }
        break;
    case 2:
        state->mode = (uint8_t)(state->phase_state % 4 + 2);
        if (state->phase_state >= 24) {
            goto group_done;
        }
        break;
    case 3:
        state->mode = (uint8_t)(state->phase_state % 4 + 4);
        if (state->phase_state >= 32) {
            goto group_done;
        }
        break;
    case 4:
        state->mode = (uint8_t)(state->phase_state % 4 + 5);
        if (state->phase_state >= 40) {
            state->phase_state = 0;
            return true;
        }
        break;
    }
    state->phase_frame = 0;
    return false;
group_done:
    Boss_AddSmallExplosion(fight, (BOSS_EXPLOSION)elly->pattern_group);
    state->mode = 255;
    elly->pattern_group++;
    state->hp = Math16_Wrap(6000 - elly->pattern_group * 1500);
    state->phase_frame = 0;
    return false;
}

static RESULT M_Attack(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit, bool *const complete)
{
    BOSS_STATE *const state = &fight->state;
    *complete = false;
    if (state->mode <= 8 && state->mode % 2 == 0) {
        MUST(M_OrbitPattern(fight, input, player_hit));
    } else if (state->mode <= 7 && state->mode % 2 != 0) {
        MUST(M_GatherPattern(state, input, player_hit));
    } else if (state->mode == 255) {
        *complete = M_SelectPattern(fight);
    }
    return OK;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 134;
    fight->hit_radius = (MATH16_VECTOR) { 384, 384 };
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_ELLY *const elly = &fight->elly;
    M_UpdateScythe(fight, input, player_hit);
    switch (state->phase) {
    case 0:
        elly->scythe_flag = 0;
        elly->scythe_mode = 0;
        state->phase++;
        state->mode = 0;
        Palette_SetColor(
            0, g_Palette->colors[0][0], g_Palette->colors[0][1], 128);
        out->palette_changed = true;
        state->hp = 6000;
        state->end_hp = 6000;
        break;
    case 1:
        M_Move(state);
        if (state->mode == 0) {
            if (state->phase_frame == 32) {
                M_InitScythe(fight, input);
            }
            if (state->phase_frame > 32 && elly->scythe_mode == 0) {
                state->mode = 255;
                state->phase_frame = 0;
            }
        } else if (state->mode == 255) {
            if (state->phase_frame <= 64) {
                if (state->phase_state == 0 || state->phase_state == 3) {
                    state->velocity.x = -16;
                } else if (state->phase_state == 1 || state->phase_state == 2) {
                    state->velocity.x = 16;
                }
            } else {
                state->phase_state = state->phase_state < 3
                    ? (uint8_t)(state->phase_state + 1)
                    : 0;
                state->mode = 0;
                state->phase_frame = 0;
                state->velocity.x = 0;
            }
        }
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        Boss_HitInvincible(fight, input);
        if (input->frame >= 9240) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            state->velocity.y = 8;
            Boss_SetBombingBackground(BOSS_BACKGROUND_ELLY);
            Background_SetMaskColor(0);
        }
        break;
    case 2:
        M_Move(state);
        state->velocity.x = state->current.x < 3072 //
            ? 32
            : state->current.x >= 3088 //
                ? -32
                : 0;
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 32) {
            state->velocity.x = 0;
            Palette_SetColor(
                0, g_Palette->colors[0][0], g_Palette->colors[0][1], 0);
            out->palette_changed = true;
            elly->orbit_frame = 0;
            state->current = (MATH16_VECTOR) { 3072, 1536 };
            state->previous.x = 0;
            Boss_NextPhase(fight, BOSS_EXPLOSION_NONE, 0);
            elly->pattern_group = 0;
        }
        break;
    case 3: {
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.origin = state->current;
        BulletPool_SetTemplate(&value);
        bool complete;
        MUST(M_Attack(fight, input, player_hit, &complete));
        if (!complete && Boss_Hit(fight, input)) {
            state->phase_state = 1;
            complete = true;
        }
        if (complete) {
            state->phase++;
            SparkPool_AddCircle(state->current, 128, 48);
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
            state->phase_frame = 0;
        }
        const uint8_t group = elly->pattern_group;
        if ((group == 0 && state->hp <= 4700)
            || (group == 1 && state->hp <= 3300)
            || (group == 2 && state->hp <= 2100)
            || (group == 3 && state->hp <= 700)) {
            Boss_DropItems(fight);
            if (g_BulletPool->clear_time < 20) {
                BulletPool_SetClearTime(20);
            }
            Boss_AddBonus(fight, 10);
            Boss_AddSmallExplosion(fight, (BOSS_EXPLOSION)group);
            state->mode = 255;
            state->phase_frame = 0;
            elly->pattern_group++;
        }
        break;
    }
    case 4:
        state->phase_frame = Math16_Wrap(state->phase_frame + 1);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 40);
            }
            state->sprite = 4;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Player_SetInvincibility(255);
            elly->scythe_mode = 0;
            elly->scythe_flag = 0;
        }
        break;
    default:
        Boss_UpdateDefeat(fight, input, homing, slowdown, out);
        return OK;
    }
    *homing = state->current;
    Hud_UpdateHp(state->hp, 6000);
    return OK;
}

static RESULT M_DrawBackground(BOSS_FIGHT *const fight, BOSS_TILES *const tiles)
{
    const BOSS_STATE *const state = &fight->state;
    if (state->phase <= 1) {
        if (state->phase_frame <= 2) {
            *tiles = BOSS_TILES_ALL;
        } else {
            Background_Invalidate(state->previous, 64, 64);
            if (fight->elly.scythe_flag != 0) {
                Background_Invalidate(fight->elly.previous, 64, 64);
            }
            *tiles = BOSS_TILES_INVALIDATE;
        }
    } else if (state->phase == 2) {
        Boss_DrawBackdrop(32, 16, 0);
        MUST(Boss_DrawEntrance(state->phase_frame >> 1));
    } else if (state->phase < 254) {
        Boss_DrawBackdrop(32, 16, 0);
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
    const BOSS_ELLY *const elly = &fight->elly;
    if (state->phase <= 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, Math16_ToPixel(state->current.x),
            Math16_Wrap(Math16_ToPixel(state->current.y) - 16),
            state->phase == 254 //
                ? BOSS_PATTERN_LARGE
                : state->phase < 254 && state->damage != 0
                    ? BOSS_PATTERN_WHITE
                    : BOSS_PATTERN_NORMAL));
    }
    if (elly->scythe_flag == 1 && elly->current.x >= 0 && elly->current.x < 6144
        && elly->current.y >= 0 && elly->current.y < 5888) {
        MUST(Boss_DrawPattern(
            patterns, 142 + frame % 8 / 2, Math16_ToPixel(elly->current.x),
            Math16_Wrap(Math16_ToPixel(elly->current.y) - 16),
            BOSS_PATTERN_NORMAL));
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

static void M_FillBackdrop(const uint8_t color)
{
    Draw_BoxFill(&m_Screen, 32, 128, 415, 383, color);
}

const BOSS_OPPONENT g_BossElly = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_background = M_DrawBackground,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
