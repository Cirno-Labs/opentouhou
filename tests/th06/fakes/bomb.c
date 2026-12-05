// Implements th06/bomb.h: records the calls in fake_Bomb, answers
// Bomb_DamageEnemy from it and draws nothing.
#include "th06/bomb.h"

#include "tests/th06/fakes/fake.h"

#include <string.h>

FAKE_BOMB fake_Bomb;
const BOMB *const g_Bomb = &fake_Bomb.state;

static void M_Update(void)
{
    fake_Bomb.update_count++;
    fake_Bomb.clear_count_at_update = fake_Bomb.clear_count;
}

void Bomb_Reset(void)
{
    fake_Bomb.reset_count++;
    fake_Bomb.state.running = false;
    memset(&fake_Bomb.result, 0, sizeof(fake_Bomb.result));
    fake_Bomb.result.speed_scale = 1.0f;
}

BOMB_RESULT Bomb_Start(const VEC3 player_pos, const VEC3 target)
{
    fake_Bomb.start_count++;
    fake_Bomb.state.running = true;
    M_Update();
    return fake_Bomb.result;
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    M_Update();
    return fake_Bomb.result;
}

void Bomb_ClearAreas(void)
{
    fake_Bomb.clear_count++;
}

int32_t Bomb_DamageEnemy(const VEC3 min, const VEC3 max, int32_t *const hits)
{
    fake_Bomb.damage_min = min;
    fake_Bomb.damage_max = max;
    *hits = fake_Bomb.hits;
    return fake_Bomb.damage;
}

void Bomb_Draw(const VEC3 player_pos)
{
}
