// Implements th07/screen_effect.h: records each effect in
// fake_ScreenEffect and draws nothing.
#include "th07/screen_effect.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"

FAKE_SCREEN_EFFECT fake_ScreenEffect;

static void M_Add(const FAKE_SCREEN_CALL call)
{
    const int32_t index = MIN(fake_ScreenEffect.call_count, FAKE_MAX_CALLS - 1);
    fake_ScreenEffect.calls[index] = call;
    fake_ScreenEffect.call_count++;
}

void ScreenEffect_FadeIn(const int32_t duration, const uint32_t color)
{
    M_Add((FAKE_SCREEN_CALL) { FAKE_FADE_IN, duration, .color = color });
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
    M_Add((FAKE_SCREEN_CALL) {
        .kind = FAKE_SHAKE,
        .duration = duration,
        .from = from,
        .to = to,
    });
}

void ScreenEffect_FadeOut(const int32_t duration, const uint32_t color)
{
    M_Add((FAKE_SCREEN_CALL) { FAKE_FADE_OUT, duration, .color = color });
}

void ScreenEffect_FadeOutScreen(const int32_t duration, const uint32_t color)
{
    M_Add(
        (FAKE_SCREEN_CALL) { FAKE_FADE_OUT_SCREEN, duration, .color = color });
}

void ScreenEffect_Flash(
    const int32_t duration, const int32_t count, const uint32_t color)
{
    M_Add((FAKE_SCREEN_CALL) {
        FAKE_FLASH,
        duration,
        .count = count,
        .color = color,
    });
}

void ScreenEffect_DrawLoading(void)
{
}
