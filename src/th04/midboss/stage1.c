#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/hud.h"
#include "th04/midboss.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

static uint8_t m_Angle;
static int16_t m_VramY;

static const uint16_t m_TileOffsets[2][4] = {
    { 0x4b4a, 0x504a, 0x1e4c, 0x234c },
    { 0x554a, 0x5a4a, 0x284c, 0x2d4c },
};

static RESULT M_Tiles(const MIDBOSS_ACTOR *const actor, const uint8_t set)
{
    const MATH16_VECTOR center = actor->current;
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) {
            Math16_Wrap(center.x - 256),
            Math16_Wrap(center.y - 256),
        },
        m_TileOffsets[set][0]));
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) },
        m_TileOffsets[set][1]));
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) { Math16_Wrap(center.x - 256), center.y },
        m_TileOffsets[set][2]));
    return Background_SetTileVram(center, m_TileOffsets[set][3]);
}

static RESULT M_Pair(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player,
    bool *const player_hit)
{
    if (actor->current.y >= 4096) {
        return OK;
    }
    if (actor->phase_frame == 1) {
        m_Angle = 1;
    }
    if (actor->phase_frame % 8 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.pattern = 76;
    value.angle = m_Angle;
    value.speed = 32;
    value.group = BULLET_SINGLE;
    value.special_motion = BULLET_MOTION_NONE;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    MUST(BulletPool_Add(player, true, false, player_hit));
    value = g_BulletPool->template;
    value.angle = (uint8_t)(128 - m_Angle);
    BulletPool_SetTemplate(&value);
    MUST(BulletPool_Add(player, true, false, player_hit));
    m_Angle += 12;
    return OK;
}

static RESULT M_Update(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player, const bool bombing,
    const bool scroll_active, const uint16_t frame, MATH16_VECTOR *const homing,
    bool *const player_hit)
{
    if (actor->phase == 0) {
        actor->velocity.y = -16;
        Midboss_Move(actor);
        MUST(M_Tiles(actor, 0));
        Midboss_Advance(actor);
        if (actor->phase_frame >= 288) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->velocity.y = 2;
            MUST(M_Tiles(actor, 1));
            actor->sprite = 136;
            actor->current.y = Math16_Wrap(actor->current.y - 64);
            actor->current.y =
                Math16_Wrap(actor->current.y + g_Background->fraction);
            m_VramY = Midboss_PhysicalY(actor->current.y, scroll_active);
            SparkPool_AddCircle(actor->current, 48, 32);
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
    } else if (actor->phase == 1 || actor->phase == 2) {
        const uint8_t phase = actor->phase;
        Midboss_Move(actor);
        *homing = actor->current;
        Midboss_Advance(actor);
        if (phase == 1) {
            if (actor->sprite < 139) {
                if (actor->phase_frame % 8 == 0) {
                    actor->sprite++;
                }
            } else if (actor->phase_frame >= 96) {
                actor->phase = 2;
                actor->phase_frame = 0;
                actor->sprite = 140;
                actor->current.y = Math16_Wrap(actor->current.y - 256);
                m_VramY = Midboss_PhysicalY(
                    Math16_Wrap(actor->current.y - 256), scroll_active);
                SparkPool_AddCircle(actor->current, 48, 32);
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
        } else if (actor->sprite < 146) {
            if (actor->phase_frame % 8 == 0) {
                actor->sprite += 2;
            }
        } else {
            actor->phase = 3;
            actor->phase_frame = 0;
        }
        Midboss_Hit(
            actor,
            phase == 1 //
                ? (MATH16_VECTOR) { 256, 192 }
                : (MATH16_VECTOR) { 384, 256 },
            AUDIO_EFFECT_INVINCIBLE_HIT, bombing, frame);
    } else if (actor->phase == 3) {
        Midboss_Move(actor);
        bool defeated = g_Background->speed > 2;
        if (!defeated) {
            *homing = actor->current;
            Midboss_Advance(actor);
            const int16_t damage = Math16_Wrap(ShotPool_Hit(
                actor->current, (MATH16_VECTOR) { 384, 256 }, false, bombing,
                frame));
            BULLET_TEMPLATE value = g_BulletPool->template;
            value.spawn_type = BULLET_PELLET;
            value.origin = actor->current;
            value.origin.y = Math16_Wrap(value.origin.y - 16);
            BulletPool_SetTemplate(&value);
            MUST(M_Pair(actor, player, player_hit));
            if (damage != 0) {
                actor->hp = Math16_Wrap(actor->hp - damage);
                if (actor->hp > 0) {
                    actor->damaged = 1;
                    Audio_PlayEffect(AUDIO_EFFECT_HIT);
                } else {
                    BulletPool_SetZap(1);
                    Midboss_Bonus(actor, 5);
                    defeated = true;
                }
            }
        }
        if (defeated) {
            actor->phase = MIDBOSS_EXPLODE;
            actor->sprite = 4;
            actor->phase_frame = 0;
            actor->velocity.y = 0;
            SparkPool_AddCircle(actor->current, 128, 48);
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Background_SetSpeed(4);
        }
    } else {
        Midboss_Defeat(actor);
    }
    Hud_UpdateHp(actor->hp, 620);
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const PATTERN_IMAGE patterns[256],
    const uint16_t frame, const bool scroll_active)
{
    const int16_t left = Math16_ToPixel(actor->current.x);
    if (actor->phase == 1) {
        return Midboss_DrawPattern(
            patterns, actor->sprite, left + 16,
            Midboss_PhysicalY(actor->current.y, scroll_active), false);
    }
    if (actor->phase == 2 || actor->phase == 3) {
        const bool white = actor->phase == 3 && actor->damaged != 0;
        const uint16_t first = actor->phase == 2
            ? actor->sprite
            : (uint16_t)((frame >> 3) % 5 + 147);
        const uint16_t second = actor->phase == 2 ? actor->sprite + 1 : 146;
        MUST(Midboss_DrawPattern(
            patterns, first, left,
            Midboss_PhysicalY(
                Math16_Wrap(actor->current.y - 256), scroll_active),
            white));
        MUST(Midboss_DrawPattern(
            patterns, second, left,
            Midboss_PhysicalY(
                Math16_Wrap(actor->current.y + 256), scroll_active),
            white));
        if (white) {
            actor->damaged = 0;
        }
    } else if (actor->phase == MIDBOSS_EXPLODE) {
        MUST(Midboss_DrawDefeat(actor, patterns, scroll_active));
    }
    return OK;
}

static void M_Begin(void)
{
    m_Angle = 0;
    m_VramY = 0;
}

const MIDBOSS_STRATEGY g_MidbossStage1 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
