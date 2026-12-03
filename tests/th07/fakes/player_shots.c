// Implements th07/player/shots.h: answers the damage queries from
// fake_PlayerShots and records them there; there are no shots to fire.
#include "tests/th07/fakes/fake.h"
#include "th07/player.h"

FAKE_PLAYER_SHOTS fake_PlayerShots;

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    fake_PlayerShots.damage_count++;
    if (fake_PlayerShots.on_calc_damage != nullptr) {
        return fake_PlayerShots.on_calc_damage(pos, size, hit_by_bomb);
    }
    *hit_by_bomb = fake_PlayerShots.hit_by_bomb;
    return fake_PlayerShots.damage;
}
