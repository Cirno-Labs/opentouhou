// Implements th06/bomb.h: Bomb_Update records what the bomb sees in
// fake_Bomb and draws nothing.
#include "th06/bomb.h"

#include "tests/th06/fakes/fake.h"
#include "th06/player.h"

FAKE_BOMB fake_Bomb;

void Bomb_Update(void)
{
    fake_Bomb.update_count++;
    fake_Bomb.seen_hit = g_Player.bomb.hits[0];
    fake_Bomb.seen_area = g_Player.bomb.clear_areas[0];
    if (fake_Bomb.invulnerable) {
        g_Player.state.value = PLAYER_INVULNERABLE;
    }
}

void Bomb_Draw(void)
{
}
