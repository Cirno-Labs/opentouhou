#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/laser_pool.h"
#include "th04/player.h"
#include "th04/shot_pool.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

typedef enum {
    ATTACK_RING,
    ATTACK_SPREAD_PAIR,
    ATTACK_BOUNCE,
    ATTACK_TURN_GATHER,
    ATTACK_CYCLE,
    ATTACK_AIMED_SPREAD,
    ATTACK_MIRROR_SPREAD,
    ATTACK_COLUMNS,
    ATTACK_RANDOM_RING,
    ATTACK_DUAL_CLUSTERS,
    ATTACK_CLOUD_RING,
    ATTACK_BLUE_RING,
} ATTACK;

static void M_Advance(BOSS_STATE *const state)
{
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
}

static void M_FinishAttack(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->mode = 255;
}

static void M_Tune(BULLET_TEMPLATE *const value)
{
    BulletPool_SetTemplate(value);
    BulletPool_TuneTemplate();
    *value = g_BulletPool->template;
}

static RESULT M_Fire(
    BULLET_TEMPLATE *const value, const BOSS_INPUT *const input,
    const bool special, const bool fixed, bool *const player_hit)
{
    BulletPool_SetTemplate(value);
    MUST(BulletPool_Add(input->player, special, fixed, player_hit));
    *value = g_BulletPool->template;
    return OK;
}

static void M_GatherIntro(const BOSS_STATE *const state)
{
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    switch (state->phase_frame) {
    case 48:
        gather.radius = 5120;
        gather.center.x = Math16_Wrap(state->current.x - 208);
        gather.center.y = Math16_Wrap(state->current.y - 768);
        gather.ring_points = 16;
        gather.color = 15;
        break;
    case 50:
        gather.color = 9;
        break;
    case 52:
        break;
    case 64:
        EffectPool_AddCircle(gather.center, false);
        EffectPool_SetCircleColor(15);
        return;
    default:
        return;
    }
    gather.angle_delta = 254;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherOnly();
    gather.angle_delta = 2;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherOnly();
}

static uint8_t M_Transition(BOSS_STATE *const state, const uint16_t frame)
{
    M_GatherIntro(state);
    if (state->phase_frame < 8) {
        return 0;
    }
    if (state->phase_frame == 8) {
        state->sprite = 130;
        return 0;
    }
    if (state->sprite < 32) {
        return 0;
    }
    if (state->phase_frame < 80) {
        if (state->phase_frame == 32) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        state->sprite = frame % 2 != 0 ? 134 : 130;
        return 1;
    }
    if (state->phase_frame == 80) {
        state->sprite = 132;
        return 2;
    }
    if (state->phase_frame < 144) {
        return 3;
    }
    state->sprite = 132;
    return 4;
}

static bool M_Wave(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_GENGETSU *const gengetsu = &fight->gengetsu;
    if (state->phase_frame == 1) {
        state->velocity.x =
            Math16_Wrap(gengetsu->wave_target - state->current.x) / 64;
    }
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    gengetsu->wave_amplitude += state->phase_frame <= 32 ? 2 : -2;
    if (state->phase_frame != 64) {
        return false;
    }
    gengetsu->wave_amplitude = 0;
    return true;
}

static bool M_Bounce(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_GENGETSU *const gengetsu = &fight->gengetsu;
    if (state->phase_frame == 1) {
        state->velocity.x = state->current.x < 3072 ? 32 : -32;
    }
    if ((state->velocity.x < 0 && state->current.x >= 3088)
        || (state->velocity.x > 0 && state->current.x <= 3072)) {
        state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    }
    gengetsu->wave_amplitude += state->phase_frame <= 64 ? 1 : -1;
    if (state->phase_frame != 128) {
        return false;
    }
    state->current.x = 3072;
    gengetsu->wave_amplitude = 0;
    return true;
}

static bool M_Hit(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    if (fight->gengetsu.wave_amplitude == 0
        && (fight->bomb_invincibility != 0 || fight->state.sprite != 0)) {
        if (fight->bomb_invincibility == 0) {
            return Boss_Hit(fight, input);
        }
        if (ShotPool_Hit(
                fight->state.current, (MATH16_VECTOR) { 768, 768 }, true,
                input->bombing, input->frame)
            != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
        }
    }
    M_Advance(&fight->state);
    return false;
}

static RESULT M_ContinuousAttack(
    BOSS_FIGHT *const fight, const ATTACK attack, BULLET_TEMPLATE *const value,
    const BOSS_INPUT *const input, bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    if (attack == ATTACK_BLUE_RING) {
        if (input->frame % 8 == 0) {
            value->group = BULLET_RING;
            value->count = 32;
            value->pattern = 76;
            value->spawn_type = BULLET_SPRITE;
            value->angle = (uint8_t)Random_RingU16();
            value->speed = 112;
            MUST(M_Fire(value, input, false, false, player_hit));
        }
        return OK;
    }
    if (attack == ATTACK_RANDOM_RING) {
        state->sprite = 128;
        if (input->frame % 8 == 0) {
            value->angle = (uint8_t)Random_RingU16();
            value->origin.x = Math16_Wrap(
                Random_RingU16() % 1024 + Math16_Wrap(state->current.x - 512));
            value->origin.y = Math16_Wrap(
                Random_RingU16() % 512 + Math16_Wrap(state->current.y - 416));
            value->group = BULLET_RING;
            value->count = 16;
            value->spawn_type = BULLET_SPRITE;
            value->pattern = 76;
            value->speed = (uint8_t)((Random_RingU16() & 63) + 16);
            MUST(M_Fire(value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        return OK;
    }
    if (attack == ATTACK_CLOUD_RING) {
        state->sprite = input->frame % 2 != 0 ? 134 : 130;
        if (input->frame % 4 == 0) {
            value->spawn_type = (uint8_t)(Random_RingU16() & 1);
            value->origin.x = Math16_Wrap(
                Random_RingU16() % 1024 + Math16_Wrap(state->current.x - 512));
            value->origin.y = Math16_Wrap(
                Random_RingU16() % 512 + Math16_Wrap(state->current.y - 416));
            value->group = BULLET_RING;
            value->count = 32;
            value->angle = (uint8_t)Random_RingU16();
            value->speed = 100;
            MUST(M_Fire(value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
        return OK;
    }
    if (input->frame % 4 != 0) {
        state->sprite = 130;
        return OK;
    }
    state->sprite = 134;
    value->group = BULLET_SPREAD;
    value->delta = 9;
    value->count = 8;
    value->speed = 56;
    value->angle = (uint8_t)(input->frame * 2);
    if (input->frame % 512 >= 256) {
        value->angle = (uint8_t)-value->angle;
    }
    MUST(M_Fire(value, input, false, false, player_hit));
    value->angle += 128;
    MUST(M_Fire(value, input, false, false, player_hit));
    value->speed = 32;
    value->spawn_type = BULLET_CLOUD_BACKWARDS;
    value->delta = 1;
    value->count = 3;
    value->pattern = 57;
    value->origin.y = Math16_Wrap(
        Random_RingU16() % 512 + Math16_Wrap(state->current.y - 416));
    value->origin.x = Math16_Wrap(state->current.x + fight->extra[15] * 16);
    value->angle = fight->extra[14];
    MUST(M_Fire(value, input, false, false, player_hit));
    value->origin.x = Math16_Wrap(state->current.x - fight->extra[15] * 16);
    value->angle = (uint8_t)-fight->extra[14];
    MUST(M_Fire(value, input, false, false, player_hit));
    fight->extra[15] += 16;
    if (fight->extra[15] > 176) {
        fight->extra[15] = 16;
    }
    fight->extra[14] += 11;
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    return OK;
}

static RESULT M_Attack(
    BOSS_FIGHT *const fight, const ATTACK attack, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (attack >= ATTACK_RANDOM_RING) {
        return M_ContinuousAttack(fight, attack, &value, input, player_hit);
    }
    if (attack == ATTACK_COLUMNS && state->phase_frame == 1) {
        const bool randomized = (Random_RingU16() & 1) != 0;
        for (size_t i = 0; i < 16; i++) {
            fight->columns[i].position.x = Math16_Wrap(
                i * 384 + (randomized ? Random_RingU16() % 192 + 96 : 192));
            fight->columns[i].position.y = 0;
        }
    }
    const uint8_t step = M_Transition(state, input->frame);
    switch (attack) {
    case ATTACK_RING:
        if (step == 2) {
            value.spawn_type = BULLET_CLOUD_BACKWARDS;
            value.pattern = 62;
            value.speed = 70;
            value.group = BULLET_RING;
            value.count = 90;
            value.angle = (uint8_t)Random_RingU16();
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_SPREAD_PAIR:
        if (step == 2) {
            value.group = BULLET_SPREAD;
            value.delta = 8;
            MUST(Math16_AngleAbs16(
                Math16_Wrap(input->player.y - value.origin.y),
                Math16_Wrap(input->player.x - value.origin.x),
                &fight->extra[15]));
            fight->extra[15] -= 64;
        } else if (step == 3 && input->frame % 2 == 0) {
            value.speed = (uint8_t)((Random_RingU16() & 63) + 8);
            value.count = (uint8_t)((Random_RingU16() & 3) + 5);
            value.angle = fight->extra[15];
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.angle = (uint8_t)(128 - fight->extra[15]);
            MUST(M_Fire(&value, input, false, false, player_hit));
            fight->extra[15] += 7;
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_BOUNCE:
        if (step == 2) {
            value.special_motion = BULLET_BOUNCE_XY;
            BulletPool_SetSpecialControl(4);
        } else if (step == 3 && input->frame % 2 != 0) {
            value.group = BULLET_SINGLE;
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 59;
            value.speed = (uint8_t)((Random_RingU16() & 63) + 42);
            value.origin.x =
                Math16_Wrap(state->current.x - 512 + Random_RingU16() % 1024);
            value.origin.y =
                Math16_Wrap(state->current.y - 512 + Random_RingU16() % 512);
            value.angle = 224;
            MUST(M_Fire(&value, input, true, false, player_hit));
            value.speed = (uint8_t)((Random_RingU16() & 63) + 42);
            value.angle = 160;
            MUST(M_Fire(&value, input, true, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            if (input->frame % 16 == 1) {
                value.pattern = 76;
                value.group = BULLET_RING_AIMED;
                value.count = 32;
                value.speed = 80;
                MUST(M_Fire(&value, input, false, false, player_hit));
            }
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_TURN_GATHER:
        if (step == 2) {
            BulletPool_SetSpecialControl(1);
        } else if (step == 4) {
            M_FinishAttack(state);
        } else if (step == 3) {
            if (input->frame % 2 != 0) {
                value.special_motion = BULLET_TURN;
                value.group = BULLET_SINGLE;
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 58;
                value.speed = (uint8_t)((Random_RingU16() & 63) + 16);
                value.origin.x = Math16_Wrap(
                    state->current.x - 512 + Random_RingU16() % 1024);
                value.origin.y = Math16_Wrap(
                    state->current.y - 416 + Random_RingU16() % 512);
                value.speed = (uint8_t)((Random_RingU16() & 63) + 16);
                value.angle = 128;
                BulletPool_SetSpecialAngle(192);
                MUST(M_Fire(&value, input, true, false, player_hit));
                value.angle = 0;
                BulletPool_SetSpecialAngle(64);
                MUST(M_Fire(&value, input, true, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
            if (input->frame % 4 == 0) {
                GATHER_TEMPLATE gather = g_BulletPool->gather_template;
                gather.ring_points = 8;
                gather.radius = 1024;
                gather.color = 14;
                value.spawn_type = BULLET_PELLET;
                gather.center.y = value.origin.y;
                gather.center.x = Math16_Wrap(Random_RingU16() % 5120 + 512);
                value.group = BULLET_RING_AIMED;
                value.count = 16;
                value.speed = 64;
                BulletPool_SetGatherTemplate(&gather);
                BulletPool_SetTemplate(&value);
                BulletPool_AddGather();
            }
        }
        break;
    case ATTACK_CYCLE:
        if (step == 0) {
            value.pattern = 62;
            value.group = BULLET_SPREAD_AIMED;
            value.special_motion = BULLET_MOTION_NONE;
            value.delta = 16;
            value.angle = 0;
            value.count = 2;
        } else if (step == 1 && (state->phase_frame & 15) == 8) {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed = 16;
            for (size_t i = 0; i < 4; i++) {
                MUST(M_Fire(&value, input, true, true, player_hit));
                value.speed += 20;
            }
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            value.count += 2;
            value.delta -= 2;
        } else if (step == 2) {
            value.group = BULLET_STACK_AIMED;
            value.count = 8;
            value.delta = 10;
            value.speed = 32;
            value.pattern = 57;
            value.angle = 0;
        } else if (step == 3 && (state->phase_frame & 3) == 0) {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_AIMED_SPREAD:
        if (step == 2) {
            value.speed = 80;
            value.group = BULLET_SPREAD;
            value.count = 1;
            value.delta = 6;
            MUST(Math16_AngleAbs16(
                Math16_Wrap(input->player.y - value.origin.y),
                Math16_Wrap(input->player.x - value.origin.x), &value.angle));
        } else if (step == 3 && input->frame % 4 == 0) {
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.count++;
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_MIRROR_SPREAD:
        if (step == 2) {
            value.pattern = 76;
            value.group = BULLET_SPREAD;
            value.count = 5;
            value.delta = 11;
            value.angle = 0;
            value.speed = 90;
        } else if (step == 3 && input->frame % 2 == 0) {
            value.spawn_type = BULLET_SPRITE;
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.angle = (uint8_t)(128 - value.angle);
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.angle = (uint8_t)(120 - value.angle);
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_COLUMNS:
        if (step == 1) {
            value.spawn_type = BULLET_SPRITE;
            value.group = BULLET_SPREAD;
            value.count = 5;
            value.delta = 24;
            value.angle = 192;
            value.pattern = 52;
            value.speed = 127;
            M_Tune(&value);
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            MUST(Math16_AngleAbs16(
                Math16_Wrap(input->player.y - value.origin.y),
                Math16_Wrap(input->player.x - value.origin.x),
                &fight->extra[15]));
            fight->extra[15] -= 48;
        } else if (step == 2) {
            const LASER_TEMPLATE laser = {
                .origin = { value.origin.x, state->current.y },
                .color = 8,
                .maximum_radius = 64,
                .radius_speed = 6,
                .line_frames = 32,
                .static_frames = 48,
            };
            LaserPool_SetTemplate(&laser);
            LaserPool_Add();
        } else if (step == 3 && input->frame % 4 == 0) {
            if (input->frame % 8 == 0) {
                value.spawn_type = BULLET_PELLET;
                value.angle = fight->extra[15];
                value.group = BULLET_STACK;
                value.count = 12;
                value.speed = 32;
                value.delta = 8;
                fight->extra[15] += 12;
                MUST(M_Fire(&value, input, false, false, player_hit));
            }
            value.speed = 128;
            value.angle = 64;
            value.pattern = 52;
            value.spawn_type = BULLET_SPRITE;
            value.origin.y = 0;
            value.group = BULLET_SINGLE;
            for (size_t i = 0; i < 16; i++) {
                value.origin.x = fight->columns[i].position.x;
                MUST(M_Fire(&value, input, false, true, player_hit));
            }
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        } else if (step == 4) {
            M_FinishAttack(state);
        }
        break;
    default:
        break;
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    if (input->bombing) {
        fight->bomb_invincibility = 32;
    }
    if (fight->bomb_invincibility != 0) {
        fight->bomb_invincibility--;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin.x = Math16_Wrap(state->current.x - 208);
    value.origin.y = Math16_Wrap(state->current.y - 768);
    value.spawn_type = BULLET_PELLET;
    BulletPool_SetTemplate(&value);
    switch (state->phase) {
    case 0:
        M_Hit(fight, input);
        state->hp = 18700;
        if (state->phase_frame > 128) {
            state->end_hp = 14700;
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            Background_SetMaskColor(15);
            Boss_SetBombingBackground(BOSS_BACKGROUND_EXTRA);
        }
        break;
    case 1:
        M_Hit(fight, input);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->mode = 0;
            state->phase_state = 0;
            state->phase_frame = 0;
            state->velocity.x = 0;
        }
        break;
    case 2:
    case 3:
    case 4:
    case 5: {
        const uint8_t phase = state->phase;
        if (state->mode == 0) {
            const ATTACK attack = phase == 2 //
                ? ATTACK_RING
                : phase == 3 //
                    ? ATTACK_BOUNCE
                    : phase == 4 //
                        ? ATTACK_CYCLE
                        : ATTACK_MIRROR_SPREAD;
            MUST(M_Attack(fight, attack, input, player_hit));
        } else if (state->mode == 1) {
            const ATTACK attack = phase == 2 //
                ? ATTACK_SPREAD_PAIR
                : phase == 3 //
                    ? ATTACK_TURN_GATHER
                    : phase == 4 //
                        ? ATTACK_AIMED_SPREAD
                        : ATTACK_COLUMNS;
            MUST(M_Attack(fight, attack, input, player_hit));
        } else if (state->mode == 255) {
            if (state->phase_frame == 1) {
                fight->gengetsu.wave_target = (state->phase_state & 1) != 0
                    ? MIN(MAX(input->player.x, 512), 5632)
                    : Math16_Wrap(Random_RingU16() % 4096 + 1024);
            }
            if (M_Wave(fight)) {
                if (phase == 2) {
                    state->phase_state++;
                }
                state->mode = state->phase_state & 1;
                if (phase != 2) {
                    state->phase_state++;
                }
                state->phase_frame = 0;
            }
        }
        if (state->phase_state >= 18 && state->mode != 255) {
            MUST(M_Attack(fight, ATTACK_BLUE_RING, input, player_hit));
        }
        if (state->phase_state < 22) {
            if (!M_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 100);
        }
        Boss_NextPhase(
            fight,
            phase == 2 ? BOSS_EXPLOSION_CIRCLE : BOSS_EXPLOSION_HORIZONTAL,
            phase == 2 //
                ? 12700
                : phase == 3 //
                    ? 8900
                    : phase == 4 //
                        ? 5500
                        : 3000);
        state->mode = 255;
        fight->gengetsu.wave_target = 3072;
        break;
    }
    case 6:
        M_Hit(fight, input);
        if (M_Bounce(fight)) {
            state->phase++;
            state->phase_frame = 32;
        }
        break;
    case 7:
        MUST(M_Attack(fight, ATTACK_RANDOM_RING, input, player_hit));
        if (state->phase_frame < 1500) {
            if (!M_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 100);
        }
        Boss_NextPhase(fight, BOSS_EXPLOSION_VERTICAL, 0);
        state->mode = 255;
        fight->gengetsu.wave_target = 3072;
        fight->extra[15] = 16;
        break;
    case 8:
        MUST(M_Attack(
            fight,
            state->phase_frame <= 3000 //
                ? ATTACK_DUAL_CLUSTERS
                : ATTACK_CLOUD_RING,
            input, player_hit));
        if (!M_Hit(fight, input) && state->phase_frame < 5000) {
            break;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
        state->phase++;
        state->phase_state = state->phase_frame < 5000;
        state->phase_frame = 0;
        state->mode = 0;
        Palette_SetToneQuiet(100);
        out->palette_changed = true;
        break;
    case 9:
        M_Advance(state);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 200);
            }
            state->sprite = 4;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            out->palette_changed = true;
            Player_SetInvincibility(255);
        }
        break;
    default:
        Boss_UpdateDefeat(fight, input, homing, slowdown, out);
        return OK;
    }
    if (fight->gengetsu.wave_amplitude == 0) {
        *homing = state->current;
    }
    *player_hit |= LaserPool_Update(input->player);
    Hud_UpdateHp(state->hp, 18700);
    return OK;
}

static RESULT M_DrawWave(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const uint8_t amplitude,
    const uint8_t phase)
{
    FAIL_IF(pattern >= 256, "Unowned Gengetsu wave pattern %u", pattern);
    const BFNT_PATTERN_IMAGE image = patterns[pattern];
    FAIL_IF(
        image.bank == nullptr || image.bank->bytes == nullptr
            || image.image >= image.bank->count,
        "Unregistered Gengetsu wave pattern %u", pattern);
    FAIL_IF(
        image.bank->width < 16 || image.bank->width > 2032
            || image.bank->width % 16 != 0 || image.bank->height == 0
            || image.bank->height > 96,
        "Invalid Gengetsu wave pattern geometry");
    return Draw_PackedWave(
        image.bank, image.image, left, top, Math16_Wrap(80 - amplitude),
        (int8_t)amplitude, phase);
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t x = Math16_ToPixel(state->current.x);
    const int16_t left = Math16_Wrap(x - 16);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 32);
    if (state->sprite != 0) {
        if (state->phase < 254) {
            if (fight->gengetsu.wave_amplitude != 0) {
                MUST(M_DrawWave(
                    patterns, state->sprite, left, top,
                    fight->gengetsu.wave_amplitude, state->angle));
                MUST(M_DrawWave(
                    patterns, (uint16_t)(state->sprite + 1),
                    Math16_Wrap(left + 48), top, fight->gengetsu.wave_amplitude,
                    state->angle));
                state->angle += 4;
            } else {
                BOSS_PATTERN kind = BOSS_PATTERN_NORMAL;
                if (state->damage != 0) {
                    fight->gengetsu.flash++;
                    if (fight->gengetsu.flash % 2 == 0) {
                        kind = BOSS_PATTERN_WHITE;
                    }
                }
                MUST(
                    Boss_DrawPattern(patterns, state->sprite, left, top, kind));
                MUST(Boss_DrawPattern(
                    patterns, (uint16_t)(state->sprite + 1),
                    Math16_Wrap(left + 48), top, kind));
                if (state->damage != 0) {
                    state->damage = 0;
                } else if (
                    fight->bomb_invincibility >= 32
                    || fight->bomb_invincibility % 2 != 0) {
                    MUST(Boss_DrawPattern(
                        patterns, 136, Math16_Wrap(x - 15), top,
                        BOSS_PATTERN_NORMAL));
                    MUST(Boss_DrawPattern(
                        patterns, 137, Math16_Wrap(x + 33), top,
                        BOSS_PATTERN_NORMAL));
                }
            }
        } else if (state->phase == 254) {
            MUST(Boss_DrawPattern(
                patterns, state->sprite, left, top, BOSS_PATTERN_ZOOM));
        }
    }
    MUST(Boss_DrawExplosions(patterns, palette_changed));
    LaserPool_Draw();
    if (state->phase == 5 && state->mode == 1 && state->phase_frame >= 32
        && state->phase_frame < 96) {
        const CLIP clip = { 32, 16, 415, 383 };
        const uint8_t color = frame % 2 != 0 ? 9 : 15;
        for (size_t i = 0; i < 16; i++) {
            const int16_t column =
                Math16_Wrap(fight->columns[i].position.x / 16 + 32);
            Draw_Line(
                &clip, (MATH16_VECTOR) { column, 16 },
                (MATH16_VECTOR) { column, 383 }, color);
        }
    }
    return OK;
}

const BOSS_OPPONENT g_BossGengetsu = {
    .update = M_Update,
    .draw_foreground = M_DrawForeground,
};
