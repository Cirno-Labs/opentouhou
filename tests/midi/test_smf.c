#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/smf.h"

#include <string.h>

#define M_HEADER(format_, tracks_)                                             \
    'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, (format_), 0, (tracks_), 0x01, 0xe0

#define M_TRACK(size_) 'M', 'T', 'r', 'k', 0, 0, 0, (size_)

static MIDI_SONG *M_Load(
    TEST_ALLOCATOR *const allocator, const uint8_t *const data,
    const size_t size, const MIDI_SMF_OPTIONS *const options)
{
    TestAllocator_Init(allocator);
    MIDI_SONG *song = nullptr;
    CHECK(Result_Log(
        MidiSmf_Load(data, size, options, &allocator->allocator, &song),
        LOG_LEVEL_ERROR));
    return song;
}

static void M_CheckEvent(
    const MIDI_EVENT *const event, const uint32_t tick,
    const uint8_t *const data, const uint32_t size)
{
    CHECK_EQ_INT(event->tick, tick);
    CHECK_EQ_INT(event->size, size);
    if (event->size == size) {
        CHECK(memcmp(event->data, data, size) == 0);
    }
}

static void M_Free(TEST_ALLOCATOR *const allocator, MIDI_SONG *const song)
{
    MidiSong_Free(song);
    CHECK_EQ_INT(allocator->live_blocks, 0);
    CHECK_EQ_INT(allocator->size_errors, 0);
}

TEST(reads_a_format_0_file)
{
    // clang-format off
    const uint8_t file[] = {
        M_HEADER(0, 1),
        M_TRACK(34),
        // Tempo 500000 at tick 0, then a text event that is dropped.
        0x00, 0xff, 0x51, 0x03, 0x07, 0xa1, 0x20,
        0x00, 0xff, 0x01, 0x02, 'h', 'i',
        // Program change, a note on, and its note off by running status.
        0x00, 0xc0, 0x05,
        0x00, 0x90, 0x3c, 0x64,
        0x83, 0x60, 0x3c, 0x00,
        // A GS reset at tick 480, then the end of the track.
        0x00, 0xf0, 0x03, 0x41, 0x10, 0xf7,
        0x00, 0xff, 0x2f, 0x00,
    };
    // clang-format on
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Load(&allocator, file, sizeof(file), nullptr);
    CHECK_EQ_INT(MidiSong_GetTicksPerQuarter(song), 480);

    size_t count = 0;
    const MIDI_EVENT *const events = MidiSong_GetEvents(song, &count);
    CHECK_EQ_INT(count, 4);
    M_CheckEvent(&events[0], 0, (const uint8_t[]) { 0xc0, 0x05 }, 2);
    M_CheckEvent(&events[1], 0, (const uint8_t[]) { 0x90, 0x3c, 0x64 }, 3);
    M_CheckEvent(&events[2], 480, (const uint8_t[]) { 0x90, 0x3c, 0x00 }, 3);
    M_CheckEvent(
        &events[3], 480, (const uint8_t[]) { 0xf0, 0x41, 0x10, 0xf7 }, 4);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 0), 500000);
    MIDI_LOOP loop = {};
    CHECK(!MidiSong_GetLoop(song, &loop));
    M_Free(&allocator, song);
}

TEST(merges_the_tracks_of_a_format_1_file)
{
    // clang-format off
    const uint8_t file[] = {
        M_HEADER(1, 2),
        M_TRACK(13),
        0x00, 0x90, 0x3c, 0x64,
        0x83, 0x60, 0x80, 0x3c, 0x00,
        0x00, 0xff, 0x2f, 0x00,
        // An unknown chunk between the tracks is skipped.
        'X', 'x', 'x', 'x', 0, 0, 0, 1, 0x00,
        M_TRACK(9),
        0x81, 0x70, 0x91, 0x40, 0x64,
        0x00, 0xff, 0x2f, 0x00,
    };
    // clang-format on
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Load(&allocator, file, sizeof(file), nullptr);
    size_t count = 0;
    const MIDI_EVENT *const events = MidiSong_GetEvents(song, &count);
    CHECK_EQ_INT(count, 3);
    M_CheckEvent(&events[0], 0, (const uint8_t[]) { 0x90, 0x3c, 0x64 }, 3);
    M_CheckEvent(&events[1], 240, (const uint8_t[]) { 0x91, 0x40, 0x64 }, 3);
    M_CheckEvent(&events[2], 480, (const uint8_t[]) { 0x80, 0x3c, 0x00 }, 3);
    M_Free(&allocator, song);
}

TEST(reads_a_loop_from_controller_markers)
{
    const MIDI_SMF_OPTIONS options = {
        .loop_start_controller = 2,
        .loop_end_controller = 4,
    };
    // Starts at 240 and 480, ends at 960 and 1440: the loop resumes after
    // the start at 480 and stops at the end at 960, whatever else plays at
    // those ticks.
    // clang-format off
    const uint8_t file[] = {
        M_HEADER(1, 2),
        M_TRACK(36),
        0x81, 0x70, 0xb0, 0x02, 0x00,
        0x81, 0x70, 0x90, 0x3c, 0x64,
        0x00, 0xb0, 0x02, 0x00,
        0x00, 0x90, 0x3e, 0x64,
        0x83, 0x60, 0xb0, 0x04, 0x00,
        0x00, 0x90, 0x40, 0x64,
        0x83, 0x60, 0xb0, 0x04, 0x00,
        0x00, 0xff, 0x2f, 0x00,
        M_TRACK(9),
        0x87, 0x40, 0x91, 0x43, 0x64,
        0x00, 0xff, 0x2f, 0x00,
    };
    // clang-format on
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Load(&allocator, file, sizeof(file), &options);
    size_t count = 0;
    const MIDI_EVENT *const events = MidiSong_GetEvents(song, &count);
    CHECK_EQ_INT(count, 8);
    MIDI_LOOP loop = {};
    CHECK(MidiSong_GetLoop(song, &loop));
    CHECK_EQ_INT(loop.start_tick, 480);
    CHECK_EQ_INT(loop.start_event, 3);
    CHECK_EQ_INT(events[3].data[1], 0x3e);
    CHECK_EQ_INT(loop.end_tick, 960);
    CHECK_EQ_INT(loop.end_event, 5);
    CHECK_EQ_INT(events[4].data[1], 0x04);
    M_Free(&allocator, song);
}

TEST(loops_the_whole_song_without_an_end_marker)
{
    const MIDI_SMF_OPTIONS options = {
        .loop_start_controller = 2,
        .loop_end_controller = 4,
    };
    // clang-format off
    const uint8_t file[] = {
        M_HEADER(0, 1),
        M_TRACK(14),
        0x81, 0x70, 0xb0, 0x02, 0x00,
        0x83, 0x60, 0x80, 0x3c, 0x00,
        0x00, 0xff, 0x2f, 0x00,
    };
    // clang-format on
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Load(&allocator, file, sizeof(file), &options);
    MIDI_LOOP loop = {};
    CHECK(MidiSong_GetLoop(song, &loop));
    CHECK_EQ_INT(loop.start_tick, 0);
    CHECK_EQ_INT(loop.start_event, 0);
    CHECK_EQ_INT(loop.end_tick, 720);
    CHECK_EQ_INT(loop.end_event, 2);
    M_Free(&allocator, song);
}

TEST(reads_tempos_in_base_257)
{
    const MIDI_SMF_OPTIONS options = { .tempo_in_base_257 = true };
    // clang-format off
    const uint8_t file[] = {
        M_HEADER(0, 1),
        M_TRACK(11),
        0x00, 0xff, 0x51, 0x03, 0x07, 0xa1, 0x20,
        0x00, 0xff, 0x2f, 0x00,
    };
    // clang-format on
    TEST_ALLOCATOR allocator;
    MIDI_SONG *const song = M_Load(&allocator, file, sizeof(file), &options);
    CHECK_EQ_INT(MidiSong_GetTempoAt(song, 0), 503752);
    M_Free(&allocator, song);
}

static void M_CheckFails(const uint8_t *const data, const size_t size)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SONG *song = nullptr;
    CHECK(!Result_Ignore(
        MidiSmf_Load(data, size, nullptr, &allocator.allocator, &song)));
    CHECK(song == nullptr);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(rejects_bad_files)
{
    const uint8_t no_header[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0 };
    M_CheckFails(no_header, sizeof(no_header));
    const uint8_t format_2[] = { M_HEADER(2, 0) };
    M_CheckFails(format_2, sizeof(format_2));
    // clang-format off
    const uint8_t smpte[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 0, 0xe7, 0x28,
    };
    // clang-format on
    M_CheckFails(smpte, sizeof(smpte));
    const uint8_t missing_track[] = { M_HEADER(0, 1) };
    M_CheckFails(missing_track, sizeof(missing_track));
    const uint8_t truncated[] = { M_HEADER(0, 1), M_TRACK(4), 0x00, 0x90 };
    M_CheckFails(truncated, sizeof(truncated));
    // clang-format off
    const uint8_t cut_message[] = {
        M_HEADER(0, 1),
        M_TRACK(3),
        0x00, 0x90, 0x3c,
    };
    // clang-format on
    M_CheckFails(cut_message, sizeof(cut_message));
    // clang-format off
    const uint8_t no_status[] = {
        M_HEADER(0, 1),
        M_TRACK(3),
        0x00, 0x3c, 0x64,
    };
    // clang-format on
    M_CheckFails(no_status, sizeof(no_status));
    // clang-format off
    const uint8_t long_delta[] = {
        M_HEADER(0, 1),
        M_TRACK(8),
        0x80, 0x80, 0x80, 0x80, 0x00, 0x90, 0x3c, 0x64,
    };
    // clang-format on
    M_CheckFails(long_delta, sizeof(long_delta));
}
