// Implements th08/effect_pool.h: records the spawns in fake_Effect and runs
// no effects.
#include "th08/effect_pool.h"

#include "tests/th08/fakes/fake.h"
#include "th08/anm.h"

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

EFFECT *EffectPool_SpawnMoving(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const int32_t count, const uint32_t color)
{
    return EffectPool_Spawn(type, pos, count, color);
}

EFFECT *EffectPool_SpawnInOrder(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t count,
    const uint32_t color)
{
    return EffectPool_Spawn(type, pos, count, color);
}

EFFECT *EffectPool_SpawnReserved(
    const EFFECT_TYPE type, const VEC3 pos, const int32_t slot,
    const uint32_t color)
{
    EFFECT *const effect = &fake_Effect.reserved[slot];
    *effect = (EFFECT) {};
    Anm_ResetVm(&effect->vm);
    effect->vm.color = color;
    effect->pos = pos;
    effect->active = true;
    effect->type = (int8_t)type;
    fake_Effect.reserved_types[slot] = type;
    return effect;
}

EFFECT *EffectPool_SpawnReservedMoving(
    const EFFECT_TYPE type, const VEC3 pos, const VEC3 velocity,
    const int32_t slot, const uint32_t color)
{
    return EffectPool_SpawnReserved(type, pos, slot, color);
}

void EffectPool_EndReserved(const int32_t slot)
{
    fake_Effect.reserved[slot].active = false;
}

const EFFECT *EffectPool_GetReserved(const int32_t slot)
{
    return &fake_Effect.reserved[slot];
}

void EffectPool_OffsetPetals(const VEC3 offset)
{
}

void EffectPool_DrawRing(const EFFECT *const effect)
{
}

void EffectPool_DrawPetals(void)
{
}

void EffectPool_DrawNear(void)
{
}
