#include "th04/audio.h"
#include "th04/background.h"
#include "th04/boss.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/laser_pool.h"
#include "th04/midboss.h"
#include "th04/player.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"
#include "th04/stage.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

typedef enum {
    ANIMATION_CLOSE,
    ANIMATION_OPEN,
    ANIMATION_FORWARD,
    ANIMATION_LEFT,
    ANIMATION_SPIN,
    ANIMATION_VANISH,
    ANIMATION_APPEAR,
    ANIMATION_SHIELD,
} ANIMATION;

typedef enum {
    GATHER_SIDE,
    GATHER_CENTER,
    GATHER_DUAL,
    GATHER_SELF,
} GATHER;

typedef enum {
    ATTACK_RING_TURN,
    ATTACK_SPIN_RINGS,
    ATTACK_GRAVITY,
    ATTACK_SAFETY_CIRCLE,
    ATTACK_BULLETS,
    ATTACK_DUAL_LASERS,
    ATTACK_DUAL_SPREADS,
    ATTACK_ROTATING_RING,
    ATTACK_GROWING_RING,
    ATTACK_CHASE_CROSSES,
    ATTACK_ALTERNATING_RINGS,
    ATTACK_DUAL_AIMED_SPREADS,
} ATTACK;

typedef struct {
    int16_t end;
    uint8_t flag;
    uint8_t count;
    struct {
        int16_t frame;
        uint8_t sprite;
    } cels[13];
} ANIMATION_SEQUENCE;

static const ANIMATION_SEQUENCE m_Animations[] = {
    { 25, 2, 4, { { 1, 128 }, { 7, 130 }, { 13, 132 }, { 19, 134 } } },
    { 25, 1, 4, { { 1, 134 }, { 7, 132 }, { 13, 130 }, { 19, 128 } } },
    { 25, 3, 4, { { 1, 134 }, { 7, 136 }, { 13, 152 }, { 19, 138 } } },
    { 19, 4, 3, { { 1, 134 }, { 7, 136 }, { 13, 150 } } },
    {
        40,
        2,
        13,
        {
            { 1, 150 },
            { 4, 152 },
            { 7, 154 },
            { 10, 156 },
            { 13, 158 },
            { 16, 160 },
            { 19, 162 },
            { 22, 164 },
            { 25, 166 },
            { 28, 168 },
            { 31, 170 },
            { 34, 172 },
            { 37, 134 },
        },
    },
    {
        36,
        0,
        5,
        { { 1, 174 }, { 8, 176 }, { 15, 178 }, { 22, 180 }, { 29, 0 } },
    },
    {
        36,
        1,
        5,
        { { 1, 180 }, { 8, 178 }, { 15, 176 }, { 22, 174 }, { 29, 128 } },
    },
    { 19, 8, 3, { { 1, 128 }, { 7, 142 }, { 13, 144 } } },
};

static const uint8_t m_FlyAngles[2][5] = {
    { 96, 0, 112, 224, 128 },
    { 32, 112, 144, 240, 16 },
};

static const uint8_t m_LaserRadii[] = { 48, 64, 80, 96 };
static const uint8_t m_RingCounts[] = { 1, 1, 2, 4 };
static const CLIP m_Playfield = { 32, 16, 415, 383 };

static void M_Advance(BOSS_STATE *const state)
{
    state->phase_frame = Math16_Wrap(state->phase_frame + 1);
}

static bool M_Animate(BOSS_FIGHT *const fight, const ANIMATION animation)
{
    BOSS_YUUKA6 *const yuuka = &fight->yuuka6;
    if (animation == ANIMATION_CLOSE) {
        yuuka->sprite_flag = 1;
    } else if (animation == ANIMATION_OPEN) {
        yuuka->sprite_flag = 2;
    }
    yuuka->animation_frame = Math16_Wrap(yuuka->animation_frame + 1);
    const ANIMATION_SEQUENCE *const sequence = &m_Animations[animation];
    for (size_t i = 0; i < sequence->count; i++) {
        if (yuuka->animation_frame == sequence->cels[i].frame) {
            fight->state.sprite = sequence->cels[i].sprite;
        }
    }
    if (yuuka->animation_frame != sequence->end) {
        return false;
    }
    yuuka->animation_frame = 0;
    yuuka->sprite_flag = sequence->flag;
    return true;
}

static bool M_Move(BOSS_FIGHT *const fight, const int16_t x, const int16_t y)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA6 *const yuuka = &fight->yuuka6;
    if (state->phase_frame < 64) {
        if (yuuka->sprite_flag != 0) {
            M_Animate(fight, ANIMATION_VANISH);
        }
    } else if (yuuka->sprite_flag == 0) {
        M_Animate(fight, ANIMATION_APPEAR);
    }
    if (state->phase_frame == 64) {
        state->current = (MATH16_VECTOR) { x, y };
        if (yuuka->mirror_state != 0) {
            yuuka->mirror_state = 2;
            yuuka->mirror = (MATH16_VECTOR) { Math16_Wrap(6144 - x), y };
        }
    } else if (state->phase_frame == 128) {
        state->phase_frame = 0;
        state->phase_state++;
        return true;
    }
    return false;
}

static RESULT M_Fly(BOSS_FIGHT *const fight, bool *const completed)
{
    BOSS_STATE *const state = &fight->state;
    const uint8_t node = state->phase_state % 6;
    *completed = false;
    if (node == 5) {
        *completed = M_Move(fight, 3072, 1280);
        return OK;
    }
    if (state->phase_frame == 1) {
        FAIL_IF(fight->yuuka6.fly_path >= 2, "Unowned Yuuka flight path");
        state->velocity =
            Math16_ToVector(8, m_FlyAngles[fight->yuuka6.fly_path][node]);
    } else if (state->phase_frame == 112) {
        state->phase_frame = 0;
        state->phase_state++;
        *completed = true;
        return OK;
    }
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    state->current.y = Math16_Wrap(state->current.y + state->velocity.y);
    return OK;
}

static void M_Wave(BOSS_STATE *const state)
{
    if (state->phase_frame == 1) {
        state->velocity.x = 32;
        state->angle = 0;
    }
    state->current.x = Math16_Wrap(state->current.x + state->velocity.x);
    if (state->current.x <= 768 || state->current.x >= 5376) {
        state->velocity.x = Math16_Wrap(-state->velocity.x);
    }
    state->current.y = Math16_PolarY(1280, 768, state->angle);
    state->angle += 2;
}

static bool M_Center(BOSS_FIGHT *const fight)
{
    if (fight->yuuka6.sprite_flag == 0) {
        M_Animate(fight, ANIMATION_APPEAR);
        return false;
    }
    fight->yuuka6.aux_flag = 0;
    if (fight->state.current.x < 3072) {
        fight->state.current.x = Math16_Wrap(fight->state.current.x + 16);
    } else if (fight->state.current.x >= 3088) {
        fight->state.current.x = Math16_Wrap(fight->state.current.x - 16);
    } else {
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

static MATH16_VECTOR M_Offset(
    const MATH16_VECTOR center, const int16_t length, const uint8_t angle)
{
    return (MATH16_VECTOR) {
        Math16_PolarX(center.x, length, angle),
        Math16_PolarY(center.y, length, angle),
    };
}

static void M_AddGather(const GATHER_TEMPLATE *const value)
{
    BulletPool_SetGatherTemplate(value);
    BulletPool_AddGatherOnly();
}

static void M_GatherPair(GATHER_TEMPLATE *const value)
{
    value->angle_delta = 254;
    M_AddGather(value);
    value->angle_delta = 2;
    M_AddGather(value);
}

static void M_Circle(const MATH16_VECTOR center)
{
    EffectPool_AddCircle(center, false);
    EffectPool_SetCircleColor(15);
}

static void M_Gather(
    const BOSS_FIGHT *const fight, const GATHER kind,
    const BULLET_TEMPLATE *const bullet)
{
    const BOSS_STATE *const state = &fight->state;
    GATHER_TEMPLATE value = g_BulletPool->gather_template;
    BulletPool_SetTemplate(bullet);
    if (kind == GATHER_SIDE) {
        switch (state->phase_frame) {
        case 16:
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            value.radius = 5120;
            value.center = (MATH16_VECTOR) {
                Math16_Wrap(state->current.x + 384),
                Math16_Wrap(state->current.y - 64),
            };
            value.ring_points = 16;
            value.color = 9;
            value.angle_delta = 254;
            [[fallthrough]];
        case 20:
            M_AddGather(&value);
            value.center.x = Math16_Wrap(value.center.x - 704);
            value.angle_delta = 2;
            M_AddGather(&value);
            break;
        case 18:
            value.color = 8;
            M_AddGather(&value);
            value.center.x = Math16_Wrap(value.center.x + 704);
            value.angle_delta = 254;
            M_AddGather(&value);
            break;
        case 32:
            EffectPool_AddCircle(value.center, false);
            M_Circle((MATH16_VECTOR) {
                Math16_Wrap(value.center.x + 704),
                value.center.y,
            });
            break;
        }
    } else if (kind == GATHER_CENTER) {
        switch (state->phase_frame) {
        case 48:
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            value.radius = 5120;
            value.center = (MATH16_VECTOR) {
                state->current.x,
                Math16_Wrap(state->current.y + 512),
            };
            value.ring_points = 8;
            value.color = 9;
            M_GatherPair(&value);
            break;
        case 50:
            value.color = 8;
            [[fallthrough]];
        case 52:
            M_GatherPair(&value);
            break;
        case 64:
            M_Circle(value.center);
            break;
        }
    } else if (kind == GATHER_DUAL) {
        switch (state->phase_frame) {
        case 32:
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            value.radius = 5120;
            value.ring_points = 8;
            value.color = 9;
            [[fallthrough]];
        case 34:
        case 36:
            if (state->phase_frame == 34) {
                value.color = 8;
            }
            value.center = (MATH16_VECTOR) {
                state->current.x,
                Math16_Wrap(state->current.y + 512),
            };
            M_GatherPair(&value);
            value.center = (MATH16_VECTOR) {
                fight->yuuka6.mirror.x,
                Math16_Wrap(fight->yuuka6.mirror.y + 512),
            };
            M_GatherPair(&value);
            break;
        case 48:
            EffectPool_AddCircle(
                (MATH16_VECTOR) {
                    state->current.x,
                    Math16_Wrap(state->current.y + 512),
                },
                false);
            M_Circle((MATH16_VECTOR) {
                fight->yuuka6.mirror.x,
                Math16_Wrap(fight->yuuka6.mirror.y + 512),
            });
            break;
        }
    } else {
        switch (state->phase_frame) {
        case 16:
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
            value.radius = 5120;
            value.center = state->current;
            value.ring_points = 16;
            value.color = 7;
            M_GatherPair(&value);
            break;
        case 18:
            value.color = 6;
            [[fallthrough]];
        case 20:
            M_GatherPair(&value);
            break;
        case 32:
            M_Circle(value.center);
            break;
        }
    }
    BulletPool_SetGatherTemplate(&value);
}

static void M_AddCross(BOSS_FIGHT *const fight, const uint8_t angle)
{
    for (size_t i = 0; i < 32; i++) {
        BOSS_CROSS *const cross = &fight->crosses[i];
        if (cross->flag == 0) {
            cross->flag = 1;
            cross->damage = 0;
            cross->age = 0;
            cross->angle = angle;
            cross->speed = 32;
            cross->hp = 100;
            cross->center = fight->state.current;
            return;
        }
    }
}

static void M_AddSafetyCircle(
    BOSS_FIGHT *const fight, const MATH16_VECTOR player)
{
    BOSS_CROSS *const circle = &fight->crosses[31];
    circle->flag = 1;
    circle->age = 0;
    circle->speed = 8;
    circle->center = (MATH16_VECTOR) {
        Math16_Wrap(Math16_ToPixel(player.x) + 32),
        Math16_Wrap(Math16_ToPixel(player.y) + 16),
    };
    circle->filled_radius = 8;
    circle->ring_distance = 80;
    Audio_PlayEffect(AUDIO_EFFECT_GATHER);
}

static RESULT M_UpdateEntities(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    for (size_t i = 0; i < 31; i++) {
        BOSS_CROSS *const cross = &fight->crosses[i];
        if (cross->flag != 1) {
            continue;
        }
        cross->velocity = Math16_ToVector(cross->speed, cross->angle);
        cross->center.x = Math16_Wrap(cross->center.x + cross->velocity.x);
        cross->center.y = Math16_Wrap(cross->center.y + cross->velocity.y);
        if (cross->center.x <= -256 || cross->center.x >= 6400
            || cross->center.y >= 6144 || cross->center.y <= -256) {
            cross->flag = 0;
        }
        const int16_t left = Math16_Wrap(cross->center.x - 192);
        const int16_t top = Math16_Wrap(cross->center.y - 192);
        if ((uint16_t)(input->player.x - left) < 384
            && (uint16_t)(input->player.y - top) < 384) {
            *player_hit = true;
        }
        if (cross->age < 56) {
            uint8_t aim;
            MUST(Math16_AngleAbs16(
                Math16_Wrap(input->player.y - cross->center.y),
                Math16_Wrap(input->player.x - cross->center.x), &aim));
            cross->angle += (uint8_t)(aim - cross->angle) < 128 ? 1 : -1;
        }
        cross->damage = Math16_Wrap(ShotPool_Hit(
            cross->center, (MATH16_VECTOR) { 192, 192 }, false, input->bombing,
            input->frame));
        if (cross->damage != 0) {
            Audio_PlayEffect(AUDIO_EFFECT_HIT);
        }
        cross->hp = Math16_Wrap(cross->hp - cross->damage);
        if (cross->hp <= 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            Score_Add(3000);
            cross->flag = 16;
            cross->age = 0;
            SparkPool_AddRandom(cross->center, 64, 8);
            ItemPool_Add(cross->center, ITEM_BIG_POWER);
        }
        cross->age++;
    }
    BOSS_CROSS *const circle = &fight->crosses[31];
    if (circle->flag == 1) {
        if (circle->filled_radius <= 128) {
            circle->filled_radius = Math16_Wrap(circle->filled_radius + 8);
        } else {
            circle->flag = 2;
        }
        return OK;
    }
    if (circle->flag != 2) {
        return OK;
    }
    const uint16_t clock = circle->age;
    if (clock < 8) {
        circle->ring_distance = Math16_Wrap(circle->ring_distance - 8);
    } else if (clock == 8) {
        circle->speed = 9;
    } else if (clock < 16) {
        circle->ring_distance = Math16_Wrap(circle->ring_distance - 2);
    } else if (clock < 160) {
        circle->ring_distance =
            Math16_Wrap(circle->ring_distance + ((clock & 31) < 16 ? 1 : -1));
        circle->speed = input->frame % 2 != 0 ? 15 : 9;
        if (clock <= 104) {
            circle->filled_radius = Math16_Wrap(circle->filled_radius - 1);
        }
        if ((clock & 15) == 0) {
            uint8_t angle_delta = 192;
            BULLET_TEMPLATE value = g_BulletPool->template;
            if ((clock & 31) == 0) {
                value.origin = (MATH16_VECTOR) {
                    fight->state.current.x,
                    Math16_Wrap(fight->state.current.y + 512),
                };
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 60;
                value.group = BULLET_RING_AIMED;
                value.count = 32;
                value.speed = 16;
                value.angle = 0;
                M_Tune(&value);
                MUST(M_Fire(&value, input, false, false, player_hit));
                angle_delta = 64;
            }
            value.spawn_type = BULLET_PELLET;
            value.delta = 12;
            uint8_t angle = (uint8_t)(input->frame / 5);
            const int16_t length = Math16_Wrap(circle->filled_radius + 4);
            for (size_t i = 0; i < 8; i++, angle += 32) {
                value.angle = angle + angle_delta;
                value.origin = M_Offset(circle->center, length, angle);
                value.origin.x =
                    Math16_Wrap(Math16_Wrap(value.origin.x - 32) * 16);
                value.origin.y =
                    Math16_Wrap(Math16_Wrap(value.origin.y - 16) * 16);
                value.group = BULLET_STACK;
                value.count = 8;
                value.speed = 16;
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.group = BULLET_SPREAD;
                value.count = 4;
                value.speed = 48;
                MUST(M_Fire(&value, input, false, false, player_hit));
            }
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    } else if (clock < 176) {
        circle->ring_distance = Math16_Wrap(circle->ring_distance + 16);
        circle->filled_radius = Math16_Wrap(circle->filled_radius - 2);
    } else {
        circle->flag = 0;
    }
    circle->age++;
    return OK;
}

static void M_FinishAttack(BOSS_STATE *const state)
{
    state->phase_frame = 0;
    state->mode = 255;
}

static void M_StartForward(BOSS_FIGHT *const fight)
{
    if (fight->yuuka6.sprite_flag == 1) {
        M_Animate(fight, ANIMATION_CLOSE);
    } else if (fight->yuuka6.sprite_flag == 2) {
        M_Animate(fight, ANIMATION_FORWARD);
    }
}

static void M_EndForward(BOSS_FIGHT *const fight)
{
    if (fight->yuuka6.sprite_flag != 2) {
        M_Animate(fight, ANIMATION_SPIN);
    } else if (M_Animate(fight, ANIMATION_OPEN)) {
        M_FinishAttack(&fight->state);
    }
}

static RESULT M_RandomSpread(BULLET_TEMPLATE *const value, const uint8_t range)
{
    BulletPool_SetTemplate(value);
    const uint16_t random = Random_RingU16();
    FAIL_IF(range == 0, "Zero Yuuka spread divisor");
    value->angle = (uint8_t)(random % (range * 2) + 64 - range);
    return OK;
}

static RESULT M_Attack(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input, const ATTACK attack,
    bool *const player_hit)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA6 *const yuuka = &fight->yuuka6;
    BULLET_TEMPLATE value = g_BulletPool->template;
    switch (attack) {
    case ATTACK_RING_TURN:
        if (yuuka->sprite_flag == 1) {
            M_Animate(fight, ANIMATION_CLOSE);
        }
        M_Gather(fight, GATHER_SIDE, &value);
        if (state->phase_frame == 48 || state->phase_frame == 64) {
            if (state->phase_frame == 48) {
                value.speed = 40;
            }
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 59;
            value.origin = (MATH16_VECTOR) {
                state->current.x,
                Math16_Wrap(state->current.y - 64),
            };
            value.angle = 0;
            value.group = BULLET_RING;
            value.special_motion = BULLET_TURN;
            value.count = 20;
            BulletPool_SetSpecialAngle(192);
            M_Tune(&value);
            MUST(M_Fire(&value, input, true, true, player_hit));
            BulletPool_SetSpecialAngle(64);
            MUST(M_Fire(&value, input, true, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            value.speed += 16;
        } else if (state->phase_frame == 80) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_SPIN_RINGS:
        if (state->phase_frame < 48) {
            if (yuuka->sprite_flag == 2) {
                M_Animate(fight, ANIMATION_LEFT);
            }
        } else if (yuuka->sprite_flag == 4) {
            M_Animate(fight, ANIMATION_SPIN);
            if (state->phase_frame <= 80) {
                value.spawn_type = BULLET_PELLET;
                value.group = BULLET_RING;
                value.count = fight->extra[1];
                uint8_t angle = (uint8_t)(-state->phase_frame * 8);
                value.speed = 40;
                value.angle = angle;
                value.origin = M_Offset(state->current, 544, angle);
                MUST(M_Fire(&value, input, false, false, player_hit));
                angle = 128 - angle;
                value.origin = M_Offset(state->current, 544, angle);
                value.speed = (uint8_t)(60 - state->phase_frame / 2);
                MUST(M_Fire(&value, input, false, false, player_hit));
                if (input->frame % 4 == 0) {
                    Audio_PlayEffect(AUDIO_EFFECT_BLAST);
                }
            }
        }
        if (state->phase_frame == 32) {
            M_Circle((MATH16_VECTOR) {
                Math16_Wrap(state->current.x - 640),
                Math16_Wrap(state->current.y + 640),
            });
        } else if (state->phase_frame == 96) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_GRAVITY:
        if (yuuka->sprite_flag == 2) {
            M_Animate(fight, ANIMATION_OPEN);
        }
        if (state->phase_frame >= 48 && state->phase_frame <= 80) {
            if (input->frame % 4 == 0) {
                value.spawn_type = input->frame % 8 / 4 + 1;
                value.pattern = 60;
                value.origin.y = Math16_Wrap(state->current.y - 64);
                value.group = BULLET_RANDOM_SPEED;
                value.count = 4;
                value.special_motion = BULLET_GRAVITY;
                value.speed = Random_RingU16() % 24 + 8;
                value.origin.x = Math16_Wrap(state->current.x - 320);
                value.angle = (uint8_t)Random_RingU16();
                BulletPool_SetSpecialControl(1);
                M_Tune(&value);
                MUST(M_Fire(&value, input, true, true, player_hit));
                value.angle = (uint8_t)Random_RingU16();
                value.origin.x = Math16_Wrap(value.origin.x + 704);
                MUST(M_Fire(&value, input, true, true, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
        } else if (state->phase_frame > 80) {
            M_FinishAttack(state);
        }
        M_Gather(fight, GATHER_SIDE, &value);
        break;
    case ATTACK_SAFETY_CIRCLE:
        if (state->phase_frame < 64) {
            M_StartForward(fight);
        } else if (state->phase_frame <= 112) {
            state->sprite = 140;
        } else if (state->phase_frame >= 288) {
            M_EndForward(fight);
        }
        M_Gather(fight, GATHER_CENTER, &value);
        if (state->phase_frame == 64) {
            M_AddSafetyCircle(fight, input->player);
        }
        break;
    case ATTACK_BULLETS:
        if (input->frame % 16 != 0) {
            break;
        }
        value.origin = state->current;
        if (state->phase == 6) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 60;
            value.angle = (uint8_t)Random_RingU16();
            value.group = BULLET_RING;
            value.count = 16;
            value.speed = 30;
            M_Tune(&value);
            MUST(M_Fire(&value, input, false, false, player_hit));
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 57;
            value.count = (uint8_t)(state->phase_frame / 16 + 2);
            value.speed = 34;
        } else {
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 76;
            value.angle = 0;
            value.group = BULLET_STACK_AIMED;
            value.count = 7;
            value.speed = 32;
            value.delta = 10;
            M_Tune(&value);
            MUST(M_Fire(&value, input, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
            value.spawn_type = BULLET_PELLET;
            value.group = BULLET_RANDOM_SPEED;
            value.count = 4;
            value.speed = 24;
        }
        M_Tune(&value);
        MUST(M_Fire(&value, input, false, false, player_hit));
        break;
    case ATTACK_DUAL_LASERS:
        if (state->phase_frame < 64) {
            M_StartForward(fight);
            value.speed = 16;
        } else if (state->phase_frame <= 128) {
            state->sprite = 140;
            if (input->frame % 8 == 0) {
                value.origin = state->current;
                value.spawn_type = BULLET_CLOUD_FORWARDS;
                value.pattern = 76;
                value.group = BULLET_SPREAD;
                value.delta = 8;
                value.count = 3;
                M_Tune(&value);
                value.angle = 96;
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.angle = 32;
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.origin.x = yuuka->mirror.x;
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.angle = 96;
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.speed += 12;
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else {
            M_EndForward(fight);
        }
        M_Gather(fight, GATHER_DUAL, &value);
        if (state->phase_frame == 64) {
            LASER_TEMPLATE laser = {
                .maximum_radius = fight->extra[0],
                .radius_speed = 4,
                .line_frames = 36,
                .static_frames = 40,
                .color = 8,
                .origin = { state->current.x,
                            Math16_Wrap(state->current.y + 512), },
            };
            LaserPool_SetTemplate(&laser);
            LaserPool_Add();
            laser.origin = (MATH16_VECTOR) {
                yuuka->mirror.x,
                Math16_Wrap(yuuka->mirror.y + 640),
            };
            LaserPool_SetTemplate(&laser);
            LaserPool_Add();
        }
        break;
    case ATTACK_DUAL_SPREADS:
        if (state->phase_frame < 64) {
            M_StartForward(fight);
            fight->extra[15] = 2;
        } else if (state->phase_frame <= 128) {
            state->sprite = 140;
            if (input->frame % 4 == 0) {
                value.origin.y = Math16_Wrap(state->current.y + 512);
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 92;
                value.group = BULLET_SPREAD;
                value.count = 5;
                value.speed = (Random_RingU16() & 31) + 12;
                value.delta = 16;
                MUST(M_RandomSpread(&value, fight->extra[15]));
                value.origin.x = state->current.x;
                MUST(M_Fire(&value, input, false, false, player_hit));
                MUST(M_RandomSpread(&value, fight->extra[15]));
                value.origin.x = yuuka->mirror.x;
                MUST(M_Fire(&value, input, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
                fight->extra[15] += 6;
            }
        } else {
            M_EndForward(fight);
        }
        M_Gather(fight, GATHER_DUAL, &value);
        break;
    case ATTACK_ROTATING_RING:
        if (state->phase_frame <= 48) {
            if (yuuka->sprite_flag != 8) {
                M_Animate(fight, ANIMATION_SHIELD);
            }
        } else if (state->phase_frame < 136) {
            state->sprite = input->frame % 4 / 2 * 2 + 146;
            if (input->frame % 2 != 0) {
                MUST(M_Fire(&value, input, false, true, player_hit));
            }
            if (input->frame % 4 == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
            if (state->phase_frame >= 112) {
                value.angle += state->angle;
            }
        } else if (input->rank >= 2 && state->phase_frame < 150) {
            value.angle -= state->angle;
            if (input->frame % 2 != 0) {
                MUST(M_Fire(&value, input, false, true, player_hit));
            }
            if (input->frame % 4 == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else {
            state->sprite = 146;
        }
        M_Gather(fight, GATHER_SELF, &value);
        if (state->phase_frame == 48) {
            uint8_t angle;
            MUST(Math16_AngleAbs16(
                Math16_Wrap(state->current.y - input->player.y),
                Math16_Wrap(state->current.x - input->player.x), &angle));
            value.angle = angle + 16;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.pattern = 61;
            value.origin = state->current;
            value.group = BULLET_RING;
            value.count = 8;
            value.speed = 144;
            state->angle = input->rank == 0 //
                ? 0
                : (Random_RingU16() & 1) != 0 //
                    ? 1
                    : 255;
        } else if (
            state->phase_frame == 156
            || (state->phase_frame == 144 && input->rank < 2)) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_GROWING_RING:
        if (state->phase_frame > 48) {
            state->sprite = input->frame % 4 / 2 * 2 + 146;
            if (input->frame % 8 == 0) {
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                value.angle += 2;
                value.group = BULLET_RING;
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 76;
                value.speed = 48;
                value.count = (uint8_t)(state->phase_frame / 4 + 4);
                M_Tune(&value);
                MUST(M_Fire(&value, input, false, false, player_hit));
            }
        } else {
            state->sprite = 146;
        }
        M_Gather(fight, GATHER_SELF, &value);
        if (state->phase_frame == 144) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_CHASE_CROSSES:
        if (state->phase_frame > 48) {
            state->sprite = input->frame % 4 / 2 * 2 + 146;
            if (input->frame % 8 == 0) {
                M_AddCross(fight, (uint8_t)Random_RingU16());
                M_AddCross(fight, (uint8_t)Random_RingU16());
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else {
            state->sprite = 146;
        }
        if (state->phase_frame == 144) {
            M_FinishAttack(state);
        }
        break;
    case ATTACK_ALTERNATING_RINGS: {
        const uint8_t sub = (uint8_t)state->phase_frame & 31;
        state->sprite = input->frame % 4 / 2 * 2 + 146;
        if ((sub & 3) == 0) {
            value.origin = state->current;
            value.spawn_type = 3 - value.spawn_type;
            value.pattern = 60;
            value.group = BULLET_RING;
            value.count = 8;
            value.speed = sub + 32;
            M_Tune(&value);
            value.angle = 130 - value.angle;
            MUST(M_Fire(&value, input, false, true, player_hit));
            value.angle = 128 - value.angle;
            MUST(M_Fire(&value, input, false, true, player_hit));
        }
        if (sub == 0) {
            value.angle += 8;
            GATHER_TEMPLATE gather = g_BulletPool->gather_template;
            gather.ring_points = 8;
            gather.color = 9;
            gather.angle_delta = (uint8_t)-gather.angle_delta;
            BulletPool_SetTemplate(&value);
            M_AddGather(&gather);
        }
        break;
    }
    case ATTACK_DUAL_AIMED_SPREADS:
        if (state->phase_frame < 64) {
            M_StartForward(fight);
        } else if (state->phase_frame <= 192) {
            state->sprite = 140;
            if (input->frame % 16 == 0) {
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 76;
                value.speed = 40;
                value.delta = 14;
                value.count = (input->frame & 31) == 0 ? 10 : 7;
                value.group = (input->frame & 31) == 0 //
                    ? BULLET_SPREAD
                    : BULLET_SPREAD_AIMED;
                value.angle = (input->frame & 31) == 0 ? 64 : 0;
                value.origin = (MATH16_VECTOR) {
                    state->current.x,
                    Math16_Wrap(state->current.y + 512),
                };
                MUST(M_Fire(&value, input, false, false, player_hit));
                value.origin.x = yuuka->mirror.x;
                MUST(M_Fire(&value, input, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else {
            M_EndForward(fight);
        }
        M_Gather(fight, GATHER_DUAL, &value);
        break;
    }
    BulletPool_SetTemplate(&value);
    return OK;
}

static void M_NextPhase(
    BOSS_FIGHT *const fight, const BOSS_EXPLOSION kind, const int16_t end_hp)
{
    BulletPool_Clear();
    Boss_AddSmallExplosion(fight, kind);
    fight->state.phase++;
    fight->state.phase_frame = 0;
    fight->state.phase_state = 0;
    fight->state.mode = 0;
    fight->state.hp = fight->state.end_hp;
    fight->state.end_hp = end_hp;
    fight->yuuka6.animation_frame = 0;
    fight->state.sprite = 128;
    fight->yuuka6.sprite_flag = 1;
}

static bool M_MirrorHit(BOSS_FIGHT *const fight, const BOSS_INPUT *const input)
{
    if (fight->yuuka6.mirror_state != 2) {
        return false;
    }
    fight->yuuka6.mirror_damage = (uint8_t)ShotPool_Hit(
        fight->yuuka6.mirror, (MATH16_VECTOR) { 384, 768 }, false,
        input->bombing, input->frame);
    if (fight->yuuka6.mirror_damage != 0) {
        Audio_PlayEffect(AUDIO_EFFECT_HIT);
    }
    fight->state.hp =
        Math16_Wrap(fight->state.hp - fight->yuuka6.mirror_damage);
    return fight->state.hp < 0;
}

static void M_StartStage(BOSS_FIGHT *const fight, const uint8_t rank)
{
    fight->state.current = (MATH16_VECTOR) { 3072, 1280 };
    fight->state.previous = fight->state.current;
    fight->state.sprite = 128;
    fight->hit_radius = (MATH16_VECTOR) { 384, 768 };
    fight->extra[0] = m_LaserRadii[rank];
    fight->extra[1] = m_RingCounts[rank];
}

static RESULT M_Update(
    BOSS_FIGHT *const fight, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit,
    uint8_t *const slowdown, BOSS_UPDATE *const out)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA6 *const yuuka = &fight->yuuka6;
    switch (state->phase) {
    case 0:
        if (state->phase_frame == 0) {
            Stage_Stop();
            Midboss_ClearStartFrame();
            yuuka->aux_flag = 0;
            yuuka->mirror_state = 0;
        }
        Boss_HitInvincible(fight, input);
        if (state->phase_frame > 128) {
            state->phase++;
            state->phase_frame = 0;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            yuuka->previous_pattern = 0;
            Boss_SetBombingBackground(BOSS_BACKGROUND_YUUKA6);
            Background_SetMaskColor(15);
        }
        break;
    case 1:
        Boss_HitInvincible(fight, input);
        if (state->phase_frame >= 64) {
            state->phase++;
            state->velocity.x = 0;
            state->phase_state = 0;
            state->mode = 0;
            state->hp = 13300;
            state->end_hp = 10600;
            state->phase_frame = 0;
            yuuka->animation_frame = 0;
            yuuka->sprite_flag = 1;
            yuuka->fly_path = Random_RingU16() & 1;
        }
        break;
    case 2: {
        bool timeout = false;
        if (state->mode <= 2) {
            MUST(M_Attack(fight, input, (ATTACK)state->mode, player_hit));
        } else if (state->mode == 255) {
            bool completed;
            MUST(M_Fly(fight, &completed));
            if (completed) {
                state->mode = state->phase_state % 3;
                timeout = state->phase_state >= 10;
            }
        }
        if (!timeout) {
            if (state->sprite == 0) {
                M_Advance(state);
                break;
            }
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 20);
            Boss_DropItems(fight);
        }
        M_NextPhase(fight, BOSS_EXPLOSION_CIRCLE, 7600);
        break;
    }
    case 3:
        M_Advance(state);
        if (M_Move(fight, 3072, 1280)) {
            state->phase++;
            state->phase_frame = 0;
            state->phase_state = 0;
        }
        break;
    case 4: {
        bool timeout = false;
        if (state->mode == 0) {
            MUST(M_Attack(fight, input, ATTACK_SAFETY_CIRCLE, player_hit));
        } else if (
            state->mode == 255
            && M_Move(fight, (int16_t)(Random_RingU16() % 4608 + 768), 1280)) {
            state->mode = 0;
            timeout = state->phase_state >= 10;
        }
        if (!timeout) {
            if (state->sprite == 0 || state->mode == 255) {
                M_Advance(state);
                break;
            }
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 20);
            Boss_DropItems(fight);
        }
        M_NextPhase(fight, BOSS_EXPLOSION_CIRCLE, 5400);
        yuuka->aux_flag = 1;
        break;
    }
    case 5:
    case 9:
        M_Advance(state);
        if (yuuka->sprite_flag != 0) {
            M_Animate(fight, ANIMATION_VANISH);
        } else {
            state->phase++;
            state->phase_frame = 0;
        }
        break;
    case 6:
    case 10:
        MUST(M_Attack(fight, input, ATTACK_BULLETS, player_hit));
        M_Advance(state);
        M_Wave(state);
        if (state->phase_frame >= 320 && state->current.y == 1280) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_SW_NE);
            BulletPool_Clear();
            state->phase++;
            state->phase_frame = 0;
            yuuka->animation_frame = 0;
        }
        break;
    case 7:
    case 11:
        Boss_Hit(fight, input);
        if (M_Center(fight)) {
            state->phase++;
            state->phase_state = 0;
            state->mode = 255;
            state->phase_frame = 0;
            yuuka->animation_frame = 0;
            yuuka->sprite_flag = 2;
            yuuka->mirror_state = 1;
            yuuka->previous_pattern = 255;
        }
        break;
    case 8:
    case 12: {
        bool timeout = false;
        if (state->mode <= 2) {
            const ATTACK attack = state->mode == 0 //
                ? ATTACK_DUAL_LASERS
                : state->mode == 1 //
                    ? ATTACK_DUAL_SPREADS
                    : ATTACK_DUAL_AIMED_SPREADS;
            MUST(M_Attack(fight, input, attack, player_hit));
        } else if (
            state->mode == 255
            && M_Move(fight, (int16_t)(Random_RingU16() % 2304 + 768), 1280)) {
            const uint8_t cursor = g_Random->cursor;
            while (true) {
                state->mode = Random_RingU16() % 3;
                if (state->mode != yuuka->previous_pattern) {
                    break;
                }
                FAIL_IF(
                    g_Random->cursor == cursor,
                    "Nonterminating Yuuka pattern selection");
            }
            yuuka->previous_pattern = state->mode;
            timeout = state->phase_state >= 10;
        }
        if (!timeout) {
            if (state->sprite == 0) {
                M_Advance(state);
                break;
            }
            if (state->mode <= 2) {
                Boss_Hit(fight, input);
                M_MirrorHit(fight, input);
            } else {
                M_Advance(state);
            }
            if (state->hp > state->end_hp) {
                break;
            }
            Boss_AddBonus(fight, 20);
            Boss_DropItems(fight);
        }
        M_NextPhase(
            fight, BOSS_EXPLOSION_CIRCLE, state->phase == 8 ? 3400 : 1200);
        if (state->phase == 9) {
            yuuka->aux_flag = 1;
        }
        yuuka->mirror_state = 0;
        break;
    }
    case 13:
        Boss_HitInvincible(fight, input);
        if (M_Center(fight)) {
            state->phase++;
            state->phase_state = 0;
            state->mode = 0;
            state->phase_frame = 0;
            yuuka->animation_frame = 0;
            yuuka->sprite_flag = 2;
            yuuka->mirror_state = 1;
        }
        break;
    case 14: {
        bool timeout = false;
        if (state->mode <= 2) {
            MUST(M_Attack(
                fight, input, (ATTACK)(ATTACK_ROTATING_RING + state->mode),
                player_hit));
        } else if (state->mode == 255) {
            state->phase_state++;
            state->mode = state->phase_state % 3;
            timeout = state->phase_state >= 18;
        }
        if (!timeout) {
            if (!Boss_Hit(fight, input)) {
                break;
            }
            Boss_AddBonus(fight, 20);
            Boss_DropItems(fight);
        }
        M_NextPhase(fight, BOSS_EXPLOSION_HORIZONTAL, 0);
        state->sprite = 146;
        break;
    }
    case 15:
        Boss_Hit(fight, input);
        if (state->phase_frame >= 128) {
            state->phase++;
            BULLET_TEMPLATE value = g_BulletPool->template;
            value.spawn_type = BULLET_PELLET;
            value.angle = 0;
            BulletPool_SetTemplate(&value);
        }
        break;
    case 16:
        MUST(M_Attack(fight, input, ATTACK_ALTERNATING_RINGS, player_hit));
        if (!Boss_Hit(fight, input) && state->phase_frame < 2500) {
            break;
        }
        Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_NW_SE);
        state->phase++;
        state->phase_state = state->phase_frame < 2500;
        state->phase_frame = 0;
        state->mode = 0;
        Palette_SetToneQuiet(100);
        out->palette_changed = true;
        break;
    case 17:
        M_Advance(state);
        if (state->phase_frame == 16) {
            Boss_AddSmallExplosion(fight, BOSS_EXPLOSION_VERTICAL);
        }
        if (state->phase_frame == 32) {
            Boss_AddBigExplosion(fight, BOSS_EXPLOSION_SW_NE);
            state->phase = 254;
            BulletPool_SetZap(state->phase_state);
            if (state->phase_state != 0) {
                Boss_AddBonus(fight, 70);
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
    *player_hit = LaserPool_Update(input->player) || *player_hit;
    MUST(M_UpdateEntities(fight, input, player_hit));
    Hud_UpdateHp(state->hp, 13300);
    return OK;
}

static RESULT M_DrawPair(
    const BFNT_PATTERN_IMAGE patterns[256], const uint8_t sprite,
    const int16_t left, const int16_t top, uint8_t *const damage,
    uint8_t *const cycle)
{
    const BOSS_PATTERN kind = *damage != 0 && (*cycle & 1) == 0
        ? BOSS_PATTERN_RED
        : BOSS_PATTERN_NORMAL;
    MUST(Boss_DrawPattern(patterns, sprite, left, top, kind));
    MUST(Boss_DrawPattern(
        patterns, sprite + 1, Math16_Wrap(left + 48), top, kind));
    *cycle += *damage != 0;
    *damage = 0;
    return OK;
}

static RESULT M_DrawEntities(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256])
{
    for (size_t i = 0; i < 31; i++) {
        BOSS_CROSS *const cross = &fight->crosses[i];
        if (cross->flag == 0) {
            continue;
        }
        const int16_t x = Math16_Wrap(Math16_ToPixel(cross->center.x) + 16);
        const int16_t y = Math16_ToPixel(cross->center.y);
        if (cross->flag == 1) {
            MUST(Boss_DrawPattern(
                patterns, 186 + ((cross->age >> 1) & 3), x, y,
                cross->damage == 0 ? BOSS_PATTERN_NORMAL : BOSS_PATTERN_WHITE));
        } else {
            MUST(Boss_DrawPattern(
                patterns, cross->flag / 4, x, y, BOSS_PATTERN_NORMAL));
            cross->flag++;
            if (cross->flag >= 48) {
                cross->flag = 0;
            }
        }
    }
    const BOSS_CROSS *const circle = &fight->crosses[31];
    if (circle->flag != 0) {
        Draw_CircleFill(circle->center, (uint16_t)circle->filled_radius, 2);
        if (circle->flag != 1) {
            Draw_Circle(
                &m_Playfield, circle->center,
                (uint16_t)(circle->ring_distance + circle->filled_radius),
                circle->speed);
        }
    }
    return OK;
}

static RESULT M_DrawForeground(
    BOSS_FIGHT *const fight, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, bool *const palette_changed)
{
    BOSS_STATE *const state = &fight->state;
    BOSS_YUUKA6 *const yuuka = &fight->yuuka6;
    const int16_t left = Math16_Wrap(Math16_ToPixel(state->current.x) - 16);
    const int16_t top = Math16_Wrap(Math16_ToPixel(state->current.y) - 32);
    if (state->phase == 255) {
        return OK;
    }
    if (state->phase == 254) {
        return Boss_DrawPattern(
            patterns, state->sprite, left, top, BOSS_PATTERN_ZOOM);
    }
    if (yuuka->aux_flag != 0) {
        MUST(Boss_DrawPattern(
            patterns, 182 + frame % 16 / 4, Math16_Wrap(left + 24),
            Math16_Wrap(top + 24), BOSS_PATTERN_NORMAL));
    }
    if (state->sprite != 0) {
        MUST(M_DrawPair(
            patterns, state->sprite, left, top, &state->damage,
            &yuuka->body_flash));
        if (yuuka->mirror_state == 2) {
            MUST(M_DrawPair(
                patterns, state->sprite,
                Math16_Wrap(Math16_ToPixel(yuuka->mirror.x) - 16),
                Math16_Wrap(Math16_ToPixel(yuuka->mirror.y) - 32),
                &yuuka->mirror_damage, &yuuka->mirror_flash));
        }
    }
    MUST(Boss_DrawExplosions(patterns, palette_changed));
    LaserPool_Draw();
    return M_DrawEntities(fight, patterns);
}

const BOSS_OPPONENT g_BossYuuka6 = {
    .start_stage = M_StartStage,
    .update = M_Update,
    .draw_foreground = M_DrawForeground,
};
