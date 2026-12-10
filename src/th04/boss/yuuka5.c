#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/laser_pool.h"
#include "th04/midboss.h"
#include "th04/player.h"
#include "th04/stage.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static const uint8_t m_LaserRadii[] = { 144, 160, 168, 180 };

static void M_Advance(BOSS_STATE *const state)
{
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
}

static void M_ResetAttack(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->phase_state = 0;
    state->mode = 0;
}

static void M_FinishAttack(BOSS_STATE *const state)
{
    state->mode = 255;
    state->phase_frame = 0;
}

static bool M_Move(BOSS_FIGHT *const fight, const bool centered)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA5 *const yuuka = &fight->yuuka5;
    if (yuuka->move_state == 0) {
        yuuka->move_state = 1;
        state->damage = 0;
        state->current.y = Math16_Wrap(state->current.y + 256);
    }
    if (yuuka->move_state == 1) {
        if (state->phase_frame < 32) {
            return false;
        }
        state->phase_frame = 0;
        yuuka->move_state = 2;
        const int16_t x = centered ? 3072 : Random_RingU16() % 4096 + 1024;
        const int16_t y = centered ? 1280 : Random_RingU16() % 1024 + 1024;
        state->velocity.x = Math16_Wrap(x - state->current.x) / 64;
        state->velocity.y = Math16_Wrap(y - state->current.y) / 64;
        return false;
    }
    if (yuuka->move_state == 2) {
        state->previous = state->current;
        state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
        state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
        if (state->phase_frame >= 64) {
            state->phase_frame = 0;
            yuuka->move_state = 3;
        }
        return false;
    }
    if (yuuka->move_state == 3 && state->phase_frame >= 8) {
        state->phase_frame = 0;
        yuuka->move_state = 0;
        state->mode = 254;
        state->current.y = Math16_Wrap(state->current.y - 256);
        return true;
    }
    return false;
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

static RESULT M_Sweep(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA5 *const yuuka = &fight->yuuka5;
    BULLET_TEMPLATE value = g_BulletPool->template;
    switch (state->phase_frame) {
    case 1:
        yuuka->sweep_x = Math16_Wrap(state->current.x - 512);
        value.spawn_type = BULLET_SPRITE;
        value.pattern = 59;
        value.group = BULLET_SPREAD;
        value.count = 11;
        value.delta = 5;
        value.speed = 40;
        M_Tune(&value);
        break;
    case 15:
        value.angle = 0;
        break;
    case 31:
    case 63:
    case 95:
    case 127:
        yuuka->sweep_x = Math16_Wrap(yuuka->sweep_x + 1024);
        value.angle = (uint8_t)(128 - (state->phase_frame - 31) / 2);
        break;
    case 47:
    case 79:
    case 111:
        yuuka->sweep_x = Math16_Wrap(yuuka->sweep_x - 1024);
        value.angle = (uint8_t)(16 + (state->phase_frame - 47) / 2);
        break;
    case 140:
        M_FinishAttack(state);
        break;
    }
    BulletPool_SetTemplate(&value);
    if (state->phase_frame % 16 == 15) {
        value.origin = (MATH16_VECTOR) { yuuka->sweep_x, state->current.y };
        MUST(M_Fire(&value, input, false, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return OK;
}

static RESULT M_Clouds(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA5 *const yuuka = &fight->yuuka5;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->phase_frame == 1) {
        value.angle = 0;
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.pattern = 76;
        value.group = BULLET_RING;
        value.count = input->rank + 1;
        value.speed = 64;
        BulletPool_SetTemplate(&value);
        yuuka->cloud_step = 1;
        yuuka->cloud_accumulator = 0;
    } else if (
        state->phase_frame < 128
        || (state->phase_frame > 128 && state->phase_frame < 256)) {
        if (yuuka->cloud_accumulator >= 16) {
            value.angle += state->phase_frame < 128 ? 7 : -7;
            MUST(M_Fire(&value, input, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            yuuka->cloud_step++;
            yuuka->cloud_accumulator -= 16;
        }
        yuuka->cloud_accumulator += yuuka->cloud_step;
    } else if (state->phase_frame == 128 || state->phase_frame == 256) {
        value.spawn_type = BULLET_SPRITE;
        value.pattern = 59;
        value.angle = state->phase_frame == 128 ? 128 : 0;
        value.speed = 16;
        value.special_motion = BULLET_ACCELERATE;
        BulletPool_SetTemplate(&value);
        BulletPool_SetSpecialControl(1);
        value.count = 32;
        M_Tune(&value);
        MUST(M_Fire(&value, input, true, true, player_hit));
        if (state->phase_frame == 128) {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed = 64;
            value.count = input->rank + 1;
            BulletPool_SetTemplate(&value);
            yuuka->cloud_step = 1;
            yuuka->cloud_accumulator = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            value.pattern = 76;
            BulletPool_SetTemplate(&value);
        } else {
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
    } else if (state->phase_frame == 288) {
        M_FinishAttack(state);
    }
    return OK;
}

static RESULT M_Gather(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    if (state->phase_frame == 1) {
        gather.center = value.origin;
        gather.ring_points = 32;
        gather.color = 11;
        gather.radius = 4096;
        gather.angle_delta = 3;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherOnly();
    } else if (state->phase_frame == 3) {
        gather.color = 10;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherOnly();
    } else if (state->phase_frame == 5) {
        BulletPool_AddGatherOnly();
    } else if (state->phase_frame == 17) {
        EffectPool_AddCircle(value.origin, false);
        EffectPool_SetCircleColor(15);
        value.spawn_type = BULLET_SPRITE;
        value.speed = 32;
        value.special_motion = BULLET_BOUNCE_X_TOP;
        value.group = BULLET_SPREAD;
        value.count = 7;
        value.delta = 8;
        value.pattern = 59;
        M_Tune(&value);
        BulletPool_SetSpecialControl(1);
    }
    if (state->phase_frame >= 32 && state->phase_frame % 16 == 0) {
        value.angle = (uint8_t)Random_RingU16();
        MUST(M_Fire(&value, input, true, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    return OK;
}

static RESULT M_SpeedupRing(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->phase_frame == 1) {
        value.spawn_type = BULLET_SPRITE;
        value.pattern = 59;
        value.group = BULLET_RING_AIMED;
        value.delta = 6;
        value.speed = 16;
        value.special_motion = BULLET_ACCELERATE;
        value.count = 8;
        BulletPool_SetTemplate(&value);
        BulletPool_SetSpecialControl(1);
    } else if (state->phase_frame == 170) {
        M_FinishAttack(state);
    }
    if (state->phase_frame % 16 == 15) {
        MUST(M_Fire(&value, input, true, false, player_hit));
        value.count += 3;
        BulletPool_SetTemplate(&value);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return OK;
}

static RESULT M_AimedSpread(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->phase_frame == 1) {
        MUST(Math16_AngleAbs16(
            Math16_Wrap(input->player.y - value.origin.y),
            Math16_Wrap(input->player.x - value.origin.x), &value.angle));
        value.spawn_type = BULLET_CLOUD_FORWARDS;
        value.pattern = 57;
        value.group = BULLET_SPREAD;
        value.count = 5;
        value.delta = 66;
        value.speed = 80;
        M_Tune(&value);
    } else if (state->phase_frame == 128) {
        M_FinishAttack(state);
    }
    if (state->phase_frame % 8 == 7) {
        value.delta -= 4;
        MUST(M_Fire(&value, input, false, false, player_hit));
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return OK;
}

static RESULT M_LaserBurst(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA5 *const yuuka = &fight->yuuka5;
    BULLET_TEMPLATE value = g_BulletPool->template;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    switch (state->phase_frame) {
    case 16:
        gather.angle_delta = 3;
        BulletPool_SetGatherTemplate(&gather);
        break;
    case 48:
        value.angle = 0;
        BulletPool_SetTemplate(&value);
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        yuuka->palette_tone = 100;
        [[fallthrough]];
    case 56:
    case 64:
    case 72:
    case 80:
        EffectPool_SetCircleColor(15);
        EffectPool_AddCircle(value.origin, false);
        [[fallthrough]];
    case 40:
        gather.angle_delta = (uint8_t)-gather.angle_delta;
        gather.center = value.origin;
        gather.ring_points = 8;
        gather.color = 9;
        gather.radius = 4096;
        BulletPool_SetGatherTemplate(&gather);
        [[fallthrough]];
    case 44:
    case 52:
    case 60:
    case 68:
    case 76:
    case 84:
        BulletPool_AddGatherOnly();
        break;
    case 42:
    case 50:
    case 58:
    case 66:
    case 74:
    case 82:
        gather.color = 8;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherOnly();
        break;
    case 96: {
        const LASER_TEMPLATE beam = {
            .origin = value.origin,
            .color = 8,
            .maximum_radius = fight->extra[0],
            .radius_speed = 6,
            .line_frames = 32,
            .static_frames = 144,
        };
        LaserPool_SetTemplate(&beam);
        LaserPool_Add();
        break;
    }
    }
    if (state->phase_frame < 128) {
        return OK;
    }
    if (state->phase_frame <= 160) {
        yuuka->palette_tone += 2;
        Palette_SetToneQuiet(yuuka->palette_tone);
        out->palette_changed = true;
    } else if (yuuka->palette_tone > 100) {
        yuuka->palette_tone -= state->phase_frame & 1;
        Palette_SetToneQuiet(yuuka->palette_tone);
        out->palette_changed = true;
    }
    if (state->phase_frame % 32 == 0) {
        value.spawn_type = BULLET_SPRITE;
        value.group = BULLET_RING;
        value.count = 32;
        value.pattern = 76;
        value.speed = 72;
        M_Tune(&value);
        MUST(M_Fire(&value, input, false, false, player_hit));
        value.angle += 2;
        BulletPool_SetTemplate(&value);
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    }
    if (state->phase_frame >= 192 && input->frame % 2 != 0) {
        value.spawn_type = BULLET_SPRITE;
        value.group = BULLET_RANDOM;
        value.pattern = 55;
        value.speed = 32;
        value.count = 2;
        M_Tune(&value);
        MUST(M_Fire(&value, input, false, false, player_hit));
    }
    return OK;
}

static RESULT M_MirroredStreams(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (state->phase_frame == 48) {
        EffectPool_AddCircle(value.origin, false);
        EffectPool_SetCircleColor(15);
        state->angle = 16;
        fight->extra[15] = 16;
        value.special_motion = BULLET_MOTION_NONE;
        BulletPool_SetTemplate(&value);
        return OK;
    }
    if (state->phase_frame < 64 || state->phase_frame % 8 != 0) {
        return OK;
    }
    value.spawn_type = BULLET_CLOUD_FORWARDS;
    value.count = 5;
    value.delta = 1;
    value.group = BULLET_SPREAD;
    value.pattern = 57;
    value.speed = 40;
    M_Tune(&value);
    value.origin.x = Math16_Wrap(value.origin.x + 512);
    value.angle = state->angle;
    MUST(M_Fire(&value, input, true, false, player_hit));
    value.origin.x = Math16_Wrap(value.origin.x - 1024);
    value.angle = (uint8_t)(128 - state->angle);
    MUST(M_Fire(&value, input, true, false, player_hit));
    state->angle -= 16;
    value.spawn_type = BULLET_PELLET;
    value.count = 3;
    value.speed = 24;
    M_Tune(&value);
    value.angle = fight->extra[15];
    MUST(M_Fire(&value, input, true, false, player_hit));
    value.origin.x = Math16_Wrap(value.origin.x + 1024);
    value.angle = (uint8_t)(128 - fight->extra[15]);
    MUST(M_Fire(&value, input, true, false, player_hit));
    fight->extra[15] += 9;
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    return OK;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1024 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 416, 416 };
    fight->extra[0] = m_LaserRadii[rank];
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin.x = state->current.x;
    value.origin.y = Math16_Wrap(state->current.y + 256);
    BulletPool_SetTemplate(&value);
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            Stage_Stop();
            Midboss_ClearStartFrame();
        }
        Boss_HitInvincible(fight, input);
        if (state->phase_frame > 128) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            fight->yuuka5.move_state = 0;
            Background_SetMaskColor(15);
            Boss_SetBombingBackground(BOSS_BACKGROUND_YUUKA5);
        }
        break;
    case 1:
        Boss_HitInvincible(fight, input);
        if (state->phase_frame == 32) {
            Palette_SetColor(0, 64, 64, 64);
            out->palette_changed = true;
        }
        if (state->phase_frame >= 64) {
            state->phase++;
            state->velocity.x = 0;
            M_ResetAttack(state);
            state->hp = 9000;
            state->end_hp = 7900;
            state->current.y = Math16_Wrap(state->current.y - 256);
        }
        break;
    case 2:
    case 5:
    case 8:
    case 11:
    case 14: {
        const bool early = state->phase < 11;
        if (state->mode == 0) {
            if (early) {
                MUST(M_Sweep(fight, input, player_hit));
            } else {
                MUST(M_SpeedupRing(fight, input, player_hit));
            }
        } else if (state->mode == 1) {
            if (early) {
                MUST(M_Clouds(fight, input, player_hit));
            } else {
                MUST(M_AimedSpread(fight, input, player_hit));
            }
        } else if (state->mode == 254) {
            state->phase_frame = 0;
            state->phase_state++;
            state->mode = state->phase_state % 2;
        } else if (state->mode == 255) {
            M_Move(fight, false);
        }
        if (fight->yuuka5.move_state == 0) {
            if (state->phase_state < 4) {
                if (!Boss_Hit(fight, input)) {
                    break;
                }
                Boss_AddBonus(fight, 15);
                Boss_DropItems(fight);
            }
            BulletPool_Clear();
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_CIRCLE);
            state->phase++;
            state->hp = state->end_hp;
            if (early) {
                state->end_hp = Math16_Wrap(state->end_hp - 800);
            }
        } else {
            M_Advance(state);
        }
        break;
    }
    case 3:
    case 6:
    case 9:
    case 12:
    case 15:
        M_Advance(state);
        if (M_Move(fight, true)) {
            state->phase++;
            M_ResetAttack(state);
        }
        break;
    case 4:
    case 7:
    case 10:
        MUST(M_Gather(fight, input, player_hit));
        if (state->phase_frame < 500) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 15);
            Boss_DropItems(fight);
        }
        BulletPool_Clear();
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
        state->phase++;
        M_ResetAttack(state);
        state->hp = state->end_hp;
        state->end_hp =
            Math16_Wrap(state->end_hp - (state->phase < 10 ? 1100 : 1200));
        break;
    case 13:
    case 16:
        MUST(M_LaserBurst(fight, input, player_hit, out));
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 288) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
            BulletPool_Clear();
            state->phase++;
            state->hp = state->end_hp;
            if (state->phase == 17) {
                state->end_hp = 0;
                Palette_SetColor(0, 128, 64, 64);
                out->palette_changed = true;
            } else {
                state->end_hp = Math16_Wrap(state->end_hp - 1200);
            }
            M_ResetAttack(state);
            Palette_SetToneQuiet(100);
            out->palette_changed = true;
        }
        break;
    case 17:
        MUST(M_MirroredStreams(fight, input, player_hit));
        if (!Boss_Hit(fight, input) && state->phase_frame < 1000) {
            break;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
        state->phase++;
        state->phase_state = state->phase_frame < 1000;
        state->phase_frame = 0;
        state->mode = 0;
        Palette_SetToneQuiet(100);
        out->palette_changed = true;
        break;
    case 18:
        M_Advance(state);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_SW_NE);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 60);
            }
            state->sprite = 4;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Palette_SetColor(0, 0, 0, 0);
            out->palette_changed = true;
            Player_SetInvincibility(255);
        }
        break;
    default:
        Boss_UpdateDefeat(fight, input, homing, slowdown, out);
        return OK;
    }
    *homing = state->current;
    *player_hit = LaserPool_Update(input->player) || *player_hit;
    Hud_UpdateHp(state->hp, 9000);
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    const int16_t x = Math16_ToPixel(state->current.x);
    const int16_t y = Math16_ToPixel(state->current.y);
    const int16_t left = Math16_Wrap(x - 16);
    const int16_t top = Math16_Wrap(y - 32);
    if (state->phase == 254) {
        MUST(Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_ZOOM));
    } else if (state->phase <= 1) {
        MUST(Boss_DrawPattern(
            patterns, 128, x, Math16_Wrap(y - 16),
            state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL));
        state->damage = 0;
    } else if (state->phase < 254) {
        if (fight->yuuka5.move_state == 0) {
            const uint16_t pattern = 129 + frame % 16 / 4 * 2;
            const BOSS_PATTERN kind =
                state->damage != 0 ? BOSS_PATTERN_WHITE : BOSS_PATTERN_NORMAL;
            MUST(Boss_DrawPattern(patterns, pattern, left, top, kind));
            MUST(Boss_DrawPattern(
                patterns, pattern + 1, Math16_Wrap(left + 48), top, kind));
            state->damage = 0;
        } else if (fight->yuuka5.move_state <= 3) {
            const uint16_t radius = fight->yuuka5.move_state == 1 //
                ? (uint16_t)(80 - state->phase_frame * 2)
                : fight->yuuka5.move_state == 2 //
                    ? 16
                    : (uint16_t)(state->phase_frame * 8 + 16);
            Draw_CircleFill(
                (MATH16_VECTOR) { Math16_Wrap(x + 32), Math16_Wrap(y + 16) },
                radius, 15);
            if (fight->yuuka5.move_state != 2) {
                MUST(Boss_DrawPattern(
                    patterns, 128, x, Math16_Wrap(y - 16),
                    BOSS_PATTERN_NORMAL));
            }
        }
    }
    MUST(Boss_DrawExplosions(patterns, palette_changed));
    if (state->phase < 255) {
        LaserPool_Draw();
    }
    return OK;
}

static void M_FillBackdrop(const uint8_t color)
{
    Draw_StageBoxFill(32, 128, 127, 383, color);
    Draw_StageBoxFill(32, 16, 415, 127, color);
}

const BOSS_OPPONENT g_BossYuuka5 = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_foreground = M_DrawForeground,
    .fill_backdrop = M_FillBackdrop,
};
