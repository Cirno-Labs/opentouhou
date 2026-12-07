// Implements th06/effect_pool.h: records the spawns in fake_Effect and runs no
// effects.
#include "th06/effect_pool.h"

#include "tests/th06/fakes/fake.h"

#include "core/base/utils.h"

FAKE_EFFECT fake_Effect;

RESULT EffectPool_Register(void)
{
    return OK;
}

void EffectPool_Remove(void)
{
}

EFFECT *EffectPool_Spawn(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t count,
    const uint32_t color)
{
    const int32_t index = MIN(fake_Effect.spawn_count, FAKE_MAX_CALLS - 1);
    fake_Effect.spawns[index] = (FAKE_EFFECT_SPAWN) { type, pos, count, color };
    fake_Effect.spawn_count++;
    return &fake_Effect.effects[index];
}
