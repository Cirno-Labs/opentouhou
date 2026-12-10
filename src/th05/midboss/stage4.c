#include "th05/bullet_pool.h"
#include "th05/hud.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"

#include "pc98/zun/random.h"

#include <string.h>

// The Stage 4 midboss: it descends for 192 frames without taking damage,
// then runs sixteen patterns in turn, random clouds, spiral rings and
// sweeping aimed stacks, each charged at frame 16, fired from frame 48 to
// 80 and ended at 96, with a vanish between them that flickers out, jumps
// to a random spot in 64..320 x 64..96 and flickers back in. Keeps the
// original's quirks: the entrance tests shots only for their sound, the
// midboss cannot be hurt and draws white from the vanish's first frame to
// its last, and after the sixteenth pattern it explodes without a bonus.

enum {
    STAGE4_HP = 1100,
    STAGE4_STILL = 208,
    STAGE4_CAST = 212,
    STAGE4_BALL_BLUE = 44,
    STAGE4_V_RED = 84,
    STAGE4_V_BLUE = 116,
};

// The patterns in the original's order; the vanish runs between the others.
typedef enum {
    STAGE4_VANISH,
    STAGE4_CLOUDS,
    STAGE4_SPIRAL,
    STAGE4_STACKS,
} STAGE4_PATTERN;

static struct {
    uint8_t done;
    uint8_t pattern;
    bool vulnerable;
    int16_t center_x;
} m_Attack;

// Charges at frame 16 with sound 8 and the cast sprite.
static void M_Charge(
    MIDBOSS_ACTOR *const actor, BULLET_TEMPLATE *const template)
{
    Audio_PlayEffect(AUDIO_EFFECT_GATHER);
    BulletPool_SetTemplate(template);
    BulletPool_TuneTemplate();
    *template = g_BulletPool->template;
    actor->sprite = STAGE4_CAST;
}

// Reports a volley frame: every cadence frames from 48 to 80.
static bool M_Volley(const MIDBOSS_ACTOR *const actor, const int16_t cadence)
{
    return actor->phase_frame >= 48 && actor->phase_frame <= 80
        && actor->phase_frame % cadence == 0;
}

// Ends the pattern at frame 96 and starts the vanish.
static void M_Finish(MIDBOSS_ACTOR *const actor)
{
    if (actor->phase_frame >= 96) {
        actor->sprite = STAGE4_STILL;
        actor->phase_frame = 0;
        m_Attack.pattern = STAGE4_VANISH;
    }
}

static void M_Clouds(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (actor->phase_frame == 16) {
        template.spawn_type = BULLET_CLOUD_FORWARDS;
        template.group = BULLET_RANDOM_SPEED;
        template.spread = 7;
        M_Charge(actor, &template);
    }
    if (M_Volley(actor, 8)) {
        template.speed = 8;
        for (int i = 0; i < 4; i++) {
            template.pattern = (i & 1) != 0 ? STAGE4_V_BLUE : 0;
            const uint16_t x = Random_RingU16() % 768;
            template.origin.x = Math16_Wrap(x + actor->current.x - 384);
            const uint16_t y = Random_RingU16() % 768;
            template.origin.y = Math16_Wrap(y + actor->current.y - 512);
            BulletPool_SetTemplate(&template);
            BulletPool_Add(input->player, false, true, player_hit);
            template.speed = (uint8_t)(template.speed + 16);
        }
        BulletPool_SetTemplate(&template);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    M_Finish(actor);
}

static void M_Spiral(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (actor->phase_frame == 16) {
        template.group = BULLET_RING;
        template.spread = 16;
        M_Charge(actor, &template);
        template.pattern = STAGE4_V_RED;
        BulletPool_SetTemplate(&template);
    }
    if (M_Volley(actor, 4)) {
        const bool fast = actor->phase_frame % 8 == 0;
        template.speed = fast ? 56 : 40;
        template.spawn_type = fast ? BULLET_CLOUD_FORWARDS : BULLET_NORMAL;
        BulletPool_SetTemplate(&template);
        BulletPool_Add(input->player, false, false, player_hit);
        template = g_BulletPool->template;
        template.angle = (uint8_t)(template.angle + 4);
        BulletPool_SetTemplate(&template);
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    }
    M_Finish(actor);
}

static void M_Stacks(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    BULLET_TEMPLATE template = g_BulletPool->template;
    if (actor->phase_frame == 16) {
        template.spawn_type = BULLET_CLOUD_FORWARDS | BULLET_NO_DECELERATE;
        template.group = BULLET_SPREAD_STACK_AIMED;
        template.angle = 32;
        template.spread = 3;
        template.spread_delta = 8;
        template.stack = 4;
        template.stack_delta = 4;
        template.speed = 16;
        template.pattern = STAGE4_BALL_BLUE;
        M_Charge(actor, &template);
    }
    if (M_Volley(actor, 4)) {
        BulletPool_Add(input->player, false, false, player_hit);
        template = g_BulletPool->template;
        template.speed = (uint8_t)(template.speed + 12);
        template.angle = (uint8_t)(template.angle - 8);
        BulletPool_SetTemplate(&template);
        Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    }
    M_Finish(actor);
}

// Flickers by frame*2 pixels around center_x, to the side the stage
// frame's parity picks, with the steps above 20 halved.
static void M_Flicker(
    MIDBOSS_ACTOR *const actor, int16_t frame, const uint16_t stage_frame)
{
    if (frame > 20) {
        frame = (int16_t)(20 + (frame - 20) / 2);
    }
    const int16_t offset = (int16_t)(frame * 32);
    actor->current.x = stage_frame % 2 != 0
        ? Math16_Wrap(m_Attack.center_x + offset)
        : Math16_Wrap(m_Attack.center_x - offset);
}

// Vanishes from frame 16 to 47, jumps at 48 and returns by frame 80;
// reports the return.
static bool M_Vanish(MIDBOSS_ACTOR *const actor, const uint16_t stage_frame)
{
    if (actor->phase_frame < 16) {
        return false;
    }
    const int16_t frame = (int16_t)(actor->phase_frame - 16);
    if (frame < 32) {
        if (frame == 0) {
            m_Attack.vulnerable = false;
            Audio_PlayEffect(AUDIO_EFFECT_BOMB);
            m_Attack.center_x = actor->current.x;
        }
        M_Flicker(actor, frame, stage_frame);
        return false;
    }
    if (frame == 32) {
        m_Attack.center_x = (int16_t)(Random_RingU16() % 4096 + 1024);
        actor->current.y = (int16_t)(Random_RingU16() % 512 + 1024);
        return false;
    }
    const int16_t remaining = (int16_t)(64 - frame);
    M_Flicker(actor, remaining, stage_frame);
    if (remaining != 0) {
        return false;
    }
    m_Attack.vulnerable = true;
    return true;
}

// Runs the pattern or the vanish; reports the sixteenth vanish's end.
static bool M_Pattern(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    bool *const player_hit)
{
    switch (m_Attack.pattern) {
    case STAGE4_VANISH:
        if (!M_Vanish(actor, input->frame)) {
            return false;
        }
        actor->phase_frame = 0;
        m_Attack.done++;
        m_Attack.pattern = (uint8_t)(m_Attack.done % 3 + STAGE4_CLOUDS);
        return m_Attack.done >= 16;
    case STAGE4_CLOUDS:
        M_Clouds(actor, input, player_hit);
        return false;
    case STAGE4_SPIRAL:
        M_Spiral(actor, input, player_hit);
        return false;
    default:
        M_Stacks(actor, input, player_hit);
        return false;
    }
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
        if (actor->phase_frame == 1) {
            m_Attack.vulnerable = true;
        }
        Midboss_Move(actor);
        Midboss_Hit(actor, input, radius, AUDIO_EFFECT_INVINCIBLE_HIT);
        if (actor->phase_frame >= 192) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->angle = 0;
            m_Attack.pattern = STAGE4_CLOUDS;
            m_Attack.done = 0;
            actor->velocity.x = 0;
        }
    } else if (actor->phase == 1) {
        actor->previous = actor->current;
        const bool finished = M_Pattern(actor, input, player_hit);
        if (!finished && m_Attack.vulnerable) {
            Midboss_Damage(actor, input, radius);
        }
        if (!finished && actor->hp <= 0) {
            BulletPool_SetZap(1);
            Midboss_Bonus(actor, 15);
            ItemPool_Add(actor->current, ITEM_BOMB);
        }
        if (finished || actor->hp <= 0) {
            Midboss_Explode(actor, 128, 48);
        }
    } else {
        Midboss_Defeat(actor);
        Hud_UpdateHp(actor->hp, STAGE4_HP);
        return OK;
    }
    Hud_UpdateHp(actor->hp, STAGE4_HP);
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
    const bool white = actor->damage != 0 || !m_Attack.vulnerable;
    const int16_t top = Math16_Wrap(actor->current.y - 256);
    MUST(Midboss_DrawPattern(
        patterns, actor->sprite + frame % 16 / 4,
        Math16_ToPixel(actor->current.x), Midboss_PhysicalY(top, scroll_active),
        white));
    if (white) {
        actor->damage = 0;
    }
    return OK;
}

static void M_Begin(void)
{
    memset(&m_Attack, 0, sizeof(m_Attack));
}

const MIDBOSS_STRATEGY g_MidbossStage4 = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
};
