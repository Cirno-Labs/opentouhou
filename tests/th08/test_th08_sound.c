#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_data.h"
#include "th08/game.h"
#include "th08/game_time.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define WAIT_MILLISECONDS 5000
#define EFFECT_FILE_COUNT 36
#define RATE 48000

static const char *const m_EffectFiles[EFFECT_FILE_COUNT] = {
    "plst00",   "enep00",  "pldead00", "power0",   "power1",   "tan00",
    "tan01",    "tan02",   "ok00",     "cancel00", "select00", "gun00",
    "cat00",    "lazer00", "lazer01",  "enep01",   "nep00",    "damage00",
    "item00",   "kira00",  "kira01",   "kira02",   "extend",   "timeout",
    "graze",    "powerup", "pause",    "cardget",  "option",   "damage01",
    "timeout2", "opshow",  "ophide",   "invalid",  "slash",    "item01",
};

// Holds the file and the volume, in hundredths of a decibel, of each sound.
static const int32_t m_SoundTable[SOUND_EFFECT_COUNT][2] = {
    { 0, -1900 },  { 0, -2100 },  { 1, -1200 },  { 1, -1500 },  { 2, -1100 },
    { 3, -700 },   { 4, -700 },   { 5, -1900 },  { 6, -2200 },  { 7, -2400 },
    { 8, -1100 },  { 9, -1100 },  { 10, -1500 }, { 11, -1500 }, { 12, -1000 },
    { 5, -1100 },  { 13, -1300 }, { 14, -1400 }, { 15, -900 },  { 16, -400 },
    { 17, -880 },  { 18, -1500 }, { 5, -300 },   { 6, -1800 },  { 7, -1800 },
    { 19, -1100 }, { 20, -1300 }, { 21, -1500 }, { 22, -500 },  { 23, -500 },
    { 24, -1100 }, { 25, -800 },  { 24, -1200 }, { 19, -500 },  { 26, -800 },
    { 27, -800 },  { 28, -800 },  { 29, -700 },  { 30, -300 },  { 31, -800 },
    { 32, -800 },  { 33, -200 },  { 34, 0 },     { 34, -600 },  { 35, -800 },
    { 8, -100 },
};

typedef struct {
    const char *name;
    uint32_t offset;
    uint32_t size;
    int32_t loop_start;
    int32_t loop_end;
    uint16_t channels;
    uint16_t bits;
} TRACK;

static void M_CheckNear(const float actual, const float expected)
{
    if (!isfinite(actual) || fabsf(actual - expected) > 0.00002f) {
        TEST_FAIL("expected %.8f, got %.8f", expected, actual);
    }
}

static float M_Mix(void)
{
    float output[2];
    const Uint64 deadline = SDL_GetTicks() + WAIT_MILLISECONDS;
    while (!AudioBackend_Mix(output, 1)) {
        if (SDL_GetTicks() >= deadline) {
            TEST_FAIL("audio mixer did not acquire its state lock");
            return 0.0f;
        }
        SDL_Delay(1);
    }
    return output[0];
}

static float M_Gain(const int32_t hundredths_of_db)
{
    return powf(10.0f, (float)hundredths_of_db / 2000.0f);
}

// Returns the left sample of frame i of the music: (i + 1) * 64.
static float M_MusicValue(const uint32_t frame)
{
    return (float)((frame + 1) * 64) / 32768.0f;
}

static float M_EffectFileValue(const int32_t file)
{
    return (float)((file + 1) * 512) / 32768.0f;
}

// Returns frames sample frames of 16-bit stereo PCM: frame i has
// (i + 1) * 64 on the left and silence on the right.
static uint8_t *M_Pcm(const uint32_t frames, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    for (uint32_t i = 0; i < frames; i++) {
        Writer_WriteI16(&writer, (int16_t)((i + 1) * 64));
        Writer_WriteI16(&writer, 0);
    }
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    return data;
}

static void M_WriteTrack(WRITER *const writer, const TRACK *const track)
{
    char name[16] = { 0 };
    if (track->name != nullptr) {
        const size_t length = strlen(track->name);
        memcpy(
            name, track->name, length < sizeof(name) ? length : sizeof(name));
    }
    Writer_WriteBytes(writer, name, sizeof(name));
    Writer_WriteU32(writer, track->offset);
    Writer_WriteU32(writer, track->size);
    Writer_WriteI32(writer, track->loop_start);
    Writer_WriteI32(writer, track->loop_end);
    const uint16_t channels = track->channels != 0 ? track->channels : 2;
    const uint16_t bits = track->bits != 0 ? track->bits : 16;
    Writer_WriteU16(writer, 1);
    Writer_WriteU16(writer, channels);
    Writer_WriteU32(writer, RATE);
    Writer_WriteU32(writer, RATE * channels * bits / 8);
    Writer_WriteU16(writer, (uint16_t)(channels * bits / 8));
    Writer_WriteU16(writer, bits);
    Writer_WriteU16(writer, 0);
    Writer_WriteU16(writer, 0);
}

// Returns thbgm.fmt with tracks and then an entry with an empty name,
// unless terminate is false.
static uint8_t *M_List(
    const TRACK *const tracks, const int32_t count, const bool terminate,
    size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    for (int32_t i = 0; i < count; i++) {
        M_WriteTrack(&writer, &tracks[i]);
    }
    if (terminate) {
        M_WriteTrack(&writer, &(TRACK) {});
    }
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    return data;
}

static RESULT M_ReadList(
    const TRACK *const tracks, const int32_t count, const bool terminate,
    SOUND_BGM_LIST *const out)
{
    size_t size;
    uint8_t *const data = M_List(tracks, count, terminate, &size);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Sound_LoadBgmList(&reader, &g_HeapAllocator, out);
    Mem_Free(data);
    return result;
}

static void M_WriteWave(
    const char *const directory, const char *const name, const int16_t value)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&writer, "RIFF", 4);
    Writer_WriteU32(&writer, 36 + 4);
    Writer_WriteBytes(&writer, "WAVEfmt ", 8);
    Writer_WriteU32(&writer, 16);
    Writer_WriteU16(&writer, 1);
    Writer_WriteU16(&writer, 2);
    Writer_WriteU32(&writer, RATE);
    Writer_WriteU32(&writer, RATE * 4);
    Writer_WriteU16(&writer, 4);
    Writer_WriteU16(&writer, 16);
    Writer_WriteBytes(&writer, "data", 4);
    Writer_WriteU32(&writer, 4);
    Writer_WriteI16(&writer, value);
    Writer_WriteI16(&writer, 0);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    Th08Data_WriteFile(directory, name, data, size);
    Mem_Free(data);
}

// Prepares a data directory: every sound effect file but skip, a skip of
// -1 writing them all, and thbgm.dat with frames frames of music that
// tracks list.
static char *M_Prepare(
    const char *const name, const int32_t skip, const uint32_t frames,
    const TRACK *const tracks, const int32_t count)
{
    char *const directory = TestDir_Prepare(name);
    size_t size;
    uint8_t *const pcm = M_Pcm(frames, &size);
    uint8_t *const music = Mem_Alloc(16 + size);
    memset(music, 0, 16);
    memcpy(music + 16, pcm, size);
    Th08Data_WriteFile(directory, "thbgm.dat", music, 16 + size);
    Mem_Free(music);
    Mem_Free(pcm);
    char *const bgm = Str_Format("%s/bgm", directory);
    CHECK(Result_Log(File_MakeDir(bgm), LOG_LEVEL_ERROR));
    Mem_Free(bgm);
    uint8_t *const list = M_List(tracks, count, true, &size);
    Th08Data_WriteFile(directory, "bgm/thbgm.fmt", list, size);
    Mem_Free(list);
    for (int32_t i = 0; i < EFFECT_FILE_COUNT; i++) {
        if (i == skip) {
            continue;
        }
        char *const path = Str_Format("se_%s.wav", m_EffectFiles[i]);
        M_WriteWave(directory, path, (int16_t)((i + 1) * 512));
        Mem_Free(path);
    }
    return directory;
}

static void M_SetVolumes(const int32_t bgm_volume, const int32_t se_volume)
{
    SETTINGS settings = *g_Settings;
    settings.bgm_volume = bgm_volume;
    settings.se_volume = se_volume;
    Settings_Set(&settings);
}

static RESULT M_Start(const char *const directory)
{
    Th08Data_OpenFiles(directory);
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    Sound_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.sound = true;
    Settings_Set(&settings);
    M_SetVolumes(100, 100);
    GameTime_Resume();
    return Sound_Init();
}

static void M_Stop(char *const directory)
{
    Sound_Shutdown();
    Audio_Shutdown();
    Th08Data_Unmount();
    Sound_Reset();
    Mem_Free(directory);
}

// Queues sound until the player can play it, and returns the first frame
// that it mixes.
static float M_PlayEffectAt(const int32_t sound, const float x)
{
    const Uint64 deadline = SDL_GetTicks() + WAIT_MILLISECONDS;
    while (SDL_GetTicks() < deadline) {
        Sound_PlayEffectAt(sound, x);
        Sound_Update();
        const float output = M_Mix();
        if (output != 0.0f) {
            return output;
        }
        SDL_Delay(1);
    }
    return 0.0f;
}

static float M_PlayEffect(const int32_t sound)
{
    return M_PlayEffectAt(sound, 192.0f);
}

// Updates the player until the music mixes a frame, and returns it.
static float M_StartMusic(void)
{
    const Uint64 deadline = SDL_GetTicks() + WAIT_MILLISECONDS;
    while (SDL_GetTicks() < deadline) {
        Sound_Update();
        const float output = M_Mix();
        if (output != 0.0f) {
            return output;
        }
        SDL_Delay(1);
    }
    TEST_FAIL("the music did not start");
    return 0.0f;
}

// Gives the worker, which polls every millisecond, time to load music,
// for checks that it stays silent.
static void M_WaitReady(void)
{
    SDL_Delay(10);
}

static void M_CheckQueue(const int32_t *const expected)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        CHECK_EQ_INT(g_SoundEvents->queue[i], expected[i]);
    }
}

static const TRACK m_Tracks[] = {
    { "th08_00.wav", 16, 64, 0, 4 * 16, 0, 0 },
    { "th08_01.wav", 16 + 4 * 16, 4 * 32, 4 * 2, 4 * 5, 0, 0 },
    { "th08_02.wav", 16 + 4 * 32, 4 * 16, 0, 4 * 3, 0, 0 },
};

TEST(queue_holds_twelve_sounds_in_order)
{
    Sound_Reset();
    const int32_t sounds[] = {
        SOUND_EFFECT_GRAZE,  SOUND_EFFECT_ITEM,   SOUND_EFFECT_DAMAGE,
        SOUND_EFFECT_SLASH,  SOUND_EFFECT_PAUSE,  SOUND_EFFECT_EXTEND,
        SOUND_EFFECT_OK,     SOUND_EFFECT_CANCEL, SOUND_EFFECT_SELECT,
        SOUND_EFFECT_OPTION, SOUND_EFFECT_KIRA_0, SOUND_EFFECT_KIRA_1,
        SOUND_EFFECT_KIRA_2,
    };
    for (size_t i = 0; i < ARRAY_SIZE(sounds); i++) {
        Sound_PlayEffect(sounds[i]);
    }
    M_CheckQueue(sounds);
}

TEST(queue_skips_a_sound_already_queued_and_takes_indices_up_to_0x7f)
{
    Sound_Reset();
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    Sound_PlayEffect(-1);
    Sound_PlayEffect(0x80);
    Sound_PlayEffect(0x7f);
    Sound_PlayEffect(SOUND_EFFECT_COUNT);
    const int32_t queue[SOUND_QUEUE_SIZE] = {
        SOUND_EFFECT_GRAZE,
        0x7f,
        SOUND_EFFECT_COUNT,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
        -1,
    };
    M_CheckQueue(queue);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 2);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], 1);
}

TEST(play_at_pans_by_the_playfield_position_and_adds_up_the_pans)
{
    Sound_Reset();
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 384.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 0.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 300.0f);
    Sound_PlayEffect(SOUND_EFFECT_SLASH);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH_QUIET, 100.0f);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_SLASH);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[0], 1000 - 1000 + 562);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 4);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[1], -479);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], 1);
}

TEST(a_queued_sound_takes_at_most_0x80_pans)
{
    Sound_Reset();
    for (int32_t i = 0; i < SOUND_PAN_LIMIT; i++) {
        Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 384.0f);
    }
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 0.0f);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[0], SOUND_PAN_LIMIT * 1000);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], SOUND_PAN_LIMIT);
}

TEST(play_names_the_wav_track_and_ignores_a_path_without_a_dot)
{
    Sound_Reset();
    Sound_PlayMusic("bgm/th08_13b.mid");
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th08_13b.wav");
    Sound_PlayMusic("bgm/x.m");
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/x.wav");
    Sound_PlayMusic("bgm/x.midi");
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/x.wavi");
    Sound_PlayMusic("bgm/nodot");
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/x.wavi");
    char path[SOUND_PATH_SIZE];
    memset(path, 'a', sizeof(path) - 5);
    memcpy(path + sizeof(path) - 5, ".mid", 5);
    Sound_PlayMusic(path);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/x.wavi");
}

TEST(play_and_stop_drop_an_earlier_fade_and_pause)
{
    Sound_Reset();
    Sound_FadeOutMusic(3.0f);
    Sound_PauseMusic();
    Sound_PlayMusic("bgm/th08_01.mid");
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_KEEP);
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_PAUSE_KEEP);
    Sound_FadeInMusic(3.0f);
    Sound_ResumeMusic();
    Sound_StopMusic();
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_STOP);
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_KEEP);
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_PAUSE_KEEP);
    Sound_FadeOutMusic(3.0f);
    Sound_FadeDownMusic(3.0f);
    Sound_FadeUpMusic(3.0f);
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_KEEP);
}

TEST(play_drops_an_earlier_midi_init)
{
    Sound_Reset();
    Sound_StopMusic();
    Sound_PlayMidiInit();
    CHECK(g_SoundEvents->midi_init);
    Sound_PlayMusic("bgm/th08_01.mid");
    CHECK(!g_SoundEvents->midi_init);
    Sound_Reset();
}

TEST(the_later_of_pause_and_resume_wins)
{
    Sound_Reset();
    Sound_PauseMusic();
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_PAUSE_MUSIC);
    Sound_ResumeMusic();
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_RESUME_MUSIC);
    Sound_PauseMusic();
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_PAUSE_MUSIC);
}

TEST(fade_seconds_stretch_while_slow_and_cut_to_whole_seconds)
{
    const float speeds[] = { 1.0f, 0.5f, 0.3f, 2.0f, 0.0f };
    const int32_t expected[] = { 3, 7, 11, 3, 3 };
    for (size_t i = 0; i < ARRAY_SIZE(speeds); i++) {
        Sound_Reset();
        GameTime_SlowDown(speeds[i]);
        Sound_FadeOutMusic(3.5f);
        CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_OUT);
        CHECK_EQ_INT((int32_t)g_SoundEvents->fade_seconds, expected[i]);
        CHECK(g_SoundEvents->fade_seconds == (float)expected[i]);
    }
    GameTime_Resume();
}

TEST(the_other_fades_keep_their_seconds_at_any_speed)
{
    Sound_Reset();
    GameTime_SlowDown(0.5f);
    Sound_FadeInMusic(2.5f);
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_IN);
    CHECK(g_SoundEvents->fade_seconds == 2.5f);
    Sound_FadeDownMusic(1.5f);
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_DOWN);
    Sound_FadeUpMusic(1.0f);
    CHECK_EQ_INT(g_SoundEvents->fade, SOUND_FADE_UP);
    CHECK(g_SoundEvents->fade_seconds == 1.0f);
    GameTime_Resume();
}

TEST(list_reads_the_tracks_up_to_the_empty_name)
{
    SOUND_BGM_LIST list;
    CHECK(Result_Log(M_ReadList(m_Tracks, 3, true, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 3);
    const SOUND_BGM_TRACK *const track = &list.tracks[1];
    CHECK_EQ_STR(track->name, "th08_01.wav");
    CHECK_EQ_INT(track->offset, 80);
    CHECK_EQ_INT(track->size, 128);
    CHECK_EQ_INT(track->loop_start, 8);
    CHECK_EQ_INT(track->loop_end, 20);
    CHECK_EQ_INT(track->format_tag, 1);
    CHECK_EQ_INT(track->channels, 2);
    CHECK_EQ_INT(track->sample_rate, RATE);
    CHECK_EQ_INT(track->block_align, 4);
    CHECK_EQ_INT(track->bits_per_sample, 16);
    Sound_FreeBgmList(&list);
    CHECK(list.tracks == nullptr);
}

TEST(list_ends_at_an_end_entry_of_one_byte)
{
    size_t size;
    uint8_t *const tracks = M_List(m_Tracks, 3, false, &size);
    uint8_t *const data = Mem_Alloc(size + 1);
    memcpy(data, tracks, size);
    data[size] = 0;
    READER reader;
    Reader_OpenBuffer(&reader, data, size + 1, nullptr);
    SOUND_BGM_LIST list;
    CHECK(Result_Log(
        Sound_LoadBgmList(&reader, &g_HeapAllocator, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 3);
    Sound_FreeBgmList(&list);
    Mem_Free(data);
    Mem_Free(tracks);
}

TEST(list_without_an_end_entry_or_a_track_fails)
{
    SOUND_BGM_LIST list;
    CHECK(!Result_Ignore(M_ReadList(m_Tracks, 3, false, &list)));
    CHECK(!Result_Ignore(M_ReadList(m_Tracks, 0, true, &list)));
    const TRACK long_name = { "th08_01.wav_long", 0, 4, 0, 4, 0, 0 };
    CHECK(!Result_Ignore(M_ReadList(&long_name, 1, true, &list)));
    CHECK(list.tracks == nullptr);
}

TEST(find_track_takes_the_file_name_and_falls_back_to_the_first)
{
    SOUND_BGM_LIST list;
    CHECK(Result_Log(M_ReadList(m_Tracks, 3, true, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th08_02.wav"), 2);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "a\\b\\th08_01.wav"), 1);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "th08_01.wav"), 1);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th08_09.wav"), 0);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th08_02.mid"), 0);
    Sound_FreeBgmList(&list);
}

TEST(each_sound_plays_its_file_at_its_volume)
{
    char *const directory = M_Prepare("volumes", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    for (int32_t sound = 0; sound < SOUND_EFFECT_COUNT; sound++) {
        const float expected = M_EffectFileValue(m_SoundTable[sound][0])
            * M_Gain(m_SoundTable[sound][1]);
        M_CheckNear(M_PlayEffect(sound), expected);
    }
    M_Stop(directory);
}

TEST(sounds_stay_queued_while_sound_is_off)
{
    char *const directory = M_Prepare("sound_off", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    SETTINGS settings = *g_Settings;
    settings.sound = false;
    Settings_Set(&settings);
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_GRAZE);
    settings = *g_Settings;
    settings.sound = true;
    Settings_Set(&settings);
    M_CheckNear(
        M_PlayEffect(SOUND_EFFECT_GRAZE),
        M_EffectFileValue(24) * M_Gain(-1100));
    M_Stop(directory);
}

TEST(a_pan_lowers_the_channel_away_from_the_sound)
{
    char *const directory = M_Prepare("pan", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    const float value = M_EffectFileValue(34);
    M_CheckNear(
        M_PlayEffectAt(SOUND_EFFECT_SLASH, 384.0f), value * M_Gain(-1000));
    M_CheckNear(M_PlayEffectAt(SOUND_EFFECT_SLASH, 0.0f), value);
    M_CheckNear(
        M_PlayEffectAt(SOUND_EFFECT_SLASH, 300.0f), value * M_Gain(-562));
    M_Stop(directory);
}

TEST(se_volume_scales_the_effects_on_a_cube)
{
    char *const directory = M_Prepare("se_volume", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    M_SetVolumes(100, 50);
    const float value = M_EffectFileValue(24);
    // (-1100 + 5000) * (1 - 0.5 ^ 3) - 5000, cut towards zero.
    M_CheckNear(M_PlayEffect(SOUND_EFFECT_GRAZE), value * M_Gain(-1588));
    M_SetVolumes(100, 0);
    M_CheckNear(M_PlayEffect(SOUND_EFFECT_GRAZE), value * M_Gain(-10000));
    M_Stop(directory);
}

TEST(bgm_volume_scales_the_music_on_a_square_and_applies_at_once)
{
    char *const directory = M_Prepare("bgm_volume", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    M_SetVolumes(50, 100);
    Sound_PlayMusic("bgm/th08_00.mid");
    // (0 + 5000) * (1 - 0.5 ^ 2) - 5000.
    M_CheckNear(M_StartMusic(), M_MusicValue(0) * M_Gain(-1250));
    M_SetVolumes(100, 100);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    M_Stop(directory);
}

TEST(a_missing_effect_file_silences_every_effect_but_not_the_music)
{
    char *const directory = M_Prepare("missing_effect", 35, 16, m_Tracks, 1);
    CHECK(!Result_Ignore(M_Start(directory)));
    for (int32_t i = 0; i < 10; i++) {
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
        Sound_Update();
        M_CheckNear(M_Mix(), 0.0f);
    }
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(play_opens_the_track_in_the_next_update_and_starts_it_once_ready)
{
    char *const directory = M_Prepare("play_start", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_02.mid");
    Sound_Update();
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    M_CheckNear(M_StartMusic(), M_MusicValue(32));
    M_CheckNear(M_Mix(), M_MusicValue(33));
    M_Stop(directory);
}

TEST(midi_music_with_a_synth_that_fails_to_open_plays_the_wave_track)
{
    char *const directory = M_Prepare("play_midi_failed", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    const MIDI_SETTINGS midi = {
        .synth = MIDI_SYNTH_SC88,
        .roms = "missing",
    };
    Sound_InitMidi(&midi);
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_MIDI;
    Settings_Set(&settings);
    Sound_PlayMusic("bgm/th08_02.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(32));
    settings.music = SETTINGS_MUSIC_WAVE;
    Settings_Set(&settings);
    M_Stop(directory);
}

TEST(play_replaces_the_music_that_plays)
{
    char *const directory = M_Prepare("play_replace", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PlayMusic("bgm/th08_02.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(32));
    M_Stop(directory);
}

TEST(a_track_plays_to_its_loop_end_and_repeats_from_its_loop_start)
{
    char *const directory = M_Prepare("loop", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_01.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(16));
    const uint32_t expected[] = { 17, 18, 19, 20, 18, 19, 20, 18 };
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        M_CheckNear(M_Mix(), M_MusicValue(expected[i]));
    }
    M_Stop(directory);
}

TEST(a_track_without_loop_start_repeats_from_its_start)
{
    char *const directory = M_Prepare("loop_zero", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_02.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(32));
    const uint32_t expected[] = { 33, 34, 32, 33, 34, 32 };
    for (size_t i = 0; i < ARRAY_SIZE(expected); i++) {
        M_CheckNear(M_Mix(), M_MusicValue(expected[i]));
    }
    M_Stop(directory);
}

TEST(an_unknown_track_plays_the_first)
{
    char *const directory = M_Prepare("unknown", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_99.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(pause_silences_the_music_resume_plays_it_on_and_stop_ends_it)
{
    char *const directory = M_Prepare("stop", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PauseMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_ResumeMusic();
    M_CheckNear(M_StartMusic(), M_MusicValue(2));
    Sound_StopMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_Stop(directory);
}

TEST(music_off_ignores_the_music_events)
{
    char *const directory = M_Prepare("music_off", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    Settings_Set(&settings);
    Sound_PauseMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_FadeOutMusic(1.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    Sound_StopMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(3));
    Sound_PlayMusic("bgm/th08_02.mid");
    Sound_Update();
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    for (uint32_t i = 4; i < 70; i++) {
        Sound_Update();
        M_CheckNear(M_Mix(), M_MusicValue(i % 16));
    }
    M_Stop(directory);
}

// Fades over 1 second, which is 60 ticks: tick n sets the volume to
// (60 - n) * 5000 / 60 - 5000 hundredths of a decibel, rounded towards
// zero, and tick 60 stops the music.
TEST(fade_lowers_the_volume_each_tick_and_then_stops)
{
    const TRACK track = { "th08_00.wav", 16, 0, 0, 4 * 4096, 0, 0 };
    char *const directory = M_Prepare("fade", -1, 4096, &track, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_FadeOutMusic(1.9f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    for (uint32_t n = 1; n < 60; n++) {
        Sound_Update();
        const int32_t volume = (int32_t)(60 - n) * 5000 / 60 - 5000;
        M_CheckNear(M_Mix(), M_MusicValue(n + 1) * M_Gain(volume));
    }
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_Stop(directory);
}

static int32_t M_FadeVolume(const SOUND_FADE_CHANGE fade, const int32_t frames)
{
    switch (fade) {
    case SOUND_FADE_IN:
        return -(frames * 5000 / 60);
    case SOUND_FADE_DOWN:
        return frames * 1000 / 60 - 1000;
    case SOUND_FADE_UP:
        return -(frames * 1000 / 60);
    default:
        return 0;
    }
}

// Fades over 1 second, which is 60 ticks: tick n sets the volume for
// 60 - n frames left, and tick 60 ends the fade at the volume of tick 59.
TEST(fades_in_down_and_up_move_the_volume_each_tick_and_keep_playing)
{
    const TRACK track = { "th08_00.wav", 16, 0, 0, 4 * 4096, 0, 0 };
    char *const directory = M_Prepare("fades", -1, 4096, &track, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    void (*const starts[])(float) = {
        Sound_FadeInMusic,
        Sound_FadeDownMusic,
        Sound_FadeUpMusic,
    };
    const SOUND_FADE_CHANGE fades[] = {
        SOUND_FADE_IN,
        SOUND_FADE_DOWN,
        SOUND_FADE_UP,
    };
    const int32_t first[] = { -10000, 0, -1000 };
    for (size_t i = 0; i < ARRAY_SIZE(fades); i++) {
        Sound_PlayMusic("bgm/th08_00.mid");
        M_CheckNear(M_StartMusic(), M_MusicValue(0));
        starts[i](1.0f);
        Sound_Update();
        M_CheckNear(M_Mix(), M_MusicValue(1) * M_Gain(first[i]));
        for (uint32_t n = 1; n < 62; n++) {
            Sound_Update();
            const int32_t left = n < 60 ? (int32_t)(60 - n) : 1;
            const float gain = M_Gain(M_FadeVolume(fades[i], left));
            M_CheckNear(M_Mix(), M_MusicValue(n + 1) * gain);
        }
    }
    M_Stop(directory);
}

TEST(a_fade_under_a_second_stops_on_the_next_update)
{
    char *const directory = M_Prepare("short_fade", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th08_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_FadeOutMusic(0.9f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_Stop(directory);
}

TEST(a_track_that_cannot_be_played_leaves_silence)
{
    const TRACK tracks[] = {
        { "end0.wav", 16, 64, 0, 0, 0, 0 },
        { "odd.wav", 16, 64, 0, 6, 0, 0 },
        { "past.wav", 16, 64, 0, 4 * 64 + 4, 0, 0 },
        { "mono8.wav", 16, 64, 0, 4, 1, 8 },
        { "late.wav", 16, 64, 8, 8, 0, 0 },
    };
    char *const directory = M_Prepare("bad_tracks", -1, 64, tracks, 5);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    const char *const paths[] = {
        "end0.mid", "odd.mid", "past.mid", "mono8.mid", "late.mid",
    };
    for (size_t i = 0; i < ARRAY_SIZE(paths); i++) {
        Sound_PlayMusic(paths[i]);
        Sound_Update();
        M_WaitReady();
        for (int32_t tick = 0; tick < 10; tick++) {
            Sound_Update();
            M_CheckNear(M_Mix(), 0.0f);
        }
    }
    M_Stop(directory);
}

TEST(player_without_audio_reports_failure_and_clears_the_events)
{
    Sound_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_WAVE;
    Settings_Set(&settings);
    CHECK(!Result_Ignore(Sound_Init()));
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    Sound_PlayMusic("bgm/th08_01.mid");
    Sound_Update();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    Sound_Shutdown();
}

static CHAIN_STATUS M_PlayGraze(void *const arg)
{
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_PlayItem(void *const arg)
{
    Sound_PlayEffect(SOUND_EFFECT_ITEM);
    return CHAIN_CONTINUE;
}

TEST(a_tick_plays_the_calc_sounds_and_keeps_the_draw_sounds_for_the_next)
{
    Sound_Reset();
    GfxRecorder_Start();
    Chain_Init();
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    Chain_InitElem(&calc, M_PlayGraze, nullptr);
    Chain_InitElem(&draw, M_PlayItem, nullptr);
    CHECK(IS_OK(Chain_AddCalc(&calc, 1)));
    CHECK(IS_OK(Chain_AddDraw(&draw, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_ITEM);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    Chain_Shutdown();
    GfxRecorder_Stop();
    Sound_Reset();
}
