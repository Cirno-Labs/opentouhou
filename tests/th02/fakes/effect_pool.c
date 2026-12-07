#include "tests/th02/fakes/effect_pool.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void EffectPool_InitSparks(void)
{
    Fake_Called("EffectPool_InitSparks");
}

void EffectPool_SetSparkDrift(int16_t acceleration_x)
{
    Fake_Called("EffectPool_SetSparkDrift");
}

void EffectPool_AddSparks(
    uint8_t back, int16_t left, uint16_t top, int16_t speed, int16_t count,
    bool as_sprite)
{
    Fake_Called("EffectPool_AddSparks");
}

void EffectPool_InvalidateSparks(void)
{
    Fake_Called("EffectPool_InvalidateSparks");
}

void EffectPool_UpdateSparks(const SPARK_IMAGES *images)
{
    Fake_Called("EffectPool_UpdateSparks");
}

void EffectPool_InitWeather(void)
{
    Fake_Called("EffectPool_InitWeather");
}

void EffectPool_BeginStage(uint8_t stage, bool reduce_effects)
{
    Fake_Called("EffectPool_BeginStage");
}

void EffectPool_InvalidateWeather(void)
{
    Fake_Called("EffectPool_InvalidateWeather");
}

void EffectPool_UpdateWeather(
    uint8_t stage, bool reduce_effects, uint8_t *slowdown)
{
    Fake_Called("EffectPool_UpdateWeather");
}

void EffectPool_StartStorm(void)
{
    Fake_Called("EffectPool_StartStorm");
}

void EffectPool_StartLightning(void)
{
    Fake_Called("EffectPool_StartLightning");
}

void EffectPool_StopLightning(void)
{
    Fake_Called("EffectPool_StopLightning");
}
