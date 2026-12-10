#include "th04/audio.h"
#include "th04/bullet_pool.h"
#include "th04/item_pool.h"
#include "th04/midboss.h"

#include "pc98/zun/random.h"

static void M_Orbit(MIDBOSS_ACTOR *const actor)
{
    actor->previous = actor->current;
    actor->current.x = Math16_PolarX(3072, actor->hp, actor->angle);
    actor->current.y = Math16_PolarY(1536, actor->hp, actor->angle);
    actor->angle -= 2;
}

static void M_Wave(MIDBOSS_ACTOR *const actor)
{
    actor->previous = actor->current;
    if (actor->phase_frame == 1) {
        actor->velocity.x = 16;
        actor->angle = 0;
    }
    actor->current.x = Math16_Wrap(actor->current.x + actor->velocity.x);
    if (actor->phase <= 5
        && (actor->current.x <= 256 || actor->current.x >= 5888)) {
        actor->velocity.x = Math16_Wrap(-actor->velocity.x);
    }
    actor->current.y = Math16_PolarY(1536, actor->hp, actor->angle);
    actor->angle += 2;
}

static RESULT M_Ring(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player, const bool cloud,
    const bool dual, const uint16_t frame, bool *const player_hit)
{
    if (frame % 16 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (cloud) {
        value.spawn_type = BULLET_CLOUD_BACKWARDS;
        value.pattern = 57;
    }
    value.group = BULLET_RING;
    value.count = 32;
    value.angle = (uint8_t)Random_RingU16();
    value.speed = cloud //
        ? (uint8_t)(actor->phase_frame / 4 + 10)
        : dual //
            ? 32
            : 48;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    MUST(BulletPool_Add(player, false, false, player_hit));
    if (cloud) {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    } else if (dual) {
        value = g_BulletPool->template;
        value.group = BULLET_RING;
        value.count = 16;
        value.angle = (uint8_t)Random_RingU16();
        value.speed = 48;
        BulletPool_SetTemplate(&value);
        BulletPool_TuneTemplate();
        MUST(BulletPool_Add(player, false, false, player_hit));
    }
    return OK;
}

static RESULT M_Bounce(
    const MATH16_VECTOR player, const uint16_t frame, bool *const player_hit)
{
    if (frame % 16 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.special_motion = BULLET_BOUNCE_X_TOP;
    value.group = BULLET_SPREAD;
    value.count = 5;
    value.delta = 12;
    value.pattern = 59;
    value.speed = 32;
    value.angle = (uint8_t)((Random_RingU16() & 15) + 184);
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    BulletPool_SetSpecialControl(2);
    MUST(BulletPool_Add(player, true, false, player_hit));
    Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    return OK;
}

static RESULT M_Events(
    const MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player,
    bool *const player_hit)
{
    switch (actor->phase_frame) {
    case 250:
    case 258:
    case 266:
    case 274:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_DREAM);
        break;
    case 290:
    case 298:
    case 306:
    case 314:
    case 390:
    case 398:
    case 406:
    case 414:
    case 490:
    case 498:
    case 506:
    case 514: {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.group = BULLET_SPREAD_AIMED;
        value.count = 5;
        value.delta = 6;
        value.angle = 0;
        value.speed = 64;
        BulletPool_SetTemplate(&value);
        BulletPool_TuneTemplate();
        MUST(BulletPool_Add(player, false, false, player_hit));
        break;
    }
    case 350:
    case 358:
    case 366:
    case 374:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_BIG_POWER);
        break;
    case 450:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_LIFE);
        break;
    }
    return OK;
}

static RESULT M_Update(
    MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player, const bool bombing,
    const bool scroll_active, const uint16_t frame, MATH16_VECTOR *const homing,
    bool *const player_hit)
{
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin = actor->current;
    value.spawn_type = BULLET_PELLET;
    BulletPool_SetTemplate(&value);
    if (actor->phase <= 2) {
        M_Orbit(actor);
        Midboss_Advance(actor);
        if (actor->phase == 1) {
            if (actor->hp < 896) {
                actor->hp = Math16_Wrap(actor->hp + 8);
            }
        } else if (actor->hp > 128) {
            actor->hp = Math16_Wrap(actor->hp - 32);
        }
        if (actor->phase_frame >= 128) {
            MUST(M_Ring(
                actor, player, actor->phase == 2, false, frame, player_hit));
            if (actor->phase_frame >= 320) {
                actor->phase_frame = 0;
                actor->phase++;
            }
        }
    } else if (actor->phase == 3) {
        if (actor->phase_frame < 128) {
            M_Orbit(actor);
        } else {
            M_Wave(actor);
            MUST(M_Bounce(player, frame, player_hit));
            if (actor->hp < 768) {
                actor->hp = Math16_Wrap(actor->hp + 8);
            }
        }
        Midboss_Advance(actor);
        if (actor->phase_frame >= 640) {
            actor->phase_frame = 0;
            actor->phase++;
        }
    } else if (actor->phase == 4 || actor->phase == 5) {
        const uint8_t phase = actor->phase;
        M_Wave(actor);
        if (phase == 4) {
            if (actor->phase_frame >= 160) {
                MUST(M_Ring(actor, player, false, true, frame, player_hit));
            }
        } else {
            MUST(M_Events(actor, player, player_hit));
        }
        Midboss_Advance(actor);
        if (actor->phase_frame >= (phase == 4 ? 440 : 520)) {
            actor->phase_frame = 2;
            actor->phase++;
        }
    } else if (actor->phase == 6) {
        M_Wave(actor);
        Midboss_Advance(actor);
        if (actor->current.x <= -256 || actor->current.x >= 6400) {
            Midboss_Reset();
        }
    }
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, const bool scroll_active)
{
    if (actor->current.y <= -256 || actor->current.x <= -256
        || actor->current.x >= 6272) {
        return OK;
    }
    return Midboss_DrawPattern(
        patterns, 148 + frame % 16 / 4, Math16_ToPixel(actor->current.x) + 16,
        Midboss_PhysicalY(actor->current.y, scroll_active), false);
}

const MIDBOSS_STRATEGY g_MidbossExtra = {
    .update = M_Update,
    .draw = M_Draw,
};
