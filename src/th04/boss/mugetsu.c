#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/midboss.h"
#include "th04/player.h"
#include "th04/shot_pool.h"
#include "th04/stage.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

typedef enum {
    ATTACK_ACCELERATING_RING,
    ATTACK_CROSS_TURNS,
    ATTACK_CLOUD_RING,
    ATTACK_RANDOM_TURNS,
    ATTACK_RANDOM_RINGS,
    ATTACK_FINAL_RINGS,
    ATTACK_SATURATION,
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

static void M_GatherIntro(const BOSS_FIGHT *const fight)
{
    const int16_t frame =
        Math16_Wrap(fight->state.phase_frame + fight->mugetsu.gather_offset);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    switch (frame) {
    case 32:
        gather.radius = 5120;
        gather.center.x = fight->mugetsu.anchor.x;
        gather.center.y = Math16_Wrap(fight->mugetsu.anchor.y - 160);
        gather.ring_points = 16;
        gather.color = 14;
        break;
    case 34:
        gather.color = 7;
        break;
    case 36:
        break;
    case 48:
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

static uint8_t M_Transition(BOSS_FIGHT *const fight, const uint16_t frame)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MUGETSU *const mugetsu = &fight->mugetsu;
    mugetsu->gather_offset = mugetsu->transition == BOSS_MUGETSU_FIRST //
        ? 16
        : mugetsu->transition == BOSS_MUGETSU_TELEPORT //
            ? 0
            : -80;
    M_GatherIntro(fight);
    if (mugetsu->transition == BOSS_MUGETSU_FIRST) {
        if (state->phase_frame < 16) {
            return 0;
        }
        if (state->phase_frame == 16) {
            state->sprite = 129;
            return 0;
        }
        if (state->sprite < 24) {
            return 0;
        }
        if (state->phase_frame < 48) {
            if (state->phase_frame == 24) {
                Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            }
            state->sprite = frame % 2 != 0 ? 130 : 129;
            return 0;
        }
        if (state->phase_frame == 48) {
            state->sprite = 128;
            return 1;
        }
        return state->phase_frame < 128 ? 2 : 3;
    }
    switch (state->phase_frame) {
    case 34:
        state->sprite = 0;
        state->current = mugetsu->anchor;
        break;
    case 32:
    case 38:
        state->sprite = 135;
        break;
    case 30:
    case 40:
        state->sprite = 134;
        break;
    case 28:
    case 42:
        state->sprite = 133;
        break;
    case 26:
    case 44:
        state->sprite = 132;
        break;
    case 24:
    case 46:
        state->sprite = 131;
        break;
    case 16:
    case 48:
        state->sprite = 129;
        break;
    default:
        break;
    }
    if (state->phase_frame < 48) {
        return 0;
    }
    const int16_t limit =
        mugetsu->transition == BOSS_MUGETSU_TELEPORT ? 64 : 128;
    const int16_t end =
        mugetsu->transition == BOSS_MUGETSU_TELEPORT ? 144 : 192;
    if (state->phase_frame < limit) {
        if (mugetsu->transition == BOSS_MUGETSU_LONG_TELEPORT
            && state->phase_frame == 48) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        state->sprite = frame % 2 != 0 ? 130 : 129;
        return 0;
    }
    if (state->phase_frame == limit) {
        state->sprite = 128;
        return 1;
    }
    return state->phase_frame < end ? 2 : 3;
}

static bool M_Hit(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    if (fight->bomb_invincibility != 0) {
        if (ShotPool_Hit(
                fight->state.current, (MATH16_VECTOR) { 768, 768 }, true,
                input->bombing, input->frame)
            != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
        }
    } else if (fight->state.sprite != 0 && fight->state.sprite <= 130) {
        return Boss_Hit(fight, input);
    }
    M_Advance(&fight->state);
    return false;
}

static RESULT M_Attack(
    BOSS_FIGHT *const fight, const ATTACK attack, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (attack == ATTACK_FINAL_RINGS) {
        if (input->frame % 8 == 0) {
            value.angle = state->angle;
            value.group = BULLET_RING;
            value.count = 16;
            value.speed = (uint8_t)(state->phase_frame / 256 + 32);
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.pattern = 76;
            value.spawn_type = BULLET_SPRITE;
            value.angle = (uint8_t)(-value.angle * 2);
            value.count = 4;
            value.speed += 16;
            MUST(M_Fire(&value, input, false, false, player_hit));
            state->angle += state->phase_frame % 1024 < 512 ? 3 : -3;
        }
        return OK;
    }
    if (attack == ATTACK_SATURATION) {
        if (input->frame % 8 == 0) {
            value.group = BULLET_RING;
            value.count = 32;
            value.pattern = 76;
            value.spawn_type = BULLET_SPRITE;
            value.angle = (uint8_t)Random_RingU16();
            value.speed = 112;
            MUST(M_Fire(&value, input, false, false, player_hit));
        }
        return OK;
    }
    const uint8_t step = M_Transition(fight, input->frame);
    switch (attack) {
    case ATTACK_ACCELERATING_RING:
        if (step == 1) {
            value.group = BULLET_RING;
            value.count = 8;
            value.speed = 32;
            value.angle = (uint8_t)Random_RingU16();
            fight->extra[15] = (uint8_t)(Random_RingU16() & 1);
        } else if (step == 2 && input->frame % 4 == 0) {
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.speed += 3;
            value.angle += fight->extra[15] != 0 ? 4 : -4;
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        } else if (step == 3) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_CROSS_TURNS:
        if (step == 1) {
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 59;
            value.angle = 0;
            value.group = BULLET_RING;
            value.count = 32;
            value.special_motion = BULLET_TURN;
            value.speed = 40;
            BulletPool_SetSpecialControl(2);
            BulletPool_SetSpecialAngle(224);
            M_Tune(&value);
            MUST(M_Fire(&value, input, true, true, player_hit));
            BulletPool_SetSpecialAngle(32);
            MUST(M_Fire(&value, input, true, true, player_hit));
            MUST(Math16_AngleAbs16(
                Math16_Wrap(input->player.y - state->current.y),
                Math16_Wrap(input->player.x - state->current.x), &value.angle));
            value.delta = 66;
        } else if (step == 2) {
            const uint8_t mod = (uint16_t)state->phase_frame & 7;
            if (mod == 0) {
                value.delta -= 8;
            }
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 76;
            value.speed = (uint8_t)(mod * 12 + 32);
            value.group = BULLET_SPREAD;
            value.count = 2;
            MUST(M_Fire(&value, input, false, false, player_hit));
            if (input->frame % 4 == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (step == 3) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_CLOUD_RING:
        if (step == 1) {
            value.spawn_type = BULLET_CLOUD_BACKWARDS;
            value.pattern = 57;
            value.group = BULLET_RING;
            value.count = 40;
            value.speed = 16;
            value.angle = (uint8_t)Random_RingU16();
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        } else if (step == 2) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_RANDOM_TURNS:
        if (step == 1) {
            value.special_motion = BULLET_TURN;
            value.group = BULLET_SINGLE;
            BulletPool_SetSpecialControl(1);
        } else if (step == 2 && input->frame % 2 != 0) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 58;
            value.speed = (uint8_t)((Random_RingU16() & 63) + 16);
            value.origin.x =
                Math16_Wrap(state->current.x - 512 + Random_RingU16() % 1024);
            value.origin.y =
                Math16_Wrap(state->current.y - 416 + Random_RingU16() % 512);
            value.angle = 0;
            BulletPool_SetSpecialAngle(64);
            MUST(M_Fire(&value, input, true, false, player_hit));
            value.speed = (uint8_t)((Random_RingU16() & 63) + 16);
            value.angle = 128;
            BulletPool_SetSpecialAngle(192);
            MUST(M_Fire(&value, input, true, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        } else if (step == 3) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_RANDOM_RINGS:
        if (step == 1) {
            value.group = BULLET_RING;
            value.count = 32;
            M_Tune(&value);
        } else if (step == 2 && input->frame % 8 == 0) {
            value.spawn_type = (uint8_t)(Random_RingU16() & 1);
            value.pattern = 57;
            value.speed = (uint8_t)((Random_RingU16() & 63) + 16);
            value.origin.x =
                Math16_Wrap(state->current.x - 512 + Random_RingU16() % 1024);
            value.origin.y =
                Math16_Wrap(state->current.y - 416 + Random_RingU16() % 512);
            value.angle = (uint8_t)Random_RingU16();
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        } else if (step == 3) {
            M_FinishAttack(state);
        }
        break;
    default:
        break;
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static RESULT M_SelectAttack(BOSS_FIGHT *const fight)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MUGETSU *const mugetsu = &fight->mugetsu;
    if ((Random_RingU16() & 3) == 0) {
        mugetsu->transition = BOSS_MUGETSU_FIRST;
    } else {
        mugetsu->transition = BOSS_MUGETSU_TELEPORT;
        const uint8_t cursor = g_Random->cursor;
        while (true) {
            const uint8_t mode = (uint8_t)(Random_RingU16() % 5);
            if (mode != state->phase_state) {
                state->phase_state = mode;
                mugetsu->anchor.x = Math16_Wrap(mode * 1024 + 1024);
                mugetsu->anchor.y = state->current.y;
                break;
            }
            FAIL_IF(
                g_Random->cursor == cursor,
                "Mugetsu mode selection repeats the random ring");
        }
    }
    state->phase_frame = 0;
    mugetsu->cycle++;
    state->mode = mugetsu->cycle & 7;
    return OK;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1280 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 384, 768 };
    fight->extra[0] = 0;
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_MUGETSU *const mugetsu = &fight->mugetsu;
    if (input->bombing) {
        fight->bomb_invincibility = 32;
    }
    if (fight->bomb_invincibility != 0) {
        fight->bomb_invincibility--;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin.x = state->current.x;
    value.origin.y = Math16_Wrap(state->current.y - 160);
    value.spawn_type = BULLET_PELLET;
    BulletPool_SetTemplate(&value);
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            Stage_Stop();
            Midboss_ClearStartFrame();
            mugetsu->transition = BOSS_MUGETSU_FIRST;
            fight->bomb_invincibility = 0;
            state->hp = 9400;
            state->end_hp = 3700;
            mugetsu->anchor = state->current;
        }
        M_Hit(fight, input);
        if (state->phase_frame > 128) {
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
            state->phase_state = 2;
            state->phase_frame = 0;
            state->velocity.x = 0;
            mugetsu->cycle = 0;
        }
        break;
    case 2:
        switch (state->mode) {
        case 0:
        case 6:
            MUST(M_Attack(fight, ATTACK_ACCELERATING_RING, input, player_hit));
            break;
        case 3:
            MUST(M_Attack(fight, ATTACK_RANDOM_TURNS, input, player_hit));
            break;
        case 1:
        case 4:
        case 5:
            MUST(M_Attack(fight, ATTACK_CLOUD_RING, input, player_hit));
            break;
        case 2:
        case 7:
            MUST(M_Attack(fight, ATTACK_CROSS_TURNS, input, player_hit));
            break;
        case 255:
            if (state->phase_frame > 16) {
                MUST(M_SelectAttack(fight));
            }
            break;
        default:
            break;
        }
        if (mugetsu->cycle >= 32 && state->mode != 255
            && state->phase_frame > 24) {
            MUST(M_Attack(fight, ATTACK_SATURATION, input, player_hit));
        }
        if (mugetsu->cycle < 36) {
            if (!M_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 100);
        }
        BulletPool_Clear();
        Boss_DropItems(fight);
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
        state->phase++;
        state->phase_frame = 0;
        state->mode = 0;
        state->phase_state = 0;
        state->hp = state->end_hp;
        state->end_hp = 0;
        mugetsu->cycle = 0;
        mugetsu->anchor.x = 3072;
        break;
    case 3:
        M_Hit(fight, input);
        if (state->phase_frame >= 64) {
            state->phase++;
            mugetsu->transition = BOSS_MUGETSU_LONG_TELEPORT;
            state->phase_frame = 0;
        }
        break;
    case 4:
        M_Hit(fight, input);
        MUST(M_Attack(fight, ATTACK_RANDOM_RINGS, input, player_hit));
        if (state->phase_frame == 0) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_HORIZONTAL);
            state->phase++;
            state->phase_frame = 0;
            state->sprite = 129;
        }
        break;
    case 5:
        M_Hit(fight, input);
        if (state->phase_frame >= 128) {
            state->phase++;
            state->phase_frame = 0;
        }
        break;
    case 6:
        MUST(M_Attack(fight, ATTACK_FINAL_RINGS, input, player_hit));
        if (state->phase_frame >= 3000) {
            MUST(M_Attack(fight, ATTACK_SATURATION, input, player_hit));
        }
        if (!M_Hit(fight, input) && state->phase_frame < 4000) {
            break;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
        state->phase++;
        state->phase_state = state->phase_frame < 4000;
        state->phase_frame = 0;
        state->mode = 0;
        Palette_SetToneQuiet(100);
        out->palette_changed = true;
        break;
    case 7:
        M_Advance(state);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_SW_NE);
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
    *homing = state->current;
    Hud_UpdateHp(state->hp, 9400);
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t left = Math16_ToPixel(state->current.x);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 32);
    if (state->sprite != 0) {
        if (state->phase < 254) {
            BOSS_PATTERN kind = BOSS_PATTERN_NORMAL;
            if (state->damage != 0) {
                fight->mugetsu.flash++;
                if (fight->mugetsu.flash % 2 == 0) {
                    kind = BOSS_PATTERN_WHITE;
                }
            }
            MUST(Boss_DrawPattern(patterns, state->sprite, left, top, kind));
            if (state->damage != 0) {
                state->damage = 0;
            } else if (
                fight->bomb_invincibility >= 32
                || fight->bomb_invincibility % 2 != 0) {
                MUST(Boss_DrawPattern(
                    patterns, 136, Math16_Wrap(left - 15), top,
                    BOSS_PATTERN_NORMAL));
                MUST(Boss_DrawPattern(
                    patterns, 137, Math16_Wrap(left + 33), top,
                    BOSS_PATTERN_NORMAL));
            }
        } else if (state->phase == 254) {
            MUST(Boss_DrawPattern(
                patterns, state->sprite, left, top, BOSS_PATTERN_LARGE));
        }
    }
    return Boss_DrawExplosions(patterns, palette_changed);
}

const BOSS_OPPONENT g_BossMugetsu = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_foreground = M_DrawForeground,
};
