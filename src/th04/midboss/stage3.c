#include "th04/audio.h"
#include "th04/bullet_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/midboss.h"
#include "th04/spark_pool.h"

#include "core/base/utils.h"
#include "pc98/zun/random.h"

static uint8_t m_Pattern;
static uint8_t m_Mirror;
static uint8_t m_Count;

static const uint8_t m_FlightAngles[] = {
    24, 104, 152, 232, 0, 96, 160, 64, 224, 128, 32, 96,
};

static RESULT M_Pattern(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player,
    bool *const player_hit)
{
    const int16_t frame = actor->phase_frame;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (m_Pattern == 0) {
        if (frame == 2) {
            actor->angle = Midboss_Aim(actor, player);
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 57;
            value.group = BULLET_RING;
            value.count = 32;
            value.speed = 40;
            value.angle = 0;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
        }
        if (frame % 4 == 0) {
            value = g_BulletPool->template;
            value.group = BULLET_SPREAD;
            value.count = 2;
            value.delta = 12;
            value.speed = 52;
            value.angle = actor->angle;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    } else if (m_Pattern == 1) {
        if (frame >= 32) {
            m_Pattern = 255;
            actor->phase_frame = 0;
            value.spawn_type = BULLET_CLOUD_BACKWARDS;
            value.pattern = 57;
            value.group = BULLET_RING;
            value.count = 32;
            value.speed = 40;
            value.angle = (uint8_t)Random_RingU16();
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
    } else if (m_Pattern == 2) {
        if (frame == 1) {
            actor->angle = 128;
        }
        if (frame % 2 == 0) {
            value.group = BULLET_SPREAD;
            value.count = 2;
            value.delta = 18;
            value.speed = 46;
            value.angle = actor->angle;
            actor->angle -= 8;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    } else if (m_Pattern == 3) {
        if (frame == 1) {
            actor->angle = (uint8_t)Random_RingU16();
        }
        if (frame % 6 == 0) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 76;
            value.group = BULLET_RING;
            value.speed = 32;
            value.angle = actor->angle;
            value.count = 24;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(BulletPool_Add(player, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            actor->angle += 6;
        }
    }
    if (m_Pattern < 4 && frame >= 32) {
        m_Pattern = 255;
        actor->phase_frame = 0;
    }
    return OK;
}

static RESULT M_Pause(MIDBOSS_ACTOR *const actor)
{
    if (m_Count < ARRAY_SIZE(m_FlightAngles)) {
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.center = actor->current;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherStack(
            (uint16_t)Math16_Wrap(actor->phase_frame - 64), 15, 9);
        if (actor->phase_frame == 64) {
            actor->velocity.x = actor->velocity.y = 0;
        } else if (actor->phase_frame == 68) {
            actor->phase_frame = 0;
            m_Pattern = m_Count & 3;
            actor->sprite = 0;
        }
    }
    if (actor->phase_frame == 1) {
        FAIL_IF(
            m_Count >= ARRAY_SIZE(m_FlightAngles),
            "Midboss flight angle outside table");
        uint8_t angle = m_FlightAngles[m_Count];
        if (m_Mirror != 0) {
            angle = (uint8_t)(128 - angle);
        }
        actor->velocity = Math16_ToVector(32, angle);
        m_Count++;
        actor->sprite = 1;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
    }
    return OK;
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
        if (actor->phase_frame >= 20) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Pattern = Random_RingU16() & 3;
            m_Mirror = Random_RingU16() & 1;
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
            MUST(M_Pause(actor));
        } else {
            MUST(M_Pattern(actor, player, player_hit));
        }
        if (actor->current.y >= 5888 || actor->current.x <= 0
            || actor->current.x >= 6144) {
            actor->phase = 3;
        }
        const int16_t damage = Midboss_Hit(
            actor, (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_HIT, bombing,
            frame);
        if (damage != 0) {
            actor->hp = Math16_Wrap(actor->hp - damage);
            actor->damaged = 1;
            if (actor->hp <= 0) {
                BulletPool_SetZap(1);
                Midboss_Bonus(actor, (uint16_t)(20 - m_Count));
                actor->phase = MIDBOSS_EXPLODE;
                actor->sprite = 4;
                actor->phase_frame = 0;
                actor->velocity.x = 0;
                SparkPool_AddCircle(actor->current, 96, 48);
                Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
                ItemPool_Add(actor->current, ITEM_LIFE);
            }
        }
    } else {
        Midboss_Defeat(actor);
    }
    Hud_UpdateHp(actor->hp, 850);
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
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
    uint16_t pattern = 144;
    if (actor->sprite == 1) {
        pattern += actor->phase_frame % 32 < 16
            ? actor->phase_frame % 16 / 4
            : 3 - actor->phase_frame % 16 / 4;
    }
    return Midboss_DrawBody(actor, patterns, pattern, scroll_active);
}

static void M_Begin(void)
{
    m_Pattern = 0;
    m_Mirror = 0;
    m_Count = 0;
}

const MIDBOSS_STRATEGY g_MidbossStage3 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
