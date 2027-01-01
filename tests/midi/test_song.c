#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/song.h"

static MIDI_SONG *M_Create(TEST_ALLOCATOR *const allocator)
{
    TestAllocator_Init(allocator);
    MIDI_SONG *song = nullptr;
    CHECK(Result_Log(
        MidiSong_Create(480, &allocator->allocator, &song), LOG_LEVEL_ERROR));
    return song;
}

static void M_Add(
    MIDI_SONG *const song, const uint32_t tick, const uint8_t status,
    const uint8_t value)
{
    const uint8_t data[] = { status, value, 0x40 };
    CHECK(Result_Log(
        MidiSong_AddEvent(song, tick, data, sizeof(data)), LOG_LEVEL_ERROR));
}

TEST(sorts_events_by_tick_keeping_the_order_within_a_tick)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    M_Add(song, 960, 0x90, 1);
    M_Add(song, 0, 0x90, 2);
    M_Add(song, 960, 0x80, 3);
    M_Add(song, 0, 0x80, 4);
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));

    size_t count = 0;
    const MIDI_EVENT *const events = MidiSong_GetEvents(song, &count);
    CHECK_EQ_INT(count, 4);
    const uint32_t ticks[] = { 0, 0, 960, 960 };
    const uint8_t values[] = { 2, 4, 1, 3 };
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(events[i].tick, ticks[i]);
        CHECK_EQ_INT(events[i].size, 3);
        CHECK_EQ_INT(events[i].data[1], values[i]);
    }
    CHECK_EQ_INT(MidiSong_GetTicksPerQuarter(song), 480);
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    CHECK_EQ_INT(allocator.size_errors, 0);
}

TEST(keeps_a_tempo_map)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    CHECK(Result_Log(MidiSong_AddTempo(song, 960, 400000), LOG_LEVEL_ERROR));
    CHECK(Result_Log(MidiSong_AddTempo(song, 480, 600000), LOG_LEVEL_ERROR));
    CHECK(Result_Log(MidiSong_AddTempo(song, 960, 300000), LOG_LEVEL_ERROR));
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));

    size_t count = 0;
    const MIDI_TEMPO *const tempos = MidiSong_GetTempos(song, &count);
    CHECK_EQ_INT(count, 3);
    CHECK_EQ_INT(tempos[0].tick, 480);
    CHECK_EQ_INT(tempos[2].microseconds_per_quarter, 300000);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 0), MIDI_DEFAULT_TEMPO);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 480), 600000);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 959), 600000);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 960), 300000);
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(places_a_loop_between_the_events_of_a_tick)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    // Adds two tracks, the first with a loop from its CC2 to its CC4.
    M_Add(song, 0, 0x90, 60);
    M_Add(song, 480, 0x90, 61);
    M_Add(song, 480, 0xb0, 2);
    M_Add(song, 480, 0x90, 62);
    M_Add(song, 960, 0xb0, 4);
    M_Add(song, 960, 0x90, 63);
    M_Add(song, 480, 0x91, 64);
    M_Add(song, 960, 0x91, 65);
    MidiSong_SetLoop(song, 2, 4);
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));

    size_t count = 0;
    const MIDI_EVENT *const events = MidiSong_GetEvents(song, &count);
    MIDI_LOOP loop = {};
    CHECK(MidiSong_GetLoop(song, &loop));
    CHECK_EQ_INT(loop.start_tick, 480);
    CHECK_EQ_INT(events[loop.start_event].data[1], 62);
    CHECK_EQ_INT(loop.end_tick, 960);
    CHECK_EQ_INT(events[loop.end_event - 1].data[1], 4);
    CHECK_EQ_INT(events[loop.end_event].data[1], 63);
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(repeats_the_whole_song)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    M_Add(song, 0, 0x90, 60);
    M_Add(song, 480, 0x90, 61);
    MidiSong_SetRepeat(song, 720);
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));
    MIDI_LOOP loop = {};
    CHECK(MidiSong_GetLoop(song, &loop));
    CHECK_EQ_INT(loop.start_tick, 0);
    CHECK_EQ_INT(loop.start_event, 0);
    CHECK_EQ_INT(loop.end_tick, 720);
    CHECK_EQ_INT(loop.end_event, 2);
    CHECK(loop.restarts);
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(places_a_loop_by_its_ticks)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    M_Add(song, 0, 0x90, 60);
    M_Add(song, 96, 0x90, 61);
    M_Add(song, 96, 0x90, 62);
    M_Add(song, 192, 0x90, 63);
    M_Add(song, 288, 0x90, 64);
    MidiSong_SetLoopTicks(song, 96, 288);
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));
    MIDI_LOOP loop = {};
    CHECK(MidiSong_GetLoop(song, &loop));
    CHECK_EQ_INT(loop.start_tick, 96);
    CHECK_EQ_INT(loop.start_event, 1);
    CHECK_EQ_INT(loop.end_tick, 288);
    CHECK_EQ_INT(loop.end_event, 4);
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(keeps_an_empty_song)
{
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Create(&allocator);
    CHECK(Result_Log(MidiSong_Finish(song), LOG_LEVEL_ERROR));
    MIDI_LOOP loop = {};
    CHECK(!MidiSong_GetLoop(song, &loop));
    size_t count = 1;
    CHECK(MidiSong_GetEvents(song, &count) == nullptr);
    CHECK_EQ_INT(count, 0);
    MidiSong_Free(song);
    MidiSong_Free(nullptr);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(rejects_bad_input)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SONG *song = nullptr;
    CHECK(!Result_Ignore(MidiSong_Create(0, &allocator.allocator, &song)));
    CHECK(song == nullptr);

    song = M_Create(&allocator);
    const uint8_t data[] = { 0x90 };
    CHECK(!Result_Ignore(MidiSong_AddEvent(song, 0, data, 0)));
    CHECK(!Result_Ignore(MidiSong_AddTempo(song, 0, 0)));
    M_Add(song, 480, 0xb0, 2);
    M_Add(song, 480, 0xb0, 4);
    MidiSong_SetLoop(song, 0, 1);
    CHECK(!Result_Ignore(MidiSong_Finish(song)));
    MidiSong_Free(song);

    song = M_Create(&allocator);
    MidiSong_SetRepeat(song, 0);
    CHECK(!Result_Ignore(MidiSong_Finish(song)));
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}
