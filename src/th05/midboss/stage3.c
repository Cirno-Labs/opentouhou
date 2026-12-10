#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"

#include "core/base/assert.h"

#include <string.h>

// The Stage 3 midboss: it descends for 192 frames without taking damage,
// then runs twelve patterns in turn, each a charge, three volleys that push
// it up and a dive that brings it back above the player, invulnerable while
// it dives. Keeps the original's quirks: the aimed stacks skip the speed
// tuning, and after the twelfth pattern it explodes without a bonus.

enum {
    STAGE3_HP = 1400,
    STAGE3_STILL = 208,
    STAGE3_DIVE = 212,
    STAGE3_BLUE = 44,
    STAGE3_RED = 48,
    STAGE3_DIAMOND = 52,
};

static struct {
    uint8_t done;
    uint8_t pattern;
    bool returning;
} m_Attack;

// Spread counts and angles of the aimed stacks' second and third volleys,
// by rank.
static const uint8_t m_AimedSpreads[2][4][2] = {
    { { 1, 1 }, { 2, 4 }, { 3, 3 }, { 4, 4 } },
    { { 1, 1 }, { 3, 5 }, { 4, 5 }, { 5, 4 } },
};

static void M_Dive(MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player)
{
    if (actor->phase_frame % 4 != 0) {
        return;
    }
    if (!m_Attack.returning) {
        actor->sprite++;
        if (actor->sprite >= 220) {
            actor->sprite = 219;
            actor->current.y = Math16_Wrap(actor->current.y + 192);
            actor->current.x = player.x;
            if (actor->current.x < 1024) {
                actor->current.x = 1024;
            } else if (actor->current.x > 5120) {
                actor->current.x = 5120;
            }
            m_Attack.returning = true;
        }
    } else {
        actor->sprite--;
        if (actor->sprite < STAGE3_DIVE) {
            actor->sprite = STAGE3_STILL;
            m_Attack.returning = false;
            actor->phase_frame = 0;
            m_Attack.pattern = 0;
        }
    }
}

static void M_Charge(MIDBOSS_ACTOR *const actor)
{
    BulletPool_AddGatherStack((uint16_t)(actor->phase_frame - 1), 11, 10);
    if (actor->phase_frame == 1) {
        Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        actor->sprite = 210;
    } else if (actor->phase_frame == 16) {
        actor->sprite = 211;
    }
}

// Fires the template, tuned when asked, and recoils 4 pixels up.
static void M_Volley(
    MIDBOSS_ACTOR *const actor, const BULLET_TEMPLATE *const template,
    const bool tune, const BOSS_INPUT *const input, bool *const player_hit)
{
    BulletPool_SetTemplate(template);
    if (tune) {
        BulletPool_TuneTemplate();
    }
    BulletPool_Add(input->player, false, false, player_hit);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    actor->previous.y = actor->current.y;
    actor->current.y = Math16_Wrap(actor->current.y - 64);
}

static void M_SpreadStack(
    BULLET_TEMPLATE *const template, const uint8_t pattern, const uint8_t speed,
    const uint8_t spread, const uint8_t delta)
{
    template->pattern = pattern;
    template->speed = speed;
    template->spread = spread;
    template->spread_delta = delta;
    template->stack = 4;
    template->stack_delta = 8;
}

static void M_Pattern(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame < 32) {
        M_Charge(actor);
        return;
    }
    const int16_t frame = actor->phase_frame;
    if (frame != 32 && frame != 48 && frame != 64) {
        if (frame >= 96) {
            M_Dive(actor, input->player);
        }
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    const size_t volley = (size_t)(frame / 16 - 2);
    bool tune = true;
    if (m_Attack.pattern == 1) {
        static const uint8_t speeds[3] = { 24, 48, 32 };
        static const uint8_t spreads[3][2] = { { 3, 16 }, { 4, 5 }, { 7, 10 } };
        if (volley == 0) {
            template.spawn_type = BULLET_CLOUD_FORWARDS;
            template.group = BULLET_SPREAD_STACK;
            template.angle = 64;
        }
        M_SpreadStack(
            &template, volley == 1 ? STAGE3_RED : STAGE3_BLUE, speeds[volley],
            spreads[volley][0], spreads[volley][1]);
    } else if (m_Attack.pattern == 2) {
        tune = false;
        if (volley == 0) {
            template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
            template.pattern = STAGE3_BLUE;
            template.speed = 24;
            template.group = BULLET_STACK_AIMED;
            template.angle = 0;
        } else {
            ASSERT(input->rank < 4);
            const uint8_t *const spread =
                m_AimedSpreads[volley - 1][input->rank];
            template.group = BULLET_SPREAD_STACK_AIMED;
            template.pattern = volley == 1 ? STAGE3_RED : STAGE3_BLUE;
            template.spread = spread[0];
            template.spread_delta = spread[1];
        }
        template.stack = 8;
        template.stack_delta = 8;
    } else {
        if (volley == 0) {
            template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
            template.pattern = STAGE3_DIAMOND;
            template.group = BULLET_SPREAD;
            template.angle = 64;
        }
        if (volley != 2) {
            template.speed = 48;
        }
        template.spread = volley == 1 ? 21 : 16;
        template.spread_delta = volley == 1 ? 4 : 8;
    }
    M_Volley(actor, &template, tune, input, player_hit);
}

static RESULT M_Update(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.origin = actor->current;
    BulletPool_SetTemplate(&template);
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = actor->current;
    BulletPool_SetGatherTemplate(&gather);
    actor->phase_frame = Math16_Wrap(actor->phase_frame + 1);
    const MATH16_VECTOR radius = { 384, 384 };
    if (actor->phase == 0) {
        Midboss_Move(actor);
        Midboss_Hit(actor, input, radius, AUDIO_EFFECT_INVINCIBLE_HIT);
        if (actor->phase_frame >= 192) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->angle = 0;
            m_Attack.returning = false;
            m_Attack.pattern = 1;
            m_Attack.done = 1;
            actor->velocity.x = 0;
        }
    } else if (actor->phase == 1) {
        actor->previous = actor->current;
        bool finished = false;
        if (m_Attack.pattern != 0) {
            M_Pattern(actor, input, player_hit);
        } else if (actor->phase_frame >= 32) {
            m_Attack.pattern = (uint8_t)(m_Attack.done % 3 + 1);
            m_Attack.done++;
            actor->phase_frame = 0;
            finished = m_Attack.done >= 13;
        }
        if (!finished && actor->sprite < STAGE3_DIVE) {
            Midboss_Damage(actor, input, radius);
        }
        if (!finished && actor->hp <= 0) {
            BulletPool_SetZap(1);
            Midboss_Bonus(actor, 15);
            ItemPool_Add(actor->current, ITEM_LIFE);
        }
        if (finished || actor->hp <= 0) {
            Midboss_Explode(actor, 128, 48);
        }
    } else {
        Midboss_Defeat(actor);
        Hud_UpdateHp(actor->hp, STAGE3_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, STAGE3_HP);
    *homing = actor->current;
    return OK;
}

static RESULT M_Draw(
    MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t frame, const bool scroll_active)
{
    if (actor->phase == MIDBOSS_EXPLODE) {
        return Midboss_DrawDefeat(actor, patterns, scroll_active);
    }
    if (actor->phase > MIDBOSS_EXPLODE || actor->current.y < 0) {
        return OK;
    }
    const uint16_t pattern = actor->sprite == STAGE3_STILL
        ? STAGE3_STILL + frame % 16 / 8
        : actor->sprite;
    return Midboss_DrawBody(actor, patterns, pattern, scroll_active);
}

static void M_Begin(void)
{
    memset(&m_Attack, 0, sizeof(m_Attack));
}

const MIDBOSS_STRATEGY g_MidbossStage3 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
