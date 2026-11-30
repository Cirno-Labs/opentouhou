#include "th03/cpu.h"

#include "th03/collision.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/target.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    uint16_t frame;
    uint16_t safety;
    uint8_t strategy;
} CPU_STATE;

static const uint16_t m_Dodge[12][9] = {
    { GAME_KEY_UP_RIGHT, GAME_KEY_RIGHT, GAME_KEY_DOWN_RIGHT, GAME_KEY_UP,
      GAME_KEY_RIGHT, GAME_KEY_RIGHT, GAME_KEY_UP_LEFT, GAME_KEY_UP_RIGHT,
      GAME_KEY_UP_RIGHT },
    { GAME_KEY_LEFT, GAME_KEY_LEFT, GAME_KEY_UP_LEFT, GAME_KEY_DOWN,
      GAME_KEY_DOWN, GAME_KEY_DOWN, GAME_KEY_UP_LEFT, GAME_KEY_UP,
      GAME_KEY_UP_RIGHT },
    { GAME_KEY_LEFT, GAME_KEY_LEFT, GAME_KEY_UP_LEFT, GAME_KEY_LEFT,
      GAME_KEY_LEFT, GAME_KEY_UP_LEFT, GAME_KEY_UP_LEFT, GAME_KEY_LEFT,
      GAME_KEY_UP_LEFT },
    { GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_RIGHT, GAME_KEY_DOWN,
      GAME_KEY_DOWN_RIGHT, GAME_KEY_DOWN_RIGHT, GAME_KEY_LEFT, GAME_KEY_RIGHT,
      GAME_KEY_RIGHT },
    { GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_RIGHT, GAME_KEY_UP,
      GAME_KEY_DOWN_LEFT, GAME_KEY_UP, GAME_KEY_UP, GAME_KEY_LEFT,
      GAME_KEY_RIGHT },
    { GAME_KEY_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN, GAME_KEY_DOWN_LEFT,
      GAME_KEY_UP_LEFT, GAME_KEY_UP_RIGHT, GAME_KEY_UP_LEFT, GAME_KEY_LEFT,
      GAME_KEY_UP },
    { GAME_KEY_UP, GAME_KEY_UP_RIGHT, GAME_KEY_DOWN, GAME_KEY_UP_LEFT,
      GAME_KEY_UP_RIGHT, GAME_KEY_UP_RIGHT, GAME_KEY_UP, GAME_KEY_DOWN_RIGHT,
      GAME_KEY_UP },
    { GAME_KEY_UP_LEFT, GAME_KEY_RIGHT, GAME_KEY_RIGHT, GAME_KEY_UP_LEFT,
      GAME_KEY_UP_RIGHT, GAME_KEY_DOWN_RIGHT, GAME_KEY_LEFT, GAME_KEY_RIGHT,
      GAME_KEY_UP },
    { GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_RIGHT, GAME_KEY_DOWN_RIGHT,
      GAME_KEY_UP_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_UP, GAME_KEY_UP,
      GAME_KEY_UP_RIGHT, GAME_KEY_UP_RIGHT },
    { GAME_KEY_DOWN, GAME_KEY_DOWN_RIGHT, GAME_KEY_RIGHT, GAME_KEY_DOWN,
      GAME_KEY_DOWN_RIGHT, GAME_KEY_DOWN_RIGHT, GAME_KEY_LEFT, GAME_KEY_RIGHT,
      GAME_KEY_RIGHT },
    { GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN_RIGHT,
      GAME_KEY_DOWN, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN, GAME_KEY_DOWN,
      GAME_KEY_LEFT, GAME_KEY_RIGHT },
    { GAME_KEY_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN, GAME_KEY_DOWN_LEFT,
      GAME_KEY_UP_LEFT, GAME_KEY_UP_RIGHT, GAME_KEY_UP_LEFT, GAME_KEY_LEFT,
      GAME_KEY_UP },
};

static const uint16_t m_Retry[3][9] = {
    { GAME_KEY_RIGHT, GAME_KEY_DOWN_RIGHT, GAME_KEY_DOWN, 0, GAME_KEY_UP_RIGHT,
      GAME_KEY_DOWN_LEFT, GAME_KEY_UP_LEFT, GAME_KEY_LEFT, GAME_KEY_UP },
    { GAME_KEY_LEFT, GAME_KEY_RIGHT, GAME_KEY_DOWN, GAME_KEY_DOWN_LEFT,
      GAME_KEY_DOWN_RIGHT, 0, GAME_KEY_UP_LEFT, GAME_KEY_UP_RIGHT,
      GAME_KEY_UP },
    { GAME_KEY_LEFT, GAME_KEY_DOWN_LEFT, GAME_KEY_DOWN, 0, GAME_KEY_UP_LEFT,
      GAME_KEY_DOWN_RIGHT, GAME_KEY_UP_RIGHT, GAME_KEY_RIGHT, GAME_KEY_UP },
};

static CPU_STATE m_States[2];

static uint16_t M_Toward(const MATH16_VECTOR center, const MATH16_VECTOR target)
{
    uint8_t flags = Math16_Wrap(target.x + 256) < center.x;
    flags |= (Math16_Wrap(target.x - 256) > center.x) << 1;
    flags |= (Math16_Wrap(target.y + 1280) < center.y) << 2;
    flags |= (center.y < target.y) << 3;
    switch (flags) {
    case 1:
        return GAME_KEY_LEFT;
    case 2:
        return GAME_KEY_RIGHT;
    case 4:
        return GAME_KEY_UP;
    case 8:
        return GAME_KEY_DOWN;
    case 5:
        return GAME_KEY_UP | GAME_KEY_LEFT;
    case 9:
        return GAME_KEY_DOWN | GAME_KEY_LEFT;
    case 6:
        return GAME_KEY_UP | GAME_KEY_RIGHT;
    case 10:
        return GAME_KEY_DOWN | GAME_KEY_RIGHT;
    default:
        return 0;
    }
}

static uint16_t M_Away(
    const uint8_t pattern, const int16_t relative_y, const MATH16_VECTOR center)
{
    ASSERT(pattern < 12);
    const uint8_t column = center.x >= 3840 ? 0 : center.x >= 256 ? 1 : 2;
    uint16_t direction;
    if (relative_y < -256) {
        direction = column == 1 || center.y >= 2048 ? m_Dodge[pattern][column]
            : column == 0                           ? GAME_KEY_LEFT
                                                    : GAME_KEY_RIGHT;
    } else {
        direction = m_Dodge[pattern][(relative_y < 512 ? 3 : 6) + column];
    }
    if (center.y >= 4864 && direction == GAME_KEY_DOWN) {
        direction = center.x >= 2048 ? GAME_KEY_LEFT : GAME_KEY_RIGHT;
    }
    return direction;
}

static void M_Hit(
    const uint8_t player, const uint16_t size, CPU_INPUT *const input)
{
    MATH16_VECTOR collision;
    if (!input->protected
        && Collision_Query(
            player, Player_GetCenter(player), size, input->palette_tone,
            &collision)) {
        input->hit = true;
    }
}

static bool M_Approach(
    const uint8_t player, RANDOM *const random, CPU_INPUT *const input)
{
    const MATH16_VECTOR center = Player_GetCenter(player);
    const uint16_t direction =
        M_Toward(center, Target_Select(player, input->boss_target));
    Random_Ring(random);
    Player_Move(player, direction);
    M_Hit(player, 4, input);
    if (!input->hit) {
        return false;
    }
    input->hit = false;
    if (input->gauge_charged <= 1280 && Random_Ring(random) % 4 == 0) {
        return true;
    }
    input->hit = true;
    return false;
}

static bool M_Dodge(const uint8_t player, CPU_INPUT *const input)
{
    const MATH16_VECTOR origin = Player_GetCenter(player);
    if (input->result_frame % 4 == 0) {
        for (uint8_t size = 32; size <= 80; size += 16) {
            M_Hit(player, size, input);
            if (input->hit) {
                break;
            }
        }
    }
    uint16_t direction;
    if (!input->hit) {
        direction = M_Toward(origin, Target_Select(player, input->boss_target));
    } else {
        const MATH16_VECTOR collision = Collision_GetLastHit();
        const int16_t dx = Math16_Wrap(collision.x - origin.x);
        const int16_t dy = Math16_Wrap(collision.y - origin.y);
        input->hit = false;
        const uint8_t side = dx <= -256 ? 0 : dx <= 256 ? 1 : 2;
        const uint8_t pattern = side + m_States[player].strategy * 3;
        direction = M_Away(pattern, dy, origin);
    }
    uint8_t attempt = 0;
    uint8_t retry = 0;
    uint8_t region = 0;
    while (true) {
        Player_Move(player, direction);
        M_Hit(player, retry == 0 ? 20 : 4, input);
        if (!input->hit) {
            return false;
        }
        input->hit = false;
        Player_RestoreCenter(player, origin);
        attempt++;
        if (attempt < 9) {
            const int16_t x = Collision_GetLastHit().x;
            region = x < 1280 ? 0 : x < 2816 ? 1 : 2;
            direction = m_Retry[region][attempt];
        } else if (retry < 9) {
            direction = m_Retry[region][retry++];
        } else {
            if (input->gauge_charged <= 1024) {
                return true;
            }
            input->hit = true;
            return false;
        }
    }
}

void Cpu_Init(void)
{
    memset(m_States, 0, sizeof(m_States));
}

void Cpu_BeginRound(const uint16_t safety_frames[2])
{
    for (size_t i = 0; i < 2; i++) {
        m_States[i].frame = 0;
        m_States[i].safety = safety_frames[i];
    }
}

void Cpu_ResetFrame(const uint8_t player)
{
    ASSERT(player < 2);
    m_States[player].frame = 0;
}

CPU_ACTION Cpu_Update(
    const uint8_t player, RANDOM *const random, CPU_INPUT input)
{
    ASSERT(player < 2);
    m_States[player].frame++;
    const bool bomb = m_States[player].frame <= m_States[player].safety
        ? M_Dodge(player, &input)
        : M_Approach(player, random, &input);
    return (CPU_ACTION) {
        .formation = Target_TakeFormation(),
        .bomb = bomb,
        .hit = input.hit,
    };
}
