#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/chain.h"
#include "th11/data.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/main.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/archive.h"
#include "core/audio.h"
#include "core/audio/backend.h"
#include "core/audio/resampler.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"
#include "stg/wave.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define WAIT_MILLISECONDS 5000
#define EFFECT_FILE_COUNT 46
#define RATE 48000

static const char *const m_EffectFiles[EFFECT_FILE_COUNT] = {
    "plst00", "enep00",  "pldead00", "power0",   "power1",   "tan00",
    "tan01",  "tan02",   "ok00",     "cancel00", "select00", "gun00",
    "cat00",  "lazer00", "lazer01",  "enep01",   "damage00", "item00",
    "kira00", "kira01",  "kira02",   "timeout",  "graze",    "powerup",
    "pause",  "cardget", "option",   "damage01", "timeout2", "invalid",
    "slash",  "ch00",    "ch01",     "hint00",   "extend",   "cardget",
    "water",  "warpl",   "warpr",    "nep00",    "msl",      "bonus",
    "bonus2", "cat01",   "enep02",   "alert",
};

// Holds the file and the volume, in hundredths of a decibel, of each sound.
static const int32_t m_SoundTable[SOUND_EFFECT_COUNT][2] = {
    { 0, -1900 },  { 0, -2100 },  { 1, -1200 },  { 1, -1500 },  { 2, -1100 },
    { 3, -700 },   { 4, -700 },   { 5, -1900 },  { 6, -2200 },  { 7, -2400 },
    { 8, -500 },   { 9, -400 },   { 10, -800 },  { 11, -1500 }, { 12, -1000 },
    { 5, -1100 },  { 13, -1300 }, { 14, -1400 }, { 15, -900 },  { 16, -880 },
    { 17, -1500 }, { 5, -300 },   { 6, -1800 },  { 7, -1800 },  { 18, -1100 },
    { 19, -1300 }, { 20, -1500 }, { 21, -500 },  { 22, -1100 }, { 23, -800 },
    { 22, -1200 }, { 18, -500 },  { 24, -800 },  { 25, -800 },  { 26, -800 },
    { 27, -500 },  { 28, -300 },  { 29, 0 },     { 30, 0 },     { 30, -600 },
    { 8, -300 },   { 31, -300 },  { 32, -300 },  { 33, -300 },  { 34, -100 },
    { 35, 0 },     { 36, -800 },  { 37, -200 },  { 38, -200 },  { 39, -200 },
    { 40, -1100 }, { 41, 0 },     { 42, 0 },     { 43, 0 },     { 44, -500 },
    { 45, -100 },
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
    return (float)(((file == 25 ? 35 : file) + 1) * 512) / 32768.0f;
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
    Th11Data_WriteFile(directory, name, data, size);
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
    Th11Data_WriteFile(directory, "thbgm.dat", music, 16 + size);
    Mem_Free(music);
    Mem_Free(pcm);
    char *const bgm = Str_Format("%s/bgm", directory);
    CHECK(Result_Log(File_MakeDir(bgm), LOG_LEVEL_ERROR));
    Mem_Free(bgm);
    uint8_t *const list = M_List(tracks, count, true, &size);
    Th11Data_WriteFile(directory, "bgm/thbgm.fmt", list, size);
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

static RESULT M_StartMode(const char *const directory, const bool preload)
{
    Th11Data_OpenFiles(directory);
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    Sound_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.preload_music = preload;
    settings.sound = true;
    Settings_Set(&settings);
    M_SetVolumes(100, 100);
    GameTime_Resume();
    return Sound_Init();
}

static RESULT M_Start(const char *const directory)
{
    return M_StartMode(directory, false);
}

static void M_Stop(char *const directory)
{
    Sound_Shutdown();
    Audio_Shutdown();
    Th11Data_Unmount();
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
    return M_PlayEffectAt(sound, 0.0f);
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
    { "th11_00.wav", 16, 64, 0, 4 * 16, 0, 0 },
    { "th11_01.wav", 16 + 4 * 16, 4 * 32, 4 * 2, 4 * 5, 0, 0 },
    { "th11_02.wav", 16 + 4 * 32, 4 * 16, 0, 4 * 3, 0, 0 },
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
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 192.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, -192.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 108.0f);
    Sound_PlayEffect(SOUND_EFFECT_SLASH);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH_QUIET, -92.0f);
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
        Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 192.0f);
    }
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, -192.0f);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[0], SOUND_PAN_LIMIT * 1000);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], SOUND_PAN_LIMIT);
}

TEST(list_reads_the_tracks_up_to_the_empty_name)
{
    SOUND_BGM_LIST list;
    CHECK(Result_Log(M_ReadList(m_Tracks, 3, true, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 3);
    const SOUND_BGM_TRACK *const track = &list.tracks[1];
    CHECK_EQ_STR(track->name, "th11_01.wav");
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
    const TRACK long_name = { "th11_01.wav_long", 0, 4, 0, 4, 0, 0 };
    CHECK(!Result_Ignore(M_ReadList(&long_name, 1, true, &list)));
    CHECK(list.tracks == nullptr);
}

TEST(find_track_takes_the_file_name_and_falls_back_to_the_first)
{
    SOUND_BGM_LIST list;
    CHECK(Result_Log(M_ReadList(m_Tracks, 3, true, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th11_02.wav"), 2);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "a\\b\\th11_01.wav"), 1);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "th11_01.wav"), 1);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th11_09.wav"), 0);
    CHECK_EQ_INT(Sound_FindBgmTrack(&list, "bgm/th11_02.mid"), 0);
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
        M_EffectFileValue(22) * M_Gain(-1100));
    M_Stop(directory);
}

TEST(a_pan_lowers_the_channel_away_from_the_sound)
{
    char *const directory = M_Prepare("pan", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    const float value = M_EffectFileValue(30);
    M_CheckNear(
        M_PlayEffectAt(SOUND_EFFECT_SLASH, 192.0f), value * M_Gain(-1000));
    M_CheckNear(M_PlayEffectAt(SOUND_EFFECT_SLASH, -192.0f), value);
    M_CheckNear(
        M_PlayEffectAt(SOUND_EFFECT_SLASH, 108.0f), value * M_Gain(-562));
    M_Stop(directory);
}

TEST(se_volume_scales_the_effects_on_a_cube)
{
    char *const directory = M_Prepare("se_volume", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    M_SetVolumes(100, 50);
    const float value = M_EffectFileValue(22);
    // (-1100 + 5000) * (1 - 0.5 ^ 3) - 5000, cut towards zero.
    M_CheckNear(M_PlayEffect(SOUND_EFFECT_GRAZE), value * M_Gain(-1588));
    M_SetVolumes(100, 0);
    M_CheckNear(M_PlayEffect(SOUND_EFFECT_GRAZE), value * M_Gain(-10000));
    M_Stop(directory);
}

TEST(a_missing_effect_file_silences_every_effect_but_not_the_music)
{
    char *const directory = M_Prepare("missing_effect", 45, 16, m_Tracks, 1);
    CHECK(!Result_Ignore(M_Start(directory)));
    for (int32_t i = 0; i < 10; i++) {
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
        Sound_Update();
        M_CheckNear(M_Mix(), 0.0f);
    }
    Sound_PlayMusic("bgm/th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(play_replaces_the_music_that_plays)
{
    char *const directory = M_Prepare("play_replace", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PlayMusic("bgm/th11_02.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(32));
    M_Stop(directory);
}

TEST(a_track_plays_to_its_loop_end_and_repeats_from_its_loop_start)
{
    char *const directory = M_Prepare("loop", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th11_01.mid");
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
    Sound_PlayMusic("bgm/th11_02.mid");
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
    Sound_PlayMusic("bgm/th11_99.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(pause_silences_the_music_resume_plays_it_on_and_stop_ends_it)
{
    char *const directory = M_Prepare("stop", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("bgm/th11_00.mid");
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

// Plays a track whose stored size runs past the end of thbgm.dat, as the
// last retail track's does, and checks that it plays its PCM.
static void M_CheckStoredPastTheEnd(const char *const name, const bool preload)
{
    const TRACK tracks[] = {
        { "last.wav", 16, 4 * 64 + 4096, 0, 4 * 64, 0, 0 },
    };
    char *const directory = M_Prepare(name, -1, 64, tracks, 1);
    CHECK(Result_Log(M_StartMode(directory, preload), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "last.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    M_Stop(directory);
}

TEST(a_track_stored_past_the_end_of_thbgm_dat_plays_its_pcm)
{
    M_CheckStoredPastTheEnd("stored_past", false);
}

TEST(a_track_stored_past_the_end_of_thbgm_dat_preloads_its_pcm)
{
    M_CheckStoredPastTheEnd("stored_past_preload", true);
}

TEST(music_requests_keep_order_and_use_the_full_capacity)
{
    Sound_Reset();
    Sound_PrepareMusic(0, "bgm/th11_00.mid");
    Sound_PrepareMusic(1, "bgm/th11_01.mid");
    Sound_PlayPreparedMusic(1);
    Sound_PauseMusic();
    Sound_ResumeMusic();
    Sound_FadeInMusic(0.5f);
    Sound_RefreshMusicVolume();
    Sound_StopMusic();
    CHECK_EQ_INT(g_SoundEvents->command_count, 8);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_PREPARE);
    CHECK_EQ_STR(g_SoundEvents->commands[0].path, "bgm/th11_00.wav");
    CHECK_EQ_INT(g_SoundEvents->commands[1].slot, 1);
    CHECK_EQ_INT(g_SoundEvents->commands[2].kind, SOUND_MUSIC_PLAY);
    CHECK_EQ_INT(g_SoundEvents->commands[2].slot, 1);
    CHECK_EQ_INT(g_SoundEvents->commands[3].kind, SOUND_MUSIC_PAUSE);
    CHECK_EQ_INT(g_SoundEvents->commands[4].kind, SOUND_MUSIC_RESUME);
    CHECK_EQ_INT(g_SoundEvents->commands[5].kind, SOUND_MUSIC_FADE_IN);
    CHECK_EQ_INT(g_SoundEvents->commands[6].kind, SOUND_MUSIC_VOLUME);
    CHECK_EQ_INT(g_SoundEvents->commands[7].kind, SOUND_MUSIC_STOP);
    for (int32_t i = 8; i < SOUND_MUSIC_QUEUE_SIZE + 5; i++) {
        Sound_StopMusic();
    }
    CHECK_EQ_INT(g_SoundEvents->command_count, SOUND_MUSIC_QUEUE_SIZE);
    Sound_Reset();
    Sound_PrepareMusic(-1, "x.mid");
    Sound_PrepareMusic(16, "x.mid");
    Sound_PlayPreparedMusic(16);
    Sound_PlayMusic("nodot");
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
}

TEST(pan_boundaries_round_each_float_operation_and_wrap_sums)
{
    Sound_Reset();
    // These values separate multiply-then-divide from a precomputed scale.
    Sound_PlayEffectAt(0, 0x1.89374cp+8f);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[0], 2048);
    Sound_Reset();
    Sound_PlayEffectAt(0, 0x1.89374cp+28f);
    Sound_PlayEffectAt(0, 0x1.89374cp+28f);
    CHECK_EQ_INT(g_SoundEvents->pan_sums[0], 0);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[0], 2);
}

TEST(menu_fade_preserves_speed_zero_fractional_and_nan_rules)
{
    const float speeds[] = { 1.0f, 0.5f, 0.3f, 2.0f, 0.0f, NAN };
    const float expected[] = { 3, 7, 11, 3, 3, -2147483648.0f };
    for (size_t i = 0; i < ARRAY_SIZE(speeds); i++) {
        Sound_Reset();
        GameTime_SlowDown(speeds[i]);
        Sound_FadeOutMusic(3.5f);
        CHECK(g_SoundEvents->commands[0].fade_seconds == expected[i]);
    }
    GameTime_Resume();
}

TEST(prepared_slots_replay_intro_and_preserve_order_through_loading)
{
    char *const directory = M_Prepare("prepared", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PrepareMusic(1, "th11_01.mid");
    Sound_PlayPreparedMusic(1);
    M_CheckNear(M_StartMusic(), M_MusicValue(16));
    M_CheckNear(M_Mix(), M_MusicValue(17));
    Sound_PlayPreparedMusic(1);
    M_CheckNear(M_StartMusic(), M_MusicValue(16));
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_PlayPreparedMusic(0);
    Sound_PauseMusic();
    Sound_ResumeMusic();
    Sound_StopMusic();
    M_WaitReady();
    for (int32_t i = 0; i < 20; i++) {
        Sound_Update();
        M_WaitReady();
    }
    M_CheckNear(M_Mix(), 0.0f);
    Sound_ResumeMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_Stop(directory);
}

TEST(a_failed_preparation_does_not_block_later_commands)
{
    const TRACK tracks[] = {
        { "bad.wav", 16, 64, 0, 6, 0, 0 },
        { "good.wav", 16, 64, 0, 16, 0, 0 },
    };
    char *const directory = M_Prepare("prepare_failure", -1, 16, tracks, 2);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "bad.mid");
    Sound_PlayPreparedMusic(0);
    Sound_PauseMusic();
    Sound_StopMusic();
    Sound_PrepareMusic(1, "good.mid");
    Sound_PlayPreparedMusic(1);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(preparing_the_playing_selection_again_keeps_its_position)
{
    char *const directory = M_Prepare("prepare_same", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    M_Stop(directory);
}

TEST(replacing_the_playing_selection_waits_for_a_play_request)
{
    char *const directory = M_Prepare("prepare_replace", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PrepareMusic(0, "th11_01.mid");
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(16));
    M_Stop(directory);
}

TEST(preparing_another_slot_keeps_the_current_music_playing)
{
    char *const directory = M_Prepare("prepare_other", -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PrepareMusic(1, "th11_01.mid");
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    Sound_PlayPreparedMusic(1);
    M_CheckNear(M_StartMusic(), M_MusicValue(16));
    M_Stop(directory);
}

static void M_CheckPreloadedPreparation(
    const char *const name, const int32_t slot, const char *const path,
    const uint32_t first_frame)
{
    char *const directory = M_Prepare(name, -1, 64, m_Tracks, 3);
    CHECK(Result_Log(M_StartMode(directory, true), LOG_LEVEL_ERROR));
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PrepareMusic(slot, path);
    Sound_Update();
    M_WaitReady();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_ResumeMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_PlayPreparedMusic(slot);
    M_CheckNear(M_StartMusic(), M_MusicValue(first_frame));
    M_Stop(directory);
}

TEST(preloading_the_playing_selection_again_stops_its_playback)
{
    M_CheckPreloadedPreparation("preload_same", 0, "th11_00.mid", 0);
}

TEST(preloading_a_replacement_selection_stops_the_current_music)
{
    M_CheckPreloadedPreparation("preload_replace", 0, "th11_01.mid", 16);
}

TEST(preloading_another_slot_stops_the_current_music)
{
    M_CheckPreloadedPreparation("preload_other", 1, "th11_01.mid", 16);
}

TEST(refresh_retains_previous_gain_for_invalid_positive_attenuation)
{
    char *const directory = M_Prepare("refresh", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    M_SetVolumes(50, 100);
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0) * M_Gain(-1250));
    M_SetVolumes(100, 100);
    Sound_RefreshMusicVolume();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1) * M_Gain(-1250));
    M_SetVolumes(50, 100);
    Sound_RefreshMusicVolume();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2) * M_Gain(-1213));
    M_Stop(directory);
}

TEST(four_fades_decrement_before_gain_and_leave_last_gain_at_completion)
{
    char *const directory = M_Prepare("fades", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    void (*const fades[])(float) = {
        Sound_FadeOutMusic,
        Sound_FadeInMusic,
        Sound_FadeDownMusic,
        Sound_FadeUpMusic,
    };
    const int32_t first[] = { -84, -3333, -334, -666 };
    const int32_t last[] = { -4917, -1666, -667, -333 };
    for (size_t i = 0; i < ARRAY_SIZE(fades); i++) {
        Sound_PlayMusic("th11_00.mid");
        M_CheckNear(M_StartMusic(), M_MusicValue(0));
        fades[i](i == 0 ? 1.0f : 0.05f);
        Sound_Update();
        M_CheckNear(M_Mix(), M_MusicValue(1) * M_Gain(first[i]));
        const int32_t ticks = i == 0 ? 60 : 3;
        for (int32_t tick = 2; tick < ticks; tick++) {
            Sound_Update();
        }
        M_CheckNear(M_Mix(), M_MusicValue(2) * M_Gain(last[i]));
        Sound_Update();
        M_CheckNear(M_Mix(), i == 0 ? 0.0f : M_MusicValue(3) * M_Gain(last[i]));
    }
    M_Stop(directory);
}

TEST(zero_and_negative_fades_never_divide_and_out_preserves_pause)
{
    char *const directory = M_Prepare("zero_fade", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_FadeInMusic(0.0f);
    Sound_FadeDownMusic(-1.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PauseMusic();
    Sound_FadeOutMusic(0.9f);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_ResumeMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    M_Stop(directory);
}

TEST(resource_restart_preserves_new_requests_and_reset_clears_only_requests)
{
    char *const directory = M_Prepare("restart", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_Reset();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PlayMusic("th11_00.mid");
    Sound_Shutdown();
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    CHECK(Result_Log(Sound_Init(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SoundEvents->command_count, 1);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    M_Stop(directory);
}

TEST(stopped_effects_and_unused_ids_are_safe_and_can_restart)
{
    char *const directory = M_Prepare("effect_stop", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_StopEffect(-1);
    Sound_StopEffect(128);
    Sound_StopEffect(127);
    Sound_StopEffect(0);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_CheckNear(M_PlayEffect(0), M_EffectFileValue(0) * M_Gain(-1900));
    Sound_StopEffect(0);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_CheckNear(M_PlayEffect(0), M_EffectFileValue(0) * M_Gain(-1900));
    M_Stop(directory);
}

static void M_Retail(const int32_t batch)
{
    READER archive_reader;
    CHECK(Result_Log(
        Th11Data_OpenRetailArchive(&archive_reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive = nullptr;
    CHECK(Result_Log(
        Archive_Open(
            &g_DataFormat, &archive_reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    int32_t decoded = 0;
    int32_t waves = 0;
    int32_t formats = 0;
    int32_t records = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const path = ArchiveEntry_GetName(entry);
        const char *const extension = strrchr(path, '.');
        if (extension == nullptr) {
            continue;
        }
        if (strcmp(extension, ".fmt") == 0) {
            READER reader;
            CHECK(Result_Log(
                Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
                LOG_LEVEL_ERROR));
            SOUND_BGM_LIST list;
            CHECK(Result_Log(
                Sound_LoadBgmList(&reader, &g_HeapAllocator, &list),
                LOG_LEVEL_ERROR));
            records += list.count;
            formats++;
            Sound_FreeBgmList(&list);
            Reader_Close(&reader);
        }
        if (strcmp(extension, ".wav") != 0 || waves++ % 4 != batch) {
            continue;
        }
        READER reader;
        CHECK(Result_Log(
            Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_ERROR));
        CHECK(Result_Log(Wave_Check(&reader, path), LOG_LEVEL_ERROR));
        AUDIO_SAMPLE *sample = nullptr;
        CHECK(Result_Log(AudioSample_Load(&reader, &sample), LOG_LEVEL_ERROR));
        const Uint64 deadline = SDL_GetTicks() + WAIT_MILLISECONDS;
        while (AudioSample_GetState(sample) == AUDIO_LOADING
               && SDL_GetTicks() < deadline) {
            SDL_Delay(1);
        }
        CHECK(Result_Log(AudioSample_GetResult(sample), LOG_LEVEL_ERROR));
        AUDIO_INFO info;
        CHECK(Result_Log(AudioSample_GetInfo(sample, &info), LOG_LEVEL_ERROR));
        CHECK(info.length > 0);
        AudioSample_Free(sample);
        Reader_Close(&reader);
        decoded++;
    }
    CHECK(waves > 0);
    CHECK(formats > 0);
    CHECK(records > 0);
    printf(
        "retail WAV decoded: %d/%d batch %d/4; FMT files: %d records: %d\n",
        decoded, waves, batch + 1, formats, records);
    Archive_Close(archive);
    Audio_Shutdown();
    Th11Data_Unmount();
}

TEST(retail_waves_and_format_batch_1)
{
    M_Retail(0);
}

TEST(retail_waves_and_format_batch_2)
{
    M_Retail(1);
}

TEST(retail_waves_and_format_batch_3)
{
    M_Retail(2);
}

TEST(retail_waves_and_format_batch_4)
{
    M_Retail(3);
}

TEST(retail_player_accepts_all_referenced_slots)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Sound_Init(), LOG_LEVEL_ERROR));
    Sound_Shutdown();
    Audio_Shutdown();
    Th11Data_Unmount();
}

// Opens the track list and thbgm.dat of the mounted retail data.
static void M_OpenRetailMusic(SOUND_BGM_LIST *const list, READER *const music)
{
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "bgm/thbgm.fmt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Sound_LoadBgmList(&reader, &g_HeapAllocator, list), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "thbgm.dat", VFS_STREAM, music),
        LOG_LEVEL_ERROR));
}

TEST(retail_tracks_tile_thbgm_dat_and_loop_inside_their_pcm)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    SOUND_BGM_LIST list;
    READER music;
    M_OpenRetailMusic(&list, &music);
    CHECK(list.count > 0);
    for (int32_t i = 0; i < list.count; i++) {
        const SOUND_BGM_TRACK *const track = &list.tracks[i];
        const int32_t block = track->block_align;
        const uint64_t end =
            (uint64_t)track->offset + (uint32_t)track->loop_end;
        uint64_t next = Reader_Size(&music);
        if (i + 1 < list.count) {
            next = list.tracks[i + 1].offset;
        }
        CHECK(block == track->channels * 2);
        CHECK(end == next);
        CHECK(track->loop_start > 0);
        CHECK(track->loop_start < track->loop_end);
        CHECK((uint32_t)track->loop_end <= track->size);
        CHECK(track->loop_start % block == 0);
        CHECK(track->loop_end % block == 0);
    }
    Reader_Close(&music);
    Sound_FreeBgmList(&list);
    Th11Data_Unmount();
}

// Frames that the retail music checks read or mix at a time.
#define RETAIL_CHUNK 1024
// Largest difference allowed between a mixed and an expected sample.
#define RETAIL_TOLERANCE 1e-5f
// Seconds of music that a retail check mixes past the first loop.
#define RETAIL_TAIL_SECONDS 2
// Wall time that a retail check allows for mixing a whole track.
#define RETAIL_WAIT_MILLISECONDS (20 * WAIT_MILLISECONDS)
// The last track in thbgm.dat: the retail data names it so.
#define RETAIL_LAST_TRACK "bgm/th10_17.wav"

// Gives the frames a retail track should mix to: from its start to its
// loop end, then from its loop start on, through the mixer's resampler.
typedef struct {
    // thbgm.dat, narrowed to the track's PCM.
    READER music;
    // Converts the PCM to the mixer's rate.
    AUDIO_RESAMPLER *resampler;
    // Bytes per sample frame.
    int32_t block;
    // First frame that the track repeats from.
    uint64_t begin;
    // Frame after the track's last: position goes back to begin there.
    uint64_t end;
    // Next frame of the PCM to resample.
    uint64_t position;
    // Frames resampled from the last chunk of PCM.
    const float *output;
    // Number of frames in output.
    uint32_t count;
    // Next frame of output to take.
    uint32_t offset;
    // Expected frame for the next mixed one.
    const float *frame;
} EXPECTED_MUSIC;

// Moves to the next expected frame, resampling more PCM as needed.
static void M_AdvanceExpected(EXPECTED_MUSIC *const expected)
{
    static float input[RETAIL_CHUNK * 2];
    while (expected->offset == expected->count) {
        if (expected->position == expected->end) {
            expected->position = expected->begin;
            Reader_Seek(
                &expected->music,
                (size_t)expected->position * (size_t)expected->block);
        }
        const uint64_t left = expected->end - expected->position;
        const uint32_t frames = (uint32_t)MIN((uint64_t)RETAIL_CHUNK, left);
        for (uint32_t i = 0; i < frames * 2; i++) {
            input[i] = (float)Reader_ReadI16(&expected->music) / 32768.0f;
        }
        const uint64_t *positions = nullptr;
        CHECK(Result_Log(
            AudioResampler_Convert(
                expected->resampler, input, frames, expected->position,
                &expected->output, &positions, &expected->count),
            LOG_LEVEL_ERROR));
        expected->offset = 0;
        expected->position += frames;
    }
    expected->frame = &expected->output[expected->offset++ * 2];
}

static void M_OpenExpected(
    EXPECTED_MUSIC *const expected, const SOUND_BGM_TRACK *const track)
{
    CHECK_EQ_INT(track->channels, 2);
    *expected = (EXPECTED_MUSIC) {
        .block = track->block_align,
        .begin = (uint64_t)(track->loop_start / track->block_align),
        .end = (uint64_t)(track->loop_end / track->block_align),
    };
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "thbgm.dat", VFS_STREAM, &expected->music),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Reader_Narrow(&expected->music, track->offset, (size_t)track->loop_end),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        AudioResampler_Create(track->sample_rate, &expected->resampler),
        LOG_LEVEL_ERROR));
    M_AdvanceExpected(expected);
}

static void M_CloseExpected(EXPECTED_MUSIC *const expected)
{
    AudioResampler_Destroy(expected->resampler);
    Reader_Close(&expected->music);
}

static bool M_IsSilent(const float *const frame)
{
    return frame[0] == 0.0f && frame[1] == 0.0f;
}

// Returns the first frame of chunk with sound, or RETAIL_CHUNK.
static uint32_t M_FirstSound(const float *const chunk)
{
    uint32_t i = 0;
    while (i < RETAIL_CHUNK && M_IsSilent(&chunk[i * 2])) {
        i++;
    }
    return i;
}

// Returns the frame after the last one of chunk with sound, or 0.
static uint32_t M_SoundEnd(const float *const chunk)
{
    uint32_t end = RETAIL_CHUNK;
    while (end > 0 && M_IsSilent(&chunk[(end - 1) * 2])) {
        end--;
    }
    return end;
}

// Compares frames from to to of chunk with the expected music, counts
// the ones that differ, and returns how many frames it took. A stream
// that runs dry leaves the rest of the chunk silent: a silent tail only
// takes frames while the track is silent too.
static uint32_t M_CompareChunk(
    const float *const chunk, const uint32_t from, const uint32_t to,
    EXPECTED_MUSIC *const expected, int64_t *const mismatches)
{
    const uint32_t sound_end = M_SoundEnd(chunk);
    uint32_t i = from;
    for (; i < to; i++) {
        const float *const got = &chunk[i * 2];
        const float *const want = expected->frame;
        if (i >= sound_end) {
            if (!M_IsSilent(want)) {
                break;
            }
        } else if (
            fabsf(got[0] - want[0]) > RETAIL_TOLERANCE
            || fabsf(got[1] - want[1]) > RETAIL_TOLERANCE) {
            (*mismatches)++;
        }
        M_AdvanceExpected(expected);
    }
    return i - from;
}

// Starts the retail data's sound with the music played from a file, or
// read whole first with preload.
static void M_StartRetail(const bool preload)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    Sound_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_WAVE;
    settings.preload_music = preload;
    settings.sound = true;
    Settings_Set(&settings);
    M_SetVolumes(100, 100);
    GameTime_Resume();
    CHECK(Result_Log(Sound_Init(), LOG_LEVEL_ERROR));
}

// Plays the retail track named as path, prepared in slot 0, and checks
// that the mixer plays its frames up to two seconds past its first loop.
static void M_CheckRetailLoop(const char *const path, const bool preload)
{
    M_StartRetail(preload);
    SOUND_BGM_LIST list;
    READER music;
    M_OpenRetailMusic(&list, &music);
    Reader_Close(&music);
    const SOUND_BGM_TRACK *const track =
        &list.tracks[Sound_FindBgmTrack(&list, path)];
    EXPECTED_MUSIC expected;
    M_OpenExpected(&expected, track);
    const uint64_t loop = expected.end * AUDIO_OUTPUT_RATE / track->sample_rate;
    const uint64_t frames = loop + RETAIL_TAIL_SECONDS * AUDIO_OUTPUT_RATE;
    // The comparison starts at the first sound, after any leading silence.
    while (M_IsSilent(expected.frame)) {
        M_AdvanceExpected(&expected);
    }
    Sound_PrepareMusic(0, path);
    Sound_PlayPreparedMusic(0);
    static float chunk[RETAIL_CHUNK * 2];
    uint64_t done = 0;
    int64_t mismatches = 0;
    bool started = false;
    const Uint64 deadline = SDL_GetTicks() + RETAIL_WAIT_MILLISECONDS;
    while (done < frames && SDL_GetTicks() < deadline) {
        SDL_Delay(1);
        Sound_Update();
        if (!AudioBackend_Mix(chunk, RETAIL_CHUNK)) {
            continue;
        }
        uint32_t from = 0;
        if (!started) {
            from = M_FirstSound(chunk);
            started = from < RETAIL_CHUNK;
        }
        const uint64_t left = frames - done;
        const uint32_t to = (uint32_t)MIN((uint64_t)RETAIL_CHUNK, from + left);
        done += M_CompareChunk(chunk, from, to, &expected, &mismatches);
    }
    CHECK_EQ_INT(done, frames);
    CHECK_EQ_INT(mismatches, 0);
    M_CloseExpected(&expected);
    Sound_FreeBgmList(&list);
    Sound_Shutdown();
    Audio_Shutdown();
    Th11Data_Unmount();
    Sound_Reset();
}

TEST(retail_title_music_loops_at_its_loop_start)
{
    M_CheckRetailLoop("bgm/th11_00.wav", false);
}

TEST(retail_stage_music_loops_at_its_loop_start)
{
    M_CheckRetailLoop("bgm/th11_01.wav", false);
}

TEST(retail_last_track_in_thbgm_dat_preloads_and_loops)
{
    M_CheckRetailLoop(RETAIL_LAST_TRACK, true);
}

static bool m_ResetSeen;

static CHAIN_STATUS M_RequestReset(void *const arg)
{
    return CHAIN_RESET;
}

static void M_ObserveReset(void *const arg, void *const data)
{
    CHECK(data == nullptr);
    m_ResetSeen = true;
    M_CheckNear(M_Mix(), M_MusicValue(1));
}

TEST(host_reset_restarts_audio_after_the_simulation_reset_hook)
{
    char *const directory = M_Prepare("host_reset", -1, 64, m_Tracks, 1);
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(directory, &version, 1);
    Th11Loading_WriteFiles(directory);
    GfxRecorder_Start();
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(g_GameDesc.init(), LOG_LEVEL_ERROR));
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    m_ResetSeen = false;
    CHECK(Result_Ignore(
        Hook_Subscribe(GAME_EVENT_RESET, M_ObserveReset, nullptr)));
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_RequestReset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(g_GameDesc.tick(&(BUTTONS_SAMPLE) {}));
    CHECK(m_ResetSeen);
    M_CheckNear(M_Mix(), 0.0f);
    CHECK_EQ_INT(g_SoundEvents->command_count, 0);
    M_CheckNear(M_PlayEffect(0), M_EffectFileValue(0) * M_Gain(-1900));
    Hook_Unsubscribe(GAME_EVENT_RESET, M_ObserveReset, nullptr);
    g_GameDesc.shutdown();
    M_Stop(directory);
    GfxRecorder_Stop();
}

TEST(music_off_still_stops_an_active_controller_but_does_not_pause_it)
{
    char *const directory = M_Prepare("music_off", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    Settings_Set(&settings);
    Sound_PauseMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_PlayPreparedMusic(0);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2));
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_StopMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    Sound_ResumeMusic();
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    M_Stop(directory);
}

typedef struct {
    VFS_SOURCE base;
    bool fail;
    atomic_int opened;
    atomic_int closed;
    atomic_int failed_reads;
} STREAM_SOURCE;

typedef struct {
    STREAM_SOURCE *owner;
    bool fail;
    uint8_t bytes[80];
} STREAM_READER;

static RESULT M_ReadStream(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    const STREAM_READER *const reader = user;
    if (reader->fail) {
        atomic_fetch_add(&reader->owner->failed_reads, 1);
        return FAIL("synthetic asynchronous read failure");
    }
    memcpy(out, reader->bytes + offset, size);
    return OK;
}

static void M_CloseStream(void *const user)
{
    STREAM_READER *const reader = user;
    atomic_fetch_add(&reader->owner->closed, 1);
    Mem_Free(reader);
}

static const READER_SOURCE_FUNCS m_StreamReaderFuncs = {
    .read_at = M_ReadStream,
    .close = M_CloseStream,
};

static bool M_ContainsStream(
    const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, "thbgm.dat") == 0;
}

static RESULT M_OpenStream(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    STREAM_SOURCE *const owner = (STREAM_SOURCE *)source;
    STREAM_READER *const reader = Mem_AllocZ(sizeof(*reader));
    reader->owner = owner;
    reader->fail = owner->fail;
    for (uint32_t i = 0; i < 16; i++) {
        const uint16_t value = (uint16_t)((i + 1) * 64);
        reader->bytes[16 + i * 4] = (uint8_t)value;
        reader->bytes[17 + i * 4] = (uint8_t)(value >> 8);
    }
    atomic_fetch_add(&owner->opened, 1);
    Reader_OpenSource(
        out, &m_StreamReaderFuncs, reader, sizeof(reader->bytes), path);
    return OK;
}

static void M_CloseStreamSource(VFS_SOURCE *const source)
{
}

static const VFS_SOURCE_FUNCS m_StreamSourceFuncs = {
    .contains = M_ContainsStream,
    .open = M_OpenStream,
    .close = M_CloseStreamSource,
};

TEST(asynchronous_failure_retries_a_prepared_path_and_closes_every_reader)
{
    char *const directory = M_Prepare("async_failure", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    STREAM_SOURCE source = {
        .base = { .funcs = &m_StreamSourceFuncs, .name = "synthetic stream" },
        .fail = true,
    };
    Vfs_MountSource(Host_GetFiles(), "", &source.base, 100);
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    Sound_StopMusic();
    Sound_Update();
    const Uint64 deadline = SDL_GetTicks() + WAIT_MILLISECONDS;
    while (atomic_load(&source.failed_reads) == 0
           && SDL_GetTicks() < deadline) {
        SDL_Delay(1);
    }
    CHECK(atomic_load(&source.failed_reads) > 0);
    Sound_Update();
    M_CheckNear(M_Mix(), 0.0f);
    source.fail = false;
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    CHECK_EQ_INT(atomic_load(&source.opened), 2);
    CHECK_EQ_INT(atomic_load(&source.closed), 1);
    Sound_Shutdown();
    CHECK_EQ_INT(atomic_load(&source.closed), 2);
    M_Stop(directory);
}

TEST(preloading_owns_the_track_after_its_archive_reader_closes)
{
    char *const directory = M_Prepare("preload_owner", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_StartMode(directory, true), LOG_LEVEL_ERROR));
    STREAM_SOURCE source = {
        .base = { .funcs = &m_StreamSourceFuncs, .name = "synthetic stream" },
    };
    Vfs_MountSource(Host_GetFiles(), "", &source.base, 100);
    Sound_PrepareMusic(0, "th11_00.mid");
    Sound_Update();
    CHECK_EQ_INT(atomic_load(&source.opened), 1);
    CHECK_EQ_INT(atomic_load(&source.closed), 1);
    if (atomic_load(&source.closed) == 1) {
        source.fail = true;
    }
    Sound_PlayPreparedMusic(0);
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    CHECK_EQ_INT(atomic_load(&source.failed_reads), 0);
    Sound_Shutdown();
    CHECK_EQ_INT(atomic_load(&source.closed), 1);
    M_Stop(directory);
}

TEST(averaged_pan_and_invalid_pan_requests_retain_the_effect_balance)
{
    char *const directory = M_Prepare("pan_average", -1, 16, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    M_PlayEffectAt(SOUND_EFFECT_SLASH, 192.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 192.0f);
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 0.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_EffectFileValue(30) * M_Gain(-500));
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, 100000.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_EffectFileValue(30) * M_Gain(-500));
    M_Stop(directory);
}

TEST(volume_boundaries_and_wrapped_fade_products_reach_the_mixer)
{
    char *const directory = M_Prepare("arithmetic", -1, 64, m_Tracks, 1);
    CHECK(Result_Log(M_Start(directory), LOG_LEVEL_ERROR));
    const int32_t percents[] = { 1, 5, 20, 33, 66, 99 };
    const int32_t volumes[] = { -4908, -4558, -3488, -2833, -2022, -1901 };
    for (size_t i = 0; i < ARRAY_SIZE(percents); i++) {
        M_SetVolumes(100, percents[i]);
        M_CheckNear(M_PlayEffect(0), M_EffectFileValue(0) * M_Gain(volumes[i]));
    }
    Sound_PlayMusic("th11_00.mid");
    M_CheckNear(M_StartMusic(), M_MusicValue(0));
    Sound_FadeInMusic(7159.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(1));
    Sound_FadeOutMusic(7159.0f);
    Sound_Update();
    M_CheckNear(M_Mix(), M_MusicValue(2) * M_Gain(-9999));
    M_Stop(directory);
}

typedef struct {
    const uint8_t *data;
    int32_t records_read;
    bool closed;
} LIST_SOURCE;

static RESULT M_ReadListSource(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    LIST_SOURCE *const source = user;
    if (offset == 0 && size == SOUND_BGM_NAME_SIZE
        && source->records_read++ != 0) {
        return FAIL("synthetic second-pass failure");
    }
    memcpy(out, source->data + offset, size);
    return OK;
}

static void M_CloseListSource(void *const user)
{
    LIST_SOURCE *const source = user;
    source->closed = true;
}

static const READER_SOURCE_FUNCS m_ListSourceFuncs = {
    .read_at = M_ReadListSource,
    .close = M_CloseListSource,
};

TEST(positioned_metadata_and_second_pass_failure_preserve_ownership)
{
    size_t size;
    uint8_t *const data = M_List(m_Tracks, 3, true, &size);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    Reader_Seek(&reader, 52);
    SOUND_BGM_LIST list;
    CHECK(Result_Log(
        Sound_LoadBgmList(&reader, &g_HeapAllocator, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 2);
    CHECK_EQ_STR(list.tracks[0].name, "th11_01.wav");
    Sound_FreeBgmList(&list);
    Reader_Close(&reader);
    LIST_SOURCE source = { .data = data };
    Reader_OpenSource(&reader, &m_ListSourceFuncs, &source, size, nullptr);
    CHECK(!Result_Ignore(Sound_LoadBgmList(&reader, &g_HeapAllocator, &list)));
    CHECK(list.tracks == nullptr);
    CHECK_EQ_INT(list.count, 0);
    Reader_Close(&reader);
    CHECK(source.closed);
    Mem_Free(data);
}
