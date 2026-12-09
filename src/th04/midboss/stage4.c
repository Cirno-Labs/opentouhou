#include "th04/audio.h"
#include "th04/bullet_pool.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/midboss.h"
#include "th04/spark_pool.h"

#include "pc98/zun/random.h"

static uint8_t m_Pattern;
static uint8_t m_Count;
static uint8_t m_Unknown;
static uint8_t m_AimToggle;

static RESULT M_Pattern(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player,
    bool *const player_hit)
{
    const int16_t frame = actor->phase_frame;
    const uint8_t pattern = m_Pattern;
    if (pattern >= 4) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (frame <= 24) {
        actor->sprite = (uint8_t)(frame / 8);
        if (frame == 24) {
            Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
            if (pattern == 2) {
                value.angle = actor->current.x < 3072 ? 54 : 86;
                BulletPool_SetTemplate(&value);
                m_AimToggle++;
            } else if (pattern == 3) {
                value.angle = 224;
                BulletPool_SetTemplate(&value);
            }
        }
        return OK;
    }
    if (pattern == 0) {
        if (frame < 128) {
            if ((frame & 3) == 0) {
                value.group = BULLET_SPREAD_AIMED;
                value.count = 2;
                value.delta = 6;
                value.speed = (uint8_t)(Random_RingU16() % 24 + 32);
                value.angle = (uint8_t)(Random_RingU16() % 96 - 48);
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(BulletPool_Add(player, false, false, player_hit));
                value = g_BulletPool->template;
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 58;
                value.speed = (uint8_t)(Random_RingU16() % 24 + 32);
                value.angle = (uint8_t)(Random_RingU16() % 96 - 48);
                BulletPool_SetTemplate(&value);
                MUST(BulletPool_Add(player, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (frame < 152) {
            actor->sprite = (uint8_t)((159 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Pattern = 255;
        }
    } else if (pattern == 1) {
        if (frame <= 120) {
            if ((frame & 7) == 0) {
                value.group = BULLET_SPREAD_AIMED;
                value.count = (uint8_t)((Random_RingU16() & 3) * 2 + 1);
                value.delta = (uint8_t)((Random_RingU16() & 7) + 10);
                value.speed = 50;
                value.angle = 0;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(BulletPool_Add(player, false, true, player_hit));
            }
            const uint8_t mod32 = (uint16_t)(frame - 25) & 31;
            if (mod32 == 0) {
                actor->angle = Midboss_Aim(actor, player);
            }
            if ((mod32 & 3) == 0) {
                value = g_BulletPool->template;
                value.spawn_type = BULLET_SPRITE;
                value.group = BULLET_SINGLE;
                value.pattern = 92;
                value.speed = (uint8_t)(mod32 * 3 + 40);
                value.angle = actor->angle;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(BulletPool_Add(player, false, true, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (frame < 144) {
            actor->sprite = (uint8_t)((151 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Pattern = 255;
        }
    } else if (pattern == 2) {
        if (frame <= 136) {
            if (((frame - 25) & 15) == 0) {
                value.group = BULLET_STACK;
                value.angle = (m_AimToggle & 1) != 0
                    ? Midboss_Aim(actor, player)
                    : (uint8_t)(value.angle - 8);
                const uint8_t previous_angle = value.angle;
                BulletPool_SetTemplate(&value);
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 58;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                value = g_BulletPool->template;
                value.speed = 16;
                value.count = 12;
                value.delta = 7;
                BulletPool_SetTemplate(&value);
                MUST(BulletPool_Add(player, false, true, player_hit));
                value = g_BulletPool->template;
                value.angle = (uint8_t)((actor->current.x > 3072 ? -96 : 96)
                                        - value.angle);
                BulletPool_SetTemplate(&value);
                MUST(BulletPool_Add(player, false, true, player_hit));
                value = g_BulletPool->template;
                value.angle = previous_angle;
                BulletPool_SetTemplate(&value);
            }
        } else if (frame < 160) {
            actor->sprite = (uint8_t)((165 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Pattern = 255;
        }
    } else if (frame < 128) {
        if ((frame & 2) == 0) {
            value.group = BULLET_SPREAD;
            value.count = 3;
            value.delta = 6;
            value.speed = 60;
            if (actor->current.x < 3072) {
                value.angle = (uint8_t)(128 - value.angle);
            }
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
            value = g_BulletPool->template;
            if (actor->current.x < 3072) {
                value.angle = (uint8_t)(128 - value.angle);
            }
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle += 6;
            BulletPool_SetTemplate(&value);
        }
    } else if (frame < 152) {
        actor->sprite = (uint8_t)((159 - frame) / 8);
    } else {
        actor->phase_frame = 0;
        m_Pattern = 255;
    }
    return OK;
}

static void M_Pause(MIDBOSS_ACTOR *const actor)
{
    if (actor->phase_frame == 1) {
        actor->velocity.x = actor->current.x >= 2880 ? -64 : 64;
    } else if (m_Count < 8) {
        if (actor->current.x <= 768 || actor->current.x >= 5376) {
            actor->velocity.x = 0;
            actor->phase_frame = 0;
            m_Count++;
            m_Pattern = m_Count & 3;
        }
    } else if (actor->current.x <= -512 || actor->current.x >= 6656) {
        actor->phase = 3;
    }
}

static RESULT M_Update(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player, const bool bombing,
    const bool scroll_active, const uint16_t frame, MATH16_VECTOR *const homing,
    bool *const player_hit)
{
    *homing = actor->current;
    if (actor->phase == 0) {
        Midboss_Move(actor);
        Midboss_Advance(actor);
        Midboss_Hit(
            actor, (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_INVINCIBLE_HIT,
            bombing, frame);
        if (actor->phase_frame >= 48) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Unknown = 0;
            m_Pattern = 0;
            m_Count = 0;
        }
    } else if (actor->phase == 1) {
        Midboss_Move(actor);
        Midboss_Advance(actor);
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin = actor->current;
        value.origin.y = Math16_Wrap(value.origin.y - 256);
        BulletPool_SetTemplate(&value);
        if (m_Pattern == 255) {
            M_Pause(actor);
        } else {
            MUST(M_Pattern(actor, player, player_hit));
        }
        if (actor->current.y >= 5888 || actor->current.x <= 0
            || actor->current.x >= 6144) {
            actor->phase = MIDBOSS_FINISHED;
        }
        const int16_t damage = Midboss_Hit(
            actor, (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_HIT, bombing,
            frame);
        if (damage != 0) {
            actor->hp = Math16_Wrap(actor->hp - damage);
            actor->damaged = 1;
            if (actor->hp <= 0) {
                BulletPool_SetZap(1);
                Midboss_Bonus(actor, (uint16_t)(30 - m_Count));
                EffectPool_StartShake(12);
                actor->phase = MIDBOSS_EXPLODE;
                actor->sprite = 4;
                actor->phase_frame = 0;
                actor->velocity.x = 0;
                SparkPool_AddCircle(actor->current, 96, 48);
                Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
                ItemPool_Add(
                    actor->current,
                    actor->start_frame == 2800 ? ITEM_BOMB : ITEM_LIFE);
            }
        }
    } else if (actor->phase == MIDBOSS_EXPLODE) {
        actor->velocity.x = actor->velocity.y = 0;
        Midboss_Move(actor);
        Midboss_Advance(actor);
        if (actor->phase_frame % 16 == 0) {
            actor->sprite++;
            if (actor->sprite >= 12) {
                actor->phase++;
                actor->hp = 0;
            }
        }
    } else {
        Midboss_Reset();
        if (actor->start_frame == 2800) {
            actor->start_frame = 5600;
            actor->current = (MATH16_VECTOR) { 3840, -512 };
            actor->previous = actor->current;
            actor->velocity = (MATH16_VECTOR) { -64, 32 };
            actor->hp = 1200;
            actor->sprite = 0;
            actor->phase_frame = 0;
            return OK;
        }
    }
    Hud_UpdateHp(actor->hp, 1200);
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const PATTERN_IMAGE patterns[256],
    const uint16_t frame, const bool scroll_active)
{
    if (actor->current.y <= 0 || actor->current.y >= 5888
        || actor->current.x <= 0 || actor->current.x >= 6144) {
        return OK;
    }
    if (actor->phase == MIDBOSS_EXPLODE) {
        return Midboss_DrawDefeat(actor, patterns, scroll_active);
    }
    if (actor->phase > 2) {
        return OK;
    }
    const uint16_t pattern =
        156 + actor->sprite + (actor->current.x >= 3072 ? 4 : 0);
    return Midboss_DrawBody(actor, patterns, pattern, scroll_active);
}

static void M_Begin(void)
{
    m_Pattern = 0;
    m_Count = 0;
    m_Unknown = 0;
    m_AimToggle = 1;
}

const MIDBOSS_STRATEGY g_MidbossStage4 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
