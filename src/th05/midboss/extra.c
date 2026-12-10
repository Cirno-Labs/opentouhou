#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"

#include "pc98/zun/random.h"

#include <string.h>

// The Extra midboss: it dashes in from the top, then dashes twenty times
// in a fixed order of directions, attacking after each dash: turning
// accelerating rings and random clouds in turn, and below 1000 HP only
// decelerating spreads that turn aside, which a 10-unit bonus and a bullet
// clear announce. Keeps the original's quirks: the entrance dash starts on
// its second frame, so it skips the dash sound, the random clouds fire only
// on frames that draw to page 1, and the dash that ends the twentieth
// attack still takes damage before the midboss explodes without a bonus.

enum {
    EXTRA_HP = 3000,
    EXTRA_ATTACK = 220,
    EXTRA_WAIT = 221,
    EXTRA_FACING = 222,
    EXTRA_SPIN = 223,
    EXTRA_PELLET_BLUE = 47,
};

typedef bool (*EXTRA_PATTERN)(
    const MIDBOSS_ACTOR *actor, const BOSS_INPUT *input, bool *player_hit);

static struct {
    EXTRA_PATTERN pattern;
    uint8_t second_half;
    uint8_t done;
    uint8_t ring_turn;
} m_Attack;

// The dash directions, by the count of dashes modulo 8.
static const uint8_t m_DashAngles[8] = {
    0x10, 0x70, 0x80, 0x80, 0x90, 0xf0, 0x00, 0x00,
};

static void M_Fire(
    const BULLET_TEMPLATE *const template, const BOSS_INPUT *const input,
    const bool special, bool *const player_hit)
{
    BulletPool_SetTemplate(template);
    BulletPool_Add(input->player, special, false, player_hit);
}

// Waits for frame 112, the entrance's end.
static bool M_Wait(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    return actor->phase_frame >= 112;
}

static bool M_Rings(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame == 94) {
        m_Attack.ring_turn = (Random_RingU16() & 1) != 0 ? 1 : 0xff;
    }
    if (actor->phase_frame <= 114) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_NO_DECELERATE;
        BulletPool_SetSpecialControl(2);
        template.special_motion = BULLET_ACCELERATE;
        template.spread = 18;
        template.spread_delta = 16;
        template.group = BULLET_RING;
        template.speed = 8;
        template.pattern = EXTRA_PELLET_BLUE;
        template.angle = (uint8_t)(template.angle + m_Attack.ring_turn);
        M_Fire(&template, input, true, player_hit);
    }
    return actor->phase_frame >= 128;
}

static bool M_Clouds(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (input->page != 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.group = BULLET_RANDOM_SPEED;
        template.speed = 16;
        template.spread = 12;
        template.spread_delta = 10;
        template.pattern = 0;
        M_Fire(&template, input, false, player_hit);
    }
    return actor->phase_frame >= 128;
}

static bool M_Spreads(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (actor->phase_frame % 16 == 0) {
        BULLET_TEMPLATE template = g_BulletPool->template;
        template.spawn_type = BULLET_CLOUD_BACKWARDS | BULLET_NO_DECELERATE;
        BulletPool_SetSpecialControl(1);
        template.special_motion = BULLET_TURN;
        template.group = BULLET_SPREAD_STACK;
        template.spread = 5;
        template.spread_delta = 8;
        template.stack = 4;
        template.stack_delta = 16;
        template.speed = 24;
        template.pattern = EXTRA_PELLET_BLUE;
        template.angle = 0x80;
        BulletPool_SetSpecialAngle(0xc8);
        M_Fire(&template, input, true, player_hit);
        template = g_BulletPool->template;
        template.angle = 0;
        BulletPool_SetSpecialAngle(0x38);
        M_Fire(&template, input, true, player_hit);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    return actor->phase_frame >= 128;
}

// The attacks by half and by dash count parity.
static const EXTRA_PATTERN m_Patterns[2][2] = {
    { M_Rings, M_Clouds },
    { M_Spreads, M_Spreads },
};

// Runs a dash that starts at frame 0: the wind-up from -8, 30 frames of
// flight at angle, slowing down, then the attack, which reports the dash's
// end from frame 40.
static bool M_Dash(
    MIDBOSS_ACTOR *const actor, int16_t frame, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    if (frame < -8) {
        return false;
    }
    if (frame < 0) {
        actor->sprite = EXTRA_WAIT;
        return false;
    }
    if (frame < 30) {
        if (frame == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_GATHER);
        }
        frame = (int16_t)(frame * 2);
        const int16_t speed = (int16_t)(64 - frame);
        actor->velocity = Math16_ToVector(speed, actor->angle);
        Midboss_Move(actor);
        const bool facing = frame < 16 || frame > 48;
        actor->sprite = facing ? EXTRA_FACING : EXTRA_SPIN;
        return false;
    }
    if (frame < 40) {
        if (frame == 30) {
            Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
        }
        actor->previous = actor->current;
        actor->sprite = EXTRA_WAIT;
        m_Attack.pattern(actor, input, player_hit);
        return false;
    }
    actor->sprite = EXTRA_ATTACK;
    return m_Attack.pattern(actor, input, player_hit);
}

// Below 1000 HP, switches to the second half once, with a bonus and a
// bullet clear.
static void M_SecondHalf(const MIDBOSS_ACTOR *const actor)
{
    if (m_Attack.second_half != 0 || actor->hp >= 1000) {
        return;
    }
    Midboss_Bonus(actor, 10);
    if (g_BulletPool->clear_time < 20) {
        BulletPool_SetClearTime(20);
    }
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    m_Attack.second_half++;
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
        Midboss_Hit(actor, input, radius, AUDIO_EFFECT_INVINCIBLE_HIT);
        actor->angle = 0x40;
        if (M_Dash(actor, actor->phase_frame, input, player_hit)) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->angle = 0;
            m_Attack.done = 0;
            m_Attack.second_half = 0;
            m_Attack.pattern = M_Rings;
        }
    } else if (actor->phase == 1) {
        const int16_t frame = Math16_Wrap(actor->phase_frame - 64);
        if (M_Dash(actor, frame, input, player_hit)) {
            M_SecondHalf(actor);
            actor->phase_frame = 0;
            actor->angle = m_DashAngles[m_Attack.done & 7];
            m_Attack.done++;
            const uint8_t half = m_Attack.second_half;
            m_Attack.pattern = m_Patterns[half][m_Attack.done % 2];
        }
        Midboss_Damage(actor, input, radius);
        const bool finished = m_Attack.done >= 20;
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
        Hud_UpdateHp(actor->hp, EXTRA_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, EXTRA_HP);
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
    m_Attack.pattern = M_Wait;
}

const MIDBOSS_STRATEGY g_MidbossExtra = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
