#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"

#include "pc98/zun/random.h"

// The Stage 1 midboss: it waits out the HP fill at its spawn point, then
// orbits it ever wider as it loses HP, firing pellet spreads and blue
// balls. Keeps the original's quirks: its two approach phases only test
// shots for sound and last 64 frames each, the orbit radius takes the HP
// loss in 16 bits before scaling it, and the spread angle lives in the
// boss's angle byte.

enum {
    STAGE1_HP = 1000,
    STAGE1_SPRITE = 204,
    STAGE1_BLUE = 44,
    STAGE1_ORBIT = 3,
};

static uint8_t m_SpreadAngle;

static void M_Pattern(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    const int16_t interval = actor->hp <= 200 ? 12 : 16;
    if (actor->phase_frame % interval != 0) {
        return;
    }
    BULLET_TEMPLATE template = g_BulletPool->template;
    template.spawn_type = BULLET_NORMAL;
    template.pattern = 0;
    template.speed = 32;
    template.group = BULLET_SPREAD;
    template.special_motion = BULLET_EXACT_LINEAR;
    template.spread = 4;
    template.spread_delta = 2;
    template.angle = m_SpreadAngle;
    m_SpreadAngle += 20;
    BulletPool_SetTemplate(&template);
    BulletPool_TuneTemplate();
    BulletPool_Add(input->player, true, false, player_hit);
    template = g_BulletPool->template;
    template.group = BULLET_SINGLE;
    template.spawn_type = BULLET_CLOUD_FORWARDS;
    template.speed = 24;
    template.pattern = STAGE1_BLUE;
    BulletPool_SetTemplate(&template);
    BulletPool_TuneTemplate();
    template = g_BulletPool->template;
    template.angle = (uint8_t)Random_RingU16();
    template.origin.x = Math16_PolarX(actor->current.x, 512, template.angle);
    template.origin.y = Math16_PolarY(actor->current.y, 512, template.angle);
    BulletPool_SetTemplate(&template);
    BulletPool_Add(input->player, false, false, player_hit);
}

// Orbits the spawn point at the radius in velocity.x.
static void M_Orbit(MIDBOSS_ACTOR *const actor)
{
    actor->previous = actor->current;
    actor->current.x = Math16_PolarX(3072, actor->velocity.x, actor->angle);
    actor->current.y = Math16_PolarY(1536, actor->velocity.x, actor->angle);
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
    if (actor->phase == 0) {
        if (actor->phase_frame >= 256) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->sprite = STAGE1_SPRITE;
        }
    } else if (actor->phase < STAGE1_ORBIT) {
        Midboss_Hit(
            actor, input, (MATH16_VECTOR) { 192, 192 },
            AUDIO_EFFECT_INVINCIBLE_HIT);
        if (actor->phase_frame >= 64) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = 0;
            m_SpreadAngle = (uint8_t)-32;
        }
    } else if (actor->phase == STAGE1_ORBIT) {
        M_Pattern(actor, input, player_hit);
        Midboss_Damage(actor, input, (MATH16_VECTOR) { 384, 384 });
        const int16_t loss = Math16_Wrap(STAGE1_HP - actor->hp);
        actor->velocity.x =
            Math16_Wrap((int32_t)((uint32_t)loss * 1024 / STAGE1_HP));
        M_Orbit(actor);
        if (actor->phase_frame >= 1500 || actor->hp <= 0) {
            if (actor->phase_frame < 1500) {
                BulletPool_SetZap(1);
                Midboss_Bonus(actor, 5);
                ItemPool_Add(actor->current, ITEM_BIG_POWER);
            }
            Midboss_Explode(actor, 128, 48);
        }
    } else {
        Midboss_Defeat(actor);
        Hud_UpdateHp(actor->hp, STAGE1_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, STAGE1_HP);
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
    if (actor->phase > MIDBOSS_EXPLODE) {
        return OK;
    }
    const int16_t left = Math16_ToPixel(actor->current.x);
    MUST(Midboss_DrawPattern(
        patterns, actor->sprite + frame % 16 / 4, left + 16,
        Midboss_PhysicalY(actor->current.y, scroll_active), false));
    if (actor->phase == 2) {
        const int16_t top = Midboss_PhysicalY(
            Math16_Wrap(actor->current.y - 256), scroll_active);
        return Midboss_DrawPattern(
            patterns, 208 + frame % 8 / 2, left, top, false);
    }
    if (actor->phase == STAGE1_ORBIT) {
        return Midboss_DrawBody(
            actor, patterns, 212 + frame % 8 / 2, scroll_active);
    }
    return OK;
}

static void M_Begin(void)
{
    m_SpreadAngle = 0;
}

const MIDBOSS_STRATEGY g_MidbossStage1 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
