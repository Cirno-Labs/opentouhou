#include "tests/th02/fakes/effects.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void Effects_InitSparks(void)
{
    Fake_Called("Effects_InitSparks");
}

void Effects_ResetSparksStage(bool reduce_effects)
{
    Fake_Called("Effects_ResetSparksStage");
}

void Effects_SetSparkDrift(int16_t acceleration_x)
{
    Fake_Called("Effects_SetSparkDrift");
}

void Effects_AddSparks(
    uint8_t back, int16_t left, uint16_t top, int16_t speed, int16_t count,
    bool as_sprite)
{
    Fake_Called("Effects_AddSparks");
}

void Effects_InvalidateSparks(void)
{
    Fake_Called("Effects_InvalidateSparks");
}

void Effects_UpdateSparks(const SPARK_IMAGES *images)
{
    Fake_Called("Effects_UpdateSparks");
}

void Effects_InitWeather(void)
{
    Fake_Called("Effects_InitWeather");
}

void Effects_ResetWeatherStage(uint8_t stage)
{
    Fake_Called("Effects_ResetWeatherStage");
}

void Effects_InvalidateWeather(void)
{
    Fake_Called("Effects_InvalidateWeather");
}

void Effects_UpdateWeather(
    uint8_t stage, bool reduce_effects, uint8_t *slowdown)
{
    Fake_Called("Effects_UpdateWeather");
}

void Effects_StartStorm(void)
{
    Fake_Called("Effects_StartStorm");
}

void Effects_StartLightning(void)
{
    Fake_Called("Effects_StartLightning");
}

void Effects_StopLightning(void)
{
    Fake_Called("Effects_StopLightning");
}
