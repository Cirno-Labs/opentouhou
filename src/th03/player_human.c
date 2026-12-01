#include "th03/input.h"
#include "th03/player.h"

#include "core/base/assert.h"

#include <string.h>

// The last accepted movement keys, kept across rounds.
static uint16_t m_Movement[2];

static void M_Init(void)
{
    memset(m_Movement, 0, sizeof(m_Movement));
}

// A conflicting key combination retries once without the keys that last
// moved the player, and then keeps the old history.
static uint16_t M_Control(
    const uint8_t player, const uint16_t keys, RANDOM *const random,
    SESSION *const session, const PLAYER_INPUT *const input,
    PLAYER_ACTION *const action)
{
    ASSERT(player < 2);
    uint16_t movement = keys & 0x0f0f;
    bool first = true;
    while (!Player_Move(player, movement) && movement != 0 && first
           && m_Movement[player] != movement) {
        movement &= (uint16_t)~m_Movement[player];
        first = false;
    }
    if (first) {
        m_Movement[player] = movement;
    }
    return keys;
}

const PLAYER_STRATEGY g_HumanPlayer = {
    .init = M_Init,
    .control = M_Control,
};
