#include "tests/test.h"
#include "th02/audio.h"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/pmd.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PMD *pmd;
    MUSIC_ASSETS songs;
    INPUT_TIME_SAMPLE samples[2];
    uint64_t rendered;
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Create(&fixture->arena, "Scene music wait", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    uint8_t song[67] = {};
    for (size_t i = 0; i < 11; i++) {
        song[1 + i * 2] = i == 0 ? 26 : 40;
    }
    song[41] = 0x80;
    song[23] = 50;
    song[25] = 62;
    const uint8_t stream[] = { 0xdf, 1, 0xf6, 0x0f, 1, 0x80 };
    memcpy(song + 27, stream, sizeof(stream));
    song[59] = 64;
    song[61] = 0x48;
    song[62] = 0xfe;
    song[64] = 0xff;
    READER reader;
    Reader_OpenBuffer(&reader, song, sizeof(song), nullptr);
    CHECK(Result_Ignore(
        PmdData_LoadSong(&reader, allocator, &fixture->songs.songs[MUSIC_OP])));
    Reader_Close(&reader);
    uint8_t effects[259] = {};
    for (size_t i = 0; i < 127; i++) {
        effects[i * 2 + 1] = 1;
    }
    effects[254] = 1;
    effects[255] = 1;
    effects[256] = 0x80;
    effects[258] = 0xff;
    Reader_OpenBuffer(&reader, effects, sizeof(effects), nullptr);
    PMD_EFFECTS *bank;
    CHECK(Result_Ignore(PmdData_LoadEffects(&reader, allocator, &bank)));
    Reader_Close(&reader);
    CHECK(Result_Ignore(
        Pmd_Create(bank, PMD_BOARD_86, 200, allocator, &fixture->pmd)));
    Audio_InitMusic(fixture->pmd, nullptr, &fixture->songs, SETTINGS_MUSIC_FM);
    Audio_LoadSong(MUSIC_OP);
}

// Runs the frame clock on by frames samples, the way a tick renders them;
// the samples stay valid for the player's calls until the next one.
static void M_Advance(FIXTURE *const fixture, const uint32_t frames)
{
    fixture->rendered += frames;
    fixture->samples[0] =
        (INPUT_TIME_SAMPLE) { .key = INPUT_TIME_ORIGIN, .microseconds = 0 };
    fixture->samples[1] = (INPUT_TIME_SAMPLE) {
        .key = INPUT_TIME_FRAME,
        .microseconds = (fixture->rendered * 125 + 5) / 6,
    };
    CHECK(IS_OK(Audio_Begin(fixture->samples, ARRAY_SIZE(fixture->samples))));
    CHECK(IS_OK(Audio_End()));
}

// The fades start at each driver phase, after each start count, at the
// speeds 15 and 40 in turn; the scene wait must end at the driver's frame
// and measure.
static const uint32_t m_Phases[] = { 0, 13, 883 };
static const uint8_t m_Counts[] = { 0, 1, 6, 7, 8, 9, 247, 248, 254, 255 };
static const struct {
    uint32_t frames;
    uint16_t ready_measure;
    uint16_t stop_measure;
} m_Boundaries[][10] = {
    {
        { 120517, 155, 164 },
        { 48739, 64, 64 },
        { 115201, 155, 164 },
        { 43422, 64, 64 },
        { 113428, 155, 164 },
        { 48739, 73, 73 },
        { 114314, 429, 438 },
        { 42536, 338, 338 },
        { 115201, 438, 448 },
        { 43422, 347, 347 },
    },
    {
        { 120504, 155, 164 },
        { 48726, 64, 64 },
        { 115188, 155, 164 },
        { 43409, 64, 64 },
        { 120505, 164, 173 },
        { 48726, 73, 73 },
        { 114301, 429, 438 },
        { 49612, 347, 347 },
        { 115188, 438, 448 },
        { 43409, 347, 347 },
    },
    {
        { 119634, 154, 163 },
        { 47856, 63, 63 },
        { 114318, 154, 163 },
        { 42539, 63, 63 },
        { 119635, 163, 172 },
        { 47856, 72, 72 },
        { 113431, 428, 437 },
        { 48742, 346, 346 },
        { 114318, 437, 447 },
        { 42539, 346, 346 },
    },
};

// Fades the song from phase at the start counts first to end - 1 and
// checks where each fade ends.
static void M_CheckFades(
    const size_t phase, const size_t first, const size_t end)
{
    for (size_t count = first; count < end; count++) {
        FIXTURE fixture;
        M_Init(&fixture);
        M_Advance(&fixture, m_Phases[phase]);
        Audio_StartSong();
        M_Advance(
            &fixture, (uint32_t)((uint64_t)m_Counts[count] * 737280 / 832));
        const int8_t speed = count % 2 == 0 ? 15 : 40;
        Audio_FadeSong(speed);
        const uint32_t blocks[] = { 1, 0, 137, 800, 2047 };
        uint32_t remaining = m_Boundaries[phase][count].frames - 1;
        unsigned index = 0;
        while (remaining != 0) {
            const uint32_t block = blocks[index++ % ARRAY_SIZE(blocks)];
            const uint32_t frames = block < remaining ? block : remaining;
            M_Advance(&fixture, frames);
            remaining -= frames;
            CHECK(!Audio_IsSongFaded());
        }
        M_Advance(&fixture, 1);
        CHECK(Audio_IsSongFaded());
        CHECK_EQ_INT(
            Pmd_GetMeasure(fixture.pmd),
            m_Boundaries[phase][count].ready_measure);
        M_Advance(&fixture, 16000);
        CHECK_EQ_INT(
            Pmd_GetMeasure(fixture.pmd),
            m_Boundaries[phase][count].stop_measure);
        M_Advance(&fixture, 10000);
        CHECK_EQ_INT(
            Pmd_GetMeasure(fixture.pmd),
            m_Boundaries[phase][count].stop_measure);
        Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
        Arena_Free(&fixture.arena);
    }
}

// Before the start counter wraps, and around its wrap.
TEST(scene_wait_matches_driver_at_phase_0_before_wrap)
{
    M_CheckFades(0, 0, 6);
}

TEST(scene_wait_matches_driver_at_phase_0_across_wrap)
{
    M_CheckFades(0, 6, 10);
}

TEST(scene_wait_matches_driver_at_phase_13_before_wrap)
{
    M_CheckFades(1, 0, 6);
}

TEST(scene_wait_matches_driver_at_phase_13_across_wrap)
{
    M_CheckFades(1, 6, 10);
}

TEST(scene_wait_matches_driver_at_phase_883_before_wrap)
{
    M_CheckFades(2, 0, 6);
}

TEST(scene_wait_matches_driver_at_phase_883_across_wrap)
{
    M_CheckFades(2, 6, 10);
}

TEST(scene_wait_releases_at_equality_before_driver_stop)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Audio_StartSong();
    Audio_FadeSong(15);
    const uint32_t equality = (uint32_t)((737280ull * 136 + 831) / 832);
    M_Advance(&fixture, equality - 1);
    CHECK(!Audio_IsSongFaded());
    M_Advance(&fixture, 1);
    CHECK(Audio_IsSongFaded());
    CHECK_EQ_INT(Pmd_GetMeasure(fixture.pmd), 155);
    M_Advance(&fixture, 776);
    CHECK_EQ_INT(Pmd_GetMeasure(fixture.pmd), 156);
    Audio_StartSong();
    CHECK(!Audio_IsSongFaded());
    M_Advance(&fixture, 17);
    Audio_StopSong();
    CHECK(Audio_IsSongFaded());
    M_Advance(&fixture, 800);
    CHECK_EQ_INT(Pmd_GetMeasure(fixture.pmd), 0);
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    Arena_Free(&fixture.arena);
}
