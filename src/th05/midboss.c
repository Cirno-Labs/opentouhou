#include "th05/midboss.h"

#include "th05/background.h"
#include "th05/display/draw.h"
#include "th05/effect_pool.h"
#include "th05/point_number_pool.h"
#include "th05/score.h"
#include "th05/shot_pool.h"
#include "th05/spark_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

// What each stage's setup gives its midboss: the strategy, the start
// frame, position, velocity, HP and sprite.
typedef struct {
    const MIDBOSS_STRATEGY *strategy;
    uint16_t frame;
    MATH16_VECTOR position;
    MATH16_VECTOR velocity;
    int16_t hp;
    uint8_t sprite;
    uint8_t angle;
} MIDBOSS_SETUP;

static const MIDBOSS_SETUP m_Setups[] = {
    { &g_MidbossStage1, 2500, { 3072, 1536 }, { 0, 0 }, 1000, 200, 0 },
    { &g_MidbossStage2, 2750, { 3072, -512 }, { 0, 8 }, 1400, 202, 0 },
    { &g_MidbossStage3, 5750, { 3072, -512 }, { 0, 8 }, 1400, 208, 0 },
    { &g_MidbossStage4, 3900, { 3072, -512 }, { 0, 8 }, 1100, 208, 0 },
    { &g_MidbossStage5, 4800, { 3072, -512 }, { 0, 8 }, 1550, 212, 0 },
    { nullptr, 30000, {}, {}, 0, 0, 0 },
    { &g_MidbossExtra, 5800, { 3072, -256 }, {}, 3000, 220, 64 },
};

static struct {
    MIDBOSS view;
    MIDBOSS_ACTOR actor;
    const MIDBOSS_STRATEGY *selected;
    const MIDBOSS_STRATEGY *running;
    uint8_t defeat_angle;
    bool begun;
    bool configured;
    bool failed;
} m_Midboss;

const MIDBOSS *const g_Midboss = &m_Midboss.view;

void Midboss_Begin(void)
{
    ASSERT(!m_Midboss.begun);
    memset(&m_Midboss, 0, sizeof(m_Midboss));
    for (size_t i = 0; i < ARRAY_SIZE(m_Setups); i++) {
        const MIDBOSS_STRATEGY *const strategy = m_Setups[i].strategy;
        if (strategy != nullptr) {
            strategy->begin();
        }
    }
    m_Midboss.begun = true;
}

void Midboss_End(void)
{
    memset(&m_Midboss, 0, sizeof(m_Midboss));
}

void Midboss_Reset(void)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    m_Midboss.running = nullptr;
    m_Midboss.actor.hp = 0;
}

void Midboss_StartStage(const STAGE stage)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    ASSERT(m_Midboss.running == nullptr && stage <= STAGE_EXTRA);
    const MIDBOSS_SETUP *const setup = &m_Setups[stage];
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    m_Midboss.selected = setup->strategy;
    m_Midboss.configured = true;
    actor->start_frame = setup->frame;
    if (setup->strategy == nullptr) {
        return;
    }
    actor->current = setup->position;
    actor->previous = setup->position;
    if (stage != STAGE_EXTRA) {
        actor->velocity = setup->velocity;
    } else {
        actor->angle = setup->angle;
    }
    actor->hp = setup->hp;
    actor->sprite = setup->sprite;
}

void Midboss_Activate(const uint16_t frame)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed && m_Midboss.configured);
    if (frame == m_Midboss.actor.start_frame) {
        m_Midboss.running = m_Midboss.selected;
        m_Midboss.actor.phase = 0;
        m_Midboss.actor.phase_frame = 0;
        m_Midboss.view.active = true;
    }
}

RESULT Midboss_Update(
    const BOSS_INPUT *const input, MATH16_VECTOR *const homing,
    bool *const player_hit)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    const MIDBOSS_STRATEGY *const strategy = m_Midboss.running;
    if (strategy == nullptr) {
        return OK;
    }
    const RESULT result =
        strategy->update(&m_Midboss.actor, input, homing, player_hit);
    m_Midboss.failed = !IS_OK(result);
    return result;
}

void Midboss_Invalidate(void)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    if (m_Midboss.running == nullptr) {
        return;
    }
    const MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (actor->phase < MIDBOSS_EXPLODE) {
        Background_Invalidate(actor->previous, 64, 64);
    } else {
        Background_Invalidate(actor->current, 128, 128);
    }
}

RESULT Midboss_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t frame,
    const bool scroll_active)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    const MIDBOSS_STRATEGY *const strategy = m_Midboss.running;
    if (strategy == nullptr) {
        return OK;
    }
    const RESULT result =
        strategy->draw(&m_Midboss.actor, patterns, frame, scroll_active);
    m_Midboss.failed = !IS_OK(result);
    return result;
}

void Midboss_Move(MIDBOSS_ACTOR *const actor)
{
    actor->previous = actor->current;
    actor->current.x = Math16_Wrap(actor->current.x + actor->velocity.x);
    actor->current.y = Math16_Wrap(actor->current.y + actor->velocity.y);
}

uint8_t Midboss_Aim(
    const MIDBOSS_ACTOR *const actor, const MATH16_VECTOR player)
{
    return Math16_AngleAbs32(
        Math16_Wrap(player.y - actor->current.y),
        Math16_Wrap(player.x - actor->current.x));
}

uint16_t Midboss_Hit(
    const MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    const MATH16_VECTOR radius, const AUDIO_EFFECT sound)
{
    const uint16_t damage =
        ShotPool_Hit(actor->current, radius, true, input->bomb, input->frame);
    if (damage != 0) {
        Audio_PlayEffect(sound);
    }
    return damage;
}

void Midboss_Damage(
    MIDBOSS_ACTOR *const actor, const BOSS_INPUT *const input,
    const MATH16_VECTOR radius)
{
    actor->damage =
        (uint8_t)Midboss_Hit(actor, input, radius, AUDIO_EFFECT_HIT);
    actor->hp = Math16_Wrap(actor->hp - actor->damage);
}

void Midboss_Bonus(const MIDBOSS_ACTOR *const actor, const uint16_t units)
{
    Score_Add((uint32_t)units * 1280);
    const int16_t left = Math16_Wrap(actor->current.x - 1024);
    const int16_t top = Math16_Wrap(actor->current.y - 1024);
    for (uint16_t i = 0; i < units; i++) {
        int16_t x = Math16_Wrap(left + Random_RingU16() % 2048);
        if (x < 0) {
            x = 0;
        } else if (x > 6144) {
            x = 6144;
        }
        const int16_t y = Math16_Wrap(top + Random_RingU16() % 2048);
        PointNumberPool_Add((MATH16_VECTOR) { x, y }, 1280, true);
    }
}

void Midboss_Explode(
    MIDBOSS_ACTOR *const actor, const int16_t radius, const uint16_t count)
{
    actor->phase = MIDBOSS_EXPLODE;
    actor->sprite = 4;
    actor->phase_frame = 0;
    SparkPool_AddCircle(actor->current, radius, count);
    Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
}

void Midboss_Defeat(MIDBOSS_ACTOR *const actor)
{
    if (actor->phase != MIDBOSS_EXPLODE) {
        Midboss_Reset();
        return;
    }
    if (actor->phase_frame == 1) {
        EffectPool_StartShake(10);
        m_Midboss.view.active = false;
    }
    if (actor->phase_frame % 16 == 0) {
        actor->sprite++;
        if (actor->sprite >= 12) {
            actor->phase = MIDBOSS_FINISHED;
        }
    }
}

int16_t Midboss_PhysicalY(const int16_t y, const bool scroll_active)
{
    int16_t top = Math16_ToPixel(y);
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top += 400;
    } else if (top >= 400) {
        top -= 400;
    }
    return top;
}

RESULT Midboss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const bool white)
{
    FAIL_IF(pattern >= 256, "Unowned midboss pattern %u", pattern);
    const BFNT_PATTERN_IMAGE image = patterns[pattern];
    if (image.bank == nullptr) {
        // Stage 1's midboss puts patterns 208 to 215, which only later
        // stages register; master.lib puts nothing for a pattern without
        // a size.
        return OK;
    }
    FAIL_IF(
        image.bank->bytes == nullptr || image.image >= image.bank->count,
        "Unregistered midboss pattern %u", pattern);
    FAIL_IF(top < 0 || top >= 400, "Midboss sprite row outside rolling domain");
    if (white) {
        Draw_PackedPatternMask(image.bank, image.image, left, top, 0, 15, true);
    } else {
        Draw_PackedPattern(image.bank, image.image, left, top, true);
    }
    return OK;
}

RESULT Midboss_DrawBody(
    MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
    const uint16_t pattern, const bool scroll_active)
{
    const bool white = actor->damage != 0;
    MUST(Midboss_DrawPattern(
        patterns, pattern, Math16_ToPixel(actor->current.x),
        Midboss_PhysicalY(Math16_Wrap(actor->current.y - 256), scroll_active),
        white));
    if (white) {
        actor->damage = 0;
    }
    return OK;
}

RESULT Midboss_DrawDefeat(
    const MIDBOSS_ACTOR *const actor, const BFNT_PATTERN_IMAGE patterns[256],
    const bool scroll_active)
{
    int16_t radius = Math16_Wrap(actor->phase_frame * 16);
    if (radius >= 768) {
        radius = 768;
        m_Midboss.defeat_angle++;
    }
    for (int i = 0; i < 16; i++) {
        const MATH16_VECTOR point = {
            Math16_PolarX(actor->current.x, radius, m_Midboss.defeat_angle),
            Math16_PolarY(actor->current.y, radius, m_Midboss.defeat_angle),
        };
        if (point.y > -256 && point.y < 6144 && point.x > -256
            && point.x < 6400) {
            MUST(Midboss_DrawPattern(
                patterns, actor->sprite, Math16_ToPixel(point.x) + 16,
                Midboss_PhysicalY(point.y, scroll_active), false));
        }
        m_Midboss.defeat_angle += 16;
    }
    return OK;
}
