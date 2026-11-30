#include "th03/player.h"

#include "th03/display/draw.h"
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
} PLAYER;

typedef struct {
    PLAYER players[2];
    MATH16_VECTOR velocity;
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

void Player_Init(const uint8_t characters[2])
{
    memset(&m_Players, 0, sizeof(m_Players));
    for (size_t i = 0; i < 2; i++) {
        ASSERT(characters[i] < 9);
        memcpy(m_Players.players[i].speed, m_Speeds[characters[i]], 4);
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
    }
}

void Player_UpdateMovement(const uint8_t index, const uint16_t keys)
{
    ASSERT(index < 2);
    PLAYER *const player = &m_Players.players[index];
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
    M_Pose(player);
}

MATH16_VECTOR Player_GetCenter(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Players.players[player].center;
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

void Player_DrawNormal(
    const BFNT *const patterns[2], const int16_t foreground_shift[2])
{
    const CLIP clip = { 0, 0, 639, 399 };
    for (uint8_t i = 0; i < 2; i++) {
        const BFNT *const bank = patterns[i];
        ASSERT(
            bank->width == 32 && bank->height == 32 && bank->count == 9
            && bank->bits_per_pixel == 4);
        const PLAYER *const player = &m_Players.players[i];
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
