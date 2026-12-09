#include "th03/collision.h"
#include "th03/enemy_pool.h"
#include "th03/input.h"
#include "th03/player.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

// Dodges in the first safety frames of each movement frame count, then
// approaches its target. Player keeps hit and weapon state; Collision
// retains the last hit.

typedef struct {
    const MATH16_VECTOR *boss_target;
    uint16_t result_frame;
    uint16_t gauge_charged;
    int16_t palette_tone;
    bool protected;
    bool hit;
} CPU_INPUT;

typedef struct {
    uint16_t frame;
    uint16_t safety;
    uint8_t strategy;
    uint8_t thresholds[64];
    uint8_t cursor;
} CPU_STATE;

static const uint16_t m_Dodge[12][9] = {
    {
        GAME_KEY_UP_RIGHT,
        GAME_KEY_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_UP,
        GAME_KEY_RIGHT,
        GAME_KEY_RIGHT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP_RIGHT,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP,
        GAME_KEY_UP_RIGHT,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP_LEFT,
    },
    {
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_RIGHT,
    },
    {
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_UP,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_UP,
        GAME_KEY_UP,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP,
    },
    {
        GAME_KEY_UP,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_DOWN,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_UP,
    },
    {
        GAME_KEY_UP_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_RIGHT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_UP,
    },
    {
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_UP,
        GAME_KEY_UP,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP_RIGHT,
    },
    {
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_RIGHT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_RIGHT,
    },
    {
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN,
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP,
    },
};

static const uint16_t m_Retry[3][9] = {
    {
        GAME_KEY_RIGHT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_DOWN,
        0,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_UP_LEFT,
        GAME_KEY_LEFT,
        GAME_KEY_UP,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_RIGHT,
        GAME_KEY_DOWN,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN_RIGHT,
        0,
        GAME_KEY_UP_LEFT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_UP,
    },
    {
        GAME_KEY_LEFT,
        GAME_KEY_DOWN_LEFT,
        GAME_KEY_DOWN,
        0,
        GAME_KEY_UP_LEFT,
        GAME_KEY_DOWN_RIGHT,
        GAME_KEY_UP_RIGHT,
        GAME_KEY_RIGHT,
        GAME_KEY_UP,
    },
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
        direction = column == 1 || center.y >= 2048 //
            ? m_Dodge[pattern][column]
            : column == 0 //
                ? GAME_KEY_LEFT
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

static bool M_Approach(const uint8_t player, CPU_INPUT *const input)
{
    const MATH16_VECTOR center = Player_GetCenter(player);
    const uint16_t direction =
        M_Toward(center, EnemyPool_SelectTarget(player, input->boss_target));
    Random_RingU16();
    Player_Move(player, direction);
    M_Hit(player, 4, input);
    if (!input->hit) {
        return false;
    }
    input->hit = false;
    if (input->gauge_charged <= 1280 && Random_RingU16() % 4 == 0) {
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
        direction = M_Toward(
            origin, EnemyPool_SelectTarget(player, input->boss_target));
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

static void M_Init(void)
{
    memset(m_States, 0, sizeof(m_States));
}

static void M_BeginRound(
    const uint8_t player, const uint8_t thresholds[64],
    const uint16_t safety_frames)
{
    ASSERT(player < 2);
    CPU_STATE *const state = &m_States[player];
    memcpy(state->thresholds, thresholds, sizeof(state->thresholds));
    state->cursor = 0;
    state->frame = 0;
    state->safety = safety_frames;
}

static void M_ResetFrame(const uint8_t player)
{
    ASSERT(player < 2);
    m_States[player].frame = 0;
}

// Advances one unlocked step, including its frame increment, real movement
// and collision queries, then spends a requested Bomb. The shared target
// marker sets the shot cadence; a hit or a charge threshold the gauge
// passes overrides the incoming keys.
static uint16_t M_Control(
    const uint8_t player, uint16_t keys, const PLAYER_INPUT *const input,
    PLAYER_ACTION *const action)
{
    ASSERT(player < 2);
    CPU_STATE *const state = &m_States[player];
    CPU_INPUT cpu = {
        .boss_target = input->boss_target,
        .result_frame = input->result_frame,
        .gauge_charged = g_Players->players[player].gauge_charged,
        .palette_tone = input->palette_tone,
        .protected = Player_IsProtected(player),
    };
    state->frame++;
    const bool bomb = state->frame <= state->safety //
        ? M_Dodge(player, &cpu)
        : M_Approach(player, &cpu);
    const uint8_t formation = EnemyPool_TakeFormation();
    if (bomb && Player_UseBomb(player, input->foreground_shift)) {
        action->damage_all = true;
    }
    const uint16_t period = formation == 0 //
        ? 6
        : formation == 255 //
            ? 32
            : formation == 254 //
                ? 7
                : 10;
    if (input->result_frame % period == 0) {
        Player_SetShotRelease(player, 4);
        keys = GAME_KEY_SHOT;
    }
    if (cpu.hit) {
        Player_SetShotRelease(player, 4);
        return 0;
    }
    const PLAYER *const self = &g_Players->players[player];
    if ((self->bombs != 0 || self->halfhearts > 3)
        && (state->thresholds[state->cursor] < (self->gauge_available >> 4)
            || self->gauge_available == 4080)) {
        Player_SetShotRelease(player, 0);
        keys = GAME_KEY_SHOT;
        if (self->gauge_charged >= self->gauge_available) {
            Player_SetShotRelease(player, 4);
            keys = 0;
            state->cursor = (state->cursor + 1) % 64;
        }
    }
    return keys;
}

const PLAYER_STRATEGY g_PlayerCpu = {
    .init = M_Init,
    .begin_round = M_BeginRound,
    .reset_frame = M_ResetFrame,
    .control = M_Control,
};
