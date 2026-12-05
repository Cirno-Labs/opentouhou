// Implements th07/bomb.h: records the calls in fake_Bomb, answers
// Bomb_DamageEnemy from it and runs no bomb.
#include "th07/bomb.h"

#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"

#include <string.h>

FAKE_BOMB fake_Bomb;
const BOMB *const g_Bomb = &fake_Bomb.state;

void Bomb_Reset(void)
{
    fake_Bomb.reset_count++;
    fake_Bomb.state.running = false;
    memset(&fake_Bomb.result, 0, sizeof(fake_Bomb.result));
    fake_Bomb.result.speed_scale = 1.0f;
    fake_Bomb.result.flat_star_score = true;
}

BOMB_RESULT Bomb_Start(
    const bool focused, const VEC3 player_pos, const VEC3 target)
{
    fake_Bomb.start_count++;
    fake_Bomb.state.running = true;
    fake_Bomb.state.focused = focused;
    fake_Bomb.update_count++;
    return fake_Bomb.result;
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    fake_Bomb.update_count++;
    return fake_Bomb.result;
}

void Bomb_ClearAreas(void)
{
    fake_Bomb.clear_count++;
}

int32_t Bomb_DamageEnemy(const VEC3 min, const VEC3 max, int32_t *const hits)
{
    *hits = fake_Bomb.hits;
    return fake_Bomb.damage;
}

void Bomb_AddClearArea(
    const VEC3 pos, const float width, const float height, const ITEM_TYPE item)
{
}

void Bomb_AddClearCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames, const ITEM_TYPE item)
{
    if (fake_Bomb.circle_count < FAKE_MAX_CALLS) {
        fake_Bomb.circles[fake_Bomb.circle_count] =
            (FAKE_CLEAR_CIRCLE) { pos, radius, growth, frames, item };
    }
    fake_Bomb.circle_count++;
}

void Bomb_Draw(const ANM_DRAW *const draw, const VEC3 player_pos)
{
    fake_Bomb.draw_count++;
}
