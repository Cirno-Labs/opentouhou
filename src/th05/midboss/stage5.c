#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"

#include "pc98/zun/random.h"

#include <string.h>

// The Stage 5 midboss: it descends for 192 frames without taking damage,
// then runs sixteen patterns in turn, blue spreads, green rings and aimed
// stacks, each after a charge that aims at the player, with a 64-pixel
// dash between them that follows left, right, right, left. Keeps the
// original's quirks: none of its patterns tune their speed, the blue
// spreads keep the charge's aim, and after the sixteenth pattern it
// explodes without a bonus.

enum {
    STAGE5_HP = 1550,
    STAGE5_CHARGE = 212,
    STAGE5_SHOOT_LAST = 219,
};

typedef bool (*STAGE5_PATTERN)(
    const MIDBOSS_ACTOR *actor, const BOSS_INPUT *input, bool *player_hit);

static struct {
    STAGE5_PATTERN pattern;
    uint8_t done;
    bool attacking;
    uint8_t step;
} m_Attack;

static void M_Fire(
    const BULLET_TEMPLATE *const template, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(input->player, false, false, player_hit);
}

static bool M_BlueSpreads(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame % 4 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.pattern = 116;
        template.speed = 88;
        template.group = BULLET_SPREAD;
        template.spread = 13;
        template.spread_delta = 7;
        M_Fire(&template, input, player_hit);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return actor->phase_frame >= 96;
}

static bool M_GreenRings(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame % 4 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_NO_DECELERATE;
        template.pattern = 68;
        template.speed = 32;
        template.group = BULLET_RING;
        template.spread = 16;
        const int16_t x = (int16_t)(Random_RingU16() % 1024 - 512);
        template.origin.x = Math16_Wrap(template.origin.x + x);
        const int16_t y = (int16_t)(Random_RingU16() % 1024 - 512);
        template.origin.y = Math16_Wrap(template.origin.y + y);
        template.angle = (uint8_t)Random_RingU16();
        M_Fire(&template, input, player_hit);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return actor->phase_frame >= 96;
}

static bool M_AimedStacks(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame == 32) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.pattern = 0;
        template.group = BULLET_SPREAD_STACK_AIMED;
        template.angle = 0;
        template.spread = 5;
        template.spread_delta = 10;
        template.stack = 5;
        template.stack_delta = 6;
        template.speed = 32;
        M_Fire(&template, input, player_hit);
        template = g_BulletPool->template;
        template.group = BULLET_RING_STACK_AIMED;
        template.stack_delta = 4;
        template.spread = 32;
        M_Fire(&template, input, player_hit);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    return actor->phase_frame >= 64;
}

static const STAGE5_PATTERN m_Patterns[3] = {
    M_BlueSpreads,
    M_GreenRings,
    M_AimedStacks,
};

// Charges for 32 frames while it aims, then runs the pattern.
static void M_Attack(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame < 32) {
        BulletPool_AddGatherStack((uint16_t)(actor->phase_frame - 16), 3, 2);
        if (actor->phase_frame == 16) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        if (actor->phase_frame == 20 || actor->phase_frame == 24
            || actor->phase_frame == 28) {
            actor->sprite++;
        }
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.angle = Midboss_Aim(actor, input->player);
        BulletPool_SetTemplate(&template);
        return;
    }
    if (actor->sprite < STAGE5_SHOOT_LAST && actor->phase_frame % 4 == 0) {
        actor->sprite++;
    }
    if (m_Attack.pattern(actor, input, player_hit)) {
        actor->phase_frame = 0;
        m_Attack.attacking = false;
        actor->sprite = STAGE5_CHARGE;
    }
}

// Dashes 64 pixels; reports the dash's end.
static bool M_Dash(MIDBOSS_ACTOR *const actor)
{
    if (actor->phase_frame == 1) {
        const bool left = m_Attack.step == 0 || m_Attack.step == 3;
        actor->velocity.x = left ? -32 : 32;
        m_Attack.step = (m_Attack.step + 1) & 3;
    }
    Midboss_Move(actor);
    return actor->phase_frame >= 32;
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
            m_Attack.step = 0;
            m_Attack.attacking = true;
            m_Attack.done = 0;
            actor->velocity.y = 0;
            m_Attack.pattern = m_Patterns[0];
        }
    } else if (actor->phase == 1) {
        actor->previous = actor->current;
        bool finished = false;
        if (m_Attack.attacking) {
            M_Attack(actor, input, player_hit);
        } else if (M_Dash(actor)) {
            actor->phase_frame = 0;
            m_Attack.done++;
            m_Attack.pattern = m_Patterns[m_Attack.done % 3];
            m_Attack.attacking = true;
            finished = m_Attack.done >= 16;
        }
        if (!finished) {
            Midboss_Damage(actor, input, radius);
        }
        if (!finished && actor->hp <= 0) {
            BulletPool_SetZap(1);
            Midboss_Bonus(actor, 30);
            ItemPool_Add(actor->current, ITEM_LIFE);
        }
        if (finished || actor->hp <= 0) {
            Midboss_Explode(actor, 128, 48);
        }
    } else {
        Midboss_Defeat(actor);
        Hud_UpdateHp(actor->hp, STAGE5_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, STAGE5_HP);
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
    return Midboss_DrawBody(actor, patterns, actor->sprite, scroll_active);
}

static void M_Begin(void)
{
    memset(&m_Attack, 0, sizeof(m_Attack));
}

bool Midboss_Stage5Attacking(void)
{
    return m_Attack.attacking;
}

const MIDBOSS_STRATEGY g_MidbossStage5 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
