// Implements th06/screen_effect.h: records the shakes in fake_ScreenEffect
// and draws nothing.
#include "th06/screen_effect.h"

#include "tests/th06/fakes/fake.h"

FAKE_SCREEN_EFFECT fake_ScreenEffect;

void ScreenEffect_FadeIn(const int32_t duration, const uint32_t color)
{
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
    if (fake_ScreenEffect.shake_count < FAKE_MAX_CALLS) {
        fake_ScreenEffect.shakes[fake_ScreenEffect.shake_count] =
            (FAKE_SHAKE) { duration, from, to };
    }
    fake_ScreenEffect.shake_count++;
}

void ScreenEffect_FadeOut(const int32_t duration, const uint32_t color)
{
}
