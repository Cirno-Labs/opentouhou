#include "th03/bosses/boss.h"

#include "th03/audio.h"
#include "th03/bullets.h"
#include "th03/collision.h"
#include "th03/display/palette.h"
#include "th03/effects.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    BOSS_FIGHT fight;
    BOSS_STATE templates[2];
    uint8_t characters[2];
    bool active[2];
} BOSSES;

static BOSSES m_Bosses;

static const BOSS_STRATEGY *const m_Strategies[9] = {
    &g_BossReimu, &g_BossMima,   &g_BossMarisa,  &g_BossEllen,  &g_BossKotohime,
    &g_BossKana,  &g_BossRikako, &g_BossChiyuri, &g_BossYumemi,
};

static const int16_t m_StartingHealth[9] = {
    110, 110, 110, 100, 110, 100, 110, 140, 130,
};

static void M_Explosion(
    const BOSS_TICK *const tick, const PI_IMAGE *const frame)
{
    const int16_t length = Math16_Wrap(m_Bosses.fight.frame * 8);
    const MATH16_VECTOR center = {
        Boss_GetScreenX(tick, m_Bosses.fight.state.center.x),
        16 + Math16_ToPixel(m_Bosses.fight.state.center.y)
    };
    for (uint8_t i = 0; i < 16; i++) {
        const MATH16_VECTOR p =
            Boss_GetOrbitPoint(center, (uint8_t)(length + i * 16), length);
        Boss_Put(
            tick, frame, 384, 0, 48, 24, p.x - 24, p.y - 24, -1, DRAW_REPLACE,
            0xffff);
    }
    for (uint8_t i = 0; i < 8; i++) {
        const MATH16_VECTOR p = Boss_GetOrbitPoint(
            center, (uint8_t)(-length + i * 32), Math16_Wrap(length * 2));
        Boss_Put(
            tick, frame, 384, 0, 48, 24, p.x - 24, p.y - 24, -1, DRAW_REPLACE,
            0xffff);
    }
    if (m_Bosses.fight.frame == 1) {
        Audio_PlayEffect(16);
    }
    if (length >= 200) {
        Score_Add(tick->player ^ 1, 2560);
        m_Bosses.fight.state.mode = BOSS_ENTERING;
        Gauge_FinishBoss();
        if (m_Bosses.characters[tick->player] == 7) {
            Boss_Restore(tick, tick->player ^ 1);
        }
    }
}

MATH16_VECTOR Boss_GetOrbitPoint(
    const MATH16_VECTOR center, const uint8_t angle, const int16_t length)
{
    return (MATH16_VECTOR) { Math16_PolarX(center.x, length, angle),
                             Math16_PolarY(center.y, length, angle) };
}

uint8_t Boss_GetAngle(const MATH16_VECTOR from, const MATH16_VECTOR to)
{
    return Math16_Angle(Math16_Wrap(to.y - from.y), Math16_Wrap(to.x - from.x));
}

void Boss_Restore(const BOSS_TICK *const tick, const uint8_t field)
{
    const GFX_COLOR *const color = &tick->input->palette[field];
    Palette_SetColor(field, color->red, color->green, color->blue);
}

void Boss_MoveSine(BOSS_FIGHT *const boss)
{
    BOSS_STATE *const s = &boss->state;
    s->center.x = Math16_Wrap(s->center.x + s->velocity.x);
    s->center.y = Math16_Wrap(s->center.y + s->velocity.y);
    s->angle++;
    s->velocity.y = Math16_PolarY(0, 16, s->angle);
    if (s->center.x <= 768) {
        s->velocity.x = 32;
    } else if (s->center.x >= 3840) {
        s->velocity.x = -32;
    }
}

void Boss_Fall(BOSS_FIGHT *const boss, const BOSS_TICK *const tick)
{
    BOSS_STATE *const s = &boss->state;
    s->center.x = Math16_Wrap(s->center.x + s->velocity.x);
    s->center.y = Math16_Wrap(s->center.y + 32);
    if (s->center.x <= 768) {
        s->velocity.x = 32;
    } else if (s->center.x >= 3840) {
        s->velocity.x = -32;
    }
    m_Bosses.active[tick->player ^ 1] = false;
    if (s->center.y >= 6656) {
        s->mode = BOSS_ENTERING;
        Gauge_FallBoss();
    }
}

void Boss_NextPattern(BOSS_FIGHT *const boss, const BOSS_TICK *const tick)
{
    Boss_MoveSine(boss);
    if (boss->frame < 80) {
        return;
    }
    uint8_t choice;
    do {
        choice = Random_RingU16(tick->random) & 15;
    } while (boss->previous + 2 >= choice
             && (int16_t)boss->previous - 2 <= choice);
    boss->previous = choice;
    boss->frame = 0;
    boss->state.mode = 2 + choice;
    boss->state.pattern++;
    if (boss->state.pattern > boss->state.count) {
        boss->state.mode = BOSS_FALLING;
    }
}

void Boss_Hit(
    BOSS_FIGHT *const boss, const BOSS_TICK *const tick, const uint8_t width,
    const uint8_t height, const int16_t radius)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    Collision_MarkRectangle(other, s->center, width, height);
    const MATH16_VECTOR hit_radius = { radius, radius };
    s->hit = Player_HitAttack(
        other, s->center, hit_radius, tick->input->combat.bombs[other],
        tick->input->combat.banner, tick->random, &tick->input->combat.frame);
    s->hp = Math16_Wrap(s->hp - s->hit);
    if (s->hp <= 0 && s->mode != BOSS_EXPLODING) {
        s->mode = BOSS_EXPLODING;
        boss->frame = 0;
        Boss_Restore(tick, other);
        Gauge_DefeatBoss(tick->player);
        m_Bosses.active[other] = false;
    }
}

void Boss_AddBullets(const BOSS_TICK *const tick)
{
    Bullets_Add(
        tick->player, tick->random, tick->input->combat.bullet_speed,
        tick->input->combat.frame.speed,
        tick->input->combat.frame.foreground_shift);
}

void Boss_AddEffect(
    const BOSS_TICK *const tick, const MATH16_VECTOR center,
    const BOSS_EFFECT kind)
{
    const uint8_t other = tick->player ^ 1;
    const int16_t shift = tick->input->combat.frame.foreground_shift[other];
    switch (kind) {
    case BOSS_CONVERGENCE:
        Effects_AddConvergence(other, center, shift);
        break;
    case BOSS_EXPLOSION:
        Effects_AddExplosion(other, center, shift);
        break;
    case BOSS_QUAD:
        Effects_AddRotatingQuad(other, center, shift, tick->random);
        break;
    }
}

int16_t Boss_GetScreenX(const BOSS_TICK *const tick, const int16_t x)
{
    const uint8_t other = tick->player ^ 1;
    return Math16_Wrap(
        16 + other * 320 + Math16_ToPixel(x)
        + tick->input->combat.frame.foreground_shift[other]);
}

void Boss_Put(
    const BOSS_TICK *const tick, const PI_IMAGE *const image,
    const int16_t source_x, const int16_t source_y, const uint16_t width,
    const uint16_t height, const int16_t left, const int16_t top,
    const int16_t monochrome, const DRAW_BLEND blend, const uint16_t mask)
{
    ASSERT(
        source_x >= 0 && source_y >= 0 && source_x + width <= image->width
        && source_y + height * 2 <= image->height);
    const SPRITE_VIEW sprite = { image->pixels + source_y * image->width
                                     + source_x,
                                 width, height, image->width * 2 };
    const uint8_t other = tick->player ^ 1;
    const CLIP clip = { other * 320, 0, other * 320 + 319, 399 };
    Draw_BattleSprite(&sprite, &clip, left, top, monochrome, blend, mask);
}

void Boss_PutCentered(
    const BOSS_TICK *const tick, const PI_IMAGE *const image,
    const int16_t source_x, const int16_t source_y, const uint16_t width,
    const uint16_t height, const MATH16_VECTOR center, const int16_t y_margin)
{
    Boss_Put(
        tick, image, source_x, source_y, width, height,
        Boss_GetScreenX(tick, center.x) - width / 2,
        Math16_ToPixel(center.y) - y_margin, -1, DRAW_REPLACE, 0xffff);
}

void Boss_Init(const uint8_t characters[2])
{
    memset(&m_Bosses, 0, sizeof(m_Bosses));
    for (size_t p = 0; p < 2; p++) {
        ASSERT(characters[p] < 9);
        m_Bosses.characters[p] = characters[p];
        BOSS_STATE *const s = &m_Bosses.templates[p];
        s->center = (MATH16_VECTOR) { 2304, 1280 };
        s->velocity.x = -32;
        s->hp = m_StartingHealth[characters[p]];
        s->spin = characters[p] == 6 ? 4 : 0;
    }
    for (size_t i = 0; i < 9; i++) {
        if (m_Strategies[i]->init != nullptr) {
            m_Strategies[i]->init();
        }
    }
}

void Boss_BeginRound(void)
{
    memset(m_Bosses.active, 0, sizeof(m_Bosses.active));
}

void Boss_Update(
    const uint8_t player, RANDOM *const random, const BOSS_INPUT *const input)
{
    ASSERT(player < 2);
    const GAUGE_BOSS routing = Gauge_GetBoss(player);
    const BOSS_TICK tick = { random, input, player, routing.level };
    const BOSS_STRATEGY *const strategy =
        m_Strategies[m_Bosses.characters[player]];
    if (routing.requested) {
        if (routing.launcher == 255) {
            m_Bosses.fight.state = m_Bosses.templates[player];
            m_Bosses.fight.state.count = 1 + (Random_RingU16(random) & 7);
            m_Bosses.fight.frame = 0;
            Gauge_LaunchBoss(player);
            Audio_PlayEffect(18);
            Boss_Restore(&tick, player ^ 1);
            m_Bosses.active[player ^ 1] = true;
            strategy->begin(&m_Bosses.fight, &tick);
        } else if (m_Bosses.fight.state.mode != BOSS_EXPLODING) {
            m_Bosses.fight.state.mode = BOSS_EXPLODING;
            m_Bosses.fight.frame = 0;
            Boss_Restore(&tick, player ^ 1);
            m_Bosses.active[player] = false;
        }
    }
    if (Gauge_GetBoss(player).launcher == player) {
        strategy->update(&m_Bosses.fight, &tick);
    }
}

const MATH16_VECTOR *Boss_GetTarget(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Bosses.active[player] ? &m_Bosses.fight.target : nullptr;
}

void Boss_Draw(
    const uint8_t player, const PI_IMAGE *const extra,
    const PI_IMAGE *const frame, const BOSS_INPUT *const input)
{
    ASSERT(player < 2);
    if (Gauge_GetBoss(player).launcher != player) {
        return;
    }
    const BOSS_TICK tick = { .input = input, .player = player };
    if (m_Bosses.fight.state.mode == BOSS_EXPLODING) {
        M_Explosion(&tick, frame);
    } else {
        m_Strategies[m_Bosses.characters[player]]->draw(
            &m_Bosses.fight, &tick, extra);
    }
}
