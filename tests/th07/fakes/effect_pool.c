// Implements th07/effect_pool.h: records the spawns in fake_Effect and runs no
// effects.
#include "th07/effect_pool.h"

#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"

#include "core/base/utils.h"

FAKE_EFFECT fake_Effect;

RESULT EffectPool_Register(void)
{
    return fake_Effect.on_register != nullptr ? fake_Effect.on_register() : OK;
}

void EffectPool_Remove(void)
{
    if (fake_Effect.on_remove != nullptr) {
        fake_Effect.on_remove();
    }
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
    fake_Effect.reserved_types[slot] = type;
    if (fake_Effect.on_spawn_reserved != nullptr) {
        fake_Effect.on_spawn_reserved(effect);
    }
    return effect;
}

void EffectPool_OffsetPetals(const VEC3 offset)
{
}

void EffectPool_StartPetalsFalling(void)
{
}

void EffectPool_SetColorScale(
    const float red, const float green, const float blue, const float alpha)
{
}

void EffectPool_DrawPetals(void)
{
}
