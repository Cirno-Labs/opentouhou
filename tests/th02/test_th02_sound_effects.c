#include "tests/test.h"
#include "tests/th02/th02_sound.h"
#include "th02/audio.h"

#include <string.h>

// Plays each effect from first to end - 1 and then each of the 33 effects,
// and checks that the one of higher priority reaches the driver at the
// next update, the second on a tie.
static void M_CheckPriorities(const int16_t first, const int16_t end)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    const uint8_t priorities[33] = {
        0, 0, 32, 9, 2, 16, 5, 6, 48, 8, 9, 5, 16, 10, 17, 12, 32, 32, 16,
    };
    for (int16_t one = first; one < end; one++) {
        for (int16_t two = 0; two < 33; two++) {
            Audio_ResetEffects();
            Audio_PlayEffect(one);
            Audio_PlayEffect(two);
            TestSound_Check(&sound, -1);
            Audio_UpdateEffects();
            TestSound_Check(
                &sound, priorities[one] <= priorities[two] ? two : one);
        }
    }
    TestSound_Free(&sound);
}

TEST(original_priority_matrix_from_effects_0_to_10)
{
    M_CheckPriorities(0, 11);
}

TEST(original_priority_matrix_from_effects_11_to_21)
{
    M_CheckPriorities(11, 22);
}

TEST(original_priority_matrix_from_effects_22_to_32)
{
    M_CheckPriorities(22, 33);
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
    Audio_PlayEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 2);
    Audio_PlayEffect(AUDIO_EFFECT_SHOT);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    Audio_PlayEffect(AUDIO_EFFECT_BOMB_2);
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
    Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
    Audio_ForceEffect(AUDIO_EFFECT_SHOT);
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
    Audio_PlayEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 2);
    TestSound_Free(&sound);
}

TEST(measured_effect_completions_advance_the_driver_before_playback)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_InitMusic(sound.actual, nullptr, nullptr, SETTINGS_MUSIC_FM);
    const INPUT_TIME_SAMPLE clocks[] = {
        { .key = INPUT_TIME_FRAME, .microseconds = 1000000 },
        { .key = INPUT_TIME_ORIGIN, .microseconds = 1000000 },
        { .key = INPUT_TIME_EFFECT_KEY, .microseconds = 1010000 },
        { .key = INPUT_TIME_EFFECT_KEY + 1, .microseconds = 1020000 },
    };
    CHECK(IS_OK(Audio_Begin(clocks, ARRAY_SIZE(clocks))));
    Audio_ForceEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
    Pmd_Render(sound.expected, nullptr, 480);
    CHECK(IS_OK(Pmd_PlayEffect(sound.expected, 2)));
    Audio_ForceEffect(AUDIO_EFFECT_BOMB_2);
    Pmd_Render(sound.expected, nullptr, 480);
    CHECK(IS_OK(Pmd_PlayEffect(sound.expected, 16)));
    TestSound_Check(&sound, -1);
    CHECK(IS_OK(Audio_End()));
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    TestSound_Free(&sound);
}

TEST(legacy_clocks_do_not_advance_effects_without_completion_samples)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_InitMusic(sound.actual, nullptr, nullptr, SETTINGS_MUSIC_FM);
    const INPUT_TIME_SAMPLE clocks[] = {
        { .key = INPUT_TIME_FRAME, .microseconds = 1000000 },
        { .key = INPUT_TIME_ORIGIN, .microseconds = 1000000 },
    };
    CHECK(IS_OK(Audio_Begin(clocks, ARRAY_SIZE(clocks))));
    Audio_ForceEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
    TestSound_Check(&sound, 2);
    CHECK(IS_OK(Audio_End()));
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    TestSound_Free(&sound);
}

TEST(measured_clock_requires_its_origin)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_InitMusic(sound.actual, nullptr, nullptr, SETTINGS_MUSIC_FM);
    const INPUT_TIME_SAMPLE clock = {
        .key = INPUT_TIME_FRAME,
        .microseconds = 1000000,
    };
    CHECK(!Result_Ignore(Audio_Begin(&clock, 1)));
    CHECK(IS_OK(Audio_End()));
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    TestSound_Free(&sound);
}

TEST(effect_entry_precedes_pending_interrupts_in_the_completion_sample)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_InitMusic(sound.actual, nullptr, nullptr, SETTINGS_MUSIC_FM);
    const INPUT_TIME_SAMPLE clocks[] = {
        { .key = INPUT_TIME_FRAME, .microseconds = 1000000 },
        { .key = INPUT_TIME_ORIGIN, .microseconds = 1000000 },
        { .key = INPUT_TIME_EFFECT_ENTRY_KEY, .microseconds = 1010000 },
        { .key = INPUT_TIME_EFFECT_KEY, .microseconds = 1020000 },
    };
    CHECK(IS_OK(Audio_Begin(clocks, ARRAY_SIZE(clocks))));
    Audio_ForceEffect(AUDIO_EFFECT_BOSS_HEAVY_HIT);
    Pmd_Render(sound.expected, nullptr, 480);
    TestSound_Check(&sound, 2);
    CHECK(IS_OK(Audio_End()));
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    TestSound_Free(&sound);
}
