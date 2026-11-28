#include "tests/test.h"
#include "tests/th02/th02_sound.h"
#include "th02/audio.h"

#include <string.h>

TEST(original_priority_matrix_reaches_the_driver_at_the_update_boundary)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    const uint8_t priorities[33] = {
        0, 0, 32, 9, 2, 16, 5, 6, 48, 8, 9, 5, 16, 10, 17, 12, 32, 32, 16,
    };
    for (int16_t first = 0; first < 33; first++) {
        for (int16_t second = 0; second < 33; second++) {
            Audio_ResetEffects();
            Audio_PlayEffect(first);
            Audio_PlayEffect(second);
            TestSound_Check(&sound, -1);
            Audio_UpdateEffects();
            TestSound_Check(
                &sound,
                priorities[first] <= priorities[second] ? second : first);
        }
    }
    TestSound_Free(&sound);
}

TEST(original_hold_frames_reject_low_priority_until_the_expiry_update)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    const uint8_t holds[19] = {
        0, 0, 36, 16, 4, 16, 8, 10, 48, 80, 24, 17, 11, 4, 80, 16, 48, 74, 32,
    };
    for (int16_t id = 2; id <= 18; id++) {
        Audio_ResetEffects();
        Audio_PlayEffect(id);
        Audio_UpdateEffects();
        TestSound_Check(&sound, id);
        for (uint8_t frame = 1; frame <= holds[id]; frame++) {
            Audio_PlayEffect(0);
            Audio_UpdateEffects();
            TestSound_Check(&sound, -1);
        }
        Audio_PlayEffect(0);
        Audio_UpdateEffects();
        TestSound_Check(&sound, 0);
    }
    TestSound_Free(&sound);
}

TEST(equal_priority_restarts_and_reset_keeps_the_driver_voice)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_PlayEffect(SOUND_EFFECT_BOSS_HEAVY_HIT);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 2);
    Audio_PlayEffect(SOUND_EFFECT_SHOT);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    Audio_PlayEffect(SOUND_EFFECT_BOMB_2);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 16);
    Audio_ResetEffects();
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    TestSound_Free(&sound);
}

TEST(force_starts_immediately_and_overrides_higher_priority)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_PlayEffect(SOUND_EFFECT_EXTEND);
    Audio_ForceEffect(SOUND_EFFECT_SHOT);
    TestSound_Check(&sound, 1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    TestSound_Free(&sound);
}

TEST(unavailable_fm_ignores_requests_before_validating_the_id)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_InitEffects(nullptr);
    Audio_PlayEffect(INT16_MIN);
    Audio_UpdateEffects();
    Audio_ForceEffect(INT16_MAX);
    TestSound_Check(&sound, -1);
    Audio_InitEffects(sound.actual);
    Audio_PlayEffect(SOUND_EFFECT_BOSS_HEAVY_HIT);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 2);
    TestSound_Free(&sound);
}

TEST(measured_effect_completions_advance_driver_and_fade_before_playback)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    MUSIC_WAIT wait;
    MUSIC_WAIT expected_wait;
    Audio_InitWait(&wait);
    Audio_InitWait(&expected_wait);
    Audio_InitClock(sound.actual, nullptr, &wait);
    const TH02_CLOCK_SAMPLE clocks[] = {
        { .key = TH02_CLOCK_FRAME, .microseconds = 1000000 },
        { .key = TH02_CLOCK_ORIGIN, .microseconds = 1000000 },
        { .key = TH02_CLOCK_EFFECT_KEY, .microseconds = 1010000 },
        { .key = TH02_CLOCK_EFFECT_KEY + 1, .microseconds = 1020000 },
    };
    Audio_Begin(clocks, ARRAY_SIZE(clocks));
    Audio_ForceEffect(SOUND_EFFECT_BOSS_HEAVY_HIT);
    Pmd_Render(sound.expected, nullptr, 480);
    Pmd_Effect(sound.expected, 2);
    Audio_ForceEffect(SOUND_EFFECT_BOMB_2);
    Pmd_Render(sound.expected, nullptr, 480);
    Pmd_Effect(sound.expected, 16);
    TestSound_Check(&sound, -1);
    Audio_AdvanceWait(&expected_wait, 960);
    CHECK(memcmp(&wait, &expected_wait, sizeof(wait)) == 0);
    CHECK(!Audio_Failed());
    Audio_InitClock(nullptr, nullptr, nullptr);
    TestSound_Free(&sound);
}

TEST(legacy_clocks_do_not_advance_effects_without_completion_samples)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    MUSIC_WAIT wait;
    Audio_InitWait(&wait);
    Audio_InitClock(sound.actual, nullptr, &wait);
    const TH02_CLOCK_SAMPLE clocks[] = {
        { .key = TH02_CLOCK_FRAME, .microseconds = 1000000 },
        { .key = TH02_CLOCK_ORIGIN, .microseconds = 1000000 },
    };
    Audio_Begin(clocks, ARRAY_SIZE(clocks));
    Audio_ForceEffect(SOUND_EFFECT_BOSS_HEAVY_HIT);
    TestSound_Check(&sound, 2);
    CHECK(!Audio_Failed());
    Audio_InitClock(nullptr, nullptr, nullptr);
    TestSound_Free(&sound);
}

TEST(measured_clock_requires_its_origin)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    MUSIC_WAIT wait;
    Audio_InitWait(&wait);
    Audio_InitClock(sound.actual, nullptr, &wait);
    const TH02_CLOCK_SAMPLE clock = { .key = TH02_CLOCK_FRAME,
                                      .microseconds = 1000000 };
    Audio_Begin(&clock, 1);
    CHECK(Audio_Failed());
    CHECK(!Result_Ignore(Audio_TakeError()));
    CHECK(!Audio_Failed());
    Audio_InitClock(nullptr, nullptr, nullptr);
    TestSound_Free(&sound);
}

TEST(effect_entry_precedes_pending_interrupts_in_the_completion_sample)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    MUSIC_WAIT wait;
    MUSIC_WAIT expected_wait;
    Audio_InitWait(&wait);
    Audio_InitWait(&expected_wait);
    Audio_InitClock(sound.actual, nullptr, &wait);
    const TH02_CLOCK_SAMPLE clocks[] = {
        { .key = TH02_CLOCK_FRAME, .microseconds = 1000000 },
        { .key = TH02_CLOCK_ORIGIN, .microseconds = 1000000 },
        { .key = TH02_CLOCK_EFFECT_ENTRY_KEY, .microseconds = 1010000 },
        { .key = TH02_CLOCK_EFFECT_KEY, .microseconds = 1020000 },
    };
    Audio_Begin(clocks, ARRAY_SIZE(clocks));
    Audio_ForceEffect(SOUND_EFFECT_BOSS_HEAVY_HIT);
    Pmd_Render(sound.expected, nullptr, 480);
    TestSound_Check(&sound, 2);
    Audio_AdvanceWait(&expected_wait, 480);
    CHECK(memcmp(&wait, &expected_wait, sizeof(wait)) == 0);
    CHECK(!Audio_Failed());
    Audio_InitClock(nullptr, nullptr, nullptr);
    TestSound_Free(&sound);
}
