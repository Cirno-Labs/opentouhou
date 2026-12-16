// Implements th08/screen_effect.h: records the flashes, the ramped shakes
// and the stops in fake_ScreenEffect and runs no effect.
#include "th08/screen_effect.h"

#include "tests/th08/fakes/fake.h"

FAKE_SCREEN_EFFECT fake_ScreenEffect;

void ScreenEffect_FadeIn(const int32_t duration, const uint32_t color)
{
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
}

void ScreenEffect_ShakeRamp(
    const int32_t amplitude, const int32_t rise, const int32_t hold,
    const int32_t fall)
{
    fake_ScreenEffect.shake_ramp_count++;
    fake_ScreenEffect.shake_ramp[0] = amplitude;
    fake_ScreenEffect.shake_ramp[1] = rise;
    fake_ScreenEffect.shake_ramp[2] = hold;
    fake_ScreenEffect.shake_ramp[3] = fall;
}

void ScreenEffect_FadeOut(const int32_t duration, const uint32_t color)
{
}

void ScreenEffect_FadeOutScreen(const int32_t duration, const uint32_t color)
{
}

void ScreenEffect_Flash(
    const int32_t duration, const int32_t count, const uint32_t color)
{
    fake_ScreenEffect.flash_count++;
    fake_ScreenEffect.flash_duration = duration;
    fake_ScreenEffect.flash_flashes = count;
    fake_ScreenEffect.flash_color = color;
}

void ScreenEffect_StartLoadingFade(void)
{
}

void ScreenEffect_EndLoadingFade(void)
{
}

void ScreenEffect_StopFor(const int32_t frames)
{
    fake_ScreenEffect.stop_frames = frames;
}

void ScreenEffect_CountFrame(void)
{
    if (fake_ScreenEffect.stop_frames != 0) {
        fake_ScreenEffect.stop_frames--;
    }
}
