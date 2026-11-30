#include "th03/combat.h"

#include "th03/audio.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/enemies.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"
#include "th03/shots.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    MATH16_VECTOR center;
    uint8_t state;
    uint8_t age;
    uint8_t size;
    uint8_t player;
    uint8_t chain;
} EXPLOSION;

typedef struct {
    EXPLOSION explosion;
    MATH16_VECTOR velocity;
    int16_t target_x;
    int16_t target_origin_x;
    uint8_t fall_speed;
    uint8_t health;
    uint8_t type;
    uint8_t generation;
} FIREBALL;

typedef struct {
    uint8_t hits;
    uint8_t value;
    uint8_t fireball;
    uint8_t extra;
} CHAIN;

typedef struct {
    CHAIN chains[2][16];
    FIREBALL fireballs[24];
    uint8_t cursors[2];
    uint8_t last_chain;
    bool last_hit;
} COMBAT;

static COMBAT m_Combat;

static void M_AddFireball(
    const EXPLOSION origin, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        FIREBALL *const fireball = &m_Combat.fireballs[i];
        EXPLOSION *const effect = &fireball->explosion;
        if (effect->state != 0) {
            continue;
        }
        effect->state = 2;
        effect->center = origin.center;
        effect->player = origin.player;
        effect->size = 48;
        fireball->fall_speed =
            (uint8_t)(20 + frame->speed / 2 + (Random_Ring(random) & 31));
        if (fireball->fall_speed > 128) {
            fireball->fall_speed = 128;
        }
        fireball->health = 2;
        fireball->type = 2;
        fireball->generation = 0;
        const uint8_t other = origin.player ^ 1;
        const int16_t source_x = Math16_Wrap(
            16 + origin.player * 320 + Math16_ToPixel(origin.center.x)
            + frame->foreground_shift[origin.player]);
        fireball->target_x = frame->result_frame % 512 < 256
            ? Random_Ring(random) % 4608
            : Math16_Wrap(
                  Player_GetCenter(other).x + (Random_Ring(random) & 511));
        const int16_t target_x = Math16_Wrap(
            16 + other * 320 + Math16_ToPixel(fireball->target_x)
            + frame->foreground_shift[other]);
        fireball->velocity = Math16_Aim(
            (MATH16_VECTOR) { Math16_Wrap(source_x * 16), origin.center.y },
            (MATH16_VECTOR) { Math16_Wrap(target_x * 16), 0 },
            70 + frame->speed / 3, 0);
        fireball->target_origin_x =
            Math16_Wrap((target_x - 16 - origin.player * 320) * 16);
        return;
    }
}

static bool M_CheckPellet(
    const EXPLOSION effect, const uint8_t player, const MATH16_VECTOR top_left,
    const MATH16_VECTOR bottom_right, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    if (effect.state < 9 || effect.player != player || (effect.age & 3) != 0) {
        return false;
    }
    const int16_t extent = effect.size * 6;
    const int16_t left = Math16_Wrap(effect.center.x - extent);
    const int16_t top = Math16_Wrap(effect.center.y - extent);
    if (bottom_right.x < left || bottom_right.y < top
        || top_left.x > Math16_Wrap(left + extent * 2)
        || top_left.y > Math16_Wrap(top + extent * 2)) {
        return false;
    }
    m_Combat.last_chain = effect.chain;
    CHAIN *const chain = &m_Combat.chains[player][effect.chain];
    if (chain->hits < 255) {
        chain->hits++;
    }
    Score_Add(player, 1);
    int16_t bonus = Math16_Wrap(chain->hits * 2 + frame->speed);
    if (frame->speed <= 48) {
        bonus = bonus / 2 - (bonus % 2 < 0);
    } else if (frame->speed >= 96) {
        bonus = Math16_Wrap(bonus * 2);
    }
    chain->value++;
    Player_AddGauge(player, 4);
    if (chain->value < 4) {
        chain->fireball += 2;
    } else if (chain->value < 10) {
        chain->fireball += 5;
    } else if (chain->value < 20) {
        chain->fireball += 2;
        chain->extra++;
    } else {
        chain->extra += 2;
    }
    if (Gauge_CheckCombo(
            player, Score_AddCombo(player, chain->hits, (uint16_t)bonus))) {
        chain->value = 0;
        chain->fireball = 0;
        chain->extra = 0;
    }
    if (chain->fireball >= 12 - frame->speed / 16) {
        chain->fireball = 0;
        M_AddFireball(effect, random, frame);
    }
    m_Combat.last_hit = true;
    return true;
}

void Combat_Init(void)
{
    memset(&m_Combat, 0, sizeof(m_Combat));
}

void Combat_BeginRound(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        m_Combat.fireballs[i].explosion.state = 0;
    }
}

uint8_t Combat_StartChain(const uint8_t player)
{
    ASSERT(player < 2);
    const uint8_t slot = m_Combat.cursors[player];
    CHAIN *const chain = &m_Combat.chains[player][slot];
    chain->hits = 1;
    chain->value = 0;
    m_Combat.cursors[player] = (slot + 1) % 16;
    return slot;
}

bool Combat_CheckPellet(
    const uint8_t player, const MATH16_VECTOR center, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    ASSERT(player < 2);
    const MATH16_VECTOR top_left = { Math16_Wrap(center.x - 96),
                                     Math16_Wrap(center.y - 96) };
    const MATH16_VECTOR bottom_right = { Math16_Wrap(center.x + 96),
                                         Math16_Wrap(center.y + 96) };
    m_Combat.last_hit = false;
    for (uint8_t i = 0; i < 40; i++) {
        const ENEMY_EXPLOSION enemy = Enemies_GetExplosion(i);
        const EXPLOSION effect = { .center = enemy.center,
                                   .state = enemy.state,
                                   .age = enemy.age,
                                   .size = enemy.size,
                                   .player = enemy.player,
                                   .chain = enemy.chain };
        M_CheckPellet(effect, player, top_left, bottom_right, random, frame);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        M_CheckPellet(
            m_Combat.fireballs[i].explosion, player, top_left, bottom_right,
            random, frame);
    }
    return m_Combat.last_hit;
}

void Combat_UpdateFireballs(const bool bombs[2])
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        FIREBALL *const fireball = &m_Combat.fireballs[i];
        EXPLOSION *const effect = &fireball->explosion;
        if (effect->state == 0) {
            continue;
        }
        effect->age++;
        if (effect->state >= 9) {
            if (effect->age == 14) {
                effect->state = 10;
            } else if (effect->age == 32) {
                effect->state = 9;
            } else if (effect->age >= 36) {
                effect->state = 0;
            }
            continue;
        }
        const int16_t x = Math16_Wrap(effect->center.x + fireball->velocity.x);
        if (effect->state == 1) {
            if (bombs[effect->player] || x <= -256 || x >= 4864) {
                effect->state = 0;
                continue;
            }
            effect->center.x = x;
            const int16_t y =
                Math16_Wrap(effect->center.y + fireball->velocity.y);
            if (y >= 6144) {
                effect->state = 0;
                continue;
            }
            effect->center.y = y;
            Collision_Rectangle(
                effect->player, (MATH16_VECTOR) { x, Math16_Wrap(y + 128) }, 8,
                8);
        } else if (effect->state == 2) {
            if (effect->player == 0 ? x >= fireball->target_origin_x
                                    : x <= fireball->target_origin_x) {
                effect->center = (MATH16_VECTOR) { fireball->target_x, 0 };
                fireball->velocity =
                    (MATH16_VECTOR) { 0, fireball->fall_speed };
                effect->state = 1;
                effect->player ^= 1;
                continue;
            }
            effect->center.x = x;
            effect->center.y =
                Math16_Wrap(effect->center.y + fireball->velocity.y);
        }
    }
}

uint8_t Combat_HitExtra(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const bool bomb, const bool banner,
    RANDOM *const random, const COMBAT_FRAME *const frame)
{
    ASSERT(player < 2);
    if (center.y < 0 || banner) {
        return 0;
    }
    uint8_t damage =
        Shots_Hit(player, center, radius, frame->foreground_shift[player]);
    const CHARGE_HIT charge = Charge_Hit(
        player, center, radius, frame->result_frame, random,
        frame->foreground_shift[player]);
    Audio_PlayEffect(charge.sound);
    damage += charge.damage;
    if (bomb && (frame->result_frame & 1) == 0) {
        damage++;
    }
    return damage;
}
