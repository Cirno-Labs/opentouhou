#include "th03/combat.h"

#include "th03/audio.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/draw.h"
#include "th03/enemies.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"
#include "th03/shots.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    AGAINST_ENEMY,
    AGAINST_PELLET,
    AGAINST_BLUE,
    AGAINST_RED,
} AGAINST;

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
    bool red_fireball;
    uint8_t previous_generation;
} COMBAT;

typedef struct {
    uint8_t damage;
    uint8_t chain;
    bool explosion;
    bool one_hit;
} COMBAT_HIT;

static COMBAT m_Combat;

// clang-format off
static const MATH16_VECTOR m_FireballExplosions[4] = {
    { 368, 0 },
    { 368, 64 },
    { 432, 0 },
    { 432, 64 },
};
// clang-format on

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
        fireball->health = m_Combat.red_fireball ? 3 : 2;
        fireball->type = fireball->health;
        fireball->generation = m_Combat.red_fireball
            ? (uint8_t)(m_Combat.previous_generation + 1)
            : 0;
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

static bool M_CheckExplosion(
    const EXPLOSION effect, const uint8_t strength, const AGAINST against,
    const uint8_t player, const MATH16_VECTOR top_left,
    const MATH16_VECTOR bottom_right, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    if (effect.state < 9 || effect.player != player || (effect.age & 3) != 0) {
        return false;
    }
    if (against == AGAINST_ENEMY
        && (effect.state == 9 || effect.state >= 10 + strength * 2)) {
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
    m_Combat.last_hit = true;
    if (against == AGAINST_ENEMY) {
        return true;
    }
    CHAIN *const chain = &m_Combat.chains[player][effect.chain];
    if (chain->hits < 255) {
        chain->hits++;
    }
    Score_Add(
        player,
        against == AGAINST_PELLET     ? 1
            : against == AGAINST_BLUE ? 40
                                      : 80);
    const int16_t base = against == AGAINST_PELLET
        ? chain->hits * 2
        : (against == AGAINST_BLUE ? 100 : 444) + chain->hits * 16;
    int16_t bonus = Math16_Wrap(base + frame->speed);
    if (frame->speed <= 48) {
        bonus = bonus / 2 - (bonus % 2 < 0);
    } else if (frame->speed >= 96) {
        bonus = Math16_Wrap(bonus * 2);
    }
    const uint8_t weight = against == AGAINST_PELLET ? 1 : against * 3;
    chain->value += weight;
    Player_AddGauge(player, against == AGAINST_PELLET ? 4 : weight * 3);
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

static uint8_t M_QueryExplosions(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const AGAINST against, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    const MATH16_VECTOR left = { Math16_Wrap(center.x - radius.x),
                                 Math16_Wrap(center.y - radius.y) };
    const MATH16_VECTOR right = { Math16_Wrap(center.x + radius.x),
                                  Math16_Wrap(center.y + radius.y) };
    uint8_t count = 0;
    m_Combat.last_hit = false;
    for (uint8_t i = 0; i < 40; i++) {
        const ENEMY_SLOT enemy = Enemies_GetSlot(i);
        const EXPLOSION effect = { .center = enemy.center,
                                   .state = enemy.state,
                                   .age = enemy.age,
                                   .size = enemy.size,
                                   .player = enemy.player,
                                   .chain = enemy.chain };
        if (M_CheckExplosion(
                effect, enemy.size / 16, against, player, left, right, random,
                frame)) {
            if (against == AGAINST_ENEMY) {
                Enemies_AdvanceExplosion(i);
            }
            count++;
        }
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        FIREBALL *const fireball = &m_Combat.fireballs[i];
        if (M_CheckExplosion(
                fireball->explosion, fireball->type, against, player, left,
                right, random, frame)) {
            if (against == AGAINST_ENEMY) {
                fireball->explosion.state++;
            }
            count++;
        }
    }
    return count;
}

static COMBAT_HIT M_Hit(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const AGAINST against, const bool explosions,
    RANDOM *const random, const COMBAT_INPUT *const input)
{
    COMBAT_HIT hit = {};
    if (center.y < 0 || input->banner) {
        return hit;
    }
    hit.damage = Shots_Hit(
        player, center, radius, input->frame.foreground_shift[player]);
    if (explosions) {
        hit.damage += M_QueryExplosions(
            player, center, radius, against, random, &input->frame);
    }
    const CHARGE_HIT charge = Charge_Hit(
        player, center, radius, input->frame.result_frame, random,
        input->frame.foreground_shift[player]);
    Audio_PlayEffect(charge.sound);
    hit.damage += charge.damage;
    hit.one_hit = charge.one_hit;
    if (input->bombs[player] && (input->frame.result_frame & 1) == 0) {
        hit.damage++;
    }
    hit.explosion = m_Combat.last_hit;
    hit.chain = m_Combat.last_chain;
    return hit;
}

static void M_ChargedExtra(
    const EXPLOSION origin, const uint8_t slot, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    ASSERT(slot < 16);
    uint8_t *const charge = &m_Combat.chains[origin.player][slot].extra;
    if (*charge >= 6 - frame->speed / 32) {
        *charge = 0;
        Extra_Add(origin.player, origin.center, random, frame);
    }
}

static void M_ChargedFireball(
    const EXPLOSION origin, const uint8_t slot, RANDOM *const random,
    const COMBAT_FRAME *const frame)
{
    uint8_t *const charge = &m_Combat.chains[origin.player][slot].fireball;
    if (*charge >= 12 - frame->speed / 16) {
        *charge = 0;
        M_AddFireball(origin, random, frame);
    }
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

static uint8_t M_StartChain(const uint8_t player)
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
    M_QueryExplosions(
        player, center, (MATH16_VECTOR) { 96, 96 }, AGAINST_PELLET, random,
        frame);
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

uint8_t Combat_HitAttack(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, const bool bomb, const bool banner,
    RANDOM *const random, const COMBAT_FRAME *const frame)
{
    ASSERT(player < 2);
    COMBAT_INPUT input = { .frame = *frame, .banner = banner };
    input.bombs[player] = bomb;
    return M_Hit(player, center, radius, AGAINST_ENEMY, false, random, &input)
        .damage;
}

static COMBAT_HIT M_HitEnemy(
    const uint8_t player, const MATH16_VECTOR center,
    const MATH16_VECTOR radius, RANDOM *const random,
    const COMBAT_INPUT *const input)
{
    ASSERT(player < 2);
    return M_Hit(player, center, radius, AGAINST_ENEMY, true, random, input);
}

static uint8_t M_KillEnemy(
    const uint8_t player, const MATH16_VECTOR center, const uint8_t size,
    const COMBAT_HIT hit, RANDOM *const random, const COMBAT_INPUT *const input)
{
    ASSERT(player < 2 && hit.damage != 0);
    const EXPLOSION origin = { .center = center, .player = player };
    uint8_t slot;
    if (!hit.explosion) {
        slot = M_StartChain(player);
    } else {
        slot = hit.chain;
        Player_AddGauge(player, 32);
        CHAIN *const chain = &m_Combat.chains[player][slot];
        if (chain->hits < 255) {
            chain->hits++;
        }
        const uint8_t hits = chain->hits;
        if (Gauge_CheckCombo(player, Score_AddCombo(player, hits, hits * 16))) {
            chain->value = 0;
            chain->fireball = 0;
            chain->extra = 0;
        }
        Bullets_SetOrigin(player, center);
        const uint8_t speed = 24 + ((24 * input->frame.speed) >> 7);
        Bullets_SetSpeed(speed < 127 ? speed : 127);
        Bullets_SetAngle(0);
        const uint8_t charge_slot = input->frame.speed / 32;
        CHAIN *const charged = &m_Combat.chains[player][charge_slot];
        bool transfer = false;
        if (hits <= 2) {
            charged->fireball++;
        } else if (hits <= 9 - charge_slot) {
            transfer = true;
            charged->fireball += 2;
        } else if (hits <= 14 - charge_slot * 2) {
            charged->fireball += 3;
            if ((hits & 1) == 0) {
                transfer = true;
                charged->extra++;
            }
        } else {
            charged->fireball += 4;
            charged->extra++;
        }
        if (transfer) {
            Bullets_SetPattern(BULLET_RANDOM_AIMED);
            Bullets_SetType(BULLET_TRANSFER);
            Bullets_Add(
                1, random, input->bullet_speed, input->frame.speed,
                input->frame.foreground_shift);
        }
        M_ChargedExtra(origin, charge_slot, random, &input->frame);
        M_ChargedFireball(origin, slot, random, &input->frame);
    }
    Score_Add(player, size / 16 * 10);
    return slot;
}

void Combat_HitEnemies(RANDOM *const random, const COMBAT_INPUT *const input)
{
    for (int16_t i = 39; i >= 0; i--) {
        if (!Enemies_IsHittable(i)) {
            continue;
        }
        const ENEMY_SLOT enemy = Enemies_GetSlot(i);
        if (input->damage_all[enemy.player]) {
            Enemies_Explode(i, M_StartChain(enemy.player));
            continue;
        }
        const int16_t radius = enemy.size == 16 ? 160 : enemy.size * 7;
        const COMBAT_HIT hit = M_HitEnemy(
            enemy.player, enemy.center, (MATH16_VECTOR) { radius, radius },
            random, input);
        if (hit.damage != 0 && Enemies_Damage(i, hit.one_hit)) {
            Enemies_Explode(
                i,
                M_KillEnemy(
                    enemy.player, enemy.center, enemy.size, hit, random,
                    input));
        }
    }
}

void Combat_HitFireballs(RANDOM *const random, const COMBAT_INPUT *const input)
{
    // Ordinary enemy blits leave the stack's high byte, 15, here. It
    // selects an Extra charge until the first explosion hit.
    uint8_t slot = 15;
    m_Combat.red_fireball = true;
    for (int16_t i = 23; i >= 0; i--) {
        FIREBALL *const fireball = &m_Combat.fireballs[i];
        EXPLOSION *const effect = &fireball->explosion;
        if (effect->state != 1) {
            continue;
        }
        const uint8_t player = effect->player;
        const uint8_t type = fireball->type;
        const COMBAT_HIT hit = M_Hit(
            player,
            (MATH16_VECTOR) { effect->center.x,
                              Math16_Wrap(effect->center.y + 48) },
            (MATH16_VECTOR) { 192, 160 }, (AGAINST)type, true, random, input);
        if (hit.damage == 0) {
            continue;
        }
        if (fireball->health == 0 || hit.explosion || hit.one_hit) {
            m_Combat.previous_generation = fireball->generation;
            if (hit.explosion) {
                effect->state = 9;
                slot = hit.chain;
                effect->chain = slot;
                uint8_t *const extra = &m_Combat.chains[player][slot].extra;
                if (type == 3) {
                    (*extra)++;
                }
                if (*extra >= 7 - input->frame.speed / 32) {
                    *extra = 0;
                    Extra_Add(player, effect->center, random, &input->frame);
                }
                if (m_Combat.previous_generation < 4) {
                    M_AddFireball(*effect, random, &input->frame);
                }
            } else {
                const uint8_t current = m_Combat.cursors[player];
                m_Combat.chains[player][current].extra += type - 1;
                effect->state = 0;
                M_ChargedExtra(*effect, current, random, &input->frame);
                Player_AddGauge(player, 16);
                Score_Add(player, 50);
                M_AddFireball(*effect, random, &input->frame);
            }
            M_ChargedExtra(*effect, slot, random, &input->frame);
        } else {
            fireball->health--;
        }
        effect->age = 0;
    }
    m_Combat.red_fireball = false;
}

void Combat_DrawFireballs(
    const PI_IMAGE *const enemy, const PI_IMAGE *const frame,
    const int16_t foreground_shift[2])
{
    ASSERT(enemy->width == 640 && enemy->height == 192);
    ASSERT(frame->width == 640 && frame->height == 48);
    const CLIP clip = { 0, 0, 639, 399 };
    for (size_t i = 0; i < ARRAY_SIZE(m_Combat.fireballs); i++) {
        const FIREBALL *const fireball = &m_Combat.fireballs[i];
        const EXPLOSION *const effect = &fireball->explosion;
        if (effect->state == 0) {
            continue;
        }
        uint8_t size;
        MATH16_VECTOR source;
        const PI_IMAGE *picture;
        if (effect->state >= 9) {
            const uint8_t cel = effect->age < 12 ? 0
                : effect->age < 32               ? 1 + ((effect->age / 4) & 1)
                                                 : 3;
            source = m_FireballExplosions[cel];
            size = 64;
            picture = enemy;
        } else if (effect->state == 1) {
            source = (MATH16_VECTOR) {
                (fireball->type - 2) * 64 + ((effect->age & 7) <= 3 ? 32 : 0), 0
            };
            size = 32;
            picture = frame;
        } else {
            source = (MATH16_VECTOR) { (fireball->type - 2) * 32
                                           + ((effect->age & 7) <= 3 ? 16 : 0),
                                       32 };
            size = 16;
            picture = frame;
        }
        const SPRITE_VIEW sprite = {
            .pixels = picture->pixels + source.y * 640 + source.x,
            .width = size,
            .height = size / 2,
            .stride = 1280,
        };
        Draw_BattleSprite(
            &sprite, &clip,
            16 + effect->player * 320 + Math16_ToPixel(effect->center.x)
                + foreground_shift[effect->player] - size / 2,
            16 + Math16_ToPixel(effect->center.y)
                - (effect->state >= 9 ? 24 : size / 2),
            -1, DRAW_REPLACE, 0xffff);
    }
}
