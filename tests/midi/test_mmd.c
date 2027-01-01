#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/mmd.h"
#include "midi/song.h"

#include <string.h>

#define M_HEADER_SIZE 0x4c
// Is the number of messages MMD sends at tick 0 to reset the channels.
#define M_RESET_COUNT 80

typedef struct {
    uint8_t bytes[512];
    size_t size;
} M_SONG;

typedef struct {
    TEST_ALLOCATOR allocator;
    MIDI_SONG *song;
    const MIDI_EVENT *events;
    size_t count;
} M_LOADED;

// Starts a song whose 18 tracks all end at once on channel 0.
static void M_Begin(M_SONG *const song, const uint8_t bpm, const uint8_t shift)
{
    memset(song, 0, sizeof(*song));
    song->bytes[0] = bpm;
    song->bytes[1] = shift;
    for (int i = 0; i < 18; i++) {
        song->bytes[2 + 4 * i] = M_HEADER_SIZE;
    }
    song->bytes[M_HEADER_SIZE] = 0xfe;
    song->size = M_HEADER_SIZE + 1;
}

static void M_Append(M_SONG *const song, const uint8_t *bytes, size_t size)
{
    memcpy(&song->bytes[song->size], bytes, size);
    song->size += size;
}

static void M_Track(
    M_SONG *const song, const int index, const uint8_t transpose,
    const uint8_t channel, const uint8_t *const bytes, const size_t size)
{
    uint8_t *const entry = &song->bytes[2 + 4 * index];
    entry[0] = (uint8_t)song->size;
    entry[1] = (uint8_t)(song->size >> 8);
    entry[2] = transpose;
    entry[3] = channel;
    M_Append(song, bytes, size);
}

static void M_Load(M_LOADED *const loaded, const M_SONG *const song)
{
    TestAllocator_Init(&loaded->allocator);
    const ALLOCATOR *const allocator = &loaded->allocator.allocator;
    const RESULT result =
        MidiMmd_Load(song->bytes, song->size, allocator, &loaded->song);
    CHECK(Result_Log(result, LOG_LEVEL_ERROR));
    loaded->events = MidiSong_GetEvents(loaded->song, &loaded->count);
    CHECK(loaded->count >= M_RESET_COUNT);
}

static void M_Free(M_LOADED *const loaded)
{
    MidiSong_Free(loaded->song);
    CHECK_EQ_INT(loaded->allocator.live_blocks, 0);
}

// Checks the nth message after the reset.
static void M_CheckEvent(
    const M_LOADED *const loaded, const size_t n, const uint32_t tick,
    const uint8_t *const bytes, const uint32_t size)
{
    CHECK(M_RESET_COUNT + n < loaded->count);
    const MIDI_EVENT *const event = &loaded->events[M_RESET_COUNT + n];
    CHECK_EQ_INT(event->tick, tick);
    CHECK_EQ_INT(event->size, size);
    CHECK(memcmp(event->data, bytes, size) == 0);
}

static void M_CheckNote(
    const M_LOADED *const loaded, const size_t n, const uint32_t tick,
    const uint8_t status, const uint8_t note, const uint8_t velocity)
{
    const uint8_t bytes[] = { status, note, velocity };
    M_CheckEvent(loaded, n, tick, bytes, sizeof(bytes));
}

static void M_CheckFails(const M_SONG *const song)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SONG *out = nullptr;
    const RESULT result =
        MidiMmd_Load(song->bytes, song->size, &allocator.allocator, &out);
    CHECK(!Result_Ignore(result));
    CHECK(out == nullptr);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

TEST(resets_the_channels_and_sets_the_tempo)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    M_LOADED loaded;
    M_Load(&loaded, &song);
    CHECK_EQ_INT(loaded.count, M_RESET_COUNT);
    const uint8_t bend[] = { 0xef, 0x00, 0x40 };
    CHECK(memcmp(loaded.events[75].data, bend, sizeof(bend)) == 0);
    CHECK_EQ_INT(MidiSong_GetTicksPerQuarter(loaded.song), 48);
    CHECK_EQ_INT(MidiSong_GetTempoAt(loaded.song, 0), 500000);
    MIDI_LOOP loop;
    CHECK(!MidiSong_GetLoop(loaded.song, &loop));
    M_Free(&loaded);
}

TEST(plays_a_note_for_its_gate)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    const uint8_t track[] = { 60, 10, 5, 100, 0xfe };
    M_Track(&song, 0, 0, 3, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    CHECK_EQ_INT(loaded.count, M_RESET_COUNT + 2);
    M_CheckNote(&loaded, 0, 1, 0x93, 60, 100);
    M_CheckNote(&loaded, 1, 6, 0x93, 60, 0);
    M_Free(&loaded);
}

TEST(repeats_the_bytes_a_compressed_command_leaves_out)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    const uint8_t track[] = { 60, 4, 2, 100, 0x88, 62, 0x81, 90, 0xfe };
    M_Track(&song, 0, 0, 0, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    M_CheckNote(&loaded, 0, 1, 0x90, 60, 100);
    M_CheckNote(&loaded, 1, 3, 0x90, 60, 0);
    M_CheckNote(&loaded, 2, 5, 0x90, 62, 100);
    M_CheckNote(&loaded, 3, 7, 0x90, 62, 0);
    M_CheckNote(&loaded, 4, 9, 0x90, 62, 90);
    M_Free(&loaded);
}

TEST(strikes_a_note_again_only_as_it_ends)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    // clang-format off
    const uint8_t track[] = {
        60, 1, 1, 100,
        60, 1, 5, 100,
        60, 10, 5, 100,
        0xfe,
    };
    // clang-format on
    M_Track(&song, 0, 0, 0, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    M_CheckNote(&loaded, 0, 1, 0x90, 60, 100);
    M_CheckNote(&loaded, 1, 2, 0x90, 60, 0);
    M_CheckNote(&loaded, 2, 2, 0x90, 60, 100);
    M_CheckNote(&loaded, 3, 8, 0x90, 60, 0);
    CHECK_EQ_INT(loaded.count, M_RESET_COUNT + 4);
    M_Free(&loaded);
}

TEST(transposes_melodic_tracks_only)
{
    M_SONG song;
    M_Begin(&song, 120, 2);
    const uint8_t track[] = { 60, 1, 1, 100, 0xfe };
    M_Track(&song, 0, 0x74, 0, track, sizeof(track));
    M_Track(&song, 1, 0x80, 9, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    M_CheckNote(&loaded, 0, 1, 0x90, 50, 100);
    M_CheckNote(&loaded, 1, 1, 0x99, 60, 100);
    M_Free(&loaded);
}

TEST(plays_a_loop_body_its_count_of_times)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    // clang-format off
    const uint8_t track[] = {
        0xf9, 0, 0, 0,
        60, 2, 1, 100,
        0xf8, 3, 0, 0,
        0xfe,
    };
    // clang-format on
    M_Track(&song, 0, 0, 0, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    CHECK_EQ_INT(loaded.count, M_RESET_COUNT + 6);
    M_CheckNote(&loaded, 0, 1, 0x90, 60, 100);
    M_CheckNote(&loaded, 2, 3, 0x90, 60, 100);
    M_CheckNote(&loaded, 4, 5, 0x90, 60, 100);
    M_Free(&loaded);
}

TEST(loops_from_where_every_track_repeats)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    // clang-format off
    const uint8_t first[] = {
        0xf9, 0, 0, 0,
        60, 12, 6, 100,
        0xf8, 0, 0, 0,
    };
    const uint8_t second[] = {
        62, 20, 1, 100,
        0xf9, 0, 0, 0,
        64, 8, 1, 100,
        0xf8, 0, 0, 0,
    };
    // clang-format on
    M_Track(&song, 0, 0, 0, first, sizeof(first));
    M_Track(&song, 1, 0, 1, second, sizeof(second));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    MIDI_LOOP loop;
    CHECK(MidiSong_GetLoop(loaded.song, &loop));
    CHECK_EQ_INT(loop.start_tick, 29);
    CHECK_EQ_INT(loop.end_tick, 29 + 24);
    for (size_t i = M_RESET_COUNT; i < loaded.count; i++) {
        CHECK(loaded.events[i].tick < loop.end_tick);
    }
    CHECK(loaded.events[loop.start_event].tick >= loop.start_tick);
    CHECK(loaded.events[loop.start_event - 1].tick < loop.start_tick);
    CHECK_EQ_INT(loop.end_event, loaded.count);
    M_Free(&loaded);
}

TEST(sends_user_and_inline_sysex)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    const uint8_t message[] = { 0x41, 0x83, 0x10, 0x20, 0x84, 0xf7 };
    const size_t message_offset = song.size;
    M_Append(&song, message, sizeof(message));
    const size_t table = song.size;
    const uint8_t entries[] = { 0, 0, (uint8_t)message_offset, 0 };
    M_Append(&song, entries, sizeof(entries));
    song.bytes[0x4a] = (uint8_t)table;
    // clang-format off
    const uint8_t track[] = {
        0x91, 1, 0, 0,
        0x98, 1, 5, 6, 0x80, 0x81, 0x82, 0xf7,
        0x98, 1, 0, 0, 0xf7,
        0xfe,
    };
    // clang-format on
    M_Track(&song, 0, 0, 4, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    CHECK_EQ_INT(loaded.count, M_RESET_COUNT + 2);
    const uint8_t user[] = { 0xf0, 0x41, 0x10, 0x20, 0x50, 0xf7 };
    M_CheckEvent(&loaded, 0, 1, user, sizeof(user));
    const uint8_t inline_sysex[] = { 0xf0, 5, 6, 4, 0xf7 };
    M_CheckEvent(&loaded, 1, 2, inline_sysex, sizeof(inline_sysex));
    M_Free(&loaded);
}

TEST(sends_channel_messages)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    // clang-format off
    const uint8_t track[] = {
        0xeb, 0, 7, 90,
        0xec, 0, 5, 0,
        0xe2, 0, 6, 8,
        0xe6, 0, 3, 0,
        0xee, 0, 0, 0x50,
        0xfe,
    };
    // clang-format on
    M_Track(&song, 0, 0, 1, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    M_CheckNote(&loaded, 0, 1, 0xb1, 7, 90);
    const uint8_t program[] = { 0xc1, 5 };
    M_CheckEvent(&loaded, 1, 1, program, sizeof(program));
    M_CheckNote(&loaded, 2, 1, 0xb1, 0x00, 8);
    M_CheckNote(&loaded, 3, 1, 0xb1, 0x20, 0);
    const uint8_t bank_program[] = { 0xc1, 6 };
    M_CheckEvent(&loaded, 4, 1, bank_program, sizeof(bank_program));
    M_CheckNote(&loaded, 5, 1, 0xe2, 0, 0x50);
    M_Free(&loaded);
}

TEST(scales_the_tempo_within_the_mpu_limits)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    // clang-format off
    const uint8_t track[] = {
        0xe7, 1, 0x20, 0,
        0xe7, 1, 0x04, 0,
        0xfe,
    };
    // clang-format on
    M_Track(&song, 0, 0, 0, track, sizeof(track));
    M_LOADED loaded;
    M_Load(&loaded, &song);
    CHECK_EQ_INT(MidiSong_GetTempoAt(loaded.song, 1), 1000000);
    CHECK_EQ_INT(MidiSong_GetTempoAt(loaded.song, 2), 1875000);
    M_Free(&loaded);
}

TEST(rejects_bad_songs)
{
    M_SONG song;
    M_Begin(&song, 120, 0);
    song.size = M_HEADER_SIZE - 1;
    M_CheckFails(&song);

    M_Begin(&song, 120, 0);
    const uint8_t cut[] = { 60, 1, 1 };
    M_Track(&song, 0, 0, 0, cut, sizeof(cut));
    M_CheckFails(&song);

    M_Begin(&song, 120, 0);
    const uint8_t tight[] = { 0xf9, 0, 0, 0, 0xf8, 0, 0, 0 };
    M_Track(&song, 0, 0, 0, tight, sizeof(tight));
    M_CheckFails(&song);

    M_Begin(&song, 120, 0);
    const uint8_t sysex[] = { 0x97, 1, 0, 0, 0xfe };
    song.bytes[0x4a] = 0xff;
    song.bytes[0x4b] = 0xff;
    M_Track(&song, 0, 0, 0, sysex, sizeof(sysex));
    M_CheckFails(&song);
}
