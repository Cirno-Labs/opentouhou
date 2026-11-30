#include "th03/player.h"

#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/collision.h"
#include "th03/cpu.h"
#include "th03/display/draw.h"
#include "th03/effects.h"
#include "th03/input.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    MOVE_INVALID,
    MOVE_VALID,
    MOVE_IDLE,
} MOVE_RESULT;

typedef struct {
    MATH16_VECTOR center;
    uint16_t movement_last;
    uint8_t speed[4];
    uint8_t charge_thresholds[64];
    uint8_t charge_cursor;
    uint8_t movement_cel;
    uint8_t invincibility;
    int8_t halfhearts;
    uint8_t damage_next;
    uint8_t move_lock;
    uint8_t knockback_time;
    uint8_t knockback_angle;
    uint8_t knockback_length;
    uint8_t lose_time;
    bool knockback_active;
    uint16_t gauge_available;
    uint16_t gauge_charged;
    uint8_t shot_active;
    uint8_t bombs;
    bool hyper_active;
} PLAYER;

typedef struct {
    PLAYER players[2];
    MATH16_VECTOR velocity;
    MATH16_VECTOR loss_origin;
    int16_t loss_radius;
} PLAYERS;

static const uint8_t m_Speeds[9][4] = {
    { 64, 64, 48, 48 }, { 72, 72, 54, 54 }, { 64, 64, 48, 48 },
    { 52, 52, 46, 46 }, { 68, 68, 52, 52 }, { 56, 56, 44, 44 },
    { 72, 72, 54, 54 }, { 80, 80, 64, 64 }, { 80, 80, 64, 64 },
};

static PLAYERS m_Players;

static int16_t M_Byte(const int16_t value)
{
    const uint8_t bits = (uint8_t)value;
    return bits < 128 ? bits : (int16_t)bits - 256;
}

static MOVE_RESULT M_Move(const uint16_t input, const uint8_t speed[4])
{
    memset(&m_Players.velocity, 0, sizeof(m_Players.velocity));
    int16_t x = 0;
    int16_t y = 0;
    switch (input) {
    case GAME_KEY_LEFT:
        x = -1;
        break;
    case GAME_KEY_DOWN | GAME_KEY_LEFT:
    case GAME_KEY_DOWN_LEFT:
        x = -1;
        y = 1;
        break;
    case GAME_KEY_DOWN:
        y = 1;
        break;
    case GAME_KEY_DOWN | GAME_KEY_RIGHT:
    case GAME_KEY_DOWN_RIGHT:
        x = 1;
        y = 1;
        break;
    case GAME_KEY_RIGHT:
        x = 1;
        break;
    case GAME_KEY_UP | GAME_KEY_RIGHT:
    case GAME_KEY_UP_RIGHT:
        x = 1;
        y = -1;
        break;
    case GAME_KEY_UP:
        y = -1;
        break;
    case GAME_KEY_UP | GAME_KEY_LEFT:
    case GAME_KEY_UP_LEFT:
        x = -1;
        y = -1;
        break;
    case 0:
        return MOVE_IDLE;
    default:
        return MOVE_INVALID;
    }
    const bool diagonal = x != 0 && y != 0;
    m_Players.velocity.x = M_Byte(x * M_Byte(speed[diagonal ? 2 : 0]));
    m_Players.velocity.y = M_Byte(y * M_Byte(speed[diagonal ? 3 : 1]));
    return MOVE_VALID;
}

static void M_Position(PLAYER *const player)
{
    int16_t x = Math16_Wrap(player->center.x + m_Players.velocity.x);
    int16_t y = Math16_Wrap(player->center.y + m_Players.velocity.y);
    x = x < 128 ? 128 : x > 4480 ? 4480 : x;
    y = y < 384 ? 384 : y > 5632 ? 5632 : y;
    player->center = (MATH16_VECTOR) { x, y };
}

static void M_Pose(PLAYER *const player)
{
    player->movement_cel = m_Players.velocity.x == 0 ? 0
        : m_Players.velocity.x < 0                   ? 1
                                                     : 2;
}

static int16_t M_Damage(
    const uint8_t index, SESSION *const session,
    const uint8_t cpu_damage_additional)
{
    PLAYER *const player = &m_Players.players[index];
    int16_t damage = M_Byte(
        player->damage_next
        + (session->cpu[index] ? cpu_damage_additional : 0));
    player->damage_next = 3;
    PLAYER *const other = &m_Players.players[index ^ 1];
    if (other->damage_next > 3) {
        other->damage_next--;
    }
    if (player->halfhearts > 1 && player->halfhearts - damage <= 0) {
        damage = player->halfhearts - 1;
    }
    Session_ReduceSkill(session, index);
    return damage;
}

static void M_DrawLoss(
    const uint8_t index, const PI_IMAGE *const enemy,
    const int16_t foreground_shift)
{
    ASSERT(enemy->width == 640 && enemy->height == 192);
    const SPRITE_VIEW sprite = {
        .pixels = enemy->pixels + 128 * 640 + 416,
        .width = 48,
        .height = 24,
        .stride = 1280,
    };
    const CLIP clip = { index * 320, 0, index * 320 + 319, 399 };
    for (uint8_t ring = 0; ring < 3; ring++) {
        uint8_t angle =
            (uint8_t)((ring == 1 ? -1 : 1) * (m_Players.loss_radius / 4));
        const int16_t phase = ring == 0 ? 32 : ring == 1 ? -32 : 0;
        for (uint8_t i = 0; i < 16; i++, angle += 16) {
            const int16_t left = Math16_Wrap(
                Math16_PolarX(
                    m_Players.loss_origin.x, m_Players.loss_radius, angle)
                + foreground_shift);
            const int16_t top = Math16_PolarY(
                m_Players.loss_origin.y, m_Players.loss_radius, angle + phase);
            Draw_BattleSprite(
                &sprite, &clip, left, top, -1, DRAW_REPLACE, 0xffff);
        }
    }
}

void Player_Init(const uint8_t characters[2])
{
    memset(&m_Players, 0, sizeof(m_Players));
    for (size_t i = 0; i < 2; i++) {
        ASSERT(characters[i] < 9);
        memcpy(m_Players.players[i].speed, m_Speeds[characters[i]], 4);
        m_Players.players[i].gauge_available = 1024;
    }
}

void Player_BeginRound(RANDOM *const random)
{
    for (size_t i = 0; i < 2; i++) {
        PLAYER *const player = &m_Players.players[i];
        player->center = (MATH16_VECTOR) { 2304, 5376 };
        for (size_t j = 0; j < 64; j++) {
            player->charge_thresholds[j] =
                (uint8_t)(((Random_Next(random) & 3) << 6) + 63);
        }
        player->charge_cursor = 0;
        player->invincibility = 50;
        player->halfhearts = 10;
        player->damage_next = 1;
        player->move_lock = 0;
        player->knockback_time = 0;
        player->knockback_active = false;
        player->lose_time = 0;
        player->hyper_active = false;
        player->gauge_charged = 0;
        player->shot_active = 1;
        player->bombs = 2;
    }
}

static void M_HumanMovement(PLAYER *const player, const uint16_t keys)
{
    uint16_t movement = keys & 0x0f0f;
    bool first = true;
    while (true) {
        const MOVE_RESULT result = M_Move(movement, player->speed);
        if (result == MOVE_INVALID && first
            && player->movement_last != movement) {
            movement &= (uint16_t)~player->movement_last;
            first = false;
            continue;
        }
        if (result == MOVE_VALID) {
            M_Position(player);
        }
        break;
    }
    if (first) {
        player->movement_last = movement;
    }
}

PLAYER_MOTION Player_UpdateHuman(
    const uint8_t index, const uint16_t keys, RANDOM *const random)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_MOTION motion = {};
    if (player->invincibility != 0) {
        player->invincibility--;
    }
    if (player->lose_time == 0) {
        if (player->move_lock == 0) {
            M_HumanMovement(player, keys);
        } else {
            player->move_lock--;
        }
        if (player->knockback_active) {
            motion.knockback = true;
            if (player->knockback_time == 64) {
                motion.knockback_started = true;
                player->knockback_angle = Random_Ring(random) & 63;
                if (player->center.x < 2304) {
                    if (player->center.y > 2944) {
                        player->knockback_angle += 192;
                    }
                } else {
                    player->knockback_angle +=
                        player->center.y < 2944 ? 64 : 128;
                }
                player->knockback_length = 64;
            }
            if (player->knockback_time > 32) {
                player->knockback_length -= 2;
                const MATH16_VECTOR vector = Math16_Vector(
                    player->knockback_length, player->knockback_angle);
                m_Players.velocity =
                    (MATH16_VECTOR) { M_Byte(vector.x), M_Byte(vector.y) };
                M_Position(player);
            } else if (player->knockback_time == 0) {
                player->knockback_active = false;
            }
            player->knockback_time--;
            Cpu_ResetFrame(index);
        }
    }
    M_Pose(player);
    return motion;
}

PLAYER_HIT Player_CheckHit(
    const uint8_t index, SESSION *const session,
    const uint8_t cpu_damage_additional, const int16_t tone,
    const int16_t foreground_shift, const bool suppressed)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_HIT result = { .halfhearts = player->halfhearts };
    if (suppressed || player->invincibility != 0 || player->lose_time != 0) {
        return result;
    }
    MATH16_VECTOR collision;
    if (!Collision_Query(index, player->center, 4, tone, &collision)
        || player->halfhearts == 0) {
        return result;
    }
    Effects_AddPlayerHit(index, player->center, foreground_shift);
    const int16_t damage = M_Damage(index, session, cpu_damage_additional);
    player->halfhearts = (int8_t)M_Byte(player->halfhearts - damage);
    if (player->halfhearts < 0) {
        player->halfhearts = 0;
    }
    if (player->halfhearts == 0) {
        player->lose_time = 48;
    } else {
        player->knockback_active = true;
        player->knockback_time = 64;
        player->invincibility = 110;
        player->move_lock = 64;
    }
    result.hit = true;
    result.halfhearts = player->halfhearts;
    result.defeated = player->halfhearts == 0;
    return result;
}

PLAYER_LOSS Player_UpdateLoss(
    const uint8_t index, const int16_t foreground_shift,
    const uint16_t result_frame)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    PLAYER_LOSS loss = {};
    if (player->lose_time == 0 || player->lose_time == 255) {
        return loss;
    }
    loss.active = true;
    if (player->lose_time == 48) {
        loss.started = true;
        m_Players.loss_origin.x = Math16_Wrap(
            16 + index * 320 + Math16_ToPixel(player->center.x)
            + foreground_shift - 24);
        m_Players.loss_origin.y = Math16_ToPixel(player->center.y) - 8;
        m_Players.loss_radius = 0;
    } else {
        m_Players.loss_radius = Math16_Wrap(m_Players.loss_radius + 9);
    }
    loss.foreground_shift = (player->lose_time & 3) < 2 ? 6 : -6;
    player->lose_time--;
    if (player->lose_time == 0) {
        memset(&m_Players.loss_origin, 0, sizeof(m_Players.loss_origin));
        m_Players.loss_radius = 0;
        player->lose_time = 255;
        loss.foreground_shift = 0;
        loss.palette_tone = 100;
        loss.finished = true;
    } else {
        loss.palette_tone = 100 + (result_frame & 1) * 30;
    }
    return loss;
}

MATH16_VECTOR Player_GetCenter(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Players.players[player].center;
}

void Player_AddGauge(const uint8_t index, const uint8_t amount)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    if (!player->hyper_active && player->gauge_available < 4080) {
        player->gauge_available += amount;
        if (player->gauge_available > 4080) {
            player->gauge_available = 4080;
        }
    }
}

void Player_ClearCharge(const uint8_t player)
{
    ASSERT(player < 2);
    m_Players.players[player].gauge_charged = 0;
}

void Player_SetShooting(const uint8_t player, const bool enabled)
{
    ASSERT(player < 2);
    m_Players.players[player].shot_active = enabled ? 1 : 0;
}

PLAYER_BOMB Player_UseBomb(
    const uint8_t index, SESSION *const session, const int16_t foreground_shift)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    if (Bomb_IsActive(index) || player->hyper_active) {
        return PLAYER_BOMB_NONE;
    }
    PLAYER_BOMB result;
    if (player->bombs != 0) {
        Bomb_Activate(index);
        player->bombs--;
        player->invincibility = 180;
        result = PLAYER_BOMB_STARTED;
    } else {
        if (player->gauge_available < 4080) {
            return PLAYER_BOMB_NONE;
        }
        Audio_PlayEffect(7);
        player->hyper_active = true;
        Effects_AddExplosion(index, player->center, foreground_shift);
        result = PLAYER_BOMB_HYPER;
    }
    Session_ReduceSkill(session, index);
    return result;
}

void Player_RestoreCenter(const uint8_t player, const MATH16_VECTOR center)
{
    ASSERT(player < 2);
    m_Players.players[player].center = center;
}

bool Player_Move(const uint8_t index, const uint16_t direction)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
    const MOVE_RESULT result = M_Move(direction, player->speed);
    if (result == MOVE_VALID) {
        M_Position(player);
    }
    M_Pose(player);
    return result == MOVE_VALID;
}

void Player_Draw(
    const BFNT *const patterns[2], const PI_IMAGE *const enemy,
    const int16_t foreground_shift[2])
{
    const CLIP clip = { 0, 0, 639, 399 };
    for (uint8_t i = 0; i < 2; i++) {
        const BFNT *const bank = patterns[i];
        ASSERT(
            bank->width == 32 && bank->height == 32 && bank->count == 9
            && bank->bits_per_pixel == 4);
        const PLAYER *const player = &m_Players.players[i];
        if (player->lose_time != 0) {
            if (player->lose_time != 255) {
                M_DrawLoss(i, enemy, foreground_shift[i]);
            }
            continue;
        }
        const SPRITE_VIEW sprite = {
            .pixels = bank->pixels + player->movement_cel * 3 * 32 * 32,
            .width = 32,
            .height = 32,
            .stride = 32,
        };
        Draw_BattleSprite(
            &sprite, &clip,
            Math16_Wrap(
                i * 320 + Math16_ToPixel(player->center.x)
                + foreground_shift[i]),
            Math16_ToPixel(player->center.y) - 16, -1, DRAW_REPLACE, 0xffff);
    }
}
