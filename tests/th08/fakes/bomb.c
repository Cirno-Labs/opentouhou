// Implements th08/bomb.h: records the calls in fake_Bomb, answers from it
// and runs no bomb.
#include "th08/bomb.h"

#include "tests/th08/fakes/fake.h"
#include "th08/anm.h"

#include <string.h>

FAKE_BOMB fake_Bomb;
const BOMB *const g_Bomb = &fake_Bomb.state;

void Bomb_Reset(void)
{
    fake_Bomb.reset_count++;
    fake_Bomb.state.running = false;
}

BOMB_RESULT Bomb_Start(
    const bool youkai, const bool last_word, const VEC3 player_pos,
    const VEC3 target)
{
    fake_Bomb.start_count++;
    fake_Bomb.state.running = true;
    fake_Bomb.state.youkai = youkai;
    fake_Bomb.state.last_word = last_word;
    fake_Bomb.state.dissolve = false;
    return fake_Bomb.result;
}

BOMB_RESULT Bomb_StartDissolve(const VEC3 player_pos, const VEC3 target)
{
    fake_Bomb.start_count++;
    fake_Bomb.state.running = true;
    fake_Bomb.state.youkai = false;
    fake_Bomb.state.last_word = false;
    fake_Bomb.state.dissolve = true;
    return fake_Bomb.result;
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    fake_Bomb.update_count++;
    if (fake_Bomb.update_count == fake_Bomb.stop_at) {
        fake_Bomb.state.running = false;
        fake_Bomb.result.speed_scale = 1.0f;
    }
    return fake_Bomb.result;
}

void Bomb_Draw(const VEC3 player_pos, const ANM_DRAW *const draw)
{
    fake_Bomb.draw_count++;
}

void Bomb_SetUp(
    BOMB *const bomb, const int32_t duration, const int32_t invulnerable_frames)
{
    bomb->duration = duration;
    bomb->invulnerable_frames = invulnerable_frames;
}

bool Bomb_HasTickedTo(const BOMB *const bomb, const int32_t frame)
{
    return bomb->timer.current == frame;
}

bool Bomb_HasTickedEvery(const BOMB *const bomb, const int32_t frames)
{
    return bomb->timer.current % frames == 0;
}

bool Bomb_IsStarting(const BOMB *const bomb)
{
    return bomb->timer.current == 0;
}

void Bomb_Tint(const BOMB *const bomb, const uint32_t tint)
{
}

void Bomb_Place(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos = pos;
}

void Bomb_Turn(ANM_VM *const vm, const float angle)
{
    vm->rotation.z = angle;
}

void Bomb_StartFadingRing(
    BOMB *const bomb, const int32_t script, const float waves, const VEC3 to,
    const float width, const float width_to)
{
    fake_Bomb.ring_count++;
}
