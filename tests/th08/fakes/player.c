// Implements th08/player.h: shows fake_PlayerState as g_Player; there is
// no player to move.
#include "th08/player.h"

#include "tests/th08/fakes/fake.h"

PLAYER fake_PlayerState;
const PLAYER *const g_Player = &fake_PlayerState;

bool Player_IsYoukai(void)
{
    return fake_PlayerState.youkai;
}
