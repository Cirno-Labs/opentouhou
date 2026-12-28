#include "tests/test.h"
#include "tests/th04/sound.h"
#include "th04/audio.h"

#include "core/audio.h"
#include "core/audio/backend.h"

#include <SDL3/SDL.h>

// The decoder thread holds the mixer lock while it pumps, and a mix
// fails while the lock is held, so a mix retries until it takes it.
static void M_Mix(float *const output, const uint32_t frames)
{
    const Uint64 deadline = SDL_GetTicks() + 5000;
    while (!AudioBackend_Mix(output, frames)) {
        if (SDL_GetTicks() >= deadline) {
            TEST_FAIL("audio mixer lock timeout");
            return;
        }
        SDL_Delay(1);
    }
}

TEST(real_live_outputs_preserve_the_silent_simulation_schedule)
{
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    uint16_t measures[2][4];
    bool audible = false;
    for (size_t live = 0; live < 2; live++) {
        VFS *const files = TestSound_CreateFiles(TEST_SOUND_VALID);
        CHECK(Result_Log(
            Audio_InitDriver(files, PMD_BOARD_86, false, live != 0),
            LOG_LEVEL_ERROR));
        Vfs_Destroy(files);
        const SETTINGS settings = { .music = 2, .sound_effects = 2 };
        CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_OPENING, &settings)));
        Audio_LoadSong(MUSIC_OP);
        Audio_StartSong();
        Audio_PlayEffect(AUDIO_EFFECT_SHOT);
        Audio_UpdateEffects();
        for (size_t step = 0; step < 4; step++) {
            CHECK(
                Result_Ignore(Audio_Advance((step + 1) * UINT64_C(25000000))));
            measures[live][step] = Audio_GetSongMeasure();
            if (live != 0) {
                float output[2400];
                M_Mix(output, 1200);
                for (size_t i = 0; i < ARRAY_SIZE(output); i++) {
                    audible |= output[i] != 0.0f;
                }
            }
            if (step == 1) {
                Audio_EndProcess();
                CHECK(Result_Ignore(
                    Audio_BeginProcess(PROGRAM_ENDING, &settings)));
                Audio_PlayEffect(AUDIO_EFFECT_SHOT);
                Audio_UpdateEffects();
            }
        }
        Audio_ShutdownDriver();
        float silence[64];
        M_Mix(silence, 32);
        for (size_t i = 0; i < ARRAY_SIZE(silence); i++) {
            CHECK(silence[i] == 0.0f);
        }
    }
    CHECK(audible);
    for (size_t step = 0; step < 4; step++) {
        CHECK_EQ_INT(measures[0][step], measures[1][step]);
    }
    Audio_Shutdown();
}

TEST(live_initialization_failure_can_retry_after_core_audio_starts)
{
    VFS *const files = TestSound_CreateFiles(TEST_SOUND_VALID);
    CHECK(!Result_Ignore(Audio_InitDriver(files, PMD_BOARD_26, true, true)));
    Audio_ShutdownDriver();
    CHECK(Result_Ignore(Audio_Init()));
    CHECK(Result_Ignore(Audio_InitDriver(files, PMD_BOARD_26, true, true)));
    const SETTINGS settings = { .music = 1, .sound_effects = 1 };
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_OPENING, &settings)));
    Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
    Audio_UpdateEffects();
    CHECK(Result_Ignore(Audio_Advance(40000000)));
    Audio_ShutdownDriver();
    Audio_Shutdown();
    Vfs_Destroy(files);
}

TEST(beeper_live_bus_is_audible_without_music_and_empty_after_process_change)
{
    CHECK(Result_Ignore(Audio_Init()));
    VFS *const files = TestSound_CreateFiles(TEST_SOUND_VALID);
    CHECK(Result_Ignore(Audio_InitDriver(files, PMD_BOARD_86, false, true)));
    Vfs_Destroy(files);
    const SETTINGS settings = { .music = 0, .sound_effects = 2 };
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_OPENING, &settings)));
    Audio_PlayEffect(AUDIO_EFFECT_SHOT);
    Audio_UpdateEffects();
    CHECK(Result_Ignore(Audio_Advance(40000000)));
    float output[960];
    M_Mix(output, 480);
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(output); i++) {
        audible |= output[i] != 0.0f;
    }
    CHECK(audible);
    // Drains the rest of the 40 ms queued above.
    for (int i = 0; i < 3; i++) {
        M_Mix(output, 480);
    }
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_ENDING, &settings)));
    Audio_PlayEffect(AUDIO_EFFECT_SHOT);
    Audio_UpdateEffects();
    CHECK(Result_Ignore(Audio_Advance(80000000)));
    M_Mix(output, 480);
    for (size_t i = 0; i < ARRAY_SIZE(output); i++) {
        CHECK(output[i] == 0.0f);
    }
    Audio_ShutdownDriver();
    Audio_Shutdown();
}
