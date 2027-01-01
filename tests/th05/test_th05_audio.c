#include "tests/test.h"
#include "tests/th05/fakes/audio_output.h"
#include "tests/th05/sound.h"
#include "th05/audio.h"
#include "th05/beeper.h"

#include "pc98/pmd/state.h"

static SETTINGS m_Settings = { .music = 2, .sound_effects = 1 };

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

static bool M_BeeperIsAudible(void)
{
    int16_t samples[800];
    Beeper_Render(samples, ARRAY_SIZE(samples));
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(samples); i++) {
        audible |= samples[i] != 0;
    }
    return audible;
}

TEST(song_names_resolve_to_the_original_files)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    static const struct {
        const char *name;
        MUSIC_ID song;
    } cases[] = {
        { "op", MUSIC_OP },       { "ST00B", MUSIC_ST00B },
        { "st03d", MUSIC_ST03D }, { "st06b", MUSIC_ST06B },
        { "ed02", MUSIC_ED02 },   { "exed", MUSIC_EXED },
        { "staff", MUSIC_STAFF }, { "logo", MUSIC_LOGO },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        MUSIC_ID song = MUSIC_COUNT;
        CHECK(Result_Ignore(Audio_FindSong(cases[i].name, &song)));
        CHECK_EQ_INT(song, cases[i].song);
    }
    MUSIC_ID song = MUSIC_COUNT;
    CHECK(!Result_Ignore(Audio_FindSong("st10", &song)));
    CHECK(!Result_Ignore(Audio_FindSong("end1", &song)));
    CHECK_EQ_INT(song, MUSIC_COUNT);
    Audio_ShutdownDriver();
}

TEST(arrangements_load_m_and_m2_and_fall_back_to_m)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    Audio_LoadSong(MUSIC_OP);
    const PMD_SONG *const fm86 = driver->sequence.song;
    CHECK(fm86 != nullptr);
    Audio_LoadSong(MUSIC_LOGO);
    const PMD_SONG *const logo = driver->sequence.song;
    CHECK(logo != nullptr && logo != fm86);
    SETTINGS settings = m_Settings;
    settings.music = 1;
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    Audio_LoadSong(MUSIC_OP);
    CHECK(driver->sequence.song != fm86);
    CHECK(driver->sequence.song != logo);
    Audio_LoadSong(MUSIC_LOGO);
    CHECK(driver->sequence.song == logo);
    Audio_ShutdownDriver();
}

TEST(fm86_request_plays_fm26_on_board_26)
{
    M_Begin(PMD_BOARD_26, &m_Settings);
    CHECK_EQ_INT(g_Audio->music, MUSIC_FM26);
    CHECK_EQ_INT(g_Audio->effects, EFFECTS_FM);
    CHECK(Audio_IsMusicOn());
    CHECK(Audio_AreEffectsOn());
    SETTINGS settings = { .music = 0, .sound_effects = 0 };
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    CHECK(!Audio_IsMusicOn());
    CHECK(!Audio_AreEffectsOn());
    settings.music = 3;
    CHECK(Result_Ignore(Audio_Configure(&settings)));
    CHECK(g_Audio->midi);
    CHECK_EQ_INT(g_Audio->music, MUSIC_FM26);
    settings.music = 4;
    CHECK(!Result_Ignore(Audio_Configure(&settings)));
    Audio_ShutdownDriver();
}

TEST(effects_hold_by_priority_for_their_frame_limits)
{
    SETTINGS settings = { .music = 0, .sound_effects = 1 };
    M_Begin(PMD_BOARD_86, &settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    Audio_PlayEffect(AUDIO_EFFECT_HIT);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_HIT);
    Audio_PlayEffect(AUDIO_EFFECT_SHOT);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_HIT);
    Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_EXTEND);
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_EXTEND);
    for (size_t frame = 0; frame < 48; frame++) {
        Audio_UpdateEffects();
    }
    Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
    Audio_UpdateEffects();
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_VOLLEY);
    Audio_PlayEffect(AUDIO_EFFECT_NONE);
    Audio_ForceEffect(AUDIO_EFFECT_SHOT);
    CHECK_EQ_INT(driver->effect.id, AUDIO_EFFECT_SHOT);
    Audio_ShutdownDriver();
}

TEST(ending_loads_the_beeper_effects)
{
    SETTINGS settings = { .music = 0, .sound_effects = 2 };
    M_Begin(PMD_BOARD_86, &settings);
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_ENDING, &settings)));
    Audio_ForceEffect(AUDIO_EFFECT_SHOT);
    CHECK(M_BeeperIsAudible());
    Audio_ShutdownDriver();
}

TEST(main_uses_the_gameplay_namespace)
{
    M_Begin(PMD_BOARD_86, &m_Settings);
    PMD *const driver = FakeAudioOutput_GetDriver();
    Audio_LoadSong(MUSIC_OP);
    const PMD_SONG *const opening = driver->sequence.song;
    Audio_EndProcess();
    CHECK(Result_Ignore(Audio_BeginProcess(PROGRAM_MAIN, &m_Settings)));
    Audio_LoadSong(MUSIC_OP);
    CHECK(driver->sequence.song != opening);
    Audio_StartSong();
    CHECK(Result_Ignore(Audio_Advance(100000000)));
    Audio_FadeSong(8);
    CHECK(Result_Ignore(Audio_Advance(200000000)));
    Audio_StopSong();
    Audio_ShutdownDriver();
}
