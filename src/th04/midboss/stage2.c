#include "th04/audio.h"
#include "th04/bullet_pool.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/midboss.h"
#include "th04/spark_pool.h"

#include "pc98/zun/random.h"

static uint8_t m_Pattern;
static uint8_t m_Direction;
static uint8_t m_Count;

static RESULT M_Pattern(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player,
    bool *const player_hit)
{
    const int16_t frame = actor->phase_frame;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (m_Pattern == 0) {
        if (frame % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle = (uint8_t)((m_Direction << 5) + 32);
            if ((frame / 8 & 1) != 0) {
                value.spawn_type = BULLET_CLOUD_FORWARDS;
                value.pattern = 57;
                value.group = BULLET_SINGLE;
                value.speed = 42;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(BulletPool_Add(player, false, false, player_hit));
                value = g_BulletPool->template;
                value.delta = 15;
            } else {
                value.delta = 10;
            }
            value.group = BULLET_SPREAD;
            value.count = 6;
            value.speed = 36;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
        }
    } else if (m_Pattern == 1) {
        if (frame % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle = (uint8_t)((m_Direction << 5) + 32);
            value.speed = (uint8_t)(frame / 2 + 32);
            value.group = BULLET_RING;
            value.count = 32;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
        }
    } else if (m_Pattern == 2) {
        if (frame % 4 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.speed = 64;
            value.group = BULLET_SINGLE;
            value.angle = (uint8_t)((m_Direction << 5) + 8);
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Direction << 5) + 16);
            BulletPool_SetTemplate(&value);
            MUST(BulletPool_Add(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Direction << 5) + 56);
            BulletPool_SetTemplate(&value);
            MUST(BulletPool_Add(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Direction << 5) + 48);
            BulletPool_SetTemplate(&value);
            MUST(BulletPool_Add(player, false, false, player_hit));
        }
    } else if (m_Pattern == 3) {
        const int16_t relative = Math16_Wrap(frame - 1);
        if (relative == 0) {
            actor->angle = Midboss_Aim(actor, player);
        }
        if (relative % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.speed = 40;
            value.group = BULLET_SPREAD;
            value.count = 5;
            value.delta = 16;
            value.angle = actor->angle;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.speed = 10;
            value.angle = Midboss_Aim(actor, player);
            value.pattern = 76;
            value.group = BULLET_SINGLE;
            value.special_motion = BULLET_MOTION_NONE;
            BulletPool_SetTemplate(&value);
        }
        if (relative % 32 >= 24) {
            value = g_BulletPool->template;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed += 10;
            BulletPool_SetTemplate(&value);
            MUST(BulletPool_Add(player, true, false, player_hit));
        }
    }
    const bool finished = m_Pattern == 3 //
        ? Math16_Wrap(frame - 1) >= 64
        : frame >= (m_Pattern == 0 ? 64 : 32);
    if (m_Pattern < 4 && finished) {
        actor->phase_frame = 0;
        m_Pattern = 255;
    }
    return OK;
}

static bool M_Pause(MIDBOSS_ACTOR *const actor)
{
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = actor->current;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherStack(
        (uint16_t)Math16_Wrap(actor->phase_frame - 48), 15, 7);
    if (actor->phase_frame == 48) {
        actor->velocity.x = 0;
    } else if (actor->phase_frame == 52) {
        actor->phase_frame = 0;
        if (m_Direction == 1) {
            actor->sprite = 0;
        }
        m_Count++;
        m_Pattern = m_Count & 3;
        return m_Count > 16;
    } else if (actor->phase_frame == 1) {
        gather = g_BulletPool->gather_template;
        gather.ring_points = 8;
        gather.radius = 1536;
        BulletPool_SetGatherTemplate(&gather);
        if (m_Direction == 1) {
            if ((Random_RingU16() & 1) != 0) {
                actor->sprite = 1;
                m_Direction = 0;
                actor->velocity.x = -48;
            } else {
                actor->sprite = 2;
                m_Direction = 2;
                actor->velocity.x = 48;
            }
        } else if (m_Direction == 0) {
            m_Direction = 1;
            actor->velocity.x = 48;
            actor->sprite = 2;
        } else if (m_Direction == 2) {
            m_Direction = 1;
            actor->velocity.x = -48;
            actor->sprite = 1;
        }
    }
    return false;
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
        if (actor->phase_frame >= 96) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Pattern = 0;
            m_Direction = 1;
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
        bool defeated = false;
        if (m_Pattern == 255) {
            defeated = M_Pause(actor);
        } else {
            MUST(M_Pattern(actor, player, player_hit));
        }
        if (!defeated) {
            const int16_t damage = Midboss_Hit(
                actor, (MATH16_VECTOR) { 384, 384 },
                AUDIO_EFFECT_INVINCIBLE_HIT, bombing, frame);
            if (damage != 0) {
                actor->hp = Math16_Wrap(actor->hp - damage);
                actor->damaged = 1;
                if (actor->hp > 0) {
                    Audio_PlayEffect(AUDIO_EFFECT_HIT);
                } else {
                    BulletPool_SetZap(1);
                    Midboss_Bonus(actor, (uint16_t)(18 - m_Count));
                    ItemPool_Add(actor->current, ITEM_BOMB);
                    EffectPool_StartShake(12);
                    defeated = true;
                }
            }
        }
        if (defeated) {
            actor->phase = 2;
            actor->sprite = 0;
            actor->phase_frame = 0;
            actor->velocity.x = 0;
            actor->velocity.y = -16;
            SparkPool_AddCircle(actor->current, 128, 48);
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
        }
    } else if (actor->phase == 2) {
        Midboss_Move(actor);
        Midboss_Advance(actor);
        if (actor->current.y <= 0) {
            actor->phase++;
            actor->hp = 0;
        }
        if (frame % 16 == 0) {
            SparkPool_AddCircle(actor->current, 128, 16);
        }
    } else {
        Midboss_Reset();
    }
    Hud_UpdateHp(actor->hp, 750);
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, const bool scroll_active)
{
    if (actor->current.y <= 0 || actor->phase > 2) {
        return OK;
    }
    FAIL_IF(actor->sprite > 2, "Unowned Stage 2 midboss sprite selection");
    const uint16_t pattern = actor->sprite == 0
        ? 146 + (frame % 16) / 4
        : 148 + actor->sprite * 2 + (frame % 8) / 4;
    return Midboss_DrawBody(actor, patterns, pattern, scroll_active);
}

static void M_Begin(void)
{
    m_Pattern = 0;
    m_Direction = 0;
    m_Count = 0;
}

const MIDBOSS_STRATEGY g_MidbossStage2 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
