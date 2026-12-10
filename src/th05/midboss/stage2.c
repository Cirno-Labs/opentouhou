#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"
#include "th05/spark_pool.h"

#include "pc98/zun/random.h"

#include <string.h>

// The Stage 2 midboss: it descends for 256 frames without taking damage,
// then orbits a center that sways between X 128 and 256 on a radius that
// breathes between 1 and 64 pixels, firing red stacks and random pellets,
// and below 400 HP fires blue stacks while it heads for (192, 64). Keeps
// the original's quirks: the center's sway speed is a byte that wraps as a
// signed one, and the last phase flies at a sixteenth of a pixel per frame,
// so it barely moves.

enum {
    STAGE2_HP = 1400,
    STAGE2_STILL = 202,
    STAGE2_MOVING = 206,
};

static struct {
    MATH16_VECTOR center;
    uint8_t sway;
    bool contracting;
} m_Orbit;

static void M_Fire(
    BULLET_TEMPLATE *const template, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    template->angle = (uint8_t)Random_RingU16();
    BulletPool_SetTemplate(template);
    BulletPool_TuneTemplate();
    BulletPool_Add(input->player, false, false, player_hit);
}

static void M_Stack(
    const uint8_t pattern, const uint8_t delta, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_NO_DECELERATE;
    template.pattern = pattern;
    template.group = BULLET_STACK;
    template.stack = 3;
    template.stack_delta = delta;
    template.speed = 24;
    M_Fire(&template, input, player_hit);
}

static void M_Pattern(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (input->frame % 16 != 0) {
        return;
    }
    M_Stack(48, 8, input, player_hit);
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
    template.pattern = 0;
    template.group = BULLET_RANDOM_SPEED;
    template.spread = 3;
    if (actor->hp <= 600) {
        template.spread = 6;
    } else if (actor->hp <= 800) {
        template.spread = 4;
    }
    template.speed = 24;
    M_Fire(&template, input, player_hit);
}

static void M_Orbit(MIDBOSS_ACTOR *const actor)
{
    actor->previous = actor->current;
    actor->current.x =
        Math16_PolarX(m_Orbit.center.x, actor->velocity.x, actor->angle);
    actor->current.y =
        Math16_PolarY(m_Orbit.center.y, actor->velocity.x, actor->angle);
    m_Orbit.center.x = Math16_Wrap(m_Orbit.center.x + (int8_t)m_Orbit.sway);
    if (m_Orbit.center.x < 2048) {
        m_Orbit.sway += 2;
    } else if (m_Orbit.center.x > 4096) {
        m_Orbit.sway -= 2;
    }
    if (!m_Orbit.contracting) {
        actor->velocity.x = Math16_Wrap(actor->velocity.x + 16);
        m_Orbit.contracting = actor->velocity.x > 1024;
    } else {
        actor->velocity.x = Math16_Wrap(actor->velocity.x - 16);
        m_Orbit.contracting = actor->velocity.x > 16;
    }
    actor->angle -= 2;
}

static RESULT M_Update(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.origin = actor->current;
    BulletPool_SetTemplate(&template);
    actor->phase_frame = Math16_Wrap(actor->phase_frame + 1);
    const MATH16_VECTOR radius = { 384, 384 };
    if (actor->phase == 0) {
        Midboss_Move(actor);
        Midboss_Hit(actor, input, radius, AUDIO_EFFECT_INVINCIBLE_HIT);
        if (actor->phase_frame >= 256) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->angle = 0;
            m_Orbit.contracting = false;
            m_Orbit.sway = 32;
            actor->velocity.x = 0;
            m_Orbit.center = (MATH16_VECTOR) { 3072, actor->current.y };
        }
    } else if (actor->phase == 1) {
        M_Pattern(actor, input, player_hit);
        M_Orbit(actor);
        Midboss_Damage(actor, input, radius);
        if (actor->phase_frame >= 1000 || actor->hp <= 400) {
            if (actor->phase_frame < 1000) {
                Midboss_Bonus(actor, 5);
                if (g_BulletPool->clear_time < 20) {
                    BulletPool_SetClearTime(20);
                }
            }
            actor->phase = 2;
            actor->sprite = STAGE2_MOVING;
            actor->phase_frame = 0;
            SparkPool_AddCircle(actor->current, 64, 32);
            Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
            actor->velocity = Math16_Aim(
                actor->current, (MATH16_VECTOR) { 3072, 1024 }, 1, 0);
        }
    } else if (actor->phase == 2) {
        if (input->frame % 4 == 0) {
            M_Stack(44, 15, input, player_hit);
        }
        Midboss_Move(actor);
        Midboss_Damage(actor, input, radius);
        if (actor->phase_frame >= 800 || actor->hp <= 0) {
            if (actor->phase_frame < 800) {
                BulletPool_SetZap(1);
                Midboss_Bonus(actor, 15);
                ItemPool_Add(actor->current, ITEM_BOMB);
            }
            Midboss_Explode(actor, 128, 48);
        }
    } else {
        Midboss_Defeat(actor);
        Hud_UpdateHp(actor->hp, STAGE2_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, STAGE2_HP);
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
    const uint16_t pattern = actor->sprite == STAGE2_STILL
        ? STAGE2_STILL + frame % 16 / 4
        : STAGE2_MOVING + frame % 8 / 2;
    return Midboss_DrawBody(actor, patterns, pattern, scroll_active);
}

static void M_Begin(void)
{
    memset(&m_Orbit, 0, sizeof(m_Orbit));
}

const MIDBOSS_STRATEGY g_MidbossStage2 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
