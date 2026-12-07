#include "tests/test.h"
#include "tests/th04/fakes/audio_output.h"
#include "tests/th04/sound.h"
#include "th04/audio.h"
#include "th04/beeper.h"

#include <string.h>

static SETTINGS m_Settings = { .bgm = 2, .sound_effects = 1 };

static void M_Begin(const PMD_BOARD board, const SETTINGS *const settings)
{
    VFS *const files = TestSound_CreateFiles(TEST_SOUND_VALID);
    FakeAudioOutput_Reset();
    CHECK(Result_Log(
        Audio_InitDriver(files, board, false, false), LOG_LEVEL_ERROR));
    Vfs_Destroy(files);
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_OPENING, settings)));
    CHECK(Result_Ignore(Audio_Advance(20834)));
}

TEST(modes_choose_arrangements_without_changing_physical_effect_voice)
{
    for (PMD_BOARD board = PMD_BOARD_26; board <= PMD_BOARD_YMF288; board++) {
        M_Begin(board, &m_Settings);
        PMD *const driver = FakeAudioOutput_GetDriver();
        CHECK_EQ_INT(driver->board, board);
        CHECK_EQ_INT(
            driver->effect.channel.fm.channel, board == PMD_BOARD_26 ? 2 : 5);
        for (int32_t music = 0; music < 3; music++) {
            for (int32_t effects = 0; effects < 3; effects++) {
                SETTINGS settings = { .bgm = music, .sound_effects = effects };
                CHECK(Result_Ignore(Audio_Configure(&settings)));
                CHECK_EQ_INT(
                    g_Audio->music,
                    music == 0 //
                        ? MUSIC_OFF
                        : board == PMD_BOARD_26 || music == 1 //
                            ? MUSIC_FM26
                            : MUSIC_FM86);
                CHECK_EQ_INT(g_Audio->effects, effects);
                CHECK_EQ_INT(driver->board, board);
            }
        }
        Audio_ShutdownDriver();
    }
}

TEST(effect_priority_inclusive_duration_reset_and_music_off)
{
    SETTINGS settings = { .bgm = 0, .sound_effects = 1 };
    M_Begin(PMD_BOARD_86, &settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    Audio_PlayEffect(4);
    CHECK(!driver->effect.playing);
    Audio_UpdateEffects();
    CHECK(driver->effect.playing);
    CHECK_EQ_INT(driver->effect.id, 4);
    for (size_t frame = 0; frame < 3; frame++) {
        Audio_UpdateEffects();
    }
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 4);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 1);
    Audio_PlayEffect(6);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 6);
    Audio_PlayEffect(11);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 11);
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 11);
    Audio_ResetEffects();
    CHECK(driver->effect.playing);
    Audio_PlayEffect(0);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 0);
    Audio_ShutdownDriver();
}

TEST(arrangement_switches_change_music_without_reinstalling_the_board)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    PMD *const driver = FakeAudioOutput_GetDriver();
    const PMD_SONG *const fm86 = driver->sequence.music;
    Audio_StartSong();
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    const uint64_t fm86_hash = FakeAudioOutput_GetHash();
    SETTINGS settings = m_Settings;
    settings.bgm = 1;
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    CHECK(driver->sequence.music != fm86);
    CHECK_EQ_INT(driver->board, PMD_BOARD_86);
    CHECK_EQ_INT(driver->effect.channel.fm.channel, 5);
    Audio_StartSong();
    FakeAudioOutput_Reset();
    CHECK(Result_Ignore(Audio_Advance(200000000)));
    CHECK(FakeAudioOutput_GetHash() != fm86_hash);
    Audio_ShutdownDriver();
}

TEST(output_failure_completes_simulation_time_before_retry)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    FakeAudioOutput_FailNextRender();
    CHECK(!Result_Ignore(Audio_Advance(100000000)));
    PMD *const driver = FakeAudioOutput_GetDriver();
    CHECK_EQ_INT(Opna_GetTime(driver->chip.opna), 3993600);
    const uint16_t measure = Audio_GetSongMeasure();
    CHECK(!Result_Ignore(Audio_Advance(1000000)));
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    CHECK_EQ_INT(Audio_GetSongMeasure(), measure);
    CHECK(Result_Ignore(Audio_Advance(120000000)));
    Audio_ShutdownDriver();
}

TEST(disabling_effects_freezes_the_pending_hold_until_reenabled)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    Audio_PlayEffect(7);
    SETTINGS settings = m_Settings;
    settings.sound_effects = 0;
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    Audio_PlayEffect(AUDIO_EFFECT_NONE);
    Audio_UpdateEffects();
    CHECK(!driver->effect.playing);
    CHECK(Result_Ignore(Audio_Configure(&m_Settings)));
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, 7);
    Audio_ShutdownDriver();
}

TEST(exact_measure_deadline_and_decreasing_time_admission)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    CHECK(Result_Ignore(Audio_Advance(73846153)));
    CHECK_EQ_INT(Audio_GetSongMeasure(), 0);
    CHECK(Result_Ignore(Audio_Advance(73846154)));
    CHECK_EQ_INT(Audio_GetSongMeasure(), 1);
    CHECK_EQ_INT(Opna_GetTime(FakeAudioOutput_GetDriver()->chip.opna), 2949120);
    CHECK(Result_Ignore(Audio_Advance(73846154)));
    CHECK(!Result_Ignore(Audio_Advance(73846153)));
    CHECK_EQ_INT(Audio_GetSongMeasure(), 1);
    Audio_StopSong();
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    CHECK_EQ_INT(Audio_GetSongMeasure(), 1);
    Audio_ShutdownDriver();
}

TEST(service_deadline_rounds_up_and_survives_process_changes)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    CHECK_EQ_INT(Audio_GetNextServiceTime(), 18461539);
    CHECK(Result_Ignore(Audio_Advance(18461538)));
    CHECK_EQ_INT(Opna_GetTime(driver->chip.opna), 737279);
    CHECK_EQ_INT(Audio_GetNextServiceTime(), 18461539);
    CHECK(Result_Ignore(Audio_Advance(18461539)));
    CHECK_EQ_INT(Opna_GetTime(driver->chip.opna), 737280);
    CHECK_EQ_INT(Audio_GetNextServiceTime(), 36923077);
    Audio_EndProcess();
    CHECK_EQ_INT(Audio_GetNextServiceTime(), 36923077);
    CHECK(Result_Ignore(Audio_Advance(36923077)));
    CHECK_EQ_INT(Audio_GetNextServiceTime(), 55384616);
    Opna_Write(driver->chip.opna, 0x27, 0);
    CHECK(Audio_GetNextServiceTime() == UINT64_MAX);
    Audio_ShutdownDriver();
}

static uint64_t M_Schedule(const bool split)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    if (split) {
        for (uint64_t time = 30000; time < 100000000; time += 137001) {
            CHECK(Result_Ignore(Audio_Advance(time)));
        }
    }
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    Audio_FadeSong(4);
    CHECK(Result_Ignore(Audio_Advance(150000000)));
    const uint64_t hash = FakeAudioOutput_GetHash();
    Audio_ShutdownDriver();
    return hash;
}

TEST(partial_and_whole_advancement_preserve_actual_chip_pcm)
{
    const uint64_t whole = M_Schedule(false);
    CHECK(whole == M_Schedule(true));
}

TEST(deadline_driven_service_preserves_music_and_effect_pcm)
{
    const uint64_t expected = M_Schedule(false);
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    uint64_t before = 20834;
    unsigned serviced = 0;
    while (Audio_GetNextServiceTime() < UINT64_C(100000000)) {
        const uint64_t deadline = Audio_GetNextServiceTime();
        CHECK(deadline > before);
        CHECK(++serviced < 128);
        CHECK(Result_Ignore(Audio_Advance(deadline)));
        before = deadline;
    }
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    Audio_FadeSong(4);
    CHECK(Result_Ignore(Audio_Advance(150000000)));
    CHECK(FakeAudioOutput_GetHash() == expected);
    Audio_ShutdownDriver();
}

TEST(process_changes_keep_resident_song_clock_and_use_separate_namespaces)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    PMD *const driver = FakeAudioOutput_GetDriver();
    const PMD_SONG *const opening = driver->sequence.music;
    const uint16_t measure = Audio_GetSongMeasure();
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_Advance(120000000)));
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_MAIN, &m_Settings)));
    CHECK(driver->sequence.music == opening);
    CHECK(Audio_GetSongMeasure() > measure);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    CHECK(driver->sequence.music != opening);
    Audio_StartSong();
    CHECK(Result_Ignore(Audio_Advance(150000000)));
    const PMD_SONG *const main = driver->sequence.music;
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_ENDING, &m_Settings)));
    CHECK(driver->sequence.music == main);
    CHECK(Result_Ignore(Audio_Advance(160000000)));
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_OPENING, &m_Settings)));
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    CHECK(driver->sequence.music == opening);
    CHECK_EQ_INT(
        Opna_GetTime(driver->chip.opna), UINT64_C(160000000) * 39936 / 1000000);
    Audio_ShutdownDriver();
}

TEST(disabled_music_skips_load_stop_start_and_fade)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_OP)));
    Audio_StartSong();
    PMD *const driver = FakeAudioOutput_GetDriver();
    SETTINGS settings = m_Settings;
    settings.bgm = 0;
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    const PMD before = *driver;
    CHECK(Result_Ignore(Audio_LoadSong(MUSIC_NAME)));
    Audio_StopSong();
    Audio_StartSong();
    Audio_FadeSong(8);
    CHECK(memcmp(&before, driver, sizeof(before)) == 0);
    Audio_ShutdownDriver();
}

TEST(fresh_ending_beeper_is_empty_and_configure_does_not_reload_it)
{
    SETTINGS settings = { .bgm = 0, .sound_effects = 2 };
    M_Begin(PMD_BOARD_86, &settings);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    int16_t samples[800];
    Beeper_Render(samples, ARRAY_SIZE(samples));
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(samples); i++) {
        audible |= samples[i] != 0;
    }
    CHECK(audible);
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_ENDING, &settings)));
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    for (int16_t id = 0; id <= 16; id++) {
        Audio_ResetEffects();
        Audio_PlayEffect((AUDIO_EFFECT)id);
        Audio_UpdateEffects();
    }
    Beeper_Render(samples, ARRAY_SIZE(samples));
    for (size_t i = 0; i < ARRAY_SIZE(samples); i++) {
        CHECK_EQ_INT(samples[i], 0);
    }
    Audio_ShutdownDriver();
}

TEST(failed_loads_release_resources_and_allow_retry)
{
    for (TEST_SOUND_DATA data = TEST_SOUND_BAD_SONG;
         data <= TEST_SOUND_NO_MAIN_EFFECTS; data++) {
        VFS *const files = TestSound_CreateFiles(data);
        const RESULT result =
            Audio_InitDriver(files, PMD_BOARD_86, false, false);
        if (data == TEST_SOUND_BAD_SONG) {
            CHECK(!Result_Ignore(result));
        } else {
            CHECK(Result_Ignore(result));
            SETTINGS settings = m_Settings;
            settings.sound_effects = data == TEST_SOUND_BAD_BEEP ? 2 : 1;
            if (data == TEST_SOUND_BAD_BEEP) {
                CHECK(!Result_Ignore(
                    Audio_BeginProcess(PROGRAM_OPENING, &settings)));
                settings.sound_effects = 1;
                CHECK(Result_Ignore(
                    Audio_BeginProcess(PROGRAM_OPENING, &settings)));
            } else {
                CHECK(Result_Ignore(
                    Audio_BeginProcess(PROGRAM_OPENING, &settings)));
                Audio_EndProcess();
                CHECK(!Result_Ignore(
                    Audio_BeginProcess(PROGRAM_MAIN, &settings)));
                CHECK(Result_Ignore(
                    Audio_BeginProcess(PROGRAM_ENDING, &settings)));
            }
        }
        Audio_ShutdownDriver();
        Audio_ShutdownDriver();
        Vfs_Destroy(files);
    }
    M_Begin(PMD_BOARD_86, &m_Settings);
    MUSIC_ID song = MUSIC_COUNT;
    CHECK(Result_Ignore(Audio_FindSong("ST00B", &song)));
    CHECK_EQ_INT(song, MUSIC_ST00B);
    CHECK(!Result_Ignore(Audio_FindSong("../op", &song)));
    CHECK(!Result_Ignore(Audio_FindSong("missing", &song)));
    CHECK(!Result_Ignore(Audio_LoadSong(MUSIC_NAME)));
    SETTINGS bad = m_Settings;
    bad.bgm = 3;
    CHECK(!Result_Ignore(Audio_Configure(&bad)));
    CHECK_EQ_INT(g_Audio->music, MUSIC_FM86);
    Audio_ShutdownDriver();
}
